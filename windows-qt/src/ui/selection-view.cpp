#include "canvas-view.h"
#include "domain/pixel-commands.h"
#include <QPainterPathStroker>
#include <QPainter>
#include <QLineF>
#include "render/canvas-blur.h"
#include <algorithm>
#include <QPointer>
#include "render/cancellation.h"
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
void CanvasView::computeSelection(std::function<Selection(const std::function<bool()> &)> work,bool commit){
    const auto serial=++selectionSerial_;if(selectionJob_&&scheduler)scheduler->cancel(selectionJob_);selectionJob_=0;
    if(!scheduler){auto result=work({});if(commit)setSelection(std::move(result));else selection=std::move(result);return;}
    auto result=std::make_shared<Selection>();QPointer<CanvasView> owner(this);const auto revision=document_->revision();
    selectionJob_=scheduler->submit(document_->id(),QStringLiteral("更新选区"),64LL*1024*1024,[work=std::move(work),result](const Scheduler::Cancellation &cancel)->QVariant{*result=work([cancel]{return cancel->load();});return true;},[owner,result,serial,revision,commit](const Scheduler::Result &outcome){
        if(!owner||owner->selectionSerial_!=serial)return;owner->selectionJob_=0;
        if(outcome.cancelled||owner->document_->revision()!=revision){owner->selectionCommitPending_=false;return;}
        if(!outcome.error.isEmpty()){owner->selectionCommitPending_=false;if(owner->error)owner->error(outcome.error);return;}
        const bool finish=owner->selectionCommitPending_;owner->selectionCommitPending_=false;
        if(commit)owner->setSelection(*result);else{owner->selection=*result;if(finish)owner->finishPixelSelection();else owner->update();}
    },Scheduler::Priority::Interactive);
}
bool CanvasView::manualSelectionTool()const{return QStringList{s("ellipseSelect"),s("lasso"),s("polygonLasso"),s("selectionBrush")}.contains(tool);}
bool CanvasView::selectionPress(QPointF point,Qt::KeyboardModifiers modifiers){
    if(!manualSelectionTool())return false;
    if(!polygonSelecting_){selectionBaseline_=selection;selectionVertices_.clear();selectionPaint_=QPainterPath();selectionGestureMode_=modifiers.testFlag(Qt::AltModifier)&&modifiers.testFlag(Qt::ShiftModifier)?s("intersect"):modifiers.testFlag(Qt::AltModifier)?s("subtract"):modifiers.testFlag(Qt::ShiftModifier)?s("add"):selectionMode;}
    if(tool==s("polygonLasso")){if(polygonSelecting_&&selectionVertices_.size()>2&&QLineF(selectionVertices_.first(),point).length()*zoom_<8){finishManualSelection();return true;}polygonSelecting_=true;}
    if(quickMask)selectionGestureMode_=qGray(color.rgb())<128?s("subtract"):s("add");
    selectionVertices_.append(point);selectionPaint_.moveTo(point);dragging_=true;updateManualSelection(point);return true;
}
void CanvasView::updateManualSelection(QPointF point){
    QPainterPath path;
    if(tool==s("ellipseSelect"))path.addEllipse(QRectF(selectionVertices_.first(),selectionRatio>0?QPointF(point.x(),selectionVertices_.first().y()+(point.y()<selectionVertices_.first().y()?-1:1)*std::abs(point.x()-selectionVertices_.first().x())/selectionRatio):point).normalized());
    else if(tool==s("selectionBrush")){selectionPaint_.lineTo(point);QPainterPathStroker stroke;stroke.setWidth(selectionDiameter);stroke.setCapStyle(Qt::RoundCap);stroke.setJoinStyle(Qt::RoundJoin);path=stroke.createStroke(selectionPaint_);path.addEllipse(point,selectionDiameter/2.,selectionDiameter/2.);}
    else{if(!polygonSelecting_)selectionVertices_.append(point);auto points=selectionVertices_;if(polygonSelecting_)points.append(point);path.addPolygon(points);path.closeSubpath();}
    auto drawn=Selection::fromPath(path);
    const auto baseline=selectionBaseline_;const auto mode=selectionGestureMode_;const auto size=document_->snapshot().size();
    if(!baseline.sampled()&&!(tool==s("selectionBrush")&&(selectionHardness<1||selectionOpacity<1))){selection=baseline.combined(drawn,mode,size,std::make_shared<PagePool>());update();return;}
    computeSelection([drawn,baseline,mode,size,tool=tool,selectionHardness=selectionHardness,selectionDiameter=selectionDiameter,selectionOpacity=selectionOpacity](const std::function<bool()> &cancelled)mutable{const RenderCancellationScope scope(cancelled);
    if(tool==s("selectionBrush")&&(selectionHardness<1||selectionOpacity<1)){const double sigma=(1-selectionHardness)*selectionDiameter/6;const int halo=canvasBlurRadius(sigma);const auto bounds=drawn.bounds().adjusted(-halo,-halo,halo,halo).intersected(QRect({},size));if(!bounds.isEmpty()){TiledImage pixels(bounds.width(),bounds.height(),std::make_shared<PagePool>());for(int y=0;y<bounds.height();y+=256)for(int x=0;x<bounds.width();x+=256){checkRenderCancellation();const auto tile=QRect(x,y,256,256).intersected(QRect({},bounds.size()));const auto world=tile.translated(bounds.topLeft());auto image=drawn.region(world.adjusted(-halo,-halo,halo,halo));if(sigma>0)image=canvasBlur(image,sigma);image=image.copy(halo,halo,tile.width(),tile.height()).convertToFormat(QImage::Format_RGBA8888);for(int yy=0;yy<image.height();++yy){auto *row=image.scanLine(yy);for(int xx=0;xx<image.width();++xx)row[xx*4+3]=uchar(row[xx*4+3]*selectionOpacity);}pixels.replaceRegion(tile.topLeft(),image);}drawn=Selection::fromAlpha(std::move(pixels),bounds.topLeft());}}
    return baseline.combined(drawn,mode,size,std::make_shared<PagePool>());
    },false);
}
void CanvasView::finishManualSelection(){if(polygonSelecting_){if(selectionVertices_.size()<3){selection=selectionBaseline_;}else{QPainterPath path;path.addPolygon(selectionVertices_);path.closeSubpath();selection=selectionBaseline_.combined(Selection::fromPath(path),selectionGestureMode_,document_->snapshot().size(),std::make_shared<PagePool>());}}polygonSelecting_=false;dragging_=false;selectionVertices_.clear();selectionPaint_=QPainterPath();finishPixelSelection();}
void CanvasView::finishPixelSelection(){if(selectionJob_){selectionCommitPending_=true;return;}if(selectionFeather>0&&!quickMask){selectionCommitPending_=true;modifySelection(s("feather"),selectionFeather,true);return;}auto next=selection;selection=selectionBaseline_;setSelection(std::move(next));}
void CanvasView::toggleQuickMask(){if(quickMask){quickMask=false;changeTool(quickMaskTool.isEmpty()?s("select"):quickMaskTool);}else{finishText(true);cancelGesture();quickMaskTool=tool;aiRegionOverlay=false;if(selection.isEmpty())setSelection(Selection(QRect({},document_->snapshot().size())));changeTool(s("selectionBrush"));quickMask=true;}notify();}
void CanvasView::setAiRegionPaintMode(bool enabled){
    if(enabled){
        if(aiRegionOverlay){if(tool!=s("selectionBrush"))changeTool(s("selectionBrush"));return;}
        finishText(true);cancelGesture();
        aiRegionPrevTool_=tool;
        aiRegionPrevSelectionMode_=selectionMode;
        quickMask=false;
        selectionMode=s("add");
        changeTool(s("selectionBrush"));
        aiRegionOverlay=true;
        notify();
    }else{
        if(!aiRegionOverlay)return;
        aiRegionOverlay=false;
        if(!aiRegionPrevSelectionMode_.isEmpty())selectionMode=aiRegionPrevSelectionMode_;
        const QString prev=aiRegionPrevTool_;
        aiRegionPrevTool_.clear();aiRegionPrevSelectionMode_.clear();
        if(tool==s("selectionBrush")&&!prev.isEmpty()&&prev!=s("selectionBrush"))changeTool(prev);
        else notify();
    }
}
void CanvasView::modifySelection(const QString &operation,int radius,bool record){
    const auto input=selection;cancelGesture();const auto size=document_->snapshot().size();
    computeSelection([selection=input,size,operation,radius](const std::function<bool()> &cancelled){
        return modifySelectionMask(selection,size,operation,radius,std::make_shared<PagePool>(),cancelled);
    },record);
}
void CanvasView::loadLayerSelection(const QString &layerId,bool fromMask,const QString &mode){
    const auto snapshot=document_->snapshot();const auto baseline=selection;cancelGesture();
    computeSelection([snapshot,baseline,layerId,fromMask,mode](const std::function<bool()> &cancelled){
        auto pool=std::make_shared<PagePool>();
        const auto loaded=selectionFromLayer(snapshot,layerId,fromMask,pool,cancelled);
        return baseline.combined(loaded,mode,snapshot.size(),pool);
    },true);
}
void CanvasView::selectColorRange(const ColorRangeOptions &options){
    const auto snapshot=document_->snapshot();cancelGesture();
    computeSelection([snapshot,options](const std::function<bool()> &cancelled){
        return colorRangeSelection(snapshot,options,std::make_shared<PagePool>(),cancelled);
    },true);
}
}
