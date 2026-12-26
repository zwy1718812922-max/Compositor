#include "filtered-raster.h"
#include "cancellation.h"
#include "compositor.h"
#include "studio-path.h"
#include "raster/pixel-read-scope.h"
#include "filters.h"
#include "canvas-blur.h"
#include "text-layout.h"
#include "domain/curves.h"
#include "domain/shapes.h"
#include "fills.h"
#include "effects.h"
#include "effect-blend.h"
#include <QCache>
#include <QMutexLocker>
#include <QThread>
#include <QScopeGuard>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QFont>
#include <QJsonArray>
#include <QPainterPath>
#include <QTextLayout>
#include <cmath>
#include <cstring>
#include <numbers>

namespace compositor {
static QString s(const char *v) { return QString::fromLatin1(v); }
QSizeF layerSize(const Layer &layer) {
    if(layer.properties.contains(s("artboard"))){const auto board=layer.properties.value(s("artboard")).toObject();return {board.value(s("width")).toDouble(),board.value(s("height")).toDouble()};}
    if (!layer.pixels.isNull()) return layer.pixels.size();
    if(layer.type()==s("text"))return layoutText(layer.properties).size;
    const auto shape = layer.properties.value(s("shape")).toObject();
    if (!shape.isEmpty()) return {shape.value(s("width")).toDouble(), shape.value(s("height")).toDouble()};
    return {layer.properties.value(s("boxWidth")).toDouble(layer.properties.value(s("width")).toDouble(500)),
            layer.properties.value(s("boxHeight")).toDouble(layer.properties.value(s("height")).toDouble(150))};
}
QPainter::CompositionMode blendMode(const QString &name) {
    if (name == s("multiply")) return QPainter::CompositionMode_Multiply;
    if (name == s("screen")) return QPainter::CompositionMode_Screen;
    if (name == s("overlay")) return QPainter::CompositionMode_Overlay;
    if (name == s("darken")) return QPainter::CompositionMode_Darken;
    if (name == s("lighten")) return QPainter::CompositionMode_Lighten;
    if (name == s("difference")) return QPainter::CompositionMode_Difference;
    if (name == s("soft-light")) return QPainter::CompositionMode_SoftLight;
    if (name == s("hard-light")) return QPainter::CompositionMode_HardLight;
    return QPainter::CompositionMode_SourceOver;
}
QPainterPath shapePath(const QJsonObject &shape) {
    if(shape.contains(s("geometry")))return decodePath(shape.value(s("geometry")).toArray());
    QPainterPath path; const auto kind = shape.value(s("kind")).toString();
    const double w = shape.value(s("width")).toDouble(100), h = shape.value(s("height")).toDouble(100);
    if (kind == s("rect")) {
        const auto radii=shape.value(s("radii")).toArray();std::array<double,4> r{};for(int i=0;i<4;++i)r[size_t(i)]=std::clamp(i<radii.size()?radii[i].toDouble():0.,0.,std::min(w,h)/2);
        path.moveTo(r[0],0);path.lineTo(w-r[1],0);if(r[1])path.arcTo(QRectF(w-2*r[1],0,2*r[1],2*r[1]),90,-90);else path.lineTo(w,0);
        path.lineTo(w,h-r[2]);if(r[2])path.arcTo(QRectF(w-2*r[2],h-2*r[2],2*r[2],2*r[2]),0,-90);else path.lineTo(w,h);
        path.lineTo(r[3],h);if(r[3])path.arcTo(QRectF(0,h-2*r[3],2*r[3],2*r[3]),270,-90);else path.lineTo(0,h);
        path.lineTo(0,r[0]);if(r[0])path.arcTo(QRectF(0,0,2*r[0],2*r[0]),180,-90);else path.lineTo(0,0);path.closeSubpath();
    }
    else if (kind == s("ellipse")) path.addEllipse(QRectF(0,0,w,h));
    else if (kind == s("line")) { path.moveTo(0,0); path.lineTo(shape.value(s("vertical")).toBool()?0:w,shape.value(s("horizontal")).toBool()?0:h); }
    else if (kind == s("triangle") || kind == s("polygon")) {
        const auto corners=shapeCorners(shape);for(size_t i=0;i<corners.size();++i){const auto &c=corners[i];const auto from=c.vertex+c.a*c.cut,to=c.vertex+c.b*c.cut;if(!i)path.moveTo(from);else path.lineTo(from);if(c.radius>0){const double half=std::acos(std::clamp(QPointF::dotProduct(c.a,c.b),-1.,1.))/2;const auto center=c.vertex+c.direction*(c.radius/std::sin(half));const double angle=-std::atan2(from.y()-center.y(),from.x()-center.x())*180/std::numbers::pi;double sweep=-std::atan2(to.y()-center.y(),to.x()-center.x())*180/std::numbers::pi-angle;while(sweep>0)sweep-=360;while(sweep<=-360)sweep+=360;path.arcTo(QRectF(center-QPointF(c.radius,c.radius),QSizeF(2*c.radius,2*c.radius)),angle,sweep);}else path.lineTo(c.vertex);}path.closeSubpath();
    } else if (kind == s("path")) return curvePath(shape);
    return path;
}
// Cache only source bytes for a large uniform raster. Keep the original tile
// rectangles, sampling, clipping, and premultiplication in the painter unchanged.
static QColor uniformRasterColor(const TiledImage &pixels){
    const qint64 area=qint64(pixels.width())*pixels.height();if(area<=16LL*1024*1024||area>64LL*1024*1024)return {};const auto key=pixels.contentIdentity();static QMutex mutex;static QCache<QByteArray,QColor> colors(128);{QMutexLocker lock(&mutex);if(auto *color=colors.object(key))return *color;}
    const PixelReadScope reads(true);const auto first=pixels.region(QRect(0,0,1,1));QColor result=first.pixelColor(0,0);const auto expected=*reinterpret_cast<const quint32 *>(first.constBits());if(result.alpha()!=255)result=QColor();
    for(int y=0;result.isValid()&&y<pixels.height();y+=512)for(int x=0;result.isValid()&&x<pixels.width();x+=512){checkRenderCancellation();const auto tile=pixels.region(QRect(x,y,std::min(512,pixels.width()-x),std::min(512,pixels.height()-y)));for(int row=0;result.isValid()&&row<tile.height();++row){const auto *data=reinterpret_cast<const quint32 *>(tile.constScanLine(row));for(int column=0;column<tile.width();++column)if(data[column]!=expected){result=QColor();break;}}}
    QMutexLocker lock(&mutex);colors.insert(key,new QColor(result));return result;
}
static QImage rasterRegion(const TiledImage &pixels,QRect region,const QColor &uniform){if(!uniform.isValid()||!QRect({},pixels.size()).contains(region))return pixels.region(region);QImage image(region.size(),QImage::Format_RGBA8888);image.fill(uniform);return image;}
static void drawLayer(QPainter &painter, const Layer &layer, QRect documentRect,bool stableTiles=false) {
    checkRenderCancellation();
    const auto &l = layer.properties; const auto transform = layerTransform(l);
    bool invertible = false; const auto inverse = transform.inverted(&invertible); if (!invertible) return;
    painter.save(); const auto restorePainter=qScopeGuard([&]{painter.restore();}); painter.setTransform(transform, true);
    const auto type = layer.type();
    if (!layer.pixels.isNull()) {
        if(layer.pixels.allocatedTiles()==0)return;
        if(type==s("raster")&&l.contains(s("cornerRadii"))){const auto corners=l.value(s("cornerRadii")).toArray();QJsonObject rounded{{s("kind"),s("rect")},{s("width"),layer.pixels.width()},{s("height"),layer.pixels.height()},{s("radii"),corners}};painter.setClipPath(shapePath(rounded),Qt::IntersectClip);}
        const auto deviceInverse=painter.combinedTransform().inverted();const int halo=std::min(16384,int(std::ceil(2*std::max(std::hypot(deviceInverse.m11(),deviceInverse.m12()),std::hypot(deviceInverse.m21(),deviceInverse.m22()))))+2);
        const auto device=painter.combinedTransform();const auto filters=l.value(s("filters")).toArray();const bool filtered=std::any_of(filters.begin(),filters.end(),[](const QJsonValue &value){const auto filter=value.toObject();return filter.value(s("enabled")).toBool(true)&&filter.value(s("strength")).toDouble(1)>0;});const bool tiled=!filtered&&halo<=1024&&device.m12()==0&&device.m21()==0;
        if(filtered){
            if(l.contains(s("filterAlpha"))){
                auto alpha=QImage::fromData(layer.attachments.value(s("filterAlpha")),"PNG");
                if(alpha.size()!=layer.pixels.size())throw std::runtime_error("Invalid filter alpha mask");
                drawFilteredRaster(painter,layer.pixels,filters,alpha.convertToFormat(QImage::Format_Grayscale8));return;
            }
            const auto region=decodePath(l.value(s("filterRegion")).toArray());
            if(region.isEmpty()){drawFilteredRaster(painter,layer.pixels,filters);return;}
            painter.save();painter.setClipPath(region,Qt::IntersectClip);
            drawFilteredRaster(painter,layer.pixels,filters);painter.restore();
            QPainterPath full;full.addRect(QRectF({},layer.pixels.size()));
            painter.setClipPath(full.subtracted(region),Qt::IntersectClip);
        }
        const auto uniform=uniformRasterColor(layer.pixels);
        // Exact integer translation needs neither a sampling halo nor repeated
        // padded subtiles. Retain the painter's existing clipping and opacity.
        if(transform.m11()==1&&transform.m22()==1&&transform.m12()==0&&transform.m21()==0&&device.m11()==1&&device.m22()==1&&device.m12()==0&&device.m21()==0&&device.dx()==std::floor(device.dx())&&device.dy()==std::floor(device.dy())){
            const auto exact=inverse.mapRect(QRectF(documentRect)).toAlignedRect().intersected(QRect({},layer.pixels.size()));
            if(qint64(exact.width())*exact.height()<=16LL*1024*1024){if(!exact.isEmpty())painter.drawImage(exact.topLeft(),rasterRegion(layer.pixels,exact,uniform));return;}
        }
        auto source = inverse.mapRect(QRectF(documentRect)).toAlignedRect().adjusted(-halo,-halo,halo,halo).intersected(QRect({},layer.pixels.size()));
        // Retain the original image edge geometry for bounded small projections.
        // Larger sources keep their paged, visible-region path.
        if(!source.isEmpty()&&!tiled&&!filtered&&qint64(layer.pixels.width())*layer.pixels.height()<=4LL*1024*1024)source=QRect({},layer.pixels.size());
        if (!source.isEmpty()) {
            if(!tiled)painter.drawImage(source.topLeft(),filtered?rasterRegion(layer.pixels,source,uniform):filteredRegion(layer.pixels,source,filters));
            else for(int y=stableTiles?source.top()/512*512:source.top();y<=source.bottom();y+=512)for(int x=stableTiles?source.left()/512*512:source.left();x<=source.right();x+=512){
                const auto samplingBounds=stableTiles?QRect({},layer.pixels.size()):source;
                const auto part=QRect(x,y,512,512).intersected(samplingBounds),padded=part.adjusted(-halo,-halo,halo,halo).intersected(samplingBounds);
                painter.save();const auto restoreTile=qScopeGuard([&]{painter.restore();});const bool antialias=painter.testRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::Antialiasing,false);auto clip=QRectF(part);if(part.left()==source.left())clip.setLeft(clip.left()-halo);if(part.top()==source.top())clip.setTop(clip.top()-halo);if(part.right()==source.right())clip.setRight(clip.right()+halo);if(part.bottom()==source.bottom())clip.setBottom(clip.bottom()+halo);painter.setClipRect(clip,Qt::IntersectClip);painter.setRenderHint(QPainter::Antialiasing,antialias);
                // Sample once in document coordinates. Independently rounding
                // a prescaled tile changes its filter and phase as the crop moves.
                painter.drawImage(padded.topLeft(),rasterRegion(layer.pixels,padded,uniform));
            }
        }
    } else if (type == s("shape")) {
        const auto shape = l.value(s("shape")).toObject(); const auto path = shapePath(shape);
        const auto fill = shape.value(s("fill")).toString(s("#ffffff")), stroke = shape.value(s("stroke")).toString(s("none"));
        auto paint=shape.value(s("paint")).toObject();if(paint.isEmpty())paint={{s("kind"),fill==s("none")?s("none"):s("solid")},{s("color"),fill},{s("opacity"),1}};
        const auto colors=shape.value(s("meshColors")).toArray();
        if(shape.contains(s("coloredPaths"))){
            auto ink=shape.value(s("coloredPaths")).toArray();
            for(auto part:ink){
                auto data=part.toObject();
                painter.fillPath(decodePath(data.value(s("path")).toArray()),QColor(data.value(s("color")).toString()));
            }
        }else if(colors.size()>=4){
            const int n=int(std::round(std::sqrt(double(colors.size()))));
            if(n>8||n*n!=colors.size())throw std::runtime_error("Invalid gradient mesh");
            // Coordinates can be non-uniform. Each cell interpolates its four
            // corner colors; adjacent cells share both their position and color.
            auto xKnots=shape.value(s("meshX")).toArray(),yKnots=shape.value(s("meshY")).toArray();
            const auto segment=[&](const QJsonArray &knots,double t){
                auto at=[&](int k){return knots.size()==n?knots[k].toDouble():double(k)/(n-1);};
                int i=0;while(i<n-2&&t>at(i+1))++i;
                return std::pair(i,std::clamp((t-at(i))/std::max(1e-6,at(i+1)-at(i)),0.,1.));
            };
            const auto mix=[](QColor a,QColor b,double t){
                auto value=[t](int i,int j){return qRound(i+(j-i)*t);};
                return QColor(value(a.red(),b.red()),value(a.green(),b.green()),value(a.blue(),b.blue()));
            };
            QList<QColor> palette;for(auto c:colors)palette<<QColor(c.toString());
            QImage mesh(513,513,QImage::Format_RGB32);
            std::array<std::pair<int,double>,513> columns;
            for(int x=0;x<=512;++x)columns[x]=segment(xKnots,x/512.);
            for(int y=0;y<=512;++y){
                auto [row,v]=segment(yKnots,y/512.);
                std::array<QColor,8> line;
                for(int i=0;i<n;++i)line[i]=mix(palette[row*n+i],palette[(row+1)*n+i],v);
                auto *pixels=reinterpret_cast<QRgb*>(mesh.scanLine(y));
                for(int x=0;x<=512;++x){auto [i,u]=columns[x];pixels[x]=mix(line[i],line[i+1],u).rgb();}
            }
            painter.save();painter.setClipPath(path,Qt::IntersectClip);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.drawImage(path.boundingRect(),mesh);painter.restore();
        }else if(shape.value(s("kind"))!=s("line"))paintFill(painter,path,paint,layerSize(layer),true);
        painter.setBrush(Qt::NoBrush);
        if(stroke==s("none")||shape.value(s("strokeWidth")).toDouble(1)<=0)return;
        QPen pen(QColor(stroke),shape.value(s("strokeWidth")).toDouble(1));pen.setMiterLimit(10);
        pen.setJoinStyle(shape.value(s("lineJoin")).toString(s("round")) == s("round") ? Qt::RoundJoin : shape.value(s("lineJoin")) == s("bevel") ? Qt::BevelJoin : Qt::MiterJoin);
        pen.setCapStyle(shape.value(s("lineCap")) == s("round") ? Qt::RoundCap : Qt::FlatCap);
        const auto dash = shape.value(s("kind"))==s("path")?shape.value(s("pathStyle")).toString():shape.value(s("dash")).toString();
        if(shape.value(s("kind"))==s("path")&&dash==s("path"))return;
        if (dash == s("dash") || dash == s("dot")) {
            const double width = std::max(.01,pen.widthF());
            if(dash==s("dot"))pen.setCapStyle(Qt::RoundCap);const double gap=shape.value(s("dashGap")).toDouble(4)+(dash==s("dot")||(shape.value(s("dashMetric"))==s("visible")&&pen.capStyle()==Qt::RoundCap)?width:0);pen.setDashPattern({(dash==s("dot")?.01:shape.value(s("dashLength")).toDouble(8))/width,gap/width});
        }
        const auto alignment=shape.value(s("strokeAlign")).toString();
        if(shape.value(s("kind"))!=s("line")&&(alignment==s("inside")||alignment==s("outside"))){
            QPainterPathStroker stroker;stroker.setWidth(pen.widthF()*2);stroker.setJoinStyle(pen.joinStyle());stroker.setCapStyle(pen.capStyle());stroker.setMiterLimit(10);if(!pen.dashPattern().isEmpty()){auto pattern=pen.dashPattern();for(auto &length:pattern)length/=2;stroker.setDashPattern(pattern);}const auto strokePath=stroker.createStroke(path);painter.fillPath(alignment==s("inside")?strokePath.intersected(path):strokePath.subtracted(path),pen.brush());
        }else{painter.setPen(pen); painter.drawPath(path);}
    } else if (type == s("text")) {
        paintText(painter,l);
    } else if (type == s("fill")) {
        const auto fill = l.value(s("fill")).toObject(); const auto kind = fill.value(s("kind")).toString(); const auto size = layerSize(layer);
        QPainterPath path;path.addRect(QRectF({},size));paintFill(painter,path,fill,size);
    }
}
QImage renderLayerContent(const Layer &layer,QRect rectangle){QImage image(rectangle.size(),QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.translate(-rectangle.x(),-rectangle.y());drawLayer(painter,layer,rectangle);return image;}
static QImage renderMaskRegion(const Layer &layer,QRectF rectangle,QSize size,double scale){
        QImage mask(size,QImage::Format_ARGB32_Premultiplied);if(mask.isNull())throw std::runtime_error("Cannot allocate mask surface");mask.fill(Qt::white);const auto props=layer.properties.value(s("mask")).toObject();if(layer.mask.isNull()||!props.value(s("enabled")).toBool(true)||!(scale>0)||!std::isfinite(scale))return mask;
        const double feather=std::max(0.,props.value(s("feather")).toDouble())*scale;const int pad=int(std::ceil(feather*3));QImage expanded(size+QSize(2*pad,2*pad),QImage::Format_ARGB32_Premultiplied);if(expanded.isNull())throw std::runtime_error("Cannot allocate mask workspace");const int gray=std::clamp(qRound(props.value(s("defaultColor")).toDouble(255)),0,255);expanded.fill(QColor(gray,gray,gray));
        const auto transform=layerTransform(props);const auto region=transform.inverted().mapRect(QRectF(rectangle).adjusted(-pad/scale,-pad/scale,pad/scale,pad/scale)).toAlignedRect().adjusted(-2,-2,2,2).intersected(QRect({},layer.mask.size()));
        {QPainter painter(&expanded);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.translate(pad,pad);painter.scale(scale,scale);painter.translate(-rectangle.x(),-rectangle.y());painter.setTransform(transform,true);if(!region.isEmpty())for(int y=region.top();y<=region.bottom();y+=512)for(int x=region.left();x<=region.right();x+=512){const auto tile=QRect(x,y,512,512).intersected(region),padded=tile.adjusted(-2,-2,2,2).intersected(region);painter.save();const auto restoreTile=qScopeGuard([&]{painter.restore();});painter.setClipRect(tile,Qt::IntersectClip);painter.drawImage(padded.topLeft(),layer.mask.region(padded));}}
        if(feather>0)expanded=canvasBlur(expanded,feather);
        // The unblurred surface is opaque ARGB32; blur returns straight RGBA.
        // Read the same eight-bit channels without constructing a QColor per pixel.
        const double density=props.value(s("density")).toDouble(1);const bool rgba=expanded.format()==QImage::Format_RGBA8888;
        std::array<int,256> grayAlpha;for(int gray=0;gray<256;++gray){const double value=gray*.2126+gray*.7152+gray*.0722;grayAlpha[size_t(gray)]=std::clamp(qRound(255*(1-density)+value*density),0,255);}
        for(int y=0;renderingContinues(y,size.height());++y){const auto *source=expanded.constScanLine(y+pad)+pad*4;auto *target=reinterpret_cast<QRgb *>(mask.scanLine(y));
            for(int x=0;x<size.width();++x){const auto pixel=rgba?qRgb(source[x*4],source[x*4+1],source[x*4+2]):reinterpret_cast<const QRgb *>(source)[x];const int red=qRed(pixel),green=qGreen(pixel),blue=qBlue(pixel);int alpha;
                if(red==green&&green==blue)alpha=grayAlpha[size_t(red)];else{const double value=red*.2126+green*.7152+blue*.0722;alpha=std::clamp(qRound(255*(1-density)+value*density),0,255);}target[x]=qRgba(alpha,alpha,alpha,alpha);
            }
        }return mask;
    }
QImage renderMask(const Layer &layer,QRect rectangle,double scale){return renderMaskRegion(layer,QRectF(rectangle),QSize(std::max(1,qRound(rectangle.width()*scale)),std::max(1,qRound(rectangle.height()*scale))),scale);}
NativeLayerSurface nativeLayerSurface(const Layer &layer,double minimumScale){
    if(layer.type()==s("group")||layer.type()==s("adjustment"))return {};
    if(!std::isfinite(minimumScale)||minimumScale<=0)minimumScale=1e-4;
    auto local=layer;const QPointF position(layer.properties.value(s("x")).toDouble(),layer.properties.value(s("y")).toDouble());local.properties[s("x")]=0;local.properties[s("y")]=0;
    auto mask=local.properties.value(s("mask")).toObject();if(!mask.isEmpty()){mask[s("x")]=mask.value(s("x")).toDouble()-position.x();mask[s("y")]=mask.value(s("y")).toDouble()-position.y();local.properties[s("mask")]=mask;}
    const int padding=effectPadding(local.properties)+4;const auto bounds=layerTransform(local.properties).mapRect(QRectF({},layerSize(local))).toAlignedRect().adjusted(-padding,-padding,padding,padding);
    double density=1;while(density/2>=std::min(1.,minimumScale*2))density/=2;
    if(layer.type()==s("text")||qint64(bounds.width())*bounds.height()<=16LL*1024*1024)density=1;
    while(qint64(std::ceil(bounds.width()*density))*qint64(std::ceil(bounds.height()*density))>16LL*1024*1024&&density/2>=std::min(1.,minimumScale))density/=2;
    const QSize projected(std::max(1,qCeil(bounds.width()*density)),std::max(1,qCeil(bounds.height()*density)));
    if(qint64(projected.width())*projected.height()>16LL*1024*1024){if(!local.pixels.isNull())uniformRasterColor(local.pixels);return {};}
    auto properties=local.properties;for(const auto &key:{s("id"),s("smartObject"),s("psdEffects"),s("opacity"),s("blend"),s("parentId"),s("visible"),s("name")})properties.remove(key);
    QByteArray bytes=QJsonDocument(properties).toJson(QJsonDocument::Compact)+local.pixels.contentIdentity()+local.mask.contentIdentity()+QByteArray::number(density,'g',17);
    for(auto it=layer.attachments.cbegin();it!=layer.attachments.cend();++it)if(it.key().startsWith(s("pattern/")))bytes+=QCryptographicHash::hash(it.value(),QCryptographicHash::Sha256);
    static QMutex mutex;static QCache<QByteArray,QImage> nativeSurfaces(256*1024*1024),displaySurfaces(64*1024*1024);auto &surfaces=density==1?nativeSurfaces:displaySurfaces;const auto key=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);QImage ink;{QMutexLocker lock(&mutex);if(auto *cached=surfaces.object(key))ink=*cached;}
    static QHash<QByteArray,std::weak_ptr<QMutex>> pending;std::shared_ptr<QMutex> gate;if(ink.isNull()){{QMutexLocker lock(&mutex);gate=pending.value(key).lock();if(!gate){gate=std::make_shared<QMutex>();if(pending.size()>128)for(auto it=pending.begin();it!=pending.end();)if(it.value().expired())it=pending.erase(it);else ++it;pending[key]=gate;}}while(!gate->tryLock(10))checkRenderCancellation();}
    const auto release=qScopeGuard([&]{if(gate)gate->unlock();});if(ink.isNull()){checkRenderCancellation();QMutexLocker lock(&mutex);if(auto *cached=surfaces.object(key))ink=*cached;}
    if(ink.isNull()){
        const auto filters=local.properties.value(s("filters")).toArray(),corners=local.properties.value(s("cornerRadii")).toArray();
        const bool filtered=std::any_of(filters.begin(),filters.end(),[](const QJsonValue &entry){const auto filter=entry.toObject();return filter.value(s("enabled")).toBool(true)&&filter.value(s("strength")).toDouble(1)>0;});
        const bool rounded=local.type()==s("raster")&&std::any_of(corners.begin(),corners.end(),[](const QJsonValue &value){return value.toDouble()>0;});
        {
        PixelReadScope readScope(qint64(bounds.width())*bounds.height()>4LL*1024*1024);
        // Integer, unfiltered pixels need no resampling or overlapping tile
        // draws. Keep the same transparent padding and premultiplication.
        const auto matrix=layerTransform(local.properties);const bool identity=matrix.m11()==1&&matrix.m22()==1&&matrix.m12()==0&&matrix.m21()==0&&matrix.dx()==0&&matrix.dy()==0;
        if(density==1&&!local.pixels.isNull()&&identity&&!filtered&&!rounded){
            if(qint64(bounds.width())*bounds.height()<=4LL*1024*1024)ink=local.pixels.region(bounds).convertToFormat(QImage::Format_ARGB32_Premultiplied);
            else{
                ink=QImage(projected,QImage::Format_ARGB32_Premultiplied);if(ink.isNull())throw std::runtime_error("Cannot allocate native layer surface");ink.fill(Qt::transparent);
                const auto source=bounds.intersected(QRect({},local.pixels.size()));const int bandRows=std::max(1,std::min(512,int(2LL*1024*1024/std::max(1,source.width()))));
                // Keep the pair of straight/premultiplied band images within
                // 16 MiB while preserving the complete native pixel grid.
                for(int y=source.top();y<=source.bottom();y+=bandRows){checkRenderCancellation();const int height=std::min(bandRows,source.bottom()-y+1);const auto band=local.pixels.region(QRect(source.x(),y,source.width(),height)).convertToFormat(QImage::Format_ARGB32_Premultiplied);
                    for(int row=0;renderingContinues(row,height);++row)std::memcpy(ink.scanLine(y-bounds.y()+row)+(source.x()-bounds.x())*4,band.constScanLine(row),size_t(source.width())*4);
                }
            }
        }
        else{ink=QImage(projected,QImage::Format_ARGB32_Premultiplied);if(ink.isNull())throw std::runtime_error("Cannot allocate native layer surface");ink.fill(Qt::transparent);QPainter painter(&ink);painter.setRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.scale(density,density);painter.translate(-bounds.x(),-bounds.y());drawLayer(painter,local,bounds);}
        if(!local.mask.isNull()&&mask.value(s("enabled")).toBool(true)){const auto alpha=renderMask(local,bounds,density);QPainter painter(&ink);painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);painter.drawImage(0,0,alpha);}
        }
        ink=applyEffects(ink,local.properties,density,QPointF(bounds.topLeft())*density,local.attachments);QMutexLocker lock(&mutex);surfaces.insert(key,new QImage(ink),int(ink.sizeInBytes()));}
    return {ink,bounds};
}
QImage render(const Snapshot &snapshot,QRect requestedRectangle,double scale,bool proof,bool whiteBackground,bool interactive,QRect outputClip,bool cacheNativeSurfaces,const QHash<QString,NativeLayerSurface> *preparedSurfaces) {
    checkRenderCancellation();
    if(hasLayerEffects(snapshot)&&!interactive){
        const auto pixels=renderTiled(snapshot,QRect({},snapshot.size()),std::make_shared<PagePool>(),proof,{},whiteBackground);
        Snapshot display;display.properties=snapshot.properties;display.properties[s("colorMode")]=s("RGB");display.layers={Layer{baseLayer(s("raster"),s("Display")),pixels,{}}};return render(display,requestedRectangle,scale,false,whiteBackground,false,outputClip,cacheNativeSurfaces);
    }
    const bool clipped=!outputClip.isNull();
    const QSize size=clipped?outputClip.size():QSize(std::max(1,qRound(requestedRectangle.width()*scale)),std::max(1,qRound(requestedRectangle.height()*scale)));
    // Preserve one device-pixel grid across fractional-zoom viewport tiles.
    const QRectF rectangle=clipped?QRectF(QPointF(requestedRectangle.topLeft())+QPointF(outputClip.topLeft())/scale,QSizeF(size)/scale):QRectF(requestedRectangle);
    if(size.isEmpty())return {};
    if(renderReservation(snapshot,QSize(qCeil(rectangle.width()),qCeil(rectangle.height())),size,!cacheNativeSurfaces)>512LL*1024*1024)throw std::runtime_error("Composition workspace exceeds budget");
    QImage output(size,QImage::Format_ARGB32_Premultiplied);if(output.isNull())throw std::runtime_error("Cannot allocate composition output");output.fill(whiteBackground?Qt::white:Qt::transparent);
    std::function<void(QImage &,const QString &)> children;
    std::function<QImage(const Layer &,QRect *)> surface;
    auto maskFor=[&](const Layer &layer){return renderMaskRegion(layer,rectangle,size,scale);};
    auto coverageFor=[&](const Layer &layer){const auto board=layer.properties.value(s("artboard")).toObject();const bool empty=board.isEmpty();const double left=layer.properties.value(s("x")).toDouble(),top=layer.properties.value(s("y")).toDouble(),right=left+board.value(s("width")).toDouble(),bottom=top+board.value(s("height")).toDouble();return [=](int x,int y){if(empty)return 1.;const double px=rectangle.x()+x/scale,py=rectangle.y()+y/scale;return std::max(0.,std::min(px+1/scale,right)-std::max(px,left))*scale*std::max(0.,std::min(py+1/scale,bottom)-std::max(py,top))*scale;};};
    auto mix=[&](const QImage &before,const QImage &after,const Layer &layer){if(layer.mask.isNull()&&!layer.properties.contains(s("artboard"))&&layer.properties.value(s("opacity")).toDouble(1)==1)return after;QImage result(before.size(),QImage::Format_ARGB32_Premultiplied);if(result.isNull())throw std::runtime_error("Cannot allocate composition blend");const bool masked=!layer.mask.isNull();const auto mask=masked?maskFor(layer):QImage();const double opacity=layer.properties.value(s("opacity")).toDouble(1);const auto coverage=coverageFor(layer);
        for(int y=0;renderingContinues(y,size.height());++y){const auto *aRow=reinterpret_cast<const QRgb *>(before.constScanLine(y)),*bRow=reinterpret_cast<const QRgb *>(after.constScanLine(y));const auto *maskRow=mask.isNull()?nullptr:reinterpret_cast<const QRgb *>(mask.constScanLine(y));auto *resultRow=reinterpret_cast<QRgb *>(result.scanLine(y));
            for(int x=0;x<size.width();++x){const double weight=std::clamp(opacity*(masked?(maskRow?qAlpha(maskRow[x]):0):255)/255.*coverage(x,y),0.,1.);const auto a=aRow[x],b=bRow[x];resultRow[x]=qRgba(qRound(qRed(a)*(1-weight)+qRed(b)*weight),qRound(qGreen(a)*(1-weight)+qGreen(b)*weight),qRound(qBlue(a)*(1-weight)+qBlue(b)*weight),qRound(qAlpha(a)*(1-weight)+qAlpha(b)*weight));}}
        return result;};
    auto adjustment=[&](QImage &target,const Layer &layer){const auto params=layer.properties.value(s("adjustment")).toObject();const auto adjusted=adjustImage(target,params.value(s("kind")).toString(),params.value(s("values")).toObject()).convertToFormat(QImage::Format_ARGB32_Premultiplied);target=mix(target,adjusted,layer);};
    auto artboardBackground=[&](QImage &target,const Layer &layer){const auto board=layer.properties.value(s("artboard")).toObject();if(board.isEmpty()||board.value(s("background"))==s("transparent"))return;QPainter painter(&target);painter.scale(scale,scale);painter.translate(-rectangle.x(),-rectangle.y());painter.fillRect(QRectF(layer.properties.value(s("x")).toDouble(),layer.properties.value(s("y")).toDouble(),board.value(s("width")).toDouble(),board.value(s("height")).toDouble()),QColor(board.value(s("background")).toString()));};
    // Full-density source preparation reuses its already warmed layer images.
    // Its group tiles are visited once, so avoid constructing one-use group keys.
    const auto *prepared=interactive&&cacheNativeSurfaces&&scale==1?preparedSurfaces:nullptr;
    static QMutex groupMutex;static QCache<QByteArray,QImage> groupSurfaces(64*1024*1024);
    surface=[&](const Layer &layer,QRect *coverage){
        if(coverage)*coverage=QRect({},size);
        QByteArray groupKey;if(interactive&&!prepared&&layer.type()==s("group")){QByteArray data=QByteArray::number(rectangle.x(),'g',17)+','+QByteArray::number(rectangle.y(),'g',17)+','+QByteArray::number(rectangle.width(),'g',17)+','+QByteArray::number(rectangle.height(),'g',17)+','+QByteArray::number(scale,'g',17)+','+QByteArray::number(cacheNativeSurfaces);QSet<QString> seen;std::function<void(const Layer &)> append=[&](const Layer &item){if(seen.contains(item.id()))throw std::runtime_error("Cyclic layer hierarchy");seen.insert(item.id());data+=QJsonDocument(item.properties).toJson(QJsonDocument::Compact)+item.pixels.contentIdentity()+item.mask.contentIdentity();for(auto it=item.attachments.cbegin();it!=item.attachments.cend();++it)if(it.key().startsWith(s("pattern/")))data+=QCryptographicHash::hash(it.value(),QCryptographicHash::Sha256);for(const auto &child:snapshot.layers)if(child.properties.value(s("parentId")).toString()==item.id())append(child);};append(layer);groupKey=QCryptographicHash::hash(data,QCryptographicHash::Sha256);QMutexLocker lock(&groupMutex);if(auto *cached=groupSurfaces.object(groupKey))return *cached;}

        if(interactive&&layer.type()!=s("group")&&layer.type()!=s("adjustment")){const int padding=effectPadding(layer.properties)+4;if(!layerTransform(layer.properties).mapRect(QRectF({},layerSize(layer))).adjusted(-padding,-padding,padding,padding).intersects(rectangle)){QImage empty(size,QImage::Format_ARGB32_Premultiplied);empty.fill(Qt::transparent);if(coverage)*coverage={};return empty;}}
        if(interactive&&(cacheNativeSurfaces||effectsNeedGlobalBounds(layer.properties))){const auto ink=[&]{if(prepared){const auto cached=prepared->constFind(layer.id());if(cached!=prepared->cend())return *cached;}return nativeLayerSurface(layer,scale);}();if(!ink.pixels.isNull()){const QPointF position(layer.properties.value(s("x")).toDouble(),layer.properties.value(s("y")).toDouble());QImage image(size,QImage::Format_ARGB32_Premultiplied);if(image.isNull())throw std::runtime_error("Cannot allocate layer surface");image.fill(Qt::transparent);QPainter painter(&image);painter.setRenderHint(QPainter::SmoothPixmapTransform);const QRectF destination((position+QPointF(ink.rectangle.topLeft())-QPointF(rectangle.topLeft()))*scale,QSizeF(ink.rectangle.size())*scale);painter.drawImage(destination,ink.pixels);painter.end();if(coverage)*coverage=destination.toAlignedRect().adjusted(-2,-2,2,2).intersected(QRect({},size));return image;}}
        QImage image(size,QImage::Format_ARGB32_Premultiplied);if(image.isNull())throw std::runtime_error("Cannot allocate layer surface");image.fill(Qt::transparent);
        if(layer.type()==s("group")){artboardBackground(image,layer);children(image,layer.id());if(layer.properties.contains(s("artboard"))){const auto coverage=coverageFor(layer);for(int y=0;renderingContinues(y,size.height());++y){auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));for(int x=0;x<size.width();++x){const double weight=coverage(x,y);const auto p=row[x];row[x]=qRgba(qRound(qRed(p)*weight),qRound(qGreen(p)*weight),qRound(qBlue(p)*weight),qRound(qAlpha(p)*weight));}}}}
        else {QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.scale(scale,scale);painter.translate(-rectangle.x(),-rectangle.y());drawLayer(painter,layer,rectangle.toAlignedRect(),!cacheNativeSurfaces);}
        if(!layer.mask.isNull()&&layer.properties.value(s("mask")).toObject().value(s("enabled")).toBool(true)){const auto mask=maskFor(layer);QPainter painter(&image);painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);painter.drawImage(0,0,mask);}
        image=applyEffects(image,layer.properties,scale,QPointF(rectangle.topLeft())*scale,layer.attachments);
        if(!groupKey.isEmpty()){QMutexLocker lock(&groupMutex);groupSurfaces.insert(groupKey,new QImage(image),int(image.sizeInBytes()));}
        return image;
    };
    auto clipBlend=[&](QImage &target,const QImage &source,const Layer &layer){const auto mode=layer.properties.value(s("blend")).toString();const double opacity=layer.properties.value(s("opacity")).toDouble(1);auto base=target.convertToFormat(QImage::Format_RGBA8888);const auto top=source.convertToFormat(QImage::Format_RGBA8888);
        for(int y=0;renderingContinues(y,size.height());++y){auto *baseRow=base.scanLine(y);const auto *topRow=top.constScanLine(y);for(int x=0;x<size.width();++x){auto *a=baseRow+x*4;const auto *b=topRow+x*4;if(!a[3]||!b[3])continue;const double alpha=b[3]/255.*opacity;const auto blended=blendEffectColor({a[0]/255.,a[1]/255.,a[2]/255.},{b[0]/255.,b[1]/255.,b[2]/255.},mode);for(int c=0;c<3;++c)a[c]=uchar(std::clamp(qRound((1-alpha)*a[c]+alpha*255*blended[size_t(c)]),0,255));}}target=base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    };
    // Preserve sibling order once rather than rescanning all layers for each group.
    QHash<QString,std::vector<const Layer *>> orderedChildren;
    for(const auto &layer:snapshot.layers)orderedChildren[layer.properties.value(s("parentId")).toString()].push_back(&layer);
    children=[&](QImage &target,const QString &parent){const auto siblings=orderedChildren.constFind(parent);if(siblings==orderedChildren.cend())return;const auto &list=*siblings;
        for(size_t i=0;renderingContinues(i,list.size());++i){const auto &layer=*list[i];const auto &props=layer.properties;if(props.value(s("clipping")).toBool())continue;std::vector<const Layer *> clipped;if(layer.type()!=s("adjustment"))while(i+1<list.size()&&list[i+1]->properties.value(s("clipping")).toBool())clipped.push_back(list[++i]);
            if(!props.value(s("visible")).toBool(true)||props.value(s("opacity")).toDouble(1)==0)continue;if(layer.type()==s("adjustment")){adjustment(target,layer);continue;}
            const bool styled=effectsEnabled(props);
            if(layer.type()==s("group")&&props.value(s("blend"))==s("pass-through")&&clipped.empty()&&!styled&&props.value(s("fillOpacity")).toDouble(1)==1){
                // An unmasked, fully opaque pass-through group contributes its
                // children directly; artboards still require coverage mixing.
                if(!props.contains(s("artboard"))&&props.value(s("opacity")).toDouble(1)==1&&(layer.mask.isNull()||!props.value(s("mask")).toObject().value(s("enabled")).toBool(true))){children(target,layer.id());continue;}
                auto after=target.copy();artboardBackground(after,layer);children(after,layer.id());target=mix(target,after,layer);continue;
            }
            // A density-1 prepared image placed on an integer pixel boundary is
            // identical to its transparent intermediate. Draw it directly only
            // when no clipping or text-gamma step needs that intermediate.
            if(prepared&&clipped.empty()&&layer.type()!=s("group")&&layer.type()!=s("adjustment")&&props.value(s("blend")).toString(s("source-over"))==s("source-over")&&!(layer.type()==s("text")&&props.value(s("textBlendGamma")).toDouble()>0)){
                const int padding=effectPadding(layer.properties)+4;if(!layerTransform(layer.properties).mapRect(QRectF({},layerSize(layer))).adjusted(-padding,-padding,padding,padding).intersects(rectangle))continue;
                const auto ink=prepared->constFind(layer.id());
                if(ink!=prepared->cend()&&!ink->pixels.isNull()&&ink->pixels.size()==ink->rectangle.size()){
                    const QPointF at=QPointF(props.value(s("x")).toDouble(),props.value(s("y")).toDouble())+QPointF(ink->rectangle.topLeft())-rectangle.topLeft();
                    if(at.x()==std::floor(at.x())&&at.y()==std::floor(at.y())){QPainter painter(&target);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.setOpacity(props.value(s("opacity")).toDouble(1));painter.setCompositionMode(QPainter::CompositionMode_SourceOver);painter.drawImage(at,ink->pixels);continue;}
                }
            }
            // Keep the same transparent intermediate and compositing order, but
            // allocate only the native ink's covered device pixels. Small text and
            // offscreen layers must not clear a viewport-sized image on every wheel frame.
            if(interactive&&clipped.empty()&&layer.type()!=s("group")&&layer.type()!=s("adjustment")&&(cacheNativeSurfaces||effectsNeedGlobalBounds(props))){
                const int padding=effectPadding(props)+4;if(!layerTransform(props).mapRect(QRectF({},layerSize(layer))).adjusted(-padding,-padding,padding,padding).intersects(rectangle))continue;
                const auto ink=[&]{if(prepared){const auto cached=prepared->constFind(layer.id());if(cached!=prepared->cend())return *cached;}return nativeLayerSurface(layer,scale);}();
                if(!ink.pixels.isNull()){
                    const QPointF position(props.value(s("x")).toDouble(),props.value(s("y")).toDouble());const QRectF destination((position+QPointF(ink.rectangle.topLeft())-rectangle.topLeft())*scale,QSizeF(ink.rectangle.size())*scale);const QRect clip=destination.toAlignedRect().adjusted(-2,-2,2,2).intersected(QRect({},size));if(clip.isEmpty())continue;
                    QImage image(clip.size(),QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);{QPainter painter(&image);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.translate(-clip.x(),-clip.y());painter.drawImage(destination,ink.pixels);}
                    if(layer.type()==s("text")&&props.value(s("textBlendGamma")).toDouble()>0&&props.value(s("blend"))==s("source-over")&&!styled){auto base=target.copy(clip);blendTextGamma(base,image,props.value(s("opacity")).toDouble(1),props.value(s("textBlendGamma")).toDouble(1.45));QPainter painter(&target);painter.setCompositionMode(QPainter::CompositionMode_Source);painter.drawImage(clip.topLeft(),base);}
                    else{compositeLayerSurface(target,image,props.value(s("blend")).toString(),props.value(s("opacity")).toDouble(1),clip.topLeft());}continue;
                }
            }
            QRect surfaceCoverage;auto image=surface(layer,&surfaceCoverage);for(const auto *upper:clipped)if(upper->properties.value(s("visible")).toBool(true)&&upper->properties.value(s("opacity")).toDouble(1)>0){if(upper->type()==s("adjustment"))adjustment(image,*upper);else clipBlend(image,surface(*upper,nullptr),*upper);}
            if(layer.type()==s("text")&&props.value(s("textBlendGamma")).toDouble()>0&&props.value(s("blend"))==s("source-over")&&!styled&&clipped.empty()){if(!surfaceCoverage.isEmpty())blendTextGamma(target,image,props.value(s("opacity")).toDouble(1),props.value(s("textBlendGamma")).toDouble(1.45),surfaceCoverage);continue;}
            compositeLayerSurface(target,image,props.value(s("blend")).toString(),props.value(s("opacity")).toDouble(1));
        }
    };children(output,{});
    if(proof&&snapshot.properties.value(s("colorMode"))==s("CMYK")){if(!snapshot.colorProfile)throw std::runtime_error("CMYK ICC transform is unavailable");return snapshot.colorProfile->proof(output);}return output;
}
}
