#pragma once
#include <QImage>
#include <functional>
namespace compositor {
QImage adaptiveUpscale(const QImage &source,int strength,const std::function<bool()> &stop);
}
