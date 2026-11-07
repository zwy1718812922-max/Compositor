#include "canvas-view.h"
#include "domain/layer-commands.h"
#include <QPainter>
#include <QLineF>
#include <QPainterPath>
#include <cmath>

namespace compositor {
static const char *keys[]={"nw","n","ne","e","se","s","sw","w"};
static QPolygonF handles(const TransformFrame &frame,double zoom,QPointF pan){
    const double w=frame.size.width(),h=frame.size.height();QPolygonF points;
    for(QPointF p:{QPointF(0,0),QPointF(w/2,0),QPointF(w,0),QPointF(w,h/2),QPointF(w,h),QPointF(w/2,h),QPointF(0,h),QPointF(0,h/2)})points<<pan+frame.transform.map(p)*zoom;
    const auto center=(points[0]+points[4])/2;auto direction=points[1]-center;const auto length=std::hypot(direction.x(),direction.y());direction=length>0?direction/length:QPointF(0,-1);points<<points[1]+direction*30;return points;
}
void CanvasView::beginTransformSession(){finishText(true);cancelGesture();tool=QStringLiteral("move");showTransform=true;transformDismissed_=false;if(!visibleTransform())return;document_->begin(QStringLiteral("自由变换"));transformSession_=true;const auto frame=visibleTransform();if(frame)transformPivot_=frame->transform.map(QPointF(frame->size.width()/2,frame->size.height()/2));setFocus();notify();}
bool CanvasView::transformControlsVisible()const{return showTransform&&(!transformDismissed_||hiddenTransformId_!=document_->snapshot().activeId()||hiddenTransformSelection_!=document_->selectionRevision());}
std::optional<TransformFrame> CanvasView::visibleTransform()const{
    if(!deformationControls_.isEmpty())return {};
    if(!transformControlsVisible()||textEditor_||(tool!=QStringLiteral("move")&&tool!=QStringLiteral("text")))return {};
    const auto visual=document_->visualRevision(),selection=document_->selectionRevision();
    if(transformFrameVisual_&&*transformFrameVisual_==visual&&transformFrameSelection_&&*transformFrameSelection_==selection&&transformFrameMask_==maskTarget)return transformFrameCache_;
    transformFrameVisual_=visual;transformFrameSelection_=selection;transformFrameMask_=maskTarget;transformFrameCache_.reset();
    const auto *active=document_->snapshot().find(document_->snapshot().activeId());if(active&&active->properties.contains(QStringLiteral("artboard")))return {};
    auto frame=transformFrame(document_->snapshot(),maskTarget);if(frame)for(const auto &item:frame->items){const auto *layer=document_->snapshot().find(item.owner);if(!layer||layerLocked(document_->snapshot(),*layer))return {};}transformFrameCache_=frame;return frame;
}
QString CanvasView::transformHit(QPointF screen)const{
    const auto frame=visibleTransform();if(!frame)return {};
    for(const auto &item:frame->items){const auto *layer=document_->snapshot().find(item.owner);if(!layer||layerLocked(document_->snapshot(),*layer))return {};}
    const auto points=handles(*frame,zoom_,pan_);
    for(int i=0;i<8;++i)if(QLineF(points[i],screen).length()<=6)return QString::fromLatin1(keys[i]);
    if(transformMode!=QStringLiteral("scale")&&QLineF(points[8],screen).length()<=8)return QStringLiteral("rotate");
    QPolygonF polygon;for(int i:{0,2,4,6})polygon<<points[i];
    if(transformMode!=QStringLiteral("scale")&&!polygon.containsPoint(screen,Qt::OddEvenFill))for(int i:{0,2,4,6})if(QLineF(points[i],screen).length()<=16)return QStringLiteral("rotate");
    return {};
}
void CanvasView::updateTransformCursor(QPointF screen){
    const auto hit=transformHit(screen);
    if(hit==QStringLiteral("rotate")){
        static const QCursor rotation=[] {QPixmap image(64,64);image.fill(Qt::transparent);image.setDevicePixelRatio(2);QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);QPainterPath path;path.arcMoveTo(QRectF(7,7,18,18),35);path.arcTo(QRectF(7,7,18,18),35,270);path.moveTo(18,22);path.lineTo(22,25);path.lineTo(25,20);painter.setPen(QPen(Qt::black,4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));painter.drawPath(path);painter.setPen(QPen(Qt::white,2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));painter.drawPath(path);painter.end();return QCursor(image,16,16);}();setCursor(rotation);
    }else if(hit==QStringLiteral("nw")||hit==QStringLiteral("se"))setCursor(Qt::SizeFDiagCursor);
    else if(hit==QStringLiteral("ne")||hit==QStringLiteral("sw"))setCursor(Qt::SizeBDiagCursor);
    else if(hit==QStringLiteral("n")||hit==QStringLiteral("s"))setCursor(Qt::SizeVerCursor);
    else if(hit==QStringLiteral("w")||hit==QStringLiteral("e"))setCursor(Qt::SizeHorCursor);
    else unsetCursor();
}
void CanvasView::paintTransform(QPainter &painter){
    const auto frame=visibleTransform();if(!frame)return;const auto points=handles(*frame,zoom_,pan_);
    painter.save();painter.setRenderHint(QPainter::Antialiasing);painter.setPen(QPen(QColor(QStringLiteral("#73a5ff")),1));painter.setBrush(Qt::NoBrush);QPolygonF polygon;for(int i:{0,2,4,6})polygon<<points[i];painter.drawPolygon(polygon);painter.drawLine(points[1],points[8]);painter.setBrush(Qt::white);
    for(int i=0;i<8;++i)painter.drawRect(QRectF(points[i]-QPointF(3,3),QSizeF(6,6)));painter.drawEllipse(points[8],4,4);painter.restore();
}
}
