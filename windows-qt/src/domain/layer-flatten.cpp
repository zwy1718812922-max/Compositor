#include "layer-flatten.h"
#include "layer-commands.h"
#include "persistence/project-store.h"
#include "render/compositor.h"
#include "render/text-layout.h"
#include "render/effects.h"
#include "render/filters.h"
#include <QFontMetricsF>
#include <QJsonArray>
#include <cmath>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static bool styled(const Layer &layer){if(!layer.properties.value(s("stylesEnabled")).toBool(true))return false;const auto styles=layer.properties.value(s("styles")).toObject();for(auto i=styles.begin();i!=styles.end();++i)if(i.value().toObject().value(s("enabled")).toBool())return true;return false;}
qint64 flattenReservation(const Snapshot &snapshot,const QString &command){return command==s("rasterize")?64LL*1024*1024:renderReservation(snapshot);}
Snapshot flattenLayers(Snapshot source,const QString &command,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    const auto check=[&]{if(cancelled&&cancelled())throw std::runtime_error("Layer conversion cancelled");};check();
    if(command==s("stampVisible")){
        QSet<QString> visibleIds;
        for(const auto &layer:source.layers)if(layerVisible(source,layer))visibleIds.insert(layer.id());
        require(!visibleIds.isEmpty(),"Show at least one layer before stamping visible layers");
        auto input=source;
        bool whole=false;int halo=2;
        for(const auto &layer:input.layers)if(visibleIds.contains(layer.id())){whole|=styled(layer);halo=std::max(halo,int(std::ceil(layer.properties.value(s("mask")).toObject().value(s("feather")).toDouble()*3))+2);}
        TiledImage pixels;
        if(whole){check();pixels=renderTiled(input,QRect({},source.size()),pool,false,cancelled);}
        else{pixels=TiledImage(source.size().width(),source.size().height(),pool);for(int y=0;y<source.size().height();y+=512)for(int x=0;x<source.size().width();x+=512){check();const auto part=QRect(x,y,512,512).intersected(QRect({},source.size()));const auto image=render(input,part.adjusted(-halo,-halo,halo,halo),1,false).copy(halo,halo,part.width(),part.height());pixels.replaceRegion(part.topLeft(),image);}}
        Layer stamped{baseLayer(s("raster"),QStringLiteral("盖印可见图层")),std::move(pixels),{}};
        const auto nextId=stamped.id();
        source.layers.push_back(std::move(stamped));
        canonicalizeLayers(source);
        source.properties[s("activeId")]=nextId;source.selectedLayers={nextId};
        check();validateMetadata(ProjectStore::metadata(source));return source;
    }
    auto *active=source.find(source.activeId());require(active,"No active layer");const auto id=active->id();require(!layerLocked(source,*active),"Unlock the layer and its parent groups");
    if(command==s("rasterize")){
        if(active->type()==s("raster")&&active->properties.contains(s("smartObject"))&&!active->pixels.isNull()){
            active->properties.remove(s("smartObject"));active->attachments.remove(s("smartSource"));
            active->attachmentStorage.remove(s("smartSource"));validateMetadata(ProjectStore::metadata(source));return source;
        }
        require(QStringList{s("text"),s("shape"),s("fill")}.contains(active->type()),"Choose a text, shape, or fill layer");Layer raw=*active;QRect bounds(QPoint(),layerSize(raw).toSize());const auto original=active->properties;
        if(raw.type()==s("shape")){const auto shape=original.value(s("shape")).toObject();const auto alignment=shape.value(s("kind"))==s("line")?s("center"):shape.value(s("strokeAlign")).toString();const double extent=shape.value(s("stroke"))==s("none")?0:shape.value(s("strokeWidth")).toDouble()*(alignment==s("inside")?0:alignment==s("outside")?1:.5)*(shape.value(s("lineJoin"))==s("miter")?10:1);const int pad=int(std::ceil(extent+2));bounds=QRect(-pad,-pad,int(std::ceil(shape.value(s("width")).toDouble()+2*pad)),int(std::ceil(shape.value(s("height")).toDouble()+2*pad)));}
        else if(raw.type()==s("text")&&raw.pixels.isNull()){const auto layout=layoutText(original);const QFontMetricsF metrics(layout.font);QRectF ink(QPointF(),layout.size);for(const auto &line:layout.lines)ink=ink.united(metrics.boundingRect(line.text).translated(line.x,line.y+textBaseline(original)));bounds=ink.toAlignedRect().adjusted(-1,-1,1,1);}
        if(raw.type()==s("text")&&raw.pixels.isNull()&&original.value(s("textWarp")).toObject().value(s("style")).toString(s("none"))!=s("none")){
            const auto size=layoutText(original).size;
            const auto padX=std::clamp(size.width()*.20,16.,256.),padY=std::clamp(size.height()*.85,24.,512.);
            bounds=bounds.united(QRectF({},size).adjusted(-padX,-padY,padX,padY).toAlignedRect());
        }
        require(bounds.width()>0&&bounds.height()>0&&bounds.width()<=16384&&bounds.height()<=16384,"Rasterized layer exceeds 16384 pixels");for(const auto key:{s("x"),s("y"),s("rotation"),s("skew")})raw.properties[key]=0;for(const auto key:{s("scale"),s("scaleY")})raw.properties[key]=1;raw.properties[s("flipX")]=false;raw.properties[s("flipY")]=false;raw.properties[s("filters")]=QJsonArray();TiledImage pixels(bounds.width(),bounds.height(),pool);
        for(int y=0;y<bounds.height();y+=512)for(int x=0;x<bounds.width();x+=512){check();const auto part=QRect(x,y,512,512).intersected(QRect({},bounds.size()));pixels.replaceRegion(part.topLeft(),renderLayerContent(raw,part.translated(bounds.topLeft())));}
        const auto origin=layerTransform(original).map(QPointF(bounds.topLeft()));active->properties[s("x")]=origin.x();active->properties[s("y")]=origin.y();active->properties[s("type")]=s("raster");active->properties.remove(s("smartObject"));active->attachments.remove(s("smartSource"));active->attachmentStorage.remove(s("smartSource"));active->properties.remove(s("textBlendGamma"));active->properties.remove(s("textOptions"));active->properties.remove(s("textWarp"));for(const auto key:{s("shape"),s("fill"),s("width"),s("height"),s("text"),s("font"),s("fontSize"),s("fontWeight"),s("color"),s("bold"),s("italic"),s("underline"),s("strike"),s("textMode"),s("boxWidth"),s("boxHeight"),s("align"),s("lineHeight"),s("letterSpacing"),s("paragraph"),s("textRasterCache"),s("psdTextSource"),s("textCacheOrigin"),s("textGeometry"),s("psdFont")})active->properties.remove(key);active->pixels=std::move(pixels);
    }else{
        const bool visible=command==s("mergeVisible");require(visible||command==s("mergeDown"),"Unknown layer conversion");const auto parent=active->properties.value(s("parentId")).toString();QStringList siblings,roots;for(const auto &layer:source.layers)if(layer.properties.value(s("parentId")).toString()==(visible?QString():parent))siblings.append(layer.id());if(visible){for(const auto &key:siblings)if(source.find(key)->properties.value(s("visible")).toBool(true))roots.append(key);}else{const auto at=siblings.indexOf(id);require(at>0,"No sibling layer below the current layer");roots={siblings[at-1],id};require(at+1>=siblings.size()||!source.find(siblings[at+1])->properties.value(s("clipping")).toBool(),"Release the clipping layer above before merging down");}
        require(roots.size()>=2,"Choose at least two visible sibling layers");QSet<QString> removed,hidden;for(const auto &layer:source.layers){const Layer *current=&layer;while(current&&!roots.contains(current->id()))current=source.find(current->properties.value(s("parentId")).toString());if(current){removed.insert(layer.id());require(!layerLocked(source,layer),"Unlock every layer in the merged subtrees");if(visible&&!layerVisible(source,layer))hidden.insert(layer.id());}}
        for(const auto &key:roots){const auto &layer=*source.find(key);require(layer.properties.value(s("visible")).toBool(true),"Show both layers before merging down");if(!visible)require(layer.properties.value(s("blend"))==s("source-over")&&!layer.properties.value(s("clipping")).toBool(),"Merge down requires normal blending without clipping");}
        auto input=source;std::erase_if(input.layers,[&](const Layer &layer){return !removed.contains(layer.id());});for(auto &layer:input.layers)if(roots.contains(layer.id()))layer.properties[s("parentId")]=QJsonValue();bool whole=false;int halo=2;for(const auto &layer:input.layers){whole|=styled(layer);halo=std::max(halo,int(std::ceil(layer.properties.value(s("mask")).toObject().value(s("feather")).toDouble()*3))+2);}TiledImage pixels;if(whole){check();pixels=renderTiled(input,QRect({},source.size()),pool,false,cancelled);}else pixels=TiledImage(source.size().width(),source.size().height(),pool);if(!whole)for(int y=0;y<source.size().height();y+=512)for(int x=0;x<source.size().width();x+=512){check();const auto part=QRect(x,y,512,512).intersected(QRect({},source.size()));const auto image=render(input,part.adjusted(-halo,-halo,halo,halo),1,false).copy(halo,halo,part.width(),part.height());pixels.replaceRegion(part.topLeft(),image);}
        Layer merged{baseLayer(s("raster"),visible?QStringLiteral("合并可见图层"):active->properties.value(s("name")).toString()),std::move(pixels),{}};if(!visible&&!parent.isEmpty())merged.properties[s("parentId")]=parent;const auto nextId=merged.id();std::vector<Layer> layers;bool inserted=false;for(auto layer:source.layers){if(!visible&&!inserted&&removed.contains(layer.id())){layers.push_back(merged);inserted=true;}if(!removed.contains(layer.id())||hidden.contains(layer.id())){if(hidden.contains(layer.id())&&removed.contains(layer.properties.value(s("parentId")).toString())&&!hidden.contains(layer.properties.value(s("parentId")).toString())){layer.properties[s("parentId")]=QJsonValue();layer.properties[s("visible")]=false;}layers.push_back(std::move(layer));}}if(visible)layers.push_back(std::move(merged));source.layers=std::move(layers);canonicalizeLayers(source);source.properties[s("activeId")]=nextId;source.selectedLayers={nextId};
    }
    check();validateMetadata(ProjectStore::metadata(source));return source;
}

