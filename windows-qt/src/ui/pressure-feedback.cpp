#include "pressure-feedback.h"
#include "pressure-devices.h"
#include <QPainter>
#include <QMouseEvent>
#include <QTabletEvent>
#include <QKeyEvent>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace compositor {
PressureFeedback::PressureFeedback(QWidget *parent):QWidget(parent){
    setObjectName(QStringLiteral("pressure-feedback"));setMinimumHeight(62);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    setToolTip(QStringLiteral("原始：数位笔上报的压力；输出：经过校准和压力曲线后的响应。鼠标保持固定粗细。"));
    repaint_.setSingleShot(true);repaint_.setInterval(16);connect(&repaint_,&QTimer::timeout,this,qOverload<>(&QWidget::update));
}
void PressureFeedback::watch(QWidget *widget){if(watched_==widget)return;if(watched_)watched_->removeEventFilter(this);disconnect(watchedDestroyed_);reset();watched_=widget;if(watched_){watched_->installEventFilter(this);watchedDestroyed_=connect(watched_,&QObject::destroyed,this,[this]{watched_=nullptr;raw_=0;pen_=contact_=mouse_=false;update();});}}
void PressureFeedback::reset(){raw_=0;pen_=contact_=mouse_=false;if(canceled)canceled();update();}
void PressureFeedback::report(double pressure,bool pen,bool contact){const bool begin=contact&&(!contact_||pen_!=pen);if(begin){samples_=0;minimum_=1;maximum_=0;history_.clear();}raw_=pen&&contact&&std::isfinite(pressure)?std::clamp(pressure,0.,1.):0;pen_=pen;contact_=contact;mouse_=!pen;if(pen&&contact){++samples_;minimum_=std::min(minimum_,raw_);maximum_=std::max(maximum_,raw_);if(history_.size()>=512){QVector<QPointF> reduced;reduced.reserve(257);for(int i=0;i<history_.size();i+=2)reduced.push_back(history_[i]);history_=std::move(reduced);}history_.push_back({raw_,outputPressure()});}if(sample)sample(raw_,pen,contact);if(!repaint_.isActive())repaint_.start();}
bool PressureFeedback::eventFilter(QObject *object,QEvent *event){
    if(object!=watched_)return false;
    if(enabled&&!enabled()){if(pen_||mouse_)reset();return false;}
    const auto type=event->type();
    if(type==QEvent::TabletPress||type==QEvent::TabletMove||type==QEvent::TabletRelease){
        auto *tablet=static_cast<QTabletEvent *>(event);const auto *device=tablet->pointingDevice();const auto key=PressureDevices::deviceKey(device);if(key!=deviceKey_){deviceKey_=key;samples_=0;minimum_=1;maximum_=0;history_.clear();contact_=false;pen_=false;}deviceName_=device?device->name():QStringLiteral("未知数位笔");capable_=device&&device->capabilities().testFlag(QInputDevice::Capability::Pressure);deviceKnown_=true;if(deviceChanged)deviceChanged(device);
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
QString PressureFeedback::diagnosticText()const{
    if(mouse_)return QStringLiteral("识别为鼠标，没有笔压力。若正在使用数位笔，请检查驱动输入模式。");
    if(!deviceKnown_)return QStringLiteral("请用数位笔在试画区轻画、重画一笔，检查压力变化。");
    if(!capable_)return QStringLiteral("%1 · 设备未声明压感能力").arg(deviceName_);
    if(!samples_)return QStringLiteral("%1 · 支持压感，等待接触采样").arg(deviceName_);
    QString text=QStringLiteral("%1 · 数位笔 · %2 个样本，范围 %3–%4%\n").arg(deviceName_).arg(samples_).arg(minimum_*100,0,'f',1).arg(maximum_*100,0,'f',1);
    text+=maximum_<=0?QStringLiteral("尚未收到正压力；请检查驱动并重新试画。"):samples_<3?QStringLiteral("已收到压力；继续交替轻压、重压试画。"):maximum_-minimum_<.005?QStringLiteral("本笔压力基本恒定；请尝试交替轻压、重压。"):QStringLiteral("已收到压力变化。");
    if(profile){const auto p=profile();if(!p.pressureSize&&!p.pressureFlow&&!p.pressureOpacity)text+=QStringLiteral(" 当前画笔未开启压力控制。");else if(!p.pressureSize)text+=QStringLiteral(" 大小未开启压力控制，粗细保持固定。");}return text;
}
void PressureFeedback::paintEvent(QPaintEvent *){
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);auto f=font();f.setPixelSize(11);p.setFont(f);p.setPen(QColor("#c7c9c9"));
    const auto title=pen_?QStringLiteral("数位笔 · %1").arg(contact_?QStringLiteral("接触中"):QStringLiteral("已抬笔")):mouse_?QStringLiteral("鼠标 · 固定粗细（无压感）"):QStringLiteral("压力反馈 · 等待数位笔");
    p.drawText(QRect(0,0,width(),18),Qt::AlignLeft|Qt::AlignVCenter,title);
    const double values[]={rawPressure(),outputPressure()};const QString names[]={QStringLiteral("原始"),QStringLiteral("输出")};
    for(int i=0;i<2;++i){const int y=25+i*19;p.setPen(QColor("#b8bcbc"));p.drawText(QRect(0,y-6,32,18),Qt::AlignVCenter,names[i]);p.drawText(QRect(width()-39,y-6,39,18),Qt::AlignRight|Qt::AlignVCenter,pen_?QString::number(qRound(values[i]*100))+QStringLiteral("%"):QStringLiteral("—"));const QRectF bar(36,y,std::max(1,width()-82),5);p.setPen(Qt::NoPen);p.setBrush(QColor("#34383b"));p.drawRoundedRect(bar,2.5,2.5);p.setBrush(QColor(i?"#a8c9bd":"#95adbf"));if(values[i]>0)p.drawRoundedRect(QRectF(bar.x(),bar.y(),bar.width()*values[i],bar.height()),2.5,2.5);}
    if(diagnostics){p.setPen(QColor("#c7c9c9"));const auto text=diagnosticText();p.drawText(QRect(0,66,width(),52),Qt::AlignLeft|Qt::TextWordWrap,text);const QRectF chart(0,122,width(),48);p.fillRect(chart,QColor("#34383b"));p.setBrush(Qt::NoBrush);for(int component=0;component<2;++component){QPainterPath line;for(int i=0;i<history_.size();++i){const auto value=component?history_[i].y():history_[i].x();const QPointF at(chart.left()+chart.width()*i/std::max(1,int(history_.size())-1),chart.bottom()-value*chart.height());if(i==0)line.moveTo(at);else line.lineTo(at);}p.setPen(QPen(QColor(component?"#a8c9bd":"#95adbf"),1.5));p.drawPath(line);}p.setPen(QColor("#aeb6ba"));p.drawText(QRect(0,173,width(),16),Qt::AlignLeft,QStringLiteral("最近一笔 · 蓝色原始 / 绿色输出 · 按采样顺序"));}
}
}
