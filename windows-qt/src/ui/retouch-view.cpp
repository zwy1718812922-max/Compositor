#include "canvas-view.h"
#include "render/compositor.h"
#include "domain/layer-commands.h"
#include <QLineF>
#include <QPainter>
#include <cmath>
#include <limits>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
bool CanvasView::retouchTool()const{return tool==s("clone")||tool==s("heal")||tool==s("spotHeal");}
bool CanvasView::retouchPress(QPointF point,Qt::KeyboardModifiers modifiers){
    if(!retouchTool())return false;
    if(modifiers.testFlag(Qt::AltModifier)&&tool!=s("spotHeal")){retouchSource_=point;retouchOffset_.reset();update();return true;}
    if(tool!=s("spotHeal")&&!retouchSource_){if(error)error(QStringLiteral("请按住 Alt 单击设置取样点"));return true;}
    const auto *active=document_->snapshot().find(document_->snapshot().activeId());
    if(!active||layerLocked(document_->snapshot(),*active)||maskTarget){if(error)error(QStringLiteral("请选择未锁定的图层进行修复"));return true;}
    retouchBaseline_=document_->snapshot();retouchSampleCache_=QImage();retouchPreview_=QImage();
    if(retouchScope==s("current")){const auto id=active->id();QSet<QString> keep{id};auto *parent=active;while(parent&&!parent->properties.value(s("parentId")).toString().isEmpty()){const auto parentId=parent->properties.value(s("parentId")).toString();keep.insert(parentId);parent=retouchBaseline_->find(parentId);}for(auto &layer:retouchBaseline_->layers)if(!keep.contains(layer.id()))layer.properties[s("visible")]=false;}
    else if(retouchScope==s("below")){bool above=false;for(auto &layer:retouchBaseline_->layers){if(above)layer.properties[s("visible")]=false;if(layer.id()==active->id())above=true;}}
    document_->begin(tool==s("clone")?QStringLiteral("仿制图章"):QStringLiteral("修复"));
    if(retouchNewLayer&&(active->id()!=retouchLayer_||active->type()!=s("raster"))){const auto id=active->id();const auto parent=active->properties.value(s("parentId"));document_->preview([&](Snapshot &state){Layer layer{baseLayer(s("raster"),QStringLiteral("修复图层")),TiledImage(state.size().width(),state.size().height(),std::make_shared<PagePool>()),{}};if(!parent.isUndefined())layer.properties[s("parentId")]=parent;retouchLayer_=layer.id();auto it=std::find_if(state.layers.begin(),state.layers.end(),[&](const Layer &v){return v.id()==id;});state.layers.insert(it+1,std::move(layer));state.properties[s("activeId")]=retouchLayer_;state.selectedLayers={retouchLayer_};});}
    else{if(active->type()!=s("raster")){document_->cancel();retouchBaseline_.reset();if(error)error(QStringLiteral("请启用新建修复图层，或选择像素图层"));return true;}retouchLayer_=active->id();}
    if(tool!=s("spotHeal")&&(!retouchAligned||!retouchOffset_))retouchOffset_=*retouchSource_-point;
    retouchLast_=point;setProperty("retouchFirst",true);setProperty("retouchPressure",brushInputPen_?brushPressure_:1.);dragging_=true;retouchTo(point);return true;
}
QImage CanvasView::sampleRetouch(QRect bounds){if(!retouchBaseline_)return {};if(retouchSampleCache_.isNull()||!retouchSampleBounds_.contains(bounds)){retouchSampleBounds_=bounds.adjusted(-64,-64,64,64);retouchSampleCache_=compositor::render(*retouchBaseline_,retouchSampleBounds_,1,false);}return retouchSampleCache_.copy(bounds.translated(-retouchSampleBounds_.topLeft()));}
void CanvasView::updateRetouchPreview(QPointF point){
    if(!retouchTool()||tool==s("spotHeal")||!retouchSource_||dragging_){retouchPreview_=QImage();return;}if(retouchPreviewClock_.isValid()&&retouchPreviewClock_.elapsed()<60)return;retouchPreviewClock_.restart();auto state=document_->snapshot();if(retouchScope==s("current")){const auto *active=state.find(state.activeId());if(!active)return;auto layer=*active;layer.properties[s("parentId")]=QJsonValue();state.layers={layer};}else if(retouchScope==s("below")){bool above=false;for(auto &layer:state.layers){if(above)layer.properties[s("visible")]=false;if(layer.id()==state.activeId())above=true;}}const auto source=retouchAligned&&retouchOffset_?point+*retouchOffset_:*retouchSource_;const double size=std::clamp(diameter,1.,1000.);const QRect area=QRectF(source-QPointF(size/2,size/2),QSizeF(size,size)).toAlignedRect();retouchPreview_=compositor::render(state,area,std::min(1.,256./size),false);
}
void CanvasView::retouchTo(QPointF point){
    if(!retouchBaseline_)return;if(point==retouchLast_&&!property("retouchFirst").toBool())return;setProperty("retouchFirst",false);
    const double currentPressure=brushInputPen_?brushPressure_:1.,previousPressure=property("retouchPressure").toDouble();const double spacing=std::max(1.,diameter*std::min(previousPressure,currentPressure)*.2);const auto from=retouchLast_;const int count=std::max(1,int(std::ceil(QLineF(from,point).length()/spacing)));
    for(int step=1;step<=count;++step){const double size=std::clamp(diameter*(previousPressure+(currentPressure-previousPressure)*step/count),1.,1000.),r=size/2;const QPointF center=from+(point-from)*(double(step)/count);const QRect bounds=QRectF(center-QPointF(r+2,r+2),QSizeF(size+4,size+4)).toAlignedRect();QPointF offset=retouchOffset_.value_or(QPointF());
        if(tool==s("spotHeal")){
            // Match the unaffected ring against nearby patches, preserving source texture.
            const auto neighborhood=bounds.adjusted(-int(size*2),-int(size*2),int(size*2),int(size*2));const auto image=sampleRetouch(neighborhood).convertToFormat(QImage::Format_ARGB32);double best=std::numeric_limits<double>::infinity();
            for(int dir=0;dir<16;++dir){const double angle=dir*6.28318530718/16;const QPoint delta(qRound(std::cos(angle)*size*1.6),qRound(std::sin(angle)*size*1.6));double score=0;int samples=0;for(int k=0;k<24;++k){const double a=k*6.28318530718/24;const QPoint dst=(center+QPointF(std::cos(a)*r,std::sin(a)*r)).toPoint()-neighborhood.topLeft(),src=dst+delta;if(!image.rect().contains(src)||!image.rect().contains(dst))continue;const auto c=image.pixelColor(dst),d=image.pixelColor(src);if(c.alpha()<128||d.alpha()<128)continue;score+=std::pow(c.red()-d.red(),2)+std::pow(c.green()-d.green(),2)+std::pow(c.blue()-d.blue(),2);++samples;}if(samples>=18&&score/samples<best){best=score/samples;offset=delta;}}
            if(!std::isfinite(best))continue;
        }
        const QRect sourceBounds=bounds.translated(offset.toPoint());auto patch=sampleRetouch(sourceBounds).convertToFormat(QImage::Format_ARGB32_Premultiplied);if(patch.isNull())continue;
        if(tool!=s("clone")){const auto destination=sampleRetouch(bounds);double dr=0,dg=0,db=0,rx=0,ry=0,gx=0,gy=0,bx=0,by=0,xxSum=0,yySum=0;int n=0;for(int y=0;y<patch.height();++y)for(int x=0;x<patch.width();++x){const double dist=QLineF(QPointF(bounds.topLeft()+QPoint(x,y)),center).length();if(dist<r*.75||dist>r)continue;auto a=patch.pixelColor(x,y),b=destination.pixelColor(x,y);if(a.alpha()<128||b.alpha()<128)continue;dr+=b.red()-a.red();dg+=b.green()-a.green();db+=b.blue()-a.blue();const double dx=(bounds.x()+x-center.x())/r,dy=(bounds.y()+y-center.y())/r;rx+=dx*(b.red()-a.red());ry+=dy*(b.red()-a.red());gx+=dx*(b.green()-a.green());gy+=dy*(b.green()-a.green());bx+=dx*(b.blue()-a.blue());by+=dy*(b.blue()-a.blue());xxSum+=dx*dx;yySum+=dy*dy;++n;}if(n)for(int y=0;y<patch.height();++y)for(int x=0;x<patch.width();++x){auto c=patch.pixelColor(x,y);const double dx=(bounds.x()+x-center.x())/r,dy=(bounds.y()+y-center.y())/r;c.setRed(std::clamp(qRound(c.red()+dr/n+dx*rx/std::max(1.,xxSum)+dy*ry/std::max(1.,yySum)),0,255));c.setGreen(std::clamp(qRound(c.green()+dg/n+dx*gx/std::max(1.,xxSum)+dy*gy/std::max(1.,yySum)),0,255));c.setBlue(std::clamp(qRound(c.blue()+db/n+dx*bx/std::max(1.,xxSum)+dy*by/std::max(1.,yySum)),0,255));patch.setPixelColor(x,y,c);}}
        const auto mask=selection.isEmpty()?QImage():selection.region(bounds);for(int y=0;y<patch.height();++y)for(int x=0;x<patch.width();++x){const double dist=QLineF(QPointF(bounds.topLeft()+QPoint(x,y)),center).length()/r;const double edge=tool==s("clone")?hardness:std::min(.75,hardness);double a=dist>=1?0:dist<=edge?1:(1-dist)/std::max(.001,1-edge);a*=opacity*brushProfile.flow;if(!mask.isNull())a*=mask.pixelColor(x,y).alphaF();auto c=patch.pixelColor(x,y);c.setAlphaF(c.alphaF()*std::clamp(a,0.,1.));patch.setPixelColor(x,y,c);}
        document_->preview([&](Snapshot &state){auto *target=state.find(retouchLayer_);if(!target)return;const auto inverse=layerTransform(target->properties).inverted();const auto local=inverse.mapRect(QRectF(bounds)).toAlignedRect().intersected(QRect({},target->pixels.size()));if(local.isEmpty())return;auto pixels=target->pixels.region(local);QPainter painter(&pixels);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.translate(-local.x(),-local.y());painter.setTransform(inverse,true);painter.drawImage(bounds.topLeft(),patch);painter.end();target->pixels.replaceRegion(local.topLeft(),pixels);});
    }retouchLast_=point;setProperty("retouchPressure",currentPressure);notify();
}
}
