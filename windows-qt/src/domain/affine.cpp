#include "affine.h"
#include "schema.h"
#include "layer-commands.h"
#include "persistence/project-store.h"
#include <QJsonArray>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
QTransform layerTransform(const QJsonObject &l) {
    const double angle=l.value(s("rotation")).toDouble()*std::numbers::pi/180,c=std::cos(angle),si=std::sin(angle),sx=l.value(s("scale")).toDouble(1)*(l.value(s("flipX")).toBool()?-1:1),sy=l.value(s("scaleY")).toDouble(l.value(s("scale")).toDouble(1))*(l.value(s("flipY")).toBool()?-1:1),k=l.value(s("skew")).toDouble();
    return QTransform(c*sx,si*sx,(c*k-si)*sy,(si*k+c)*sy,l.value(s("x")).toDouble(),l.value(s("y")).toDouble());
}
QJsonObject decomposeTransform(const QTransform &m){const double scale=std::hypot(m.m11(),m.m12()),sy=m.determinant()/scale,rotation=std::atan2(m.m12(),m.m11())*180/std::numbers::pi,skew=(m.m11()*m.m21()+m.m12()*m.m22())/(scale*sy);require(std::isfinite(scale)&&std::isfinite(sy)&&std::isfinite(rotation)&&std::isfinite(skew)&&std::min(scale,std::abs(sy))>=.01-1e-8&&std::max(scale,std::abs(sy))<=100+1e-8&&std::abs(skew)<=100&&std::abs(m.dx())<=100000&&std::abs(m.dy())<=100000,"Transform is outside the editable range");return {{s("x"),m.dx()},{s("y"),m.dy()},{s("scale"),std::clamp(scale,.01,100.)},{s("scaleY"),std::clamp(std::abs(sy),.01,100.)},{s("rotation"),rotation},{s("skew"),skew},{s("flipX"),false},{s("flipY"),sy<0}};}
bool transformProperty(const QString &key){return QStringList{s("x"),s("y"),s("scale"),s("scaleY"),s("rotation"),s("skew"),s("flipX"),s("flipY")}.contains(key);}
void transformLayerProperties(Layer &layer,const QJsonObject &values){const auto previous=layer.properties;auto next=previous;for(auto it=values.begin();it!=values.end();++it)next[it.key()]=it.value();if(values.contains(s("scale"))&&!values.contains(s("scaleY"))&&previous.contains(s("scaleY")))next[s("scaleY")]=previous.value(s("scaleY")).toDouble()*values.value(s("scale")).toDouble()/previous.value(s("scale")).toDouble();
    if(!layer.mask.isNull()&&previous.value(s("mask")).toObject().value(s("linked")).toBool()){auto mask=previous.value(s("mask")).toObject();bool translation=true;for(auto it=values.begin();it!=values.end();++it)translation&=it.key()==s("x")||it.key()==s("y");
        if(translation){for(const auto *key:{"x","y"}){const double position=mask.value(s(key)).toDouble()+(next.value(s(key)).toDouble()-previous.value(s(key)).toDouble());require(std::isfinite(position)&&std::abs(position)<=100000,"Transform is outside the editable range");mask[s(key)]=position;}}
        else{bool valid;const auto inverse=layerTransform(previous).inverted(&valid);require(valid,"Original layer transform is singular");const auto transformed=layerTransform(mask)*inverse*layerTransform(next);const auto geometry=decomposeTransform(transformed);for(auto it=geometry.begin();it!=geometry.end();++it)mask[it.key()]=it.value();}next[s("mask")]=mask;}
    if(layer.type()==s("shape")){const double sx=next.value(s("scale")).toDouble(1),sy=next.value(s("scaleY")).toDouble(sx);if(sx!=1||sy!=1){auto shape=next.value(s("shape")).toObject();const double width=shape.value(s("width")).toDouble()*sx,height=shape.value(s("height")).toDouble()*sy;shape[s("width")]=width;shape[s("height")]=height;
        if(shape.contains(s("geometry"))){
            auto entries=shape.value(s("geometry")).toArray();
            for(int i=1;i<entries.size();++i){
                auto row=entries[i].toArray();if(row.size()!=3)throw std::runtime_error("Invalid path element");
                row[1]=row[1].toDouble()*sx;row[2]=row[2].toDouble()*sy;entries[i]=row;
            }
            shape[s("geometry")]=entries;
            if(shape.contains(s("coloredPaths"))){
                auto parts=shape.value(s("coloredPaths")).toArray();
                for(int k=0;k<parts.size();++k){
                    auto part=parts[k].toObject();auto path=part.value(s("path")).toArray();
                    for(int j=1;j<path.size();++j){
                        auto row=path[j].toArray();if(row.size()!=3)throw std::runtime_error("Invalid path element");
                        row[1]=row[1].toDouble()*sx;row[2]=row[2].toDouble()*sy;path[j]=row;
                    }
                    part[s("path")]=path;parts[k]=part;
                }
                shape[s("coloredPaths")]=parts;
            }
        }
        for(auto key:{"radii","vertexRadii"})if(shape.contains(s(key))){auto radii=shape.value(s(key)).toArray();for(qsizetype i=0;i<radii.size();++i)radii[i]=std::min(radii[i].toDouble(),std::min(width,height)/2);shape[s(key)]=radii;}if(shape.value(s("kind"))==s("path")){auto points=shape.value(s("points")).toArray();for(qsizetype i=0;i<points.size();++i){auto point=points[i].toObject();point[s("x")]=point.value(s("x")).toDouble()*sx;point[s("y")]=point.value(s("y")).toDouble()*sy;points[i]=point;}shape[s("points")]=points;}next[s("shape")]=shape;next[s("scale")]=1;next[s("scaleY")]=1;}}
    layer.properties=std::move(next);
}
void translateSelection(Snapshot &snapshot,QPointF delta,bool maskOnly){require(std::isfinite(delta.x())&&std::isfinite(delta.y()),"Invalid movement");auto selected=snapshot.selectedLayers;if(!selected.contains(snapshot.activeId()))selected={snapshot.activeId()};if(maskOnly){auto *layer=snapshot.find(snapshot.activeId());require(layer&&!layerLocked(snapshot,*layer)&&!layer->mask.isNull(),"Choose an unlocked mask");auto mask=layer->properties.value(s("mask")).toObject();mask[s("x")]=mask.value(s("x")).toDouble()+delta.x();mask[s("y")]=mask.value(s("y")).toDouble()+delta.y();layer->properties[s("mask")]=mask;validateMetadata(ProjectStore::metadata(snapshot));return;}
    QSet<QString> moving;for(const auto &layer:snapshot.layers){auto current=&layer;while(current){if(selected.contains(current->id())){moving.insert(layer.id());break;}const auto parent=current->properties.value(s("parentId")).toString();current=parent.isEmpty()?nullptr:snapshot.find(parent);}}
    for(const auto &id:moving){auto *layer=snapshot.find(id);require(!layerLocked(snapshot,*layer),"Selected subtree contains locked layers");if(layer->type()!=s("group")||layer->properties.contains(s("artboard")))transformLayerProperties(*layer,{{s("x"),layer->properties.value(s("x")).toDouble()+delta.x()},{s("y"),layer->properties.value(s("y")).toDouble()+delta.y()}});else if(!layer->mask.isNull()){auto mask=layer->properties.value(s("mask")).toObject();if(mask.value(s("linked")).toBool()){mask[s("x")]=mask.value(s("x")).toDouble()+delta.x();mask[s("y")]=mask.value(s("y")).toDouble()+delta.y();layer->properties[s("mask")]=mask;}}}validateMetadata(ProjectStore::metadata(snapshot));
}
TranslationPlan::TranslationPlan(Snapshot baseline,bool maskOnly):baseline_(std::move(baseline)),maskOnly_(maskOnly){
    validateMetadata(ProjectStore::metadata(baseline_));auto selected=baseline_.selectedLayers;if(!selected.contains(baseline_.activeId()))selected={baseline_.activeId()};
    for(size_t i=0;i<baseline_.layers.size();++i){const auto &layer=baseline_.layers[i];const Layer *current=&layer;while(current){if(maskOnly_?current->id()==baseline_.activeId():selected.contains(current->id())){require(!layerLocked(baseline_,layer),"Selected subtree contains locked layers");if(maskOnly_)require(!layer.mask.isNull(),"Choose an unlocked mask");moving_.push_back(i);break;}if(maskOnly_)break;const auto parent=current->properties.value(s("parentId")).toString();current=parent.isEmpty()?nullptr:baseline_.find(parent);}}
}
Snapshot TranslationPlan::translated(QPointF delta)const{
    require(std::isfinite(delta.x())&&std::isfinite(delta.y()),"Invalid movement");auto result=baseline_;
    for(const auto index:moving_){auto &layer=result.layers[index];if(maskOnly_||(layer.type()==s("group")&&!layer.properties.contains(s("artboard")))){auto mask=layer.properties.value(s("mask")).toObject();if(maskOnly_||(!layer.mask.isNull()&&mask.value(s("linked")).toBool())){mask[s("x")]=mask.value(s("x")).toDouble()+delta.x();mask[s("y")]=mask.value(s("y")).toDouble()+delta.y();layer.properties[s("mask")]=mask;}}
        else transformLayerProperties(layer,{{s("x"),layer.properties.value(s("x")).toDouble()+delta.x()},{s("y"),layer.properties.value(s("y")).toDouble()+delta.y()}});
        const double x=layer.properties.value(s("x")).toDouble(),y=layer.properties.value(s("y")).toDouble();require(std::isfinite(x)&&std::isfinite(y)&&std::abs(x)<=100000&&std::abs(y)<=100000,"Invalid transform or opacity");validateLayerDetails(layer.properties,baseline_.properties.value(s("version")).toInt());
    }return result;
}

}
