#include "shapes.h"
#include "artboards.h"
#include "layer-commands.h"
#include "persistence/project-store.h"
#include <QJsonArray>
#include <cmath>
#include <numbers>
namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
bool shapeTool(const QString &kind){return QStringList{s("rect"),s("ellipse"),s("triangle"),s("polygon"),s("line")}.contains(kind);}
QJsonObject shapeSettings(const QString &kind,QSizeF size,const QString &color){return {{s("kind"),kind},{s("width"),size.width()},{s("height"),size.height()},{s("fill"),kind==s("line")?s("none"):color},{s("stroke"),kind==s("line")?color:s("none")},{s("strokeWidth"),kind==s("line")?2:1},{s("dash"),s("solid")},{s("dashLength"),8},{s("dashGap"),4},{s("dashMetric"),s("visible")},{s("lineCap"),s("butt")},{s("sides"),6},{s("radii"),QJsonArray{0,0,0,0}},{s("linked"),true}};}
std::vector<ShapeCorner> shapeCorners(const QJsonObject &shape){
    const auto kind=shape.value(s("kind")).toString();const double w=shape.value(s("width")).toDouble(),h=shape.value(s("height")).toDouble();std::vector<QPointF> vertices;
    if(kind==s("rect"))vertices={{0,0},{w,0},{w,h},{0,h}};else if(kind==s("triangle")||kind==s("polygon")){const int n=kind==s("triangle")?3:shape.value(s("sides")).toInt(6);for(int i=0;i<n;++i){const double angle=-std::numbers::pi/2+i*2*std::numbers::pi/n;vertices.push_back({w/2+std::cos(angle)*w/2,h/2+std::sin(angle)*h/2});}}
    const auto radii=shape.value(kind==s("rect")?s("radii"):s("vertexRadii")).toArray();std::vector<ShapeCorner> result;std::vector<double> lengths;const auto length=[](QPointF p){return std::hypot(p.x(),p.y());};
    for(size_t i=0;i<vertices.size();++i){ShapeCorner c;c.vertex=vertices[i];c.a=vertices[(i+vertices.size()-1)%vertices.size()]-c.vertex;c.b=vertices[(i+1)%vertices.size()]-c.vertex;const double la=length(c.a),lb=length(c.b);if(la<=0||lb<=0)throw std::runtime_error("Degenerate shape corner");c.a/=la;c.b/=lb;c.direction=c.a+c.b;c.direction/=length(c.direction);const double tangent=std::tan(std::acos(std::clamp(QPointF::dotProduct(c.a,c.b),-1.,1.))/2);c.radius=i<size_t(radii.size())?radii[qsizetype(i)].toDouble():0;c.cut=c.radius/std::max(.0001,tangent);result.push_back(c);lengths.push_back(lb);}
    double factor=1;for(size_t i=0;i<result.size();++i){const double sum=result[i].cut+result[(i+1)%result.size()].cut;if(sum>0)factor=std::min(factor,lengths[i]/sum);}for(auto &c:result){c.radius*=factor;c.cut*=factor;}return result;
}
void setShapeRadius(QJsonObject &shape,int index,double radius){const auto corners=shapeCorners(shape);if(index<0||index>=int(corners.size())||!std::isfinite(radius))throw std::runtime_error("Invalid shape corner");const auto key=shape.value(s("kind"))==s("rect")?s("radii"):s("vertexRadii");auto values=shape.value(key).toArray();while(values.size()<qsizetype(corners.size()))values.append(0);radius=std::clamp(radius,0.,std::min(shape.value(s("width")).toDouble(),shape.value(s("height")).toDouble())/2);for(int i=0;i<values.size();++i)if(shape.value(s("linked")).toBool()||i==index)values[i]=radius;shape[key]=values;if(key==s("vertexRadii")){values={};for(const auto &corner:shapeCorners(shape))values.append(corner.radius);shape[key]=values;}}
QString drawingParent(const Snapshot &snapshot,QPointF start){
    const auto *current=snapshot.find(snapshot.activeId());const Layer *owner=current;while(owner&&!isArtboard(*owner))owner=snapshot.find(owner->properties.value(s("parentId")).toString());const Layer *board=nullptr;for(auto it=snapshot.layers.rbegin();it!=snapshot.layers.rend();++it)if(isArtboard(*it)){const auto p=it->properties,a=p.value(s("artboard")).toObject();if(QRectF(p.value(s("x")).toDouble(),p.value(s("y")).toDouble(),a.value(s("width")).toDouble(),a.value(s("height")).toDouble()).contains(start)){board=&*it;break;}}
    return board&&board!=owner?board->id():current&&current->type()==s("group")?current->id():current&&!current->properties.value(s("parentId")).toString().isEmpty()?current->properties.value(s("parentId")).toString():board?board->id():QString();}
QString createShape(Snapshot &snapshot,const QString &kind,QPointF start,QPointF end,const QString &color,double opacity){
    if(!shapeTool(kind))throw std::runtime_error("Invalid shape tool");const auto area=QRectF(start,end).normalized();Layer layer{baseLayer(s("shape"),QStringLiteral("形状")),{},{} };layer.properties[s("x")]=area.x();layer.properties[s("y")]=area.y();layer.properties[s("opacity")]=opacity;auto shape=shapeSettings(kind,{std::max(1.,area.width()),std::max(1.,area.height())},color);
    if(kind==s("line")){if((end.x()-start.x())*(end.y()-start.y())<0){layer.properties[s("flipY")]=true;layer.properties[s("y")]=area.bottom();}shape[s("horizontal")]=start.y()==end.y();shape[s("vertical")]=start.x()==end.x();}layer.properties[s("shape")]=shape;
    const auto parent=drawingParent(snapshot,start);if(const auto *target=snapshot.find(parent);target&&layerLocked(snapshot,*target))throw std::runtime_error("Unlock the destination group before drawing");if(!parent.isEmpty())layer.properties[s("parentId")]=parent;const auto id=layer.id();snapshot.layers.push_back(std::move(layer));canonicalizeLayers(snapshot);snapshot.properties[s("activeId")]=id;snapshot.selectedLayers={id};validateMetadata(ProjectStore::metadata(snapshot));return id;
}
}
