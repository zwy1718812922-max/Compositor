#pragma once
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QDoubleValidator>
#include <QIntValidator>
#include <functional>
#include <algorithm>
#include <cmath>

namespace compositor {
inline bool scrubNumericLineEdit(QObject *object,QEvent *event){
    auto *field=qobject_cast<QLineEdit *>(object);if(!field||!field->isEnabled()||field->isReadOnly()||(field->parent()&&field->parent()->inherits("QAbstractSpinBox")))return false;
    const auto *decimal=qobject_cast<const QDoubleValidator *>(field->validator());const auto *integer=qobject_cast<const QIntValidator *>(field->validator());if(!decimal&&!integer&&!field->property("numericScrub").toBool())return false;
    if(event->type()==QEvent::MouseButtonPress){const auto *mouse=static_cast<QMouseEvent *>(event);if(mouse->button()!=Qt::LeftButton)return false;auto text=field->text();text.remove(QLatin1Char('%'));bool valid=false;const double value=field->locale().toDouble(text,&valid);if(valid){field->setProperty("scrubPressed",true);field->setProperty("scrubOrigin",mouse->globalPosition().x());field->setProperty("scrubValue",value);field->setProperty("scrubText",field->text());}}
    if(event->type()==QEvent::MouseMove&&field->property("scrubPressed").toBool()){const auto *mouse=static_cast<QMouseEvent *>(event);const double distance=mouse->globalPosition().x()-field->property("scrubOrigin").toDouble();if(std::abs(distance)<4&&!field->property("scrubDragging").toBool())return false;field->setProperty("scrubDragging",true);const double minimum=decimal?decimal->bottom():integer?integer->bottom():field->property("scrubMinimum").toDouble(),maximum=decimal?decimal->top():integer?integer->top():field->property("scrubMaximum").toDouble();const double value=std::clamp(field->property("scrubValue").toDouble()+distance*(mouse->modifiers().testFlag(Qt::ShiftModifier)?.1:1),minimum,maximum);const bool percent=field->property("scrubText").toString().contains(QLatin1Char('%'));field->setText(QString::number(value,'f',integer?0:std::min(2,decimal?decimal->decimals():2))+(percent?QStringLiteral("%"):QString()));return true;}
    if((event->type()==QEvent::KeyPress&&static_cast<QKeyEvent *>(event)->key()==Qt::Key_Escape)||event->type()==QEvent::MouseButtonRelease||event->type()==QEvent::FocusOut){const bool dragged=field->property("scrubDragging").toBool();if(dragged&&event->type()==QEvent::KeyPress)field->setText(field->property("scrubText").toString());field->setProperty("scrubPressed",false);field->setProperty("scrubDragging",false);if(dragged){QMetaObject::invokeMethod(field,"editingFinished",Qt::DirectConnection);return event->type()!=QEvent::FocusOut;}}
    return false;
}
class EditorInteger final:public QSpinBox {
public:
    explicit EditorInteger(QWidget *parent=nullptr):QSpinBox(parent){lineEdit()->installEventFilter(this);}
protected:
    bool eventFilter(QObject *object,QEvent *event)override{
        if(object==lineEdit()){
            if(event->type()==QEvent::MouseButtonPress){auto *mouse=static_cast<QMouseEvent *>(event);if(mouse->button()==Qt::LeftButton&&isEnabled()){pressed_=true;origin_=mouse->globalPosition().x();original_=value();}}
            if(event->type()==QEvent::MouseMove&&pressed_){const auto *mouse=static_cast<QMouseEvent *>(event);const double distance=mouse->globalPosition().x()-origin_;if(std::abs(distance)>=4)dragging_=true;if(dragging_){const double factor=mouse->modifiers().testFlag(Qt::ShiftModifier)?.1:1;setValue(int(std::clamp(original_+distance*singleStep()*factor,double(minimum()),double(maximum()))));return true;}}
            if(event->type()==QEvent::KeyPress&&dragging_&&static_cast<QKeyEvent *>(event)->key()==Qt::Key_Escape){setValue(original_);pressed_=dragging_=false;emit editingFinished();return true;}
            if(event->type()==QEvent::MouseButtonRelease||event->type()==QEvent::FocusOut){const bool dragged=dragging_;pressed_=dragging_=false;if(dragged){emit editingFinished();return event->type()!=QEvent::FocusOut;}}
        }return QSpinBox::eventFilter(object,event);
    }
private:
    bool pressed_=false,dragging_=false;double origin_=0;int original_=0;
};
class EditorNumber final:public QDoubleSpinBox {
public:
    explicit EditorNumber(QWidget *parent=nullptr):QDoubleSpinBox(parent){setStyleSheet(QStringLiteral("QDoubleSpinBox{padding-right:2px;}QDoubleSpinBox::up-button,QDoubleSpinBox::down-button{width:0px;border:0;}"));lineEdit()->setStyleSheet(QStringLiteral("QLineEdit{border:0;min-width:0;min-height:0;padding:0;background:transparent;}"));lineEdit()->installEventFilter(this);}
    std::function<void()> scrubStarted;
    std::function<void(bool)> scrubFinished;
protected:
    QString textFromValue(double value)const override{auto text=locale().toString(value,'f',decimals());if(text.contains(locale().decimalPoint())){while(text.endsWith(QLatin1Char('0')))text.chop(1);if(text.endsWith(locale().decimalPoint()))text.chop(locale().decimalPoint().size());}return text;}
    bool eventFilter(QObject *object,QEvent *event)override{
        if(object==lineEdit()){
            if(event->type()==QEvent::MouseButtonPress){auto *mouse=static_cast<QMouseEvent *>(event);if(mouse->button()==Qt::LeftButton&&isEnabled()){pressed_=true;origin_=mouse->globalPosition().x();original_=value();}}
            if(event->type()==QEvent::MouseMove&&pressed_){auto *mouse=static_cast<QMouseEvent *>(event);const double distance=mouse->globalPosition().x()-origin_;if(!dragging_&&std::abs(distance)>=4){dragging_=true;if(scrubStarted)scrubStarted();}if(dragging_){const double factor=mouse->modifiers().testFlag(Qt::ShiftModifier)?.1:1;setValue(std::clamp(original_+distance*singleStep()*factor,minimum(),maximum()));if(scrubStarted)emit editingFinished();return true;}}
            if(event->type()==QEvent::KeyPress&&dragging_&&static_cast<QKeyEvent *>(event)->key()==Qt::Key_Escape){setValue(original_);if(scrubStarted)emit editingFinished();finish(true);return true;}
            if(event->type()==QEvent::MouseButtonRelease){const bool dragged=dragging_;finish(false);if(dragged)return true;}
            if(event->type()==QEvent::FocusOut)finish(false);
        }return QDoubleSpinBox::eventFilter(object,event);
    }
private:
    bool pressed_=false,dragging_=false;double origin_=0,original_=0;
    void finish(bool cancel){pressed_=false;if(!dragging_)return;dragging_=false;if(scrubFinished)scrubFinished(cancel);else if(!cancel)emit editingFinished();}
};
}
