#include "pressure-feedback.h"
#include <QPainter>
#include <QMouseEvent>
#include <QTabletEvent>
#include <QKeyEvent>
#include <algorithm>
#include <cmath>

namespace compositor {
PressureFeedback::PressureFeedback(QWidget *parent):QWidget(parent){
    setObjectName(QStringLiteral("pressure-feedback"));setMinimumHeight(62);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    setToolTip(QStringLiteral("原始：数位笔上报的压力；输出：经过校准和压力曲线后的响应。鼠标保持固定粗细。"));
    repaint_.setSingleShot(true);repaint_.setInterval(16);connect(&repaint_,&QTimer::timeout,this,qOverload<>(&QWidget::update));
}
void PressureFeedback::watch(QWidget *widget){if(watched_==widget)return;if(watched_)watched_->removeEventFilter(this);reset();watched_=widget;if(watched_)watched_->installEventFilter(this);}
void PressureFeedback::reset(){raw_=0;pen_=contact_=mouse_=false;if(canceled)canceled();update();}
void PressureFeedback::report(double pressure,bool pen,bool contact){raw_=pen&&contact&&std::isfinite(pressure)?std::clamp(pressure,0.,1.):0;pen_=pen;contact_=contact;mouse_=!pen;if(sample)sample(raw_,pen,contact);if(!repaint_.isActive())repaint_.start();}
bool PressureFeedback::eventFilter(QObject *object,QEvent *event){
    if(object!=watched_)return false;
    if(enabled&&!enabled()){if(pen_||mouse_)reset();return false;}
    const auto type=event->type();
    if(type==QEvent::TabletPress||type==QEvent::TabletMove||type==QEvent::TabletRelease){
        auto *tablet=static_cast<QTabletEvent *>(event);
        if(type==QEvent::TabletPress&&tablet->button()==Qt::LeftButton)report(tablet->pressure(),true,true);
        else if(type==QEvent::TabletMove)report(tablet->pressure(),true,contact_&&pen_);
        else if(type==QEvent::TabletRelease&&tablet->button()==Qt::LeftButton)report(0,true,false);
    }else if(type==QEvent::MouseButtonPress||type==QEvent::MouseButtonRelease||type==QEvent::MouseMove){
        auto *mouse=static_cast<QMouseEvent *>(event);
        if(mouse->source()==Qt::MouseEventNotSynthesized&&!pen_&&((mouse->buttons()&Qt::LeftButton)||mouse->button()==Qt::LeftButton))report(0,false,type!=QEvent::MouseButtonRelease);
        else if(mouse->source()==Qt::MouseEventNotSynthesized&&type==QEvent::MouseButtonPress&&mouse->button()==Qt::LeftButton&&!contact_)report(0,false,true);
    }else if(type==QEvent::FocusOut||type==QEvent::Hide||type==QEvent::UngrabMouse||(type==QEvent::KeyPress&&static_cast<QKeyEvent *>(event)->key()==Qt::Key_Escape))reset();
    return false;
}
void PressureFeedback::paintEvent(QPaintEvent *){
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);auto f=font();f.setPixelSize(11);p.setFont(f);p.setPen(QColor("#c7c9c9"));
    const auto title=pen_?QStringLiteral("数位笔 · %1").arg(contact_?QStringLiteral("接触中"):QStringLiteral("已抬笔")):mouse_?QStringLiteral("鼠标 · 固定粗细（无压感）"):QStringLiteral("压力反馈 · 等待数位笔");
    p.drawText(QRect(0,0,width(),18),Qt::AlignLeft|Qt::AlignVCenter,title);
    const double values[]={rawPressure(),outputPressure()};const QString names[]={QStringLiteral("原始"),QStringLiteral("输出")};
    for(int i=0;i<2;++i){const int y=25+i*19;p.setPen(QColor("#b8bcbc"));p.drawText(QRect(0,y-6,32,18),Qt::AlignVCenter,names[i]);p.drawText(QRect(width()-39,y-6,39,18),Qt::AlignRight|Qt::AlignVCenter,pen_?QString::number(qRound(values[i]*100))+QStringLiteral("%"):QStringLiteral("—"));const QRectF bar(36,y,std::max(1,width()-82),5);p.setPen(Qt::NoPen);p.setBrush(QColor("#34383b"));p.drawRoundedRect(bar,2.5,2.5);p.setBrush(QColor(i?"#a8c9bd":"#95adbf"));if(values[i]>0)p.drawRoundedRect(QRectF(bar.x(),bar.y(),bar.width()*values[i],bar.height()),2.5,2.5);}
}
}
