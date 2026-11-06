#pragma once
#include <QImage>
namespace compositor {
int canvasBlurRadius(double sigma);
QImage canvasBlur(const QImage &source,double sigma);
// Alpha8 in/out. Uses the same integer passes and rounding as canvasBlur's alpha.
QImage canvasBlurAlpha(const QImage &source,double sigma);
}
