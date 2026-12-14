#include "canvas-view.h"
#include "render/compositor.h"
#include "domain/layer-commands.h"
#include <QLineF>
#include <QPainter>
#include <cmath>
#include <QPointer>
#include <QCache>
#include <cstring>
#include "render/cancellation.h"
#include "raster/spot-heal.h"
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
// One immutable sampling source per stroke. Cache source-resolution tiles rather
// than copying and converting the entire search neighborhood for every dab.
class RetouchSampler {
    Snapshot source_;
    TiledImage preparedPixels_;
    QCache<quint64,QImage> tiles_{32}; // 32 MiB of 512 x 512 premultiplied pixels.
    const QImage &tile(int x,int y){
        checkRenderCancellation();
        // A restricted sampling scope may differ from the displayed composite.
        // Recompose it through the warmed exact native surfaces, instead of
        // rebuilding every layer effect through the uncached export path.
        if(preparedPixels_.isNull()&&hasLayerEffects(source_)&&source_.properties.value(s("colorMode")).toString(s("RGB"))==s("RGB"))preparedPixels_=renderPresentationSource(source_,std::make_shared<PagePool>());
        const quint64 key=(quint64(quint32(x))<<32)|quint32(y);if(auto *cached=tiles_.object(key))return *cached;
        const QRect area(x*512,y*512,512,512);auto *image=new QImage(!preparedPixels_.isNull()?preparedPixels_.region(area).convertToFormat(QImage::Format_ARGB32_Premultiplied):hasLayerEffects(source_)?renderRetouchRegion(source_,area):compositor::render(source_,area,1,false));tiles_.insert(key,image);++renderedTiles;return *image;
    }
public:
    SpotHealStroke spotStroke;
    std::optional<TiledImage> spotOriginal;
    QImage legacyRender(QRect bounds){return hasLayerEffects(source_)?renderRetouchRegion(source_,bounds):compositor::render(source_,bounds,1,false);}
    int renderedTiles=0;
    explicit RetouchSampler(Snapshot source,TiledImage prepared={}):source_(std::move(source)),preparedPixels_(std::move(prepared)){}

