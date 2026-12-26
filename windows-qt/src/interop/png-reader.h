#pragma once
#include "raster/tiled-image.h"
#include <QIODevice>

namespace compositor {
struct PngReadStats {qint64 maxBandBytes=0,maxReadBytes=0,rows=0;int passes=0;};
TiledImage readPng(QIODevice &device,qint64 offset,qint64 length,QSize expected,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={},PngReadStats *stats=nullptr,const std::function<void(const QImage &)> &capture={});
}
