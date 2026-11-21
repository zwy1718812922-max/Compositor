#include "compositor.h"
#include "effects.h"
#include "filters.h"
#include "filtered-raster.h"
#include <QJsonArray>
#include <QSet>
#include <cmath>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
qint64 renderReservation(const Snapshot &snapshot,QSize tileSize,QSize outputSize,bool projectedEffects){
    QHash<QString,const Layer *> byId;byId.reserve(qsizetype(snapshot.layers.size()));for(const auto &layer:snapshot.layers)if(!byId.contains(layer.id()))byId.insert(layer.id(),&layer);
    const auto rendered=[&](const Layer &layer){const Layer *current=&layer;QSet<QString> seen;while(current){if(!current->properties.value(s("visible")).toBool(true)||current->properties.value(s("opacity")).toDouble(1)==0)return false;if(seen.contains(current->id()))throw std::runtime_error("Cyclic layer hierarchy");seen.insert(current->id());const auto parent=current->properties.value(s("parentId")).toString();if(parent.isEmpty())break;current=byId.value(parent,nullptr);if(!current)throw std::runtime_error("Layer parent is missing");}return true;};
    if(outputSize.isEmpty())outputSize=tileSize;int depth=0;for(const auto &layer:snapshot.layers){if(!rendered(layer))continue;int current=0;auto parent=layer.properties.value(s("parentId")).toString();QSet<QString> seen;while(!parent.isEmpty()){if(seen.contains(parent))throw std::runtime_error("Cyclic layer hierarchy");seen.insert(parent);const auto *ancestor=byId.value(parent,nullptr);if(!ancestor)break;++current;parent=ancestor->properties.value(s("parentId")).toString();}depth=std::max(depth,current);}
    double halo=2;for(const auto &layer:snapshot.layers)if(!layer.mask.isNull()&&rendered(layer))halo=std::max(halo,std::ceil(layer.properties.value(s("mask")).toObject().value(s("feather")).toDouble()*3)+2);
    const double worldWidth=tileSize.width()+2*halo,worldHeight=tileSize.height()+2*halo; qint64 scratch=0;bool effects=false;
    const auto area=[](const QTransform &inverse,double width,double height,QSize source,double padding){const double w=std::min(double(source.width()),std::ceil(std::abs(inverse.m11())*width+std::abs(inverse.m21())*height+padding)),h=std::min(double(source.height()),std::ceil(std::abs(inverse.m12())*width+std::abs(inverse.m22())*height+padding));return qint64(std::max(0.,w))*qint64(std::max(0.,h));};
    for(const auto &layer:snapshot.layers){
        if(!rendered(layer))continue;
        if(!layer.pixels.isNull()){const auto filters=layer.properties.value(s("filters")).toArray();
            // A larger scale gives a smaller projection factor and reserves at
            // least the actual halo workspace, including output rounding.
            const double upperScale=std::max((outputSize.width()+1.)/std::max(1,tileSize.width()),(outputSize.height()+1.)/std::max(1,tileSize.height()))*(1+1e-6);
            const auto transform=layerTransform(layer.properties);const QTransform device(transform.m11()*upperScale,transform.m12()*upperScale,transform.m21()*upperScale,transform.m22()*upperScale,0,0);
            const auto workspace=filterWorkspaceReservation(projectedFilters(filters,filterProjectionFactor(device)));
            if(workspace)scratch=std::max(scratch,workspace);
            else {double padding=4;for(const auto &entry:filters){const auto filter=entry.toObject();if(filter.value(s("enabled")).toBool(true)&&filter.value(s("strength")).toDouble(1)>0)padding+=2*filterHalo(filter);}const auto inverse=layerTransform(layer.properties).inverted();const bool simple=inverse.m12()==0&&inverse.m21()==0;const double footprint=area(inverse,worldWidth,worldHeight,layer.pixels.size(),padding);scratch=std::max(scratch,std::max(workspace,qint64((simple?std::min(footprint,1028.*1028.):footprint)*32)));}}

        if(!layer.mask.isNull()){const auto mask=layer.properties.value(s("mask")).toObject();const double projection=std::max(double(outputSize.width())/std::max(1,tileSize.width()),double(outputSize.height())/std::max(1,tileSize.height()));const double padding=2*std::ceil(std::max(0.,mask.value(s("feather")).toDouble())*projection*3);const double maskBytes=double(516LL*516*8)+(double(outputSize.width())+padding)*(double(outputSize.height())+padding)*16.;scratch=std::max(scratch,qint64(std::min(double(1LL<<60),std::isfinite(maskBytes)&&maskBytes>0?maskBytes:double(1LL<<60))));}

        if(effectsEnabled(layer.properties)){effects=true;const double projection=projectedEffects?std::max(double(outputSize.width())/std::max(1,tileSize.width()),double(outputSize.height())/std::max(1,tileSize.height())):1.;const double pad=std::ceil(std::max(0,effectPadding(layer.properties))*projection)+2;const double width=double(projectedEffects?outputSize.width():512)+2*pad,height=double(projectedEffects?outputSize.height():512)+2*pad;const double effectBytes=width*height*40.;scratch=std::max(scratch,qint64(std::min(double(1LL<<60),std::isfinite(effectBytes)&&effectBytes>0?effectBytes:double(1LL<<60))));}
    }
    // Decode/filter scratch is based on a world tile's inverse footprint, not
    // the entire source. Paged effect intermediates retain their own allowance.
    const double total=double(64LL*1024*1024)+double(scratch)+double(effects&&!projectedEffects?192LL*1024*1024:0)+double(outputSize.width())*double(outputSize.height())*(32.+8.*depth);
    return qint64(std::min(double(1LL<<60),std::isfinite(total)&&total>0?total:double(1LL<<60)));
}
}
