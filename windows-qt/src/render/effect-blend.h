#pragma once
#include <QImage>
#include <QString>
#include <array>
namespace compositor {
std::array<double,3> blendEffectColor(std::array<double,3> backdrop,std::array<double,3> source,const QString &mode);
void compositeEffectSurface(QImage &backdrop,const QImage &source,const QString &mode);
}
