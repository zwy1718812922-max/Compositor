#pragma once
#include "tiled-image.h"
#include <QPolygonF>
#include <QTransform>
namespace compositor {
struct DeformedPixels {TiledImage pixels;QTransform transform;};
QPointF deformationPoint(const QPolygonF &controls,double u,double v,bool grid);
DeformedPixels deformPixels(const TiledImage &source,const QTransform &sourceTransform,const QTransform &frame,QSizeF size,const QPolygonF &controls,bool grid,int previewLimit=0,const std::function<bool()> &cancelled={});
}
