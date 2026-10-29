#pragma once
#include <QJsonObject>
#include <QImage>
#include <QString>
#include <vector>

namespace compositor {
struct BrushProfile {
    QString id=QStringLiteral("round-hard"),name=QStringLiteral("硬边圆"),category=QStringLiteral("基础");
    QByteArray source;
    QByteArray tipPng;
    double diameter=32,hardness=1,opacity=1,flow=1,spacing=.12,smoothing=0;
    double roundness=1,angle=0,scatter=0,grain=0,minSize=.12,pressureGamma=1,sprayRate=20;
    double pressureMin=0,pressureMax=1;
    bool pressureSize=false,pressureFlow=false,pressureOpacity=false,spray=false;
    bool useDevicePressure=true;
    double mappedPressure(double raw)const;
    QJsonObject toJson()const;
    static BrushProfile fromJson(const QJsonObject &json);
};
std::vector<BrushProfile> builtinBrushes();
QImage brushPreview(const BrushProfile &profile,QSize size=QSize(240,64),QColor color=QColor(226,224,218));
}