Snapshot buildFrequencySeparation(const Snapshot &snapshot,double radius,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    const auto check=[&]{if(cancelled&&cancelled())throw std::runtime_error("Cancelled");};
    check();
    const double r=std::clamp(radius,0.5,50.);
    Snapshot next=snapshot;
    const QString activeId=next.activeId();
    const auto *orig=next.find(activeId);
    if(!orig||layerLocked(next,*orig)||!layerVisible(next,*orig))throw std::runtime_error("Choose a visible unlocked raster layer for Frequency Separation");
    if(orig->type()!=s("raster")||orig->properties.contains(s("smartObject"))||orig->pixels.isNull())throw std::runtime_error("Rasterize the active layer before building Frequency Separation");

    const QSize sz=orig->pixels.size();
    if(styled(*orig)||!orig->properties.value(s("filters")).toArray().isEmpty()||orig->properties.contains(s("cornerRadii"))||
       orig->properties.value(s("fillOpacity")).toDouble(1)!=1)
        throw std::runtime_error("请先将图层效果、滤镜、圆角或填充不透明度合成为普通像素层，再进行高低频分离。");
    const QJsonObject blurFilter{{s("kind"),s("gaussian")},{s("enabled"),true},{s("strength"),1.},{s("values"),QJsonObject{{s("radius"),r}}}};
    const int halo=filterHalo(blurFilter);
    const QRect bounds({},sz);
    TiledImage low(sz.width(),sz.height(),pool),high(sz.width(),sz.height(),pool);
    for(int y=0;y<sz.height();y+=512)for(int x=0;x<sz.width();x+=512){
        check();
        const auto tile=QRect(x,y,512,512).intersected(bounds);
        const auto expanded=tile.adjusted(-halo,-halo,halo,halo).intersected(bounds);
        const auto input=orig->pixels.region(expanded).convertToFormat(QImage::Format_RGBA8888);
        const auto offset=tile.topLeft()-expanded.topLeft();
        auto blurred=filterImage(input,blurFilter).convertToFormat(QImage::Format_RGBA8888).copy(QRect(offset,tile.size()));
        QImage detail(tile.size(),QImage::Format_RGBA8888);
        require(!blurred.isNull()&&!detail.isNull(),"Cannot allocate frequency separation tile");
        for(int row=0;row<tile.height();++row){
            const auto *src=input.constScanLine(row+offset.y())+4*offset.x();
            auto *lo=blurred.scanLine(row);auto *hi=detail.scanLine(row);
            for(int i=0;i<tile.width()*4;i+=4){
                // Leave partial coverage on the base only, never composite its alpha twice.
                if(src[i+3]!=255){std::copy_n(src+i,4,lo+i);std::fill_n(hi+i,4,0);continue;}
                for(int c=0;c<3;++c)hi[i+c]=uchar(std::clamp(qRound(128.+(double(src[i+c])-lo[i+c])*.5),0,255));
                hi[i+3]=lo[i+3]=255;
            }
        }
        low.replaceRegion(tile.topLeft(),blurred);high.replaceRegion(tile.topLeft(),detail);
    }
    check();
    const QString parentId=orig->properties.value(s("parentId")).toString();
    Layer group{baseLayer(s("group"),QStringLiteral("高低频磨皮")),{},{}};
    group.properties[s("parentId")]=parentId.isEmpty()?QJsonValue():QJsonValue(parentId);
    group.properties[s("blend")]=orig->properties.value(s("blend")).toString(s("source-over"));
    group.properties[s("opacity")]=orig->properties.value(s("opacity")).toDouble(1);
    group.properties[s("clipping")]=orig->properties.value(s("clipping")).toBool();
    group.mask=orig->mask;
    if(!group.mask.isNull())group.properties[s("mask")]=orig->properties.value(s("mask"));
    group.properties[s("collapsed")]=false;
    const QString groupId=group.id();

    Layer lowLayer{baseLayer(s("raster"),QStringLiteral("低频 · 光影与色彩")),std::move(low),{}};
    Layer highLayer{baseLayer(s("raster"),QStringLiteral("高频 · 纹理与细节")),std::move(high),{}};
    for(const char *k:{"x","y","scale","scaleY","rotation","skew","flipX","flipY"}){
        if(orig->properties.contains(s(k))){
            lowLayer.properties[s(k)]=orig->properties.value(s(k));
            highLayer.properties[s(k)]=orig->properties.value(s(k));
        }
    }
    lowLayer.properties[s("parentId")]=groupId;
    lowLayer.properties[s("blend")]=s("source-over");
    highLayer.properties[s("parentId")]=groupId;
    highLayer.properties[s("blend")]=s("linear-light");
    const QString highId=highLayer.id();

    if(auto *origMut=next.find(activeId))origMut->properties[s("visible")]=false;
    auto where=std::find_if(next.layers.begin(),next.layers.end(),[&](const Layer &l){return l.id()==activeId;});
    std::vector<Layer> inserted;
    inserted.push_back(std::move(lowLayer));
    inserted.push_back(std::move(highLayer));
    inserted.push_back(std::move(group));
    if(where!=next.layers.end())next.layers.insert(where+1,std::make_move_iterator(inserted.begin()),std::make_move_iterator(inserted.end()));
    else next.layers.insert(next.layers.end(),std::make_move_iterator(inserted.begin()),std::make_move_iterator(inserted.end()));
    canonicalizeLayers(next);
    next.properties[s("activeId")]=highId;
    next.selectedLayers={highId};
    validateMetadata(ProjectStore::metadata(next));
    return next;
}
}
