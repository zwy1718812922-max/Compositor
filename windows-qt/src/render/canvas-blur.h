#pragma once
#include <QImage>
namespace compositor {
int canvasBlurRadius(double sigma);
QImage canvasBlur(const QImage &source,double sigma);
}
