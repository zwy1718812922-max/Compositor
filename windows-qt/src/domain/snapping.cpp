#include "snapping.h"
#include "guides.h"
#include "affine.h"
#include "layer-commands.h"
#include "render/compositor.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static double start(QRectF r,bool x){return x?r.x():r.y();}
static double size(QRectF r,bool x){return x?r.width():r.height();}
static double end(QRectF r,bool x){return start(r,x)+size(r,x);}
static std::array<double,3> anchors(QRectF r,bool x){return {start(r,x),start(r,x)+size(r,x)/2,end(r,x)};}
std::optional<QPair<double,double>> boxGap(QRectF a,QRectF b,bool x){if(end(a,x)<=start(b,x))return QPair(end(a,x),start(b,x));if(end(b,x)<=start(a,x))return QPair(end(b,x),start(a,x));return {};}
SnapResult snapBox(QRectF box,const std::vector<SnapTarget> &targets,QPointF delta,double threshold,const SnapResult *previous){
    if(!std::isfinite(threshold)||threshold<0||!std::isfinite(delta.x())||!std::isfinite(delta.y()))throw std::runtime_error("Invalid snapping geometry");const auto proposed=box.translated(delta);SnapResult result{delta,proposed,{}};
    for(bool x:{true,false}){const auto same=[&](const SnapHit &hit){return previous&&std::any_of(previous->hits.begin(),previous->hits.end(),[&](const SnapHit &old){return old.x==x&&old.target==hit.target&&old.pair==hit.pair&&old.spacing==hit.spacing&&old.value==hit.value;});};std::vector<SnapHit> candidates;for(size_t i=0;i<targets.size();++i){const auto &t=targets[i];if(!t.axis.isEmpty()&&t.axis!=(x?s("x"):s("y")))continue;for(double value:anchors(t.box,x))for(double source:anchors(proposed,x)){const double distance=value-source;const SnapHit hit{x,distance,value,int(i),-1,false};if(std::abs(distance)<=threshold*(same(hit)?1.5:1))candidates.push_back(hit);}}
        std::vector<int> neighbors;for(size_t i=0;i<targets.size();++i){const auto &t=targets[i];if(!t.canvas&&!t.guide&&end(t.box,!x)>=start(proposed,!x)&&end(proposed,!x)>=start(t.box,!x))neighbors.push_back(int(i));}
        for(int ai:neighbors)for(int bi:neighbors){const auto a=targets[size_t(ai)].box,b=targets[size_t(bi)].box;if(ai==bi||end(a,x)>start(b,x))continue;const double gap=start(b,x)-end(a,x),width=size(proposed,x);std::vector<double> values{end(b,x)+gap,start(a,x)-gap-width};if(gap>=width)values.push_back((end(a,x)+start(b,x)-width)/2);for(double value:values){const double distance=value-start(proposed,x);const SnapHit hit{x,distance,value,bi,ai,true};if(std::abs(distance)<=threshold*(same(hit)?1.5:1))candidates.push_back(hit);}}
        std::stable_sort(candidates.begin(),candidates.end(),[](const SnapHit &a,const SnapHit &b){if(std::abs(a.delta)!=std::abs(b.delta))return std::abs(a.delta)<std::abs(b.delta);return a.spacing<b.spacing;});if(!candidates.empty()){// Hold the acquired guide until the pointer leaves its wider release band.
        // Adjacent guides must not alternate merely because their distances cross.
        const auto held=std::find_if(candidates.begin(),candidates.end(),same);const auto hit=held==candidates.end()?candidates.front():*held;result.hits.push_back(hit);if(x)result.delta.rx()+=hit.delta;else result.delta.ry()+=hit.delta;}
    }result.box=box.translated(result.delta);return result;
}
static std::optional<QRectF> worldBox(const Layer &layer,bool mask=false){const auto &pixels=mask?layer.mask:layer.pixels;const auto props=mask?layer.properties.value(s("mask")).toObject():layer.properties;QRectF bounds;if(!pixels.isNull()){bounds=pixels.contentBounds(qint64(pixels.width())*pixels.height()>8LL*1024*1024);if(bounds.isEmpty())return {};}else if(props.contains(s("artboard"))){const auto board=props.value(s("artboard")).toObject();bounds={0,0,board.value(s("width")).toDouble(),board.value(s("height")).toDouble()};}else bounds=QRectF({},layerSize(layer));return layerTransform(props).mapRect(bounds);}
SnapPlan planSnapping(const Snapshot &snapshot,bool maskOnly){
    SnapPlan result;auto selected=snapshot.selectedLayers;if(!selected.contains(snapshot.activeId()))selected={snapshot.activeId()};QSet<QString> moving;for(const auto &layer:snapshot.layers){const Layer *current=&layer;while(current){if((maskOnly?current->id()==snapshot.activeId():selected.contains(current->id()))){moving.insert(layer.id());break;}if(maskOnly)break;current=snapshot.find(current->properties.value(s("parentId")).toString());}}
    for(const auto &layer:snapshot.layers)if(moving.contains(layer.id())){if(layerLocked(snapshot,layer))throw std::runtime_error("Selected subtree contains a locked layer");if((maskOnly||layer.type()!=s("group")||layer.properties.contains(s("artboard")))&&layerVisible(snapshot,layer)){const auto box=worldBox(layer,maskOnly);if(box)result.box=result.box?result.box->united(*box):box;}}
    if(rulerSettings(snapshot).value(s("guidesVisible")).toBool())for(const auto &value:snapshot.properties.value(s("guides")).toArray()){const auto guide=value.toObject();const auto axis=guide.value(s("axis")).toString();const double position=guide.value(s("position")).toDouble();result.targets.push_back({QRectF(axis==s("x")?position:0,axis==s("y")?position:0,axis==s("x")?0:snapshot.size().width(),axis==s("y")?0:snapshot.size().height()),guide.value(s("id")).toString(),axis,true,true});}
    result.targets.push_back({QRectF({},snapshot.size()),{},{},true,false});for(const auto &layer:snapshot.layers)if((layer.type()!=s("group")||layer.properties.contains(s("artboard")))&&!moving.contains(layer.id())&&layerVisible(snapshot,layer)){const auto box=worldBox(layer);if(box)result.targets.push_back({*box,layer.id(),{},false,false});}return result;
}
}
