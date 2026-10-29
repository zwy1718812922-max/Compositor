#pragma once
#include "raster/brush-profile.h"
#include <QMap>
#include <QPointingDevice>

namespace compositor {
struct PressureRange {
    QString name;
    double low=0,high=1;
};
class PressureDevices {
public:
    QMap<QString,PressureRange> ranges;
    QString activeKey=QStringLiteral("default");
    PressureDevices();
    static QString deviceKey(const QPointingDevice *device);
    QString observe(const QPointingDevice *device);
    BrushProfile apply(BrushProfile profile,const QString &key={})const;
    PressureRange current()const;
    void setRange(double low,double high);
    QJsonObject toJson()const;
    static PressureDevices fromJson(const QJsonObject &json);
};
}
