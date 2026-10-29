#pragma once
#include "raster/brush-profile.h"
#include <QPointer>
#include <QWidget>
#include <QTimer>
#include <QPointingDevice>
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
    bool diagnostics=false;
    QString diagnosticText()const;
    int sampleCount()const{return samples_;}
    double minimumPressure()const{return minimum_;}
    double maximumPressure()const{return maximum_;}
    std::function<void(const QPointingDevice *)> deviceChanged;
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
    QString deviceName_,deviceKey_;
    QMetaObject::Connection watchedDestroyed_;
    bool capable_=false,deviceKnown_=false;
    int samples_=0;
    double minimum_=1,maximum_=0;
    QVector<QPointF> history_;
    void report(double pressure,bool pen,bool contact);
};
}