    QImage region(QRect bounds){
        QImage output(bounds.size(),QImage::Format_ARGB32_Premultiplied);if(output.isNull())return output;
        const int left=int(std::floor(bounds.left()/512.)),top=int(std::floor(bounds.top()/512.)),right=int(std::floor(bounds.right()/512.)),bottom=int(std::floor(bounds.bottom()/512.));
        for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x){const auto &image=tile(x,y);const auto area=bounds.intersected(QRect(x*512,y*512,512,512));for(int row=area.top();row<=area.bottom();++row)std::memcpy(output.scanLine(row-bounds.y())+(area.x()-bounds.x())*4,image.constScanLine(row-y*512)+(area.x()-x*512)*4,size_t(area.width())*4);}
        return output;
    }
};
static Snapshot retouchSourceSnapshot(Snapshot snapshot,const QString &scope){
    if(scope!=s("current")&&scope!=s("below"))return snapshot;
    const auto *active=snapshot.find(snapshot.activeId());if(!active)return snapshot;
    QSet<QString> ancestors;auto parent=active->properties.value(s("parentId")).toString();
    while(!parent.isEmpty()){ancestors.insert(parent);const auto *group=snapshot.find(parent);if(!group)break;parent=group->properties.value(s("parentId")).toString();}
    bool above=false;for(auto &layer:snapshot.layers){
        const bool selected=layer.id()==snapshot.activeId();
        if(!ancestors.contains(layer.id())&&(scope==s("current")?!selected:above))layer.properties[s("visible")]=false;
        if(selected)above=true;
    }
    return snapshot;
}
static Snapshot retouchDabs(Snapshot candidate,RetouchSampler &sampler,const Selection &selection,const QString &tool,const QString &retouchLayer_,QPointF from,QPointF point,double diameter,double hardness,double opacity,double flow,double previousPressure,double currentPressure,std::optional<QPointF> retouchOffset_){
    QImage sampleCache;QRect sampleBounds;
    const auto sampleRetouch=[&](QRect bounds){if(sampleCache.isNull()||!sampleBounds.contains(bounds)){sampleBounds=bounds.adjusted(-64,-64,64,64);sampleCache=sampler.legacyRender(sampleBounds);}return sampleCache.copy(bounds.translated(-sampleBounds.topLeft()));};
    const double spacing=std::max(1.,diameter*std::min(previousPressure,currentPressure)*.2);const int count=std::max(1,int(std::ceil(QLineF(from,point).length()/spacing)));
    for(int step=1;step<=count;++step){checkRenderCancellation();const double size=std::clamp(diameter*(previousPressure+(currentPressure-previousPressure)*step/count),1.,1000.),r=size/2;const QPointF center=from+(point-from)*(double(step)/count);const QRect bounds=QRectF(center-QPointF(r+2,r+2),QSizeF(size+4,size+4)).toAlignedRect();QPointF offset=retouchOffset_.value_or(QPointF());
        const QRect sourceBounds=bounds.translated(offset.toPoint());auto patch=sampleRetouch(sourceBounds).convertToFormat(QImage::Format_ARGB32_Premultiplied);if(patch.isNull())continue;
        if(tool!=s("clone")){const auto destination=sampleRetouch(bounds);double dr=0,dg=0,db=0,rx=0,ry=0,gx=0,gy=0,bx=0,by=0,xxSum=0,yySum=0;int n=0;for(int y=0;y<patch.height();++y)for(int x=0;x<patch.width();++x){const double dist=QLineF(QPointF(bounds.topLeft()+QPoint(x,y)),center).length();if(dist<r*.75||dist>r)continue;auto a=patch.pixelColor(x,y),b=destination.pixelColor(x,y);if(a.alpha()<128||b.alpha()<128)continue;dr+=b.red()-a.red();dg+=b.green()-a.green();db+=b.blue()-a.blue();const double dx=(bounds.x()+x-center.x())/r,dy=(bounds.y()+y-center.y())/r;rx+=dx*(b.red()-a.red());ry+=dy*(b.red()-a.red());gx+=dx*(b.green()-a.green());gy+=dy*(b.green()-a.green());bx+=dx*(b.blue()-a.blue());by+=dy*(b.blue()-a.blue());xxSum+=dx*dx;yySum+=dy*dy;++n;}if(n)for(int y=0;y<patch.height();++y)for(int x=0;x<patch.width();++x){auto c=patch.pixelColor(x,y);const double dx=(bounds.x()+x-center.x())/r,dy=(bounds.y()+y-center.y())/r;c.setRed(std::clamp(qRound(c.red()+dr/n+dx*rx/std::max(1.,xxSum)+dy*ry/std::max(1.,yySum)),0,255));c.setGreen(std::clamp(qRound(c.green()+dg/n+dx*gx/std::max(1.,xxSum)+dy*gy/std::max(1.,yySum)),0,255));c.setBlue(std::clamp(qRound(c.blue()+db/n+dx*bx/std::max(1.,xxSum)+dy*by/std::max(1.,yySum)),0,255));patch.setPixelColor(x,y,c);}}
        const auto mask=selection.isEmpty()?QImage():selection.region(bounds);for(int y=0;y<patch.height();++y)for(int x=0;x<patch.width();++x){const double dist=QLineF(QPointF(bounds.topLeft()+QPoint(x,y)),center).length()/r;const double edge=tool==s("clone")?hardness:std::min(.75,hardness);double a=dist>=1?0:dist<=edge?1:(1-dist)/std::max(.001,1-edge);a*=opacity*flow;if(!mask.isNull())a*=mask.pixelColor(x,y).alphaF();auto c=patch.pixelColor(x,y);c.setAlphaF(c.alphaF()*std::clamp(a,0.,1.));patch.setPixelColor(x,y,c);}
        [&](Snapshot &state){auto *target=state.find(retouchLayer_);if(!target)return;const auto inverse=layerTransform(target->properties).inverted();const auto local=inverse.mapRect(QRectF(bounds)).toAlignedRect().intersected(QRect({},target->pixels.size()));if(local.isEmpty())return;auto pixels=target->pixels.region(local);QPainter painter(&pixels);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.translate(-local.x(),-local.y());painter.setTransform(inverse,true);painter.drawImage(bounds.topLeft(),patch);painter.end();target->pixels.replaceRegion(local.topLeft(),pixels);}(candidate);
    }
    return candidate;
}
static Snapshot spotHealBatch(Snapshot state,RetouchSampler &sampler,const Selection &selection,const QString &id,QPointF from,const QList<QPair<QPointF,double>> &points,double diameter,double hardness,double opacity,double flow,double previousPressure){
    auto *target=state.find(id);if(!target)return state;
    if(!sampler.spotOriginal)sampler.spotOriginal=target->pixels;
    const QRect canvas({},state.size());
    for(const auto &point:points){sampler.spotStroke.add(from,point.first,std::clamp(diameter*previousPressure,1.,1000.),std::clamp(diameter*point.second,1.,1000.),hardness,canvas);from=point.first;previousPressure=point.second;}
    auto result=sampler.spotStroke.render([&](QRect area){return sampler.region(area);},canvas);
    if(result.bounds.isEmpty())return state;
    auto &patch=result.pixels;const auto mask=selection.isEmpty()?QImage():selection.region(result.bounds).convertToFormat(QImage::Format_ARGB32);
    const double strength=std::clamp(opacity*flow,0.,1.);
    for(int y=0;y<patch.height();++y){checkRenderCancellation();auto *row=reinterpret_cast<QRgb *>(patch.scanLine(y));const auto *selected=mask.isNull()?nullptr:reinterpret_cast<const QRgb *>(mask.constScanLine(y));for(int x=0;x<patch.width();++x){const int factor=qRound(strength*(selected?qAlpha(selected[x]):255));const QRgb value=row[x];row[x]=qRgba(qRed(value)*factor/255,qGreen(value)*factor/255,qBlue(value)*factor/255,qAlpha(value)*factor/255);}}
    const auto inverse=layerTransform(target->properties).inverted();const auto local=inverse.mapRect(QRectF(result.bounds)).toAlignedRect().intersected(QRect({},target->pixels.size()));
    if(local.isEmpty())return state;
    auto pixels=target->pixels.region(local);QPainter painter(&pixels);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.translate(-local.x(),-local.y());
    // Restore only the affected shape from the transaction baseline, so updating
    // a patch does not accumulate opacity or erase rotated neighboring patches.
    QPainterPath clip;clip.addRect(QRectF(result.bounds));painter.setClipPath(inverse.map(clip));painter.setCompositionMode(QPainter::CompositionMode_Source);painter.drawImage(local.topLeft(),sampler.spotOriginal->region(local));
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);painter.setTransform(inverse,true);painter.drawImage(result.bounds.topLeft(),patch);painter.end();target->pixels.replaceRegion(local.topLeft(),pixels);
    return state;
}
bool CanvasView::retouchTool()const{return tool==s("clone")||tool==s("heal")||tool==s("spotHeal");}
bool CanvasView::retouchPress(QPointF point,Qt::KeyboardModifiers modifiers){
    if(!retouchTool())return false;
    if(retouchBaseline_&&retouchFinish_){retouchDeferredEvents_.append({0,point,brushInputPen_?brushPressure_:1.,modifiers});retouchDeferred_=true;dragging_=true;return true;}
    if(modifiers.testFlag(Qt::AltModifier)&&tool!=s("spotHeal")){retouchSource_=point;retouchOffset_.reset();update();return true;}
    if(tool!=s("spotHeal")&&!retouchSource_){if(error)error(QStringLiteral("请按住 Alt 单击设置取样点"));return true;}
    const auto *active=document_->snapshot().find(document_->snapshot().activeId());
    if(!active||layerLocked(document_->snapshot(),*active)||maskTarget){if(error)error(QStringLiteral("请选择未锁定的图层进行修复"));return true;}
    if(!retouchNewLayer&&active->properties.contains(s("smartObject"))){if(error)error(QStringLiteral("请启用新建修复图层，或先栅格化智能对象。"));return true;}
    cancelRetouch();retouchBaseline_=retouchSourceSnapshot(document_->snapshot(),retouchScope);TiledImage prepared;
    if(tool==s("spotHeal")&&hasLayerEffects(*retouchBaseline_)&&retouchBaseline_->properties.value(s("colorMode")).toString(s("RGB"))==s("RGB")&&effectsSnapshot_&&effectsCache_.size()==retouchBaseline_->size()&&effectsRegion_==QRect({},retouchBaseline_->size())&&presentationIdentity(*effectsSnapshot_)==presentationIdentity(*retouchBaseline_))prepared=effectsCache_;
    setProperty("retouchReusedSource",!prepared.isNull());setProperty("retouchPeakQueue",0);setProperty("retouchPeakWorkMs",0.);setProperty("retouchPeakQueueMs",0.);setProperty("retouchPublished",0);retouchSampler_=std::make_shared<RetouchSampler>(*retouchBaseline_,std::move(prepared));setProperty("retouchSourceTiles",0);retouchSampleCache_=QImage();retouchPreview_=QImage();
    document_->begin(tool==s("clone")?QStringLiteral("仿制图章"):QStringLiteral("修复"));
    if(retouchNewLayer&&(active->id()!=retouchLayer_||active->type()!=s("raster"))){const auto id=active->id();const auto parent=active->properties.value(s("parentId"));document_->preview([&](Snapshot &state){auto pool=!state.layers.empty()&&!state.layers.front().pixels.isNull()?state.layers.front().pixels.pool():std::make_shared<PagePool>();Layer layer{baseLayer(s("raster"),QStringLiteral("修复图层")),TiledImage(state.size().width(),state.size().height(),pool),{}};if(!parent.isUndefined())layer.properties[s("parentId")]=parent;retouchLayer_=layer.id();auto it=std::find_if(state.layers.begin(),state.layers.end(),[&](const Layer &v){return v.id()==id;});state.layers.insert(it+1,std::move(layer));state.properties[s("activeId")]=retouchLayer_;state.selectedLayers={retouchLayer_};});}
    else{if(active->type()!=s("raster")){document_->cancel();retouchBaseline_.reset();retouchSampler_.reset();if(error)error(QStringLiteral("请启用新建修复图层，或选择像素图层"));return true;}retouchLayer_=active->id();}
    if(tool!=s("spotHeal")&&(!retouchAligned||!retouchOffset_))retouchOffset_=*retouchSource_-point;
    retouchLast_=point;setProperty("retouchFirst",true);setProperty("retouchPressure",brushInputPen_?brushPressure_:1.);dragging_=true;retouchTo(point);return true;
}
QImage CanvasView::sampleRetouch(QRect bounds){if(!retouchBaseline_)return {};if(retouchSampleCache_.isNull()||!retouchSampleBounds_.contains(bounds)){retouchSampleBounds_=bounds.adjusted(-64,-64,64,64);retouchSampleCache_=compositor::render(*retouchBaseline_,retouchSampleBounds_,1,false);}return retouchSampleCache_.copy(bounds.translated(-retouchSampleBounds_.topLeft()));}
void CanvasView::updateRetouchPreview(QPointF point){
    if(!retouchTool()||tool==s("spotHeal")||!retouchSource_||dragging_){retouchPreview_=QImage();return;}if(retouchPreviewClock_.isValid()&&retouchPreviewClock_.elapsed()<60)return;retouchPreviewClock_.restart();const auto state=retouchSourceSnapshot(document_->snapshot(),retouchScope);const auto source=retouchAligned&&retouchOffset_?point+*retouchOffset_:*retouchSource_;const double size=std::clamp(diameter,1.,1000.);const QRect area=QRectF(source-QPointF(size/2,size/2),QSizeF(size,size)).toAlignedRect();const double scale=std::min(1.,256./size);if(!scheduler){retouchPreview_=compositor::render(state,area,scale,false);return;}
    const auto serial=++retouchHoverSerial_;if(retouchHoverJob_)scheduler->cancel(retouchHoverJob_);auto result=std::make_shared<QImage>();QPointer<CanvasView> owner(this);const auto visual=document_->visualRevision();
    try{retouchHoverJob_=scheduler->submit(document_->id(),QStringLiteral("修复取样预览"),64LL*1024*1024,[state,area,scale,result](const Scheduler::Cancellation &cancel)->QVariant{const RenderCancellationScope scope([cancel]{return cancel->load();});*result=hasLayerEffects(state)?renderRetouchRegion(state,area).scaled(std::max(1,qRound(area.width()*scale)),std::max(1,qRound(area.height()*scale)),Qt::IgnoreAspectRatio,Qt::SmoothTransformation):compositor::render(state,area,scale,false);return true;},[owner,result,serial,visual](const Scheduler::Result &outcome){if(!owner||owner->retouchHoverSerial_!=serial)return;owner->retouchHoverJob_=0;if(!outcome.cancelled&&outcome.error.isEmpty()&&owner->document_->visualRevision()==visual&&!owner->dragging_&&owner->retouchTool()){owner->retouchPreview_=*result;owner->update();}},Scheduler::Priority::Background);}catch(const std::exception &){retouchHoverJob_=0;}
}
void CanvasView::cancelRetouch(){deferredRetouchTool_.clear();++retouchSerial_;++retouchHoverSerial_;if(scheduler){if(retouchJob_)scheduler->cancel(retouchJob_);if(retouchHoverJob_)scheduler->cancel(retouchHoverJob_);}retouchJob_=retouchHoverJob_=0;retouchQueue_.clear();retouchDeferredEvents_.clear();retouchDeferred_=false;retouchFinish_=false;retouchBaseline_.reset();retouchSampler_.reset();}
void CanvasView::retouchTo(QPointF point){
    if(!retouchBaseline_)return;update();const double pressure=brushInputPen_?brushPressure_:1.;
    if(retouchDeferred_){retouchDeferredEvents_.append({1,point,pressure,{}});return;}
    if(!retouchQueue_.isEmpty()&&retouchQueue_.last()==qMakePair(point,pressure))return;
    retouchQueue_.append({point,pressure});setProperty("retouchPeakQueue",std::max(property("retouchPeakQueue").toInt(),int(retouchQueue_.size())));pumpRetouch();
}
void CanvasView::finishRetouch(){dragging_=false;if(retouchDeferred_){retouchDeferredEvents_.append({2,{},0,{}});return;}retouchFinish_=true;pumpRetouch();}
void CanvasView::pumpRetouch(){
    if(retouchJob_||!retouchBaseline_)return;
    if(retouchQueue_.isEmpty()){if(retouchFinish_){document_->commit();retouchBaseline_.reset();retouchSampler_.reset();retouchFinish_=false;notify();
        const auto events=std::exchange(retouchDeferredEvents_,{});retouchDeferred_=false;
        const auto pen=brushInputPen_;const auto pressure=brushPressure_;
        for(const auto &event:events){brushInputPen_=true;brushPressure_=event.pressure;if(event.type==0)retouchPress(event.point,event.modifiers);else if(event.type==1)retouchTo(event.point);else finishRetouch();}
        brushInputPen_=pen;brushPressure_=pressure;
        if(!retouchBaseline_&&!deferredRetouchTool_.isEmpty()){
            const auto next=std::exchange(deferredRetouchTool_,QString());
            changeTool(next);
        }
    }return;}
    QList<QPair<QPointF,double>> points;const int budgetMs=retouchFinish_?32:8;const int count=tool==s("spotHeal")?int(retouchQueue_.size()):scheduler?std::min(retouchFinish_?64:16,int(retouchQueue_.size())):1;for(int i=0;i<count;++i)points.append(retouchQueue_.takeFirst());
    const auto serial=retouchSerial_,transaction=document_->transactionSerial(),revision=document_->revision();
    struct Batch {Snapshot state;int consumed=0;QPointF last;double pressure=1,queuedMs=0,workMs=0;};auto result=std::make_shared<Batch>();QElapsedTimer queued;queued.start();
    const auto work=[candidate=document_->snapshot(),sampler=retouchSampler_,selected=selection,tool=tool,id=retouchLayer_,from=retouchLast_,points,diameter=diameter,hardness=hardness,opacity=opacity,flow=brushProfile.flow,previous=property("retouchPressure").toDouble(),offset=retouchOffset_,result,budgetMs]()mutable{
        QElapsedTimer clock;clock.start();if(tool==s("spotHeal")){candidate=spotHealBatch(std::move(candidate),*sampler,selected,id,from,points,diameter,hardness,opacity,flow,previous);result->consumed=int(points.size());from=points.last().first;previous=points.last().second;}else for(const auto &point:points){checkRenderCancellation();candidate=retouchDabs(std::move(candidate),*sampler,selected,tool,id,from,point.first,diameter,hardness,opacity,flow,previous,point.second,offset);from=point.first;previous=point.second;++result->consumed;if(clock.elapsed()>=budgetMs)break;}
        result->state=std::move(candidate);result->last=from;result->pressure=previous;result->workMs=clock.nsecsElapsed()/1e6;
    };
    const auto publish=[this,points,result]{
        for(int i=int(points.size())-1;i>=result->consumed;--i)retouchQueue_.prepend(points[i]);
        setProperty("retouchLastQueueMs",result->queuedMs);setProperty("retouchLastWorkMs",result->workMs);setProperty("retouchPeakQueueMs",std::max(property("retouchPeakQueueMs").toDouble(),result->queuedMs));setProperty("retouchPeakWorkMs",std::max(property("retouchPeakWorkMs").toDouble(),result->workMs));setProperty("retouchPublished",property("retouchPublished").toInt()+1);
        document_->preview([&](Snapshot &state){state=std::move(result->state);});retouchLast_=result->last;setProperty("retouchPressure",result->pressure);setProperty("retouchSourceTiles",retouchSampler_->renderedTiles);notify();
    };
    if(!scheduler){auto run=work;run();publish();pumpRetouch();return;}
    QPointer<CanvasView> owner(this);
    try{retouchJob_=scheduler->submit(document_->id(),QStringLiteral("修复笔迹"),128LL*1024*1024,[work=work,result,queued](const Scheduler::Cancellation &cancel)mutable->QVariant{result->queuedMs=queued.nsecsElapsed()/1e6;const RenderCancellationScope scope([cancel]{return cancel->load();});work();return true;},[owner,publish,serial,transaction,revision](const Scheduler::Result &outcome){
        if(!owner||owner->retouchSerial_!=serial)return;owner->retouchJob_=0;
        if(outcome.cancelled||!outcome.error.isEmpty()||!owner->document_->inTransaction()||owner->document_->transactionSerial()!=transaction||owner->document_->revision()!=revision){const bool ownTransaction=owner->document_->inTransaction()&&owner->document_->transactionSerial()==transaction;owner->cancelRetouch();if(ownTransaction)owner->document_->cancel();if(!outcome.error.isEmpty()&&owner->error)owner->error(outcome.error);return;}
        publish();owner->pumpRetouch();
    },Scheduler::Priority::Interactive);}catch(const std::exception &e){const bool ownTransaction=document_->inTransaction()&&document_->transactionSerial()==transaction;dragging_=false;cancelRetouch();if(ownTransaction)document_->cancel();if(error)error(QString::fromUtf8(e.what()));}
}
}
