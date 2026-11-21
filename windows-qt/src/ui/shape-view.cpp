#include "canvas-view.h"
#include "domain/shapes.h"
#include "domain/pixel-commands.h"
#include "domain/layer-commands.h"
#include "render/compositor.h"
#include <QPainter>
#include <QLineF>
#include <QJsonArray>
namespace compositor {
static QJsonObject cornerShape(const Layer &layer,bool linked=true){
    if(layer.type()==QStringLiteral("raster"))return {{QStringLiteral("kind"),QStringLiteral("rect")},{QStringLiteral("width"),layer.pixels.width()},{QStringLiteral("height"),layer.pixels.height()},{QStringLiteral("radii"),layer.properties.value(QStringLiteral("cornerRadii")).toArray()},{QStringLiteral("linked"),linked}};
    return layer.properties.value(QStringLiteral("shape")).toObject();
}
static QPointF cornerPoint(const ShapeCorner &corner,const QJsonObject &shape,double zoom,const QTransform &transform){
    const auto direction=transform.map(corner.direction)-transform.map(QPointF());const double scale=std::max(.0001,QLineF(QPointF(),direction).length());const double radius=std::min(std::min(shape.value(QStringLiteral("width")).toDouble(),shape.value(QStringLiteral("height")).toDouble())/2,std::max(12/(zoom*scale),corner.radius*.99));return corner.vertex+corner.direction*radius;
}
static bool hasCornerControls(const Snapshot &snapshot,const Layer &layer){return (layer.type()==QStringLiteral("shape")||layer.type()==QStringLiteral("raster"))&&!layerLocked(snapshot,layer)&&layerVisible(snapshot,layer)&&(layer.type()!=QStringLiteral("raster")||snapshot.selectedLayers.size()<=1);}
int CanvasView::shapeCornerHit(QPointF screen)const{
    if(!transformControlsVisible()||maskTarget||(tool!=QStringLiteral("move")&&!shapeTool(tool)))return -1;const auto &snapshot=document_->snapshot();const auto *layer=snapshot.find(snapshot.activeId());if(!layer||!hasCornerControls(snapshot,*layer))return -1;const auto shape=cornerShape(*layer);const auto transform=layerTransform(layer->properties);const auto corners=shapeCorners(shape);if(layer->type()==QStringLiteral("raster")&&std::min(layer->pixels.width(),layer->pixels.height())*zoom_<36)return -1;for(size_t i=0;i<corners.size();++i)if(QLineF(screen,pan_+transform.map(cornerPoint(corners[i],shape,zoom_,transform))*zoom_).length()<=6)return int(i);return -1;
}
void CanvasView::moveShapeRadius(QPointF point){
    const auto *original=radiusBaseline_->find(radiusBaseline_->activeId());const bool linked=!property("imageCornersLinked").isValid()||property("imageCornersLinked").toBool();const auto shape=cornerShape(*original,linked);const auto corner=shapeCorners(shape).at(size_t(radiusCorner_));const auto inverse=layerTransform(original->properties).inverted();const auto delta=inverse.map(point)-inverse.map(start_);
    document_->preview([&](Snapshot &state){state=*radiusBaseline_;if(std::abs(delta.x())+std::abs(delta.y())<=.0001)return;auto updated=shape;setShapeRadius(updated,radiusCorner_,corner.radius+QPointF::dotProduct(delta,corner.direction)/.99);auto *target=state.find(original->id());if(original->type()==QStringLiteral("raster"))target->properties[QStringLiteral("cornerRadii")]=updated.value(QStringLiteral("radii"));else target->properties[QStringLiteral("shape")]=updated;});notify();
}
void CanvasView::finishShapeMask(){
    if(!scheduler)throw std::runtime_error("Mask drawing scheduler is unavailable");const auto source=document_->snapshot();const auto *layer=source.find(source.activeId());if(!layer||layer->mask.isNull())throw std::runtime_error("Choose an existing mask");const auto transform=layerTransform(layer->properties.value(QStringLiteral("mask")).toObject());const qint64 reservation=16LL*1024*1024+((transform.m11()!=1||transform.m22()!=1||transform.m12()!=0||transform.m21()!=0)?qint64(layer->mask.width())*layer->mask.height()*8:0);if(selectionJob_)scheduler->cancel(selectionJob_);const auto revision=document_->revision(),serial=++selectionSerial_;const auto begin=start_,end=last_;const auto kind=tool;const auto selected=selection;const auto paint=color;const auto alpha=opacity;auto output=std::make_shared<Snapshot>();QPointer<CanvasView> owner(this);
    selectionJob_=scheduler->submit(document_->id(),QStringLiteral("绘制蒙版形状"),reservation,[source,begin,end,kind,selected,paint,alpha,output](const Scheduler::Cancellation &cancel){*output=shapeMask(source,kind,begin,end,selected,paint,alpha,std::make_shared<PagePool>(),[cancel]{return cancel->load();});return QVariant(true);},[owner,revision,serial,output](const Scheduler::Result &result){if(!owner||owner->selectionSerial_!=serial)return;owner->selectionJob_=0;if(result.cancelled||owner->document_->revision()!=revision||owner->document_->inTransaction())return;if(!result.error.isEmpty()){if(owner->error)owner->error(result.error);return;}try{owner->document_->edit(QStringLiteral("绘制蒙版形状"),[&](Snapshot &state){const auto active=state.activeId();const auto selected=state.selectedLayers;state=*output;state.properties[QStringLiteral("activeId")]=active;state.selectedLayers=selected;});owner->notify();}catch(const std::exception &e){if(owner->error)owner->error(QString::fromUtf8(e.what()));}});
}
void CanvasView::paintShapeControls(QPainter &painter){
    painter.save();painter.setRenderHint(QPainter::Antialiasing);painter.setPen(QPen(QColor(QStringLiteral("#73a5ff")),1));painter.setBrush(Qt::NoBrush);
    if(shapeCreating_){const auto area=QRectF(start_,last_).normalized();auto shape=shapeSettings(tool,{std::max(1.,area.width()),std::max(1.,area.height())},color.name());painter.translate(pan_);painter.scale(zoom_,zoom_);painter.translate(area.topLeft());if(tool==QStringLiteral("line")&&(last_.x()-start_.x())*(last_.y()-start_.y())<0){painter.translate(0,area.height());painter.scale(1,-1);}painter.drawPath(shapePath(shape));}
    else if(transformControlsVisible()&&!maskTarget&&(tool==QStringLiteral("move")||shapeTool(tool))){const auto &snapshot=document_->snapshot();const auto *layer=snapshot.find(snapshot.activeId());if(layer&&hasCornerControls(snapshot,*layer)){const auto shape=cornerShape(*layer);const auto transform=layerTransform(layer->properties);painter.setBrush(Qt::white);for(const auto &corner:shapeCorners(shape)){const auto p=pan_+transform.map(cornerPoint(corner,shape,zoom_,transform))*zoom_;if(layer->type()!=QStringLiteral("raster")||radiusCorner_>=0||QLineF(p,mapFromGlobal(QCursor::pos())).length()<28)painter.drawEllipse(p,4,4);}}}
    painter.restore();
}
}
