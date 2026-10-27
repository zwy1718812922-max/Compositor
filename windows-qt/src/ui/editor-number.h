#pragma once
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QMouseEvent>
#include <QKeyEvent>
#include <functional>
#include <algorithm>
#include <cmath>

namespace compositor {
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
