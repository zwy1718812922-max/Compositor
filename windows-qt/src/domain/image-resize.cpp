#include "image-resize.h"
#include "affine.h"
#include "raster/resample.h"
#include "persistence/project-store.h"
#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static int dimension(double value){if(!std::isfinite(value)||value>16384.499999)throw std::runtime_error("Resized pixel source exceeds 16384 pixels");return std::max(1,qRound(value));}
static void merge(QJsonObject &object,const QJsonObject &values){for(auto it=values.begin();it!=values.end();++it)object[it.key()]=it.value();}
static QJsonObject scaledTransform(const QJsonObject &p,double fx,double fy,double density){const auto m=layerTransform(p);return decomposeTransform(QTransform(m.m11()*fx/density,m.m12()*fy/density,m.m21()*fx/density,m.m22()*fy/density,m.dx()*fx,m.dy()*fy));}
Snapshot planImageResize(Snapshot snapshot,QSize target,double resolution){
    if(target.width()<1||target.height()<1||target.width()>16384||target.height()>16384||!std::isfinite(resolution)||resolution<1||resolution>9600)throw std::runtime_error("Image dimensions or resolution are invalid");validateMetadata(ProjectStore::metadata(snapshot));const auto original=snapshot.size();const double fx=double(target.width())/original.width(),fy=double(target.height())/original.height(),factor=std::min(fx,fy);
    for(auto &layer:snapshot.layers){const auto previous=layer.properties;auto &p=layer.properties;const auto type=layer.type();p[s("x")]=previous.value(s("x")).toDouble()*fx;p[s("y")]=previous.value(s("y")).toDouble()*fy;
        if(type!=s("group")&&type!=s("adjustment")){const double density=type==s("text")?1:type==s("shape")?std::min(1.,factor):factor;merge(p,scaledTransform(previous,fx,fy,density));}
        if(!layer.pixels.isNull()&&type!=s("text")){const QSize size(dimension(layer.pixels.width()*factor),dimension(layer.pixels.height()*factor));if(type==s("raster")&&p.contains(s("cornerRadii"))){auto radii=p.value(s("cornerRadii")).toArray();for(qsizetype i=0;i<radii.size();++i)radii[i]=std::min(radii[i].toDouble()*factor,std::min(size.width(),size.height())/2.);p[s("cornerRadii")]=radii;}}
        if(type==s("shape")){const double density=std::min(1.,factor);auto shape=previous.value(s("shape")).toObject();for(auto key:{"width","height","strokeWidth"})shape[s(key)]=shape.value(s(key)).toDouble()*density;for(auto key:{"radii","vertexRadii"})if(shape.contains(s(key))){auto radii=shape.value(s(key)).toArray();for(qsizetype i=0;i<radii.size();++i)radii[i]=radii[i].toDouble()*density;shape[s(key)]=radii;}
            if(shape.value(s("kind"))==s("path")){auto points=shape.value(s("points")).toArray();for(qsizetype i=0;i<points.size();++i){auto point=points[i].toObject();point[s("x")]=point.value(s("x")).toDouble()*density;point[s("y")]=point.value(s("y")).toDouble()*density;points[i]=point;}shape[s("points")]=points;}
            p[s("shape")]=shape;Layer normalized{p,{}, {}};transformLayerProperties(normalized,{});p=std::move(normalized.properties);}
        if(type==s("fill")){p[s("width")]=dimension(previous.value(s("width")).toDouble()*factor);p[s("height")]=dimension(previous.value(s("height")).toDouble()*factor);auto fill=previous.value(s("fill")).toObject();if(fill.value(s("kind"))==s("pattern"))fill[s("scale")]=std::clamp(fill.value(s("scale")).toDouble()*factor,1.,1000.);if(fill.contains(s("gradient"))){auto gradient=fill.value(s("gradient")).toObject();for(auto key:{"start","end"}){auto point=gradient.value(s(key)).toObject();point[s("x")]=point.value(s("x")).toDouble()*factor;point[s("y")]=point.value(s("y")).toDouble()*factor;gradient[s(key)]=point;}fill[s("gradient")]=gradient;}p[s("fill")]=fill;}
        if(p.contains(s("artboard"))){auto board=p.value(s("artboard")).toObject();board[s("width")]=dimension(board.value(s("width")).toDouble()*fx);board[s("height")]=dimension(board.value(s("height")).toDouble()*fy);p[s("artboard")]=board;}
        if(p.contains(s("styles"))){auto styles=p.value(s("styles")).toObject();for(auto it=styles.begin();it!=styles.end();++it){auto effect=it.value().toObject();for(auto key:{"size","distance"})if(effect.contains(s(key)))effect[s(key)]=effect.value(s(key)).toDouble()*factor;it.value()=effect;}p[s("styles")]=styles;p[s("stylesModified")]=true;}
        if(!layer.mask.isNull()){auto mask=previous.value(s("mask")).toObject();merge(mask,scaledTransform(mask,fx,fy,factor));mask[s("feather")]=mask.value(s("feather")).toDouble()*factor;p[s("mask")]=mask;dimension(layer.mask.width()*factor);dimension(layer.mask.height()*factor);}
    }
    if(snapshot.properties.contains(s("guides"))){auto guides=snapshot.properties.value(s("guides")).toArray();for(qsizetype i=0;i<guides.size();++i){auto guide=guides[i].toObject();guide[s("position")]=guide.value(s("position")).toDouble()*(guide.value(s("axis"))==s("x")?fx:fy);guides[i]=guide;}snapshot.properties[s("guides")]=guides;}
    if(snapshot.properties.contains(s("ruler"))){auto ruler=snapshot.properties.value(s("ruler")).toObject(),origin=ruler.value(s("origin")).toObject();origin[s("x")]=origin.value(s("x")).toDouble()*fx;origin[s("y")]=origin.value(s("y")).toDouble()*fy;ruler[s("origin")]=origin;snapshot.properties[s("ruler")]=ruler;}
    snapshot.properties[s("width")]=target.width();snapshot.properties[s("height")]=target.height();snapshot.properties[s("resolution")]=resolution;validateMetadata(ProjectStore::metadata(snapshot));return snapshot;
}
Snapshot resizeImage(Snapshot snapshot,QSize target,double resolution,const QString &method,const std::function<bool()> &cancelled){
    if(cancelled&&cancelled())throw std::runtime_error("Image resizing cancelled");auto result=planImageResize(snapshot,target,resolution);const double factor=std::min(double(target.width())/snapshot.size().width(),double(target.height())/snapshot.size().height());const auto sampling=method==s("auto")||method==s("high")?s("bicubic"):method;if(!QStringList{s("nearest"),s("bilinear"),s("bicubic")}.contains(sampling))throw std::runtime_error("Unknown image resizing method");QHash<QByteArray,TiledImage> cache;
    const auto scaled=[&](const TiledImage &source){const QSize size(dimension(source.width()*factor),dimension(source.height()*factor));if(size==source.size())return source;const auto identity=source.contentIdentity();auto it=cache.constFind(identity);if(it!=cache.cend())return it.value();auto pixels=resample(source,size,sampling,cancelled);cache.insert(identity,pixels);return pixels;};
    for(size_t i=0;i<snapshot.layers.size();++i){if(cancelled&&cancelled())throw std::runtime_error("Image resizing cancelled");const auto &source=snapshot.layers[i];auto &layer=result.layers[i];if(!source.pixels.isNull()&&source.type()!=s("text"))layer.pixels=scaled(source.pixels);if(!source.mask.isNull())layer.mask=scaled(source.mask);}validateMetadata(ProjectStore::metadata(result));return result;
}
}
