#include "free-transform.h"
#include "affine.h"
#include "artboards.h"
#include "layer-commands.h"
#include "persistence/project-store.h"
#include "render/compositor.h"
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static QRectF localBounds(const Layer &layer,bool mask){const auto &pixels=mask?layer.mask:layer.pixels;if(!pixels.isNull())return pixels.contentBounds(qint64(pixels.width())*pixels.height()>8LL*1024*1024);return QRectF({},layerSize(layer));}
std::optional<TransformFrame> transformFrame(const Snapshot &snapshot,bool maskTarget){
    const auto *active=snapshot.find(snapshot.activeId());if(!active||active->type()==s("adjustment")||isArtboard(*active)||!layerVisible(snapshot,*active))return {};TransformFrame frame;const bool onlyMask=maskTarget&&!active->mask.isNull()&&!active->properties.value(s("mask")).toObject().value(s("linked")).toBool();
    if(onlyMask)frame.items.push_back({active->id(),true});else{auto selected=snapshot.selectedLayers;if(!selected.contains(snapshot.activeId()))selected={snapshot.activeId()};for(const auto &layer:snapshot.layers){const Layer *current=&layer;bool moving=false;while(current){if(selected.contains(current->id())){moving=true;break;}current=snapshot.find(current->properties.value(s("parentId")).toString());}if(!moving)continue;if(layer.type()==s("group")){if(!layer.mask.isNull()&&layer.properties.value(s("mask")).toObject().value(s("linked")).toBool())frame.items.push_back({layer.id(),true});}else frame.items.push_back({layer.id(),false});}}
    if(frame.items.empty())return {};if(frame.items.size()==1&&(active->type()!=s("group")||maskTarget)){const auto &item=frame.items.front();const auto *owner=snapshot.find(item.owner);const bool frameMask=maskTarget&&!active->mask.isNull();const auto *frameOwner=frameMask?active:owner;const auto bounds=localBounds(*frameOwner,frameMask);if(bounds.isEmpty())return {};frame.size=bounds.size();frame.transform=QTransform::fromTranslate(bounds.x(),bounds.y())*layerTransform(frameMask?frameOwner->properties.value(s("mask")).toObject():frameOwner->properties);}
    else{std::optional<QRectF> bounds;for(const auto &item:frame.items){const auto *owner=snapshot.find(item.owner);if(owner->type()==s("group")||!layerVisible(snapshot,*owner))continue;const auto local=localBounds(*owner,item.mask);if(local.isEmpty())continue;const auto world=layerTransform(item.mask?owner->properties.value(s("mask")).toObject():owner->properties).mapRect(local);bounds=bounds?bounds->united(world):world;}if(!bounds)return {};frame.size={std::max(1.,bounds->width()),std::max(1.,bounds->height())};frame.transform=QTransform::fromTranslate(bounds->x(),bounds->y());}return frame;
}
Snapshot freeTransform(const Snapshot &source,const TransformFrame &frame,const QString &handle,QPointF start,QPointF point,bool centered,bool proportional){
    const QHash<QString,QPointF> positions{{s("nw"),{0,0}},{s("n"),{.5,0}},{s("ne"),{1,0}},{s("e"),{1,.5}},{s("se"),{1,1}},{s("s"),{.5,1}},{s("sw"),{0,1}},{s("w"),{0,.5}},{s("rotate"),{.5,0}}};if(!positions.contains(handle)||!std::isfinite(point.x())||!std::isfinite(point.y())||frame.items.empty())throw std::runtime_error("Invalid transform gesture");for(const auto &item:frame.items){const auto *layer=source.find(item.owner);if(!layer||layerLocked(source,*layer))throw std::runtime_error("Unlock every selected layer before transforming");}
    const auto position=positions.value(handle);const bool rotation=handle==s("rotate");const auto pivot=frame.transform.map(QPointF((centered||rotation?.5:1-position.x())*frame.size.width(),(centered||rotation?.5:1-position.y())*frame.size.height()));QTransform matrix;double fx=1,fy=1,angle=0;
    if(rotation){angle=(std::atan2(point.y()-pivot.y(),point.x()-pivot.x())-std::atan2(start.y()-pivot.y(),start.x()-pivot.x()))*180/std::numbers::pi;angle=std::fmod(angle+540,360)-180;if(proportional)angle=std::floor(angle/15+.5)*15;matrix.rotate(angle);}
    else{const auto anchor=frame.transform.map(QPointF(position.x()*frame.size.width(),position.y()*frame.size.height()));bool invertible;const auto inverse=frame.transform.inverted(&invertible);if(!invertible)throw std::runtime_error("Transform basis is singular");const auto from=inverse.map(anchor)-inverse.map(pivot),to=inverse.map(anchor+point-start)-inverse.map(pivot);if(proportional)fx=fy=std::max(.001,QPointF::dotProduct(to,from)/std::max(.0001,QPointF::dotProduct(from,from)));else{if(handle!=s("n")&&handle!=s("s"))fx=std::max(.001,to.x()/from.x());if(handle!=s("e")&&handle!=s("w"))fy=std::max(.001,to.y()/from.y());}const QTransform basis(frame.transform.m11(),frame.transform.m12(),frame.transform.m21(),frame.transform.m22(),0,0);matrix=basis.inverted()*QTransform::fromScale(fx,fy)*basis;}
    if(std::abs(fx-1)<1e-10&&std::abs(fy-1)<1e-10&&std::abs(angle)<1e-10)return source;const auto world=QTransform::fromTranslate(-pivot.x(),-pivot.y())*matrix*QTransform::fromTranslate(pivot.x(),pivot.y());auto result=source;
    for(const auto &item:frame.items){auto *layer=result.find(item.owner);if(item.mask){auto mask=layer->properties.value(s("mask")).toObject();const auto values=decomposeTransform(layerTransform(mask)*world);for(auto it=values.begin();it!=values.end();++it)mask[it.key()]=it.value();layer->properties[s("mask")]=mask;}else transformLayerProperties(*layer,decomposeTransform(layerTransform(layer->properties)*world));}validateMetadata(ProjectStore::metadata(result));return result;
}
}
