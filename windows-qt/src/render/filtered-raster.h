#pragma once
#include "raster/tiled-image.h"
#include "filters.h"
#include <QJsonArray>
#include <QCache>
#include <QPainter>

namespace compositor {
int filterProjectionFactor(const QTransform &matrix);
QJsonArray projectedFilters(const QJsonArray &filters,int factor);
class FilterRenderSession {
    FilterRenderSession *previous_;
    QHash<QByteArray,FilterRenderCache> means_;
    QCache<QByteArray,QImage> tiles_{32*1024*1024};
    friend void drawFilteredRaster(QPainter &,const TiledImage &,const QJsonArray &,const QImage &);
public:
    FilterRenderSession();
    ~FilterRenderSession();
    FilterRenderSession(const FilterRenderSession &)=delete;
    FilterRenderSession &operator=(const FilterRenderSession &)=delete;
};
void drawFilteredRaster(QPainter &painter,const TiledImage &source,const QJsonArray &filters,const QImage &alpha={});
}
