#pragma once
#include <QImage>
#include <QPoint>
#include <QString>
#include <array>
namespace compositor {
bool isNativeQtBlendMode(const QString &mode);
std::array<double,3> blendEffectColor(std::array<double,3> backdrop,std::array<double,3> source,const QString &mode);
void compositeEffectSurface(QImage &backdrop,const QImage &source,const QString &mode);
void compositeLayerSurface(QImage &backdrop,const QImage &source,const QString &mode,double opacity=1,QPoint offset={});
}
