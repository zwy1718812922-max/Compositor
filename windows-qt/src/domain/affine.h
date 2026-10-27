#pragma once
#include "document.h"
#include <QTransform>
namespace compositor {
QTransform layerTransform(const QJsonObject &properties);
QJsonObject decomposeTransform(const QTransform &transform);
bool transformProperty(const QString &key);
void transformLayerProperties(Layer &layer,const QJsonObject &values);
void translateSelection(Snapshot &snapshot,QPointF delta,bool maskOnly=false);
}
