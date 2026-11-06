#pragma once
#include <QImage>
#include <QMap>
#include <QJsonObject>
#include <QJsonArray>
#include <vector>
#include "raster/tiled-image.h"
#include <functional>

namespace compositor {
QJsonArray effectInstances(const QJsonObject &style);
bool effectsEnabled(const QJsonObject &layer);
bool effectsNeedGlobalBounds(const QJsonObject &layer);
int effectPadding(const QJsonObject &layer);
std::vector<float> effectAlphaBlur(const std::vector<float> &alpha,int width,int height,double size,double dx=0,double dy=0,bool inverse=false);
QImage applyEffects(const QImage &raw,const QJsonObject &layer,double scale = 1,QPointF origin = {},const QMap<QString,QByteArray> &assets = {});
TiledImage applyEffectsTiled(const TiledImage &raw,const QJsonObject &layer,std::shared_ptr<PagePool> pool,QPoint origin={},const std::function<bool()> &cancelled={},const QMap<QString,QByteArray> &assets={});
}
