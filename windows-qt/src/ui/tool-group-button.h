#pragma once
#include <QMenu>
#include <QMouseEvent>
#include <QTimer>
#include <QToolButton>

namespace compositor {
class ToolGroupButton final:public QToolButton {
public:
    explicit ToolGroupButton(QWidget *parent):QToolButton(parent){
        hold_.setSingleShot(true);hold_.setInterval(450);
        connect(&hold_,&QTimer::timeout,this,[this]{if(isDown()&&menu()&&!menu()->isVisible()){opened_=true;setDown(false);showMenu();}});
        setPopupMode(QToolButton::MenuButtonPopup);
    }
protected:
    void mousePressEvent(QMouseEvent *event)override{opened_=false;if(event->button()==Qt::LeftButton)hold_.start();QToolButton::mousePressEvent(event);}
    void mouseReleaseEvent(QMouseEvent *event)override{hold_.stop();if(opened_){opened_=false;setDown(false);event->accept();return;}QToolButton::mouseReleaseEvent(event);}
    void leaveEvent(QEvent *event)override{hold_.stop();QToolButton::leaveEvent(event);}
private:
    QTimer hold_;
    bool opened_=false;
};
}
