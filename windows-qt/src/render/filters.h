#pragma once
#include "raster/tiled-image.h"
#include <QImage>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <functional>

namespace compositor {
struct BeautyRenderCache;
QImage adjustImage(const QImage &input, const QString &kind, const QJsonObject &values,const std::function<bool()> &cancelled={});
struct AutoColorAnalysis {
    int black=0,white=255;
    int rBlack=0,rWhite=255,gBlack=0,gWhite=255,bBlack=0,bWhite=255;
    double temperature=0.,tint=0.;
};
std::pair<double,double> whiteBalanceFromNeutralSample(QColor sample);
AutoColorAnalysis analyzeAutoColor(const QImage &image,double clipFraction=0.002);
QImage filterImage(const QImage &input, const QJsonObject &filter,QPoint origin={},int factor=1,BeautyRenderCache *beauty=nullptr);
int filterHalo(const QJsonObject &filter);
qint64 filterWorkspaceReservation(const QJsonArray &filters,int tileSize=512);
struct FilterRenderCache {QHash<int,QColor> means;};
QImage filteredRenderRegion(const TiledImage &source,QRect rectangle,const QJsonArray &filters,FilterRenderCache *cache=nullptr,int factor=1,BeautyRenderCache *beauty=nullptr);
QImage filteredRegion(const TiledImage &source, QRect rectangle, const QJsonArray &filters);
}
