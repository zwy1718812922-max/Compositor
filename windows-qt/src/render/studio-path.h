#pragma once
#include <QJsonArray>
#include <QPainterPath>
#include <QColor>
#include <QJsonObject>
namespace compositor {
QJsonArray encodePath(const QPainterPath &path);
QPainterPath decodePath(const QJsonArray &data);
struct InkPath {QPainterPath path;QColor color;};
QPainterPath typeOutline(const QJsonObject &properties,bool *overflow=nullptr,QPainter *paint=nullptr,QList<QRectF> *carets=nullptr,QList<InkPath> *ink=nullptr);
QList<InkPath> shapedOutlines(const QJsonObject &properties);
bool typeOverflow(const QJsonObject &properties);
}
