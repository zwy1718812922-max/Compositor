#pragma once
#include "document.h"
#include <QPointF>
namespace compositor {
struct ShapeCorner {QPointF vertex,a,b,direction;double radius=0,cut=0;};
bool shapeTool(const QString &kind);
QJsonObject shapeSettings(const QString &kind,QSizeF size,const QString &color);
std::vector<ShapeCorner> shapeCorners(const QJsonObject &shape);
void setShapeRadius(QJsonObject &shape,int index,double radius);
QString drawingParent(const Snapshot &snapshot,QPointF start);
QString createShape(Snapshot &snapshot,const QString &kind,QPointF start,QPointF end,const QString &color,double opacity);
}
