#pragma once
#include <QImage>
#include <QIODevice>
#include <functional>

namespace compositor {
void writeJpeg(QIODevice &device,QSize size,const std::function<QImage(int)> &row,int quality=92,double resolution=300,const QByteArray &icc={},const std::function<bool()> &cancelled={});
}
