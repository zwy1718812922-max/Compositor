#include "pressure-devices.h"
#include <QCryptographicHash>
#include <cmath>

namespace compositor {
PressureDevices::PressureDevices(){ranges.insert(activeKey,{QStringLiteral("通用数位笔（未识别设备）"),0,1});}
QString PressureDevices::deviceKey(const QPointingDevice *device){
    if(!device)return QStringLiteral("default");
    // systemId can change across reconnects. Use the serial when available,
    // otherwise share calibration by reported model and pointer type.
    const auto identity=device->name()+QLatin1Char('/')+QString::number(int(device->type()))+QLatin1Char('/')+QString::number(int(device->pointerType()))+QLatin1Char('/')+(device->uniqueId().isValid()?QString::number(device->uniqueId().numericId()):QStringLiteral("model"));
    return QString::fromLatin1(QCryptographicHash::hash(identity.toUtf8(),QCryptographicHash::Sha256).toHex());
}
QString PressureDevices::observe(const QPointingDevice *device){const auto key=deviceKey(device);if(!ranges.contains(key)&&ranges.size()<65)ranges.insert(key,{device&& !device->name().isEmpty()?device->name():QStringLiteral("数位笔"),0,1});activeKey=ranges.contains(key)?key:QStringLiteral("default");return activeKey;}
PressureRange PressureDevices::current()const{return ranges.value(activeKey,ranges.value(QStringLiteral("default")));}
BrushProfile PressureDevices::apply(BrushProfile profile,const QString &key)const{if(profile.useDevicePressure){const auto range=ranges.value(key.isEmpty()?activeKey:key,ranges.value(QStringLiteral("default")));profile.pressureMin=range.low;profile.pressureMax=range.high;}return profile;}
void PressureDevices::setRange(double low,double high){if(!std::isfinite(low)||!std::isfinite(high)||low<0||high>1||high-low<.05-1e-9)return;auto range=current();range.low=low;range.high=high;ranges[activeKey]=range;}
QJsonObject PressureDevices::toJson()const{QJsonObject records;for(auto it=ranges.cbegin();it!=ranges.cend();++it)records[it.key()]=QJsonObject{{QStringLiteral("name"),it->name},{QStringLiteral("low"),it->low},{QStringLiteral("high"),it->high}};return {{QStringLiteral("active"),activeKey},{QStringLiteral("ranges"),records}};}
PressureDevices PressureDevices::fromJson(const QJsonObject &json){PressureDevices devices;const auto records=json.value(QStringLiteral("ranges")).toObject();for(auto it=records.begin();it!=records.end()&&devices.ranges.size()<65;++it){if(it.key().size()>100)continue;const auto record=it.value().toObject();const auto low=record.value(QStringLiteral("low")).toDouble(0),high=record.value(QStringLiteral("high")).toDouble(1);if(!std::isfinite(low)||!std::isfinite(high)||low<0||high>1||high-low<.05-1e-9)continue;devices.ranges[it.key()]={record.value(QStringLiteral("name")).toString().left(120),low,high};}const auto key=json.value(QStringLiteral("active")).toString();if(devices.ranges.contains(key))devices.activeKey=key;return devices;}
}
