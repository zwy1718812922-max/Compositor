#include "canvas-view.h"
#include "raster/deformation.h"
#include "render/compositor.h"
#include "domain/layer-commands.h"
#include <QProgressDialog>
#include <QPointer>
#include <QScopeGuard>
#include <QApplication>
#include <QPainter>
#include <QLineF>
#include <cmath>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
void CanvasView::beginSelectionTransform(){if(selection.isEmpty())return;beginTransformSession();if(!transformSession_){document_->begin(QStringLiteral("变换选区"));transformSession_=true;}transformSelectionOnly_=true;transformSelectionBaseline_=selection;setTransformMode(s("distort"));}
void CanvasView::setTransformMode(const QString &mode){
    if(finalizingDeformation_)return;
    QPointer<CanvasView> self(this);
    try{
        if(!transformSession_)beginTransformSession();if(!transformSession_)return;
        if(!deformationControls_.isEmpty()){previewDeformation(true);if(!self)return;}
        deformationControls_.clear();deformationSource_.reset();deformationFrame_.reset();transformMode=mode;
        if(!transformSelectionOnly_&&mode!=s("distort")&&mode!=s("perspective")&&mode!=s("warp")){notify();return;}
        auto frame=transformSelectionOnly_?std::optional<TransformFrame>(TransformFrame{QTransform::fromTranslate(selection.bounds().x(),selection.bounds().y()),QSizeF(selection.bounds().size()),{}}):transformFrame(document_->snapshot(),maskTarget);
        if(!frame)return;
        if(!transformSelectionOnly_)for(const auto &item:frame->items){const auto *layer=document_->snapshot().find(item.owner);if(!layer||layerLocked(document_->snapshot(),*layer)||(!item.mask&&(layer->type()!=s("raster")||layer->properties.contains(s("smartObject")))))throw std::runtime_error("Perspective and mesh deformation require a pixel layer or mask. Text and shapes remain editable with affine transforms.");}
        deformationFrame_=frame;deformationSource_=document_->snapshot();if(transformSelectionOnly_)transformSelectionBaseline_=selection;
        if(mode==s("warp")){for(int y=0;y<3;++y)for(int x=0;x<3;++x)deformationControls_<<frame->transform.map(QPointF(x*frame->size.width()/2,y*frame->size.height()/2));}
        else for(QPointF p:{QPointF(0,0),QPointF(frame->size.width(),0),QPointF(frame->size.width(),frame->size.height()),QPointF(0,frame->size.height())})deformationControls_<<frame->transform.map(p);
        notify();
    }catch(const std::exception &e){if(!self)return;transformMode=s("free");if(error)error(QString::fromUtf8(e.what()));notify();}
}
bool CanvasView::deformationPress(QPointF screen){
    if(!transformSession_)return false;
    if(transformMode!=s("warp")&&transformPivot_&&QLineF(pan_+*transformPivot_*zoom_,screen).length()<7){pivotDragging_=dragging_=true;return true;}
    for(int i=0;i<deformationControls_.size();++i)if(QLineF(pan_+deformationControls_[i]*zoom_,screen).length()<9){deformationHandle_=i;deformationDragControls_=deformationControls_;deformationDragging_=dragging_=true;return true;}
    return false;
}
void CanvasView::deformationMove(QPointF point){
    if(pivotDragging_){transformPivot_=point;update();return;}if(!deformationDragging_||!deformationFrame_)return;
    auto controls=deformationDragControls_;const auto delta=point-start_;controls[deformationHandle_]+=delta;
    if(transformSelectionOnly_&&QStringList{s("free"),s("scale"),s("rotate"),s("skew")}.contains(transformMode)){const auto &frame=*deformationFrame_;const auto inverse=frame.transform.inverted();const auto original=deformationDragControls_;const auto anchor=original[(deformationHandle_+2)%4];QTransform matrix;if(transformMode==s("rotate")){const auto pivot=transformPivot_.value_or(original.boundingRect().center());const double a=std::atan2(point.y()-pivot.y(),point.x()-pivot.x())-std::atan2(start_.y()-pivot.y(),start_.x()-pivot.x());matrix.translate(pivot.x(),pivot.y());matrix.rotate(a*180/3.141592653589793);matrix.translate(-pivot.x(),-pivot.y());}else{const auto from=inverse.map(original[deformationHandle_])-inverse.map(anchor),to=from+inverse.map(point)-inverse.map(start_);QTransform local;if(transformMode==s("skew"))local.shear((to.x()-from.x())/std::max(1.,frame.size.height()),0);else local.scale(std::abs(from.x())>.001?std::max(.01,to.x()/from.x()):1,std::abs(from.y())>.001?std::max(.01,to.y()/from.y()):1);const QTransform basis(frame.transform.m11(),frame.transform.m12(),frame.transform.m21(),frame.transform.m22(),0,0);matrix=QTransform::fromTranslate(-anchor.x(),-anchor.y())*basis.inverted()*local*basis*QTransform::fromTranslate(anchor.x(),anchor.y());}for(int i=0;i<controls.size();++i)controls[i]=matrix.map(original[i]);}
    if(transformMode==s("perspective")){const int opposite=deformationHandle_^1;const auto inv=deformationFrame_->transform.inverted();const auto local=inv.map(point)-inv.map(start_);auto other=inv.map(controls[opposite]);other.rx()-=local.x();other.ry()+=local.y();controls[opposite]=deformationFrame_->transform.map(other);}
    const auto previous=deformationControls_;deformationControls_=controls;try{previewDeformation();}catch(const std::exception &e){deformationControls_=previous;if(error)error(QString::fromUtf8(e.what()));}update();
}
void CanvasView::previewDeformation(bool final){
    if(!deformationSource_||!deformationFrame_||deformationControls_.isEmpty())return;
    QPointer<CanvasView> self(this);
    if(final){if(finalizingDeformation_)throw std::runtime_error("Deformation already in progress");finalizingDeformation_=true;}
    const auto resetFinal=qScopeGuard([self,final]{if(final&&self)self->finalizingDeformation_=false;});
    const auto frame=*deformationFrame_;const auto controls=deformationControls_;const bool grid=transformMode==s("warp");
    QPointer<QProgressDialog> progress;if(final){progress=new QProgressDialog(QStringLiteral("正在应用变形…"),QStringLiteral("取消"),0,0,this);progress->setWindowModality(Qt::ApplicationModal);progress->setMinimumDuration(300);}
    const auto deleteProgress=qScopeGuard([progress]{delete progress.data();});
    const auto cancelled=[self,progress]{if(!progress)return !self;QApplication::processEvents(QEventLoop::AllEvents,5);return !self||!progress||progress->wasCanceled();};
    const auto deform=[&](const TiledImage &pixels,const QTransform &matrix){return deformPixels(pixels,matrix,frame.transform,frame.size,controls,grid,final?0:640,cancelled);};
    if(transformSelectionOnly_){
        if(!final){ // Selection previews use a full-resolution vector boundary; final alpha is resampled once.
            QPainterPath path;if(grid){for(int edge=0;edge<4;++edge)for(int i=0;i<=32;++i){const double v=i/32.;const auto p=deformationPoint(controls,edge==0?v:edge==1?1:edge==2?1-v:0,edge==0?0:edge==1?v:edge==2?1:1-v,true);if(path.isEmpty())path.moveTo(p);else path.lineTo(p);}}else path.addPolygon(controls);path.closeSubpath();selection=Selection::fromPath(path);
        }else{const auto bounds=transformSelectionBaseline_.bounds();const auto &snap=document_->snapshot();auto pool=!snap.layers.empty()&&!snap.layers.front().pixels.isNull()?snap.layers.front().pixels.pool():std::make_shared<PagePool>();TiledImage pixels(bounds.width(),bounds.height(),pool);for(int y=0;y<bounds.height();y+=512)for(int x=0;x<bounds.width();x+=512){const auto tile=QRect(x,y,512,512).intersected(QRect({},bounds.size()));pixels.replaceRegion(tile.topLeft(),transformSelectionBaseline_.region(tile.translated(bounds.topLeft())));}auto result=deform(pixels,QTransform::fromTranslate(bounds.x(),bounds.y()));if(!self)return;selection=Selection::fromAlpha(std::move(result.pixels),QPoint(qRound(result.transform.dx()),qRound(result.transform.dy())));}if(self)update();return;
    }
    auto sourceSnapshot=*deformationSource_;auto candidate=sourceSnapshot;
    for(const auto &item:frame.items){const auto *original=sourceSnapshot.find(item.owner);auto *layer=candidate.find(item.owner);if(!original||!layer)continue;const auto replace=[&](bool mask){auto properties=mask?original->properties.value(s("mask")).toObject():original->properties;auto result=deform(mask?original->mask:original->pixels,layerTransform(properties));const auto geometry=decomposeTransform(result.transform);for(auto it=geometry.begin();it!=geometry.end();++it)properties[it.key()]=it.value();if(mask){layer->mask=std::move(result.pixels);layer->properties[s("mask")]=properties;}else{layer->pixels=std::move(result.pixels);layer->properties=properties;}};replace(item.mask);if(!item.mask&&!original->mask.isNull()&&original->properties.value(s("mask")).toObject().value(s("linked")).toBool())replace(true);}
    if(!self||!deformationSource_)return;
    document_->preview([&](Snapshot &state){state=std::move(candidate);});notify();
}
void CanvasView::finishTransformSession(){
    if(!transformSession_||finalizingDeformation_)return;QPointer<CanvasView> self(this);try{previewDeformation(true);if(!self)return;if(transformSelectionOnly_){auto next=selection;document_->cancel();setSelection(std::move(next));}else document_->commit();transformSession_=false;transformSelectionOnly_=false;deformationControls_.clear();deformationSource_.reset();deformationFrame_.reset();transformGesture_.reset();transformBaseline_.reset();transformMode=s("free");dragging_=deformationDragging_=pivotDragging_=false;notify();}catch(const std::exception &e){if(!self)return;if(error)error(QString::fromUtf8(e.what()));}
}
void CanvasView::paintDeformation(QPainter &painter){
    if(!transformSession_)return;painter.save();painter.setRenderHint(QPainter::Antialiasing);painter.setPen(QPen(QColor(s("#73a5ff")),1));painter.setBrush(Qt::white);
    if(!deformationControls_.isEmpty()){const bool grid=transformMode==s("warp");if(grid){for(int axis=0;axis<2;++axis)for(int line=0;line<3;++line){QPainterPath path;for(int i=0;i<=40;++i){const auto p=pan_+deformationPoint(deformationControls_,axis?line/2.:i/40.,axis?i/40.:line/2.,true)*zoom_;if(!i)path.moveTo(p);else path.lineTo(p);}painter.drawPath(path);}}else{auto polygon=deformationControls_;for(auto &p:polygon)p=pan_+p*zoom_;painter.drawPolygon(polygon);}for(const auto &p:deformationControls_)painter.drawRect(QRectF(pan_+p*zoom_-QPointF(4,4),QSizeF(8,8)));}
    if(transformMode!=s("warp")&&transformPivot_){const auto p=pan_+*transformPivot_*zoom_;painter.drawEllipse(p,4,4);painter.drawLine(p-QPointF(7,0),p+QPointF(7,0));painter.drawLine(p-QPointF(0,7),p+QPointF(0,7));}painter.restore();
}
void CanvasView::applyTransformValues(double x,double y,double width,double height,double angle){
    if(!transformSession_)beginTransformSession();if(!transformSession_)return;if(!deformationControls_.isEmpty()){const auto center=transformPivot_.value_or(deformationControls_.boundingRect().center());QTransform matrix;matrix.translate(x,y);matrix.translate(center.x(),center.y());matrix.rotate(angle);matrix.scale(width/100,height/100);matrix.translate(-center.x(),-center.y());for(auto &point:deformationControls_)point=matrix.map(point);previewDeformation();notify();return;}
    const auto frame=transformFrame(document_->snapshot(),maskTarget);if(!frame)return;const auto pivot=transformPivot_.value_or(frame->transform.map(QPointF(frame->size.width()/2,frame->size.height()/2)));QTransform change;change.translate(x,y);change.translate(pivot.x(),pivot.y());change.rotate(angle);change.scale(width/100,height/100);change.translate(-pivot.x(),-pivot.y());document_->preview([&](Snapshot &state){for(const auto &item:frame->items){auto *layer=state.find(item.owner);if(item.mask){auto p=layer->properties.value(s("mask")).toObject();auto values=decomposeTransform(layerTransform(p)*change);for(auto it=values.begin();it!=values.end();++it)p[it.key()]=it.value();layer->properties[s("mask")]=p;}else transformLayerProperties(*layer,decomposeTransform(layerTransform(layer->properties)*change));}});notify();
}
}
