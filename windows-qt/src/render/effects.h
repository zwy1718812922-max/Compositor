#pragma once
#include <QImage>
#include <QJsonObject>
#include <vector>
#include "raster/tiled-image.h"
#include <functional>

namespace compositor {
int effectPadding(const QJsonObject &layer);
std::vector<float> effectAlphaBlur(const std::vector<float> &alpha,int width,int height,double size,double dx=0,double dy=0,bool inverse=false);
QImage applyEffects(const QImage &raw,const QJsonObject &layer,double scale = 1,QPointF origin = {});
TiledImage applyEffectsTiled(const TiledImage &raw,const QJsonObject &layer,std::shared_ptr<PagePool> pool,QPoint origin={},const std::function<bool()> &cancelled={});
}
