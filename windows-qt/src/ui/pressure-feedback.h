#pragma once
#include "raster/brush-profile.h"
#include <QPointer>
#include <QWidget>
#include <QTimer>
#include <functional>

namespace compositor {
class PressureFeedback:public QWidget {
public:
    explicit PressureFeedback(QWidget *parent=nullptr);
    void watch(QWidget *widget);
    void reset();
    double rawPressure()const{return raw_;}
    double outputPressure()const{return pen_&&profile?profile().mappedPressure(raw_):0;}
    bool penInput()const{return pen_;}
    std::function<BrushProfile()> profile;
    std::function<bool()> enabled;
    std::function<void(double,bool,bool)> sample;
    std::function<void()> canceled;
protected:
    bool eventFilter(QObject *object,QEvent *event)override;
    void paintEvent(QPaintEvent *)override;
private:
    QPointer<QWidget> watched_;
    QTimer repaint_;
    double raw_=0;
    bool pen_=false,contact_=false,mouse_=false;
    void report(double pressure,bool pen,bool contact);
};
}
