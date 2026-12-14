#include "pixel-commands.h"
#include "layer-commands.h"
#include "shapes.h"
#include "affine.h"
#include "persistence/project-store.h"
#include "render/cancellation.h"
#include "render/compositor.h"
#include "render/effects.h"
#include "render/fills.h"
#include "domain/schema.h"
#include "raster/paint-result.h"
#include <QJsonArray>
#include <QPainter>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void check(const std::function<bool()> &cancelled){if(cancelled&&cancelled())throw std::runtime_error("Pixel operation cancelled");}
static void sizeCheck(QSize size){if(size.width()<1||size.height()<1||size.width()>16384||size.height()>16384)throw std::runtime_error("Expanded pixel source exceeds the size limit");}
template<typename Function>static void tiles(QSize size,const std::function<bool()> &cancelled,Function function){for(int y=0;y<size.height();y+=512)for(int x=0;x<size.width();x+=512){check(cancelled);function(QRect(x,y,512,512).intersected(QRect({},size)));}}
static TiledImage translated(const TiledImage &source,QSize size,QPoint offset,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    sizeCheck(size);TiledImage result(size.width(),size.height(),std::move(pool));tiles(source.size(),cancelled,[&](QRect part){result.replaceRegion(part.topLeft()+offset,source.region(part));});return result;
}
static void expandRaster(Layer &layer,QRect rectangle,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    const auto transform=layerTransform(layer.properties);const auto local=transform.inverted().mapRect(QRectF(rectangle)).toAlignedRect();const auto bounds=QRect({},layer.pixels.size()).united(local);if(bounds==QRect({},layer.pixels.size()))return;
    auto pixels=translated(layer.pixels,bounds.size(),-bounds.topLeft(),std::move(pool),cancelled);const auto position=transform.map(QPointF(bounds.topLeft()));layer.properties[s("x")]=position.x();layer.properties[s("y")]=position.y();layer.pixels=std::move(pixels);
}
static Snapshot isolated(const Snapshot &snapshot,Layer layer){auto result=snapshot;layer.properties[s("parentId")]=QJsonValue();layer.properties[s("visible")]=true;layer.properties[s("opacity")]=1;layer.properties[s("blend")]=s("source-over");layer.properties[s("clipping")]=false;result.layers={std::move(layer)};result.properties[s("colorMode")]=s("RGB");return result;}
qint64 pixelCommandReservation(const Snapshot &snapshot,const QString &command,bool maskTarget){
    const auto *layer=snapshot.find(snapshot.activeId());if(!layer)throw std::runtime_error("No active pixel operation layer");
    if(command==s("applyMask")||command==s("copySelection")){auto content=*layer;if(command==s("copySelection")){content.properties.remove(s("styles"));content.properties.remove(s("psdEffects"));content.properties[s("fillOpacity")]=1;}return renderReservation(isolated(snapshot,std::move(content)));}
    if(command==s("expandMask")||(maskTarget&&(command==s("fillSelection")||command==s("clearSelection")))){Layer source{baseLayer(s("raster"),s("Mask")),layer->mask,{}};const auto mask=layer->properties.value(s("mask")).toObject();for(auto it=mask.begin();it!=mask.end();++it)if(transformProperty(it.key()))source.properties[it.key()]=it.value();return renderReservation(isolated(snapshot,std::move(source)));}
    return 64LL*1024*1024;
}
static void expandMask(Snapshot &snapshot,Layer &layer,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    auto props=layer.properties.value(s("mask")).toObject();const auto transform=layerTransform(props);const auto document=QRect({},snapshot.size());
    if(transform.m11()==1&&transform.m22()==1&&transform.m12()==0&&transform.m21()==0&&transform.mapRect(QRectF({},layer.mask.size())).contains(QRectF(document)))return;
    const auto bounds=transform.mapRect(QRectF({},layer.mask.size())).toAlignedRect().united(document);sizeCheck(bounds.size());Layer source{baseLayer(s("raster"),s("Mask source")),layer.mask,{}};for(auto it=props.begin();it!=props.end();++it)if(transformProperty(it.key()))source.properties[it.key()]=it.value();const auto input=isolated(snapshot,std::move(source));
    TiledImage result(bounds.width(),bounds.height(),std::move(pool));const int gray=props.value(s("defaultColor")).toInt(255);tiles(bounds.size(),cancelled,[&](QRect part){auto image=QImage(part.size(),QImage::Format_ARGB32_Premultiplied);image.fill(QColor(gray,gray,gray));{QPainter painter(&image);painter.drawImage(0,0,render(input,part.translated(bounds.topLeft()),1,false));}result.replaceRegion(part.topLeft(),image);});
    layer.mask=std::move(result);props[s("x")]=bounds.x();props[s("y")]=bounds.y();for(auto key:{"scale","scaleY"})props[s(key)]=1;for(auto key:{"rotation","skew"})props[s(key)]=0;for(auto key:{"flipX","flipY"})props[s(key)]=false;layer.properties[s("mask")]=props;
}
Snapshot gradientMask(Snapshot snapshot,QJsonObject gradient,const Selection &selection,double opacity,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    validateGradient(gradient,true);auto *layer=snapshot.find(snapshot.activeId());if(!layer||layer->mask.isNull()||layerLocked(snapshot,*layer)||!layerVisible(snapshot,*layer))throw std::runtime_error("Choose a visible, unlocked mask");if(!std::isfinite(opacity)||opacity<0||opacity>1)throw std::runtime_error("Invalid gradient opacity");check(cancelled);expandMask(snapshot,*layer,pool,cancelled);auto stops=gradient.value(s("stops")).toArray();for(int i=0;i<stops.size();++i){auto stop=stops[i].toObject();const QColor color(stop.value(s("color")).toString());const int gray=qRound(color.red()*.2126+color.green()*.7152+color.blue()*.0722);stop[s("color")]=QColor(gray,gray,gray).name();stops[i]=stop;}gradient[s("stops")]=stops;const QJsonObject fill{{s("kind"),s("gradient")},{s("gradient"),gradient},{s("alpha"),opacity}};const auto transform=layerTransform(layer->properties.value(s("mask")).toObject()),inverse=transform.inverted();QPainterPath path;path.addRect(QRectF({},snapshot.size()));const auto affected=(selection.isEmpty()?QRect({},snapshot.size()):selection.bounds().intersected(QRect({},snapshot.size())));const auto changed=inverse.mapRect(QRectF(affected)).toAlignedRect().intersected(QRect({},layer->mask.size()));
    for(int y=changed.top();!changed.isEmpty()&&y<=changed.bottom();y+=512)for(int x=changed.left();x<=changed.right();x+=512){check(cancelled);const auto part=QRect(x,y,512,512).intersected(changed);const auto original=layer->mask.region(part);auto image=original.convertToFormat(QImage::Format_ARGB32_Premultiplied);{QPainter painter(&image);painter.translate(-part.x(),-part.y());if(!selection.isEmpty()&&!selection.sampled())painter.setClipPath(inverse.map(selection.path(transform.mapRect(QRectF(part)).toAlignedRect().adjusted(-1,-1,1,1))));painter.setTransform(inverse,true);paintFill(painter,path,fill,snapshot.size());}layer->mask.replaceRegion(part.topLeft(),selectedPaintResult(original,image,selection,part,transform));}check(cancelled);validateMetadata(ProjectStore::metadata(snapshot));return snapshot;
}
Snapshot shapeMask(Snapshot snapshot,const QString &kind,QPointF start,QPointF end,const Selection &selection,QColor color,double opacity,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    auto *layer=snapshot.find(snapshot.activeId());if(!layer||layer->mask.isNull()||layerLocked(snapshot,*layer)||!layerVisible(snapshot,*layer))throw std::runtime_error("Choose a visible, unlocked mask");if(!shapeTool(kind)||!color.isValid()||!std::isfinite(opacity)||opacity<0||opacity>1)throw std::runtime_error("Invalid mask shape");check(cancelled);expandMask(snapshot,*layer,pool,cancelled);const auto area=QRectF(start,end).normalized();const int gray=qRound(color.red()*.2126+color.green()*.7152+color.blue()*.0722);color=QColor(gray,gray,gray);const auto shape=shapeSettings(kind,{std::max(1.,area.width()),std::max(1.,area.height())},color.name());const auto path=QTransform::fromTranslate(area.x(),area.y()).map(shapePath(shape));const auto transform=layerTransform(layer->properties.value(s("mask")).toObject()),inverse=transform.inverted();const auto changed=inverse.mapRect(area.adjusted(-2,-2,2,2)).toAlignedRect().intersected(QRect({},layer->mask.size()));
    for(int y=changed.top();!changed.isEmpty()&&y<=changed.bottom();y+=512)for(int x=changed.left();x<=changed.right();x+=512){check(cancelled);const auto part=QRect(x,y,512,512).intersected(changed);const auto original=layer->mask.region(part);auto image=original.convertToFormat(QImage::Format_ARGB32_Premultiplied);{QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);painter.translate(-part.x(),-part.y());if(!selection.isEmpty()&&!selection.sampled())painter.setClipPath(inverse.map(selection.path(transform.mapRect(QRectF(part)).toAlignedRect().adjusted(-1,-1,1,1))));painter.setTransform(inverse,true);painter.setOpacity(opacity);if(kind==s("line")){painter.setPen(QPen(color,2,Qt::SolidLine,Qt::FlatCap));painter.setBrush(Qt::NoBrush);painter.drawPath(path);}else painter.fillPath(path,color);}layer->mask.replaceRegion(part.topLeft(),selectedPaintResult(original,image,selection,part,transform));}
    check(cancelled);validateMetadata(ProjectStore::metadata(snapshot));return snapshot;
}
Snapshot pixelCommand(Snapshot snapshot,const QString &command,const Selection &selection,QColor color,double opacity,bool maskTarget,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    check(cancelled);auto *layer=snapshot.find(snapshot.activeId());if(!layer||layerLocked(snapshot,*layer))throw std::runtime_error("Choose an unlocked layer and parent groups");if(!std::isfinite(opacity)||opacity<0||opacity>1||!color.isValid())throw std::runtime_error("Pixel fill settings are invalid");
    if(command==s("copySelection")){
        if(selection.isEmpty()||layer->type()==s("group")||layer->type()==s("adjustment"))throw std::runtime_error("Select content in a pixel, text, shape, or fill layer");
        const auto bounds=selection.bounds().intersected(QRect({},snapshot.size()));if(bounds.isEmpty())throw std::runtime_error("The selection is outside the canvas");
        const auto original=*layer;auto content=original;content.properties.remove(s("styles"));content.properties.remove(s("psdEffects"));content.properties[s("fillOpacity")]=1;const auto input=isolated(snapshot,content);const int halo=int(std::ceil(content.properties.value(s("mask")).toObject().value(s("feather")).toDouble()*3))+2;
        TiledImage pixels(bounds.width(),bounds.height(),pool);bool populated=false;tiles(bounds.size(),cancelled,[&](QRect part){const auto world=part.translated(bounds.topLeft());auto image=render(input,world.adjusted(-halo,-halo,halo,halo),1,false).copy(halo,halo,part.width(),part.height());{QPainter painter(&image);painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);painter.drawImage(0,0,selection.region(world));}for(int y=0;y<image.height()&&!populated;++y)for(int x=0;x<image.width();++x)if(image.pixelColor(x,y).alpha()){populated=true;break;}pixels.replaceRegion(part.topLeft(),image);});
        if(!populated)throw std::runtime_error("The selection contains no pixels");Layer copy{baseLayer(s("raster"),(original.properties.value(s("name")).toString()+QStringLiteral(" 选区副本")).left(200)),std::move(pixels),{}};copy.properties[s("x")]=bounds.x();copy.properties[s("y")]=bounds.y();for(const auto *key:{"parentId","opacity","blend","styles","stylesEnabled","fillOpacity"})if(original.properties.contains(s(key)))copy.properties[s(key)]=original.properties.value(s(key));for(auto it=original.attachments.cbegin();it!=original.attachments.cend();++it)if(it.key()!=s("smartSource"))copy.attachments[it.key()]=it.value();for(auto it=original.attachmentStorage.cbegin();it!=original.attachmentStorage.cend();++it)if(it.key()!=s("smartSource"))copy.attachmentStorage[it.key()]=it.value();const auto id=copy.id();const auto position=std::find_if(snapshot.layers.begin(),snapshot.layers.end(),[&](const Layer &item){return item.id()==original.id();});snapshot.layers.insert(position+1,std::move(copy));canonicalizeLayers(snapshot);snapshot.properties[s("activeId")]=id;snapshot.selectedLayers={id};check(cancelled);validateMetadata(ProjectStore::metadata(snapshot));return snapshot;
    }
    if(command==s("addMask")||command==s("hideMask")){
        if(!layer->mask.isNull())return snapshot;const bool hide=command==s("hideMask");const auto size=snapshot.size();TiledImage mask(size.width(),size.height(),pool);tiles(size,cancelled,[&](QRect part){QImage image(part.size(),QImage::Format_RGBA8888);image.fill((hide&&!selection.isEmpty())||(!hide&&selection.isEmpty())?Qt::white:Qt::black);if(!selection.isEmpty()){const auto alpha=selection.region(part);for(int y=0;y<part.height();++y){auto *row=image.scanLine(y);const auto *input=alpha.constScanLine(y);for(int x=0;x<part.width();++x){const auto value=uchar(hide?255-input[x*4+3]:input[x*4+3]);row[x*4]=row[x*4+1]=row[x*4+2]=value;row[x*4+3]=255;}}}mask.replaceRegion(part.topLeft(),image);});
        layer->mask=std::move(mask);layer->properties[s("mask")]=QJsonObject{{s("x"),0},{s("y"),0},{s("scale"),1},{s("scaleY"),1},{s("rotation"),0},{s("skew"),0},{s("flipX"),false},{s("flipY"),false},{s("defaultColor"),hide||!selection.isEmpty()?0:255},{s("density"),1},{s("feather"),0},{s("enabled"),true},{s("linked"),true}};
    }else if(command==s("fillSelection")||command==s("clearSelection")){
        if(!layerVisible(snapshot,*layer))throw std::runtime_error("Show the layer and its parent groups before editing pixels");
        if(!maskTarget&&(layer->type()!=s("raster")||layer->properties.contains(s("smartObject"))))throw std::runtime_error("Rasterize the layer before editing pixels");if(maskTarget&&layer->mask.isNull())throw std::runtime_error("Choose an existing mask");
        if(maskTarget)expandMask(snapshot,*layer,pool,cancelled);else if(command==s("fillSelection"))expandRaster(*layer,selection.isEmpty()?QRect({},snapshot.size()):selection.bounds(),pool,cancelled);
        auto &pixels=maskTarget?layer->mask:layer->pixels;const auto transform=layerTransform(maskTarget?layer->properties.value(s("mask")).toObject():layer->properties),inverse=transform.inverted();const auto changed=selection.isEmpty()?QRect({},pixels.size()):inverse.mapRect(QRectF(selection.bounds())).toAlignedRect().adjusted(-1,-1,1,1).intersected(QRect({},pixels.size()));
        color.setAlpha(255);if(maskTarget){const int value=command==s("clearSelection")?0:qRound(color.red()*.2126+color.green()*.7152+color.blue()*.0722);color=QColor(value,value,value);}
        for(int y=changed.top();!changed.isEmpty()&&y<=changed.bottom();y+=512)for(int x=changed.left();x<=changed.right();x+=512){check(cancelled);const auto part=QRect(x,y,512,512).intersected(changed);const auto original=pixels.region(part);auto image=original.convertToFormat(QImage::Format_ARGB32_Premultiplied);{QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);painter.translate(-part.x(),-part.y());if(!selection.isEmpty()&&!selection.sampled())painter.setClipPath(inverse.map(selection.path(transform.mapRect(QRectF(part)).toAlignedRect().adjusted(-1,-1,1,1))));if(command==s("clearSelection")&&!maskTarget)painter.setCompositionMode(QPainter::CompositionMode_Clear);else painter.setOpacity(opacity);painter.fillRect(part,color);}pixels.replaceRegion(part.topLeft(),selectedPaintResult(original,image,selection,part,transform));}
    }else{
        if(layer->mask.isNull())throw std::runtime_error("The selected layer has no mask");auto mask=layer->properties.value(s("mask")).toObject();
        if(command==s("deleteMask")){layer->mask={};layer->properties.remove(s("mask"));}
        else if(command==s("toggleMask")||command==s("linkMask")){const auto key=command==s("toggleMask")?s("enabled"):s("linked");mask[key]=!mask.value(key).toBool(true);layer->properties[s("mask")]=mask;}
        else if(command==s("invertMask")){tiles(layer->mask.size(),cancelled,[&](QRect part){auto image=layer->mask.region(part);for(int y=0;y<part.height();++y){auto *row=image.scanLine(y);for(int x=0;x<part.width();++x){const auto gray=uchar(255-row[x*4]);row[x*4]=row[x*4+1]=row[x*4+2]=gray;row[x*4+3]=255;}}layer->mask.replaceRegion(part.topLeft(),image);});mask[s("defaultColor")]=255-mask.value(s("defaultColor")).toInt(255);layer->properties[s("mask")]=mask;}
        else if(command==s("expandMask"))expandMask(snapshot,*layer,pool,cancelled);
        else if(command==s("applyMask")){
            if(layer->type()==s("group")||layer->type()==s("adjustment"))throw std::runtime_error("Merge a group or adjustment layer before applying its mask");const auto input=isolated(snapshot,*layer);bool styled=false;const auto styles=layer->properties.value(s("styles")).toObject();if(layer->properties.value(s("stylesEnabled")).toBool(true))for(auto it=styles.begin();it!=styles.end();++it)styled|=it.value().toObject().value(s("enabled")).toBool();
            TiledImage pixels;if(styled)pixels=renderTiled(input,QRect({},snapshot.size()),pool,false,cancelled);else{pixels=TiledImage(snapshot.size().width(),snapshot.size().height(),pool);const int halo=int(std::ceil(mask.value(s("feather")).toDouble()*3))+2;tiles(snapshot.size(),cancelled,[&](QRect part){const auto image=render(input,part.adjusted(-halo,-halo,halo,halo),1,false).copy(halo,halo,part.width(),part.height());pixels.replaceRegion(part.topLeft(),image);});}
            layer->pixels=std::move(pixels);layer->mask={};layer->properties[s("type")]=s("raster");layer->properties.remove(s("smartObject"));layer->properties.remove(s("textBlendGamma"));layer->properties.remove(s("textOptions"));layer->properties.remove(s("textWarp"));layer->attachments.clear();layer->attachmentStorage.clear();for(const auto &key:QStringList{s("shape"),s("fill"),s("width"),s("height"),s("mask"),s("paragraph"),s("text"),s("font"),s("fontSize"),s("fontWeight"),s("psdFont"),s("bold"),s("italic"),s("underline"),s("strike"),s("align"),s("lineHeight"),s("letterSpacing"),s("boxWidth"),s("boxHeight"),s("color"),s("styles"),s("stylesEnabled"),s("stylesModified"),s("psdEffects"),s("textRasterCache"),s("psdTextSource"),s("textMode"),s("textGeometry"),s("textCacheOrigin"),s("fillOpacity"),s("filters"),s("cornerRadii")})layer->properties.remove(key);for(auto key:{"x","y","rotation","skew"})layer->properties[s(key)]=0;for(auto key:{"scale","scaleY"})layer->properties[s(key)]=1;for(auto key:{"flipX","flipY"})layer->properties[s(key)]=false;
        }else throw std::runtime_error("Unknown pixel command");
    }
    check(cancelled);validateMetadata(ProjectStore::metadata(snapshot));return snapshot;
}
Selection selectionFromLayer(const Snapshot &snapshot,const QString &layerId,bool fromMask,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    check(cancelled);
    if(!pool)pool=std::make_shared<PagePool>();
    const auto *target=snapshot.find(layerId);
    if(!target)throw std::runtime_error("Selected layer was not found");
    const QRect canvas({},snapshot.size());
    if(canvas.isEmpty())return {};
    auto loadMask=[&](const Layer &source){
        if(source.mask.isNull())throw std::runtime_error("The selected layer has no mask");
        Layer copy=source;
        auto props=copy.properties.value(s("mask")).toObject();
        props[s("enabled")]=true;
        copy.properties[s("mask")]=props;
        TiledImage alpha(canvas.width(),canvas.height(),pool);
        tiles(canvas.size(),cancelled,[&](QRect part){
            const auto rendered=renderMask(copy,part,1).convertToFormat(QImage::Format_RGBA8888);
            QImage tile(part.size(),QImage::Format_RGBA8888);
            for(int yy=0;yy<part.height();++yy){
                const uchar *src=rendered.constScanLine(yy);
                uchar *dst=tile.scanLine(yy);
                for(int xx=0;xx<part.width();++xx){
                    const uchar a=src[xx*4+3];
                    dst[xx*4]=dst[xx*4+1]=dst[xx*4+2]=a?255:0;
                    dst[xx*4+3]=a;
                }
            }
            alpha.replaceRegion(part.topLeft(),tile);
        });
        return Selection::fromAlpha(std::move(alpha),{});
    };
    if(fromMask)return loadMask(*target);
    if(target->type()==s("adjustment"))return target->mask.isNull()?Selection(canvas):loadMask(*target);
    const auto transform=layerTransform(target->properties);
    const auto filters=target->properties.value(s("filters")).toArray();
    const bool hasFilters=std::any_of(filters.begin(),filters.end(),[](const QJsonValue &entry){const auto f=entry.toObject();return f.value(s("enabled")).toBool(true)&&f.value(s("strength")).toDouble(1)>0;});
    const bool simpleRaster=target->type()==s("raster")&&!target->pixels.isNull()&&!hasFilters&&!target->properties.contains(s("cornerRadii"))&&transform.m11()==1&&transform.m22()==1&&transform.m12()==0&&transform.m21()==0&&transform.dx()==std::floor(transform.dx())&&transform.dy()==std::floor(transform.dy());
    if(simpleRaster){
        const QPoint offset(int(transform.dx()),int(transform.dy()));
        const QRect visible=QRect(offset,target->pixels.size()).intersected(canvas);
        if(visible.isEmpty())return {};
        TiledImage alpha(visible.width(),visible.height(),pool);
        tiles(visible.size(),cancelled,[&](QRect part){
            auto tile=target->pixels.region(part.translated(visible.topLeft()-offset));
            for(int yy=0;yy<tile.height();++yy){
                uchar *row=tile.scanLine(yy);
                for(int xx=0;xx<tile.width();++xx){const uchar a=row[xx*4+3];row[xx*4]=row[xx*4+1]=row[xx*4+2]=a?255:0;}
            }
            alpha.replaceRegion(part.topLeft(),tile);
        });
        return Selection::fromAlpha(std::move(alpha),visible.topLeft());
    }
    Snapshot scene{snapshot.properties,{},snapshot.colorProfile,{}};
    scene.properties[s("colorMode")]=s("RGB");
    QSet<QString> members{layerId};
    if(target->type()==s("group")){
        for(const auto &layer:snapshot.layers){
            const Layer *current=&layer;
            QSet<QString> seen;
            while(current&&current->id()!=layerId){
                if(seen.contains(current->id()))break;
                seen.insert(current->id());
                current=snapshot.find(current->properties.value(s("parentId")).toString());
            }
            if(current)members.insert(layer.id());
        }
    }
    for(const auto &layer:snapshot.layers){
        if(!members.contains(layer.id()))continue;
        Layer copy=layer;
        if(copy.id()==layerId){
            copy.properties[s("parentId")]=QJsonValue();
            copy.properties[s("visible")]=true;
            copy.properties[s("opacity")]=1;
            copy.properties[s("blend")]=s("source-over");
            copy.properties[s("clipping")]=false;
            copy.properties[s("stylesEnabled")]=false;
            copy.mask={};
            copy.properties.remove(s("mask"));
        }
        scene.layers.push_back(std::move(copy));
    }
    QRect bounds=canvas;
    if(target->type()!=s("group")&&!hasFilters){
        const QRect projected=transform.mapRect(QRectF({},layerSize(*target))).toAlignedRect().adjusted(-4,-4,4,4).intersected(canvas);
        if(projected.isEmpty())return {};
        bounds=projected;
    }
    TiledImage alpha(bounds.width(),bounds.height(),pool);
    tiles(bounds.size(),cancelled,[&](QRect part){
        const QRect docPart=part.translated(bounds.topLeft());
        const auto rendered=render(scene,docPart,1,false,false,false).convertToFormat(QImage::Format_RGBA8888);
        QImage tile(part.size(),QImage::Format_RGBA8888);
        for(int yy=0;yy<part.height();++yy){
            const uchar *src=rendered.constScanLine(yy);
            uchar *dst=tile.scanLine(yy);
            for(int xx=0;xx<part.width();++xx){
                const uchar a=src[xx*4+3];
                dst[xx*4]=dst[xx*4+1]=dst[xx*4+2]=a?255:0;
                dst[xx*4+3]=a;
            }
        }
        alpha.replaceRegion(part.topLeft(),tile);
    });
    return Selection::fromAlpha(std::move(alpha),bounds.topLeft());
}
Selection colorRangeSelection(const Snapshot &snapshot,const ColorRangeOptions &options,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    const QSize size=snapshot.size();
    if(!size.isValid()||size.isEmpty())return {};
    const RenderCancellationScope scope(cancelled);
    checkRenderCancellation();
    const QRect bounds({},size);
    const auto scene=renderTiled(snapshot,bounds,pool,false,cancelled);
    TiledImage tiled(size.width(),size.height(),pool);
    bool any=false;
    for(int y=0;y<size.height();y+=512)for(int x=0;x<size.width();x+=512){
        checkRenderCancellation();
        const auto tile=QRect(x,y,512,512).intersected(bounds);
        const auto mask=colorRangeMask(scene.region(tile),options,cancelled);
        if(mask.isEmpty())continue;
        QImage rgba(tile.size(),QImage::Format_RGBA8888);
        for(int row=0;row<tile.height();++row){
            auto *dst=rgba.scanLine(row);
            for(int col=0;col<tile.width();++col){
                const uchar alpha=uchar(mask[row*tile.width()+col]);
                any|=alpha!=0;
                dst[0]=dst[1]=dst[2]=alpha?255:0;dst[3]=alpha;dst+=4;
            }
        }
        tiled.replaceRegion(tile.topLeft(),rgba);
    }
    if(!any)return {};
    return Selection::fromAlpha(std::move(tiled));
}
}
