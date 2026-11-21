#pragma once
#include <QByteArray>
#include <QImage>
#include <QHash>
#include <QJsonObject>
#include <QPoint>
namespace compositor {
struct BeautyRenderCache {QHash<QByteArray,QImage> images;qint64 bytes=0;};
QImage beautyImage(const QImage &input,const QJsonObject &values,QPoint origin={},int factor=1,BeautyRenderCache *cache=nullptr);
}
