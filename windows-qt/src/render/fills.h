#pragma once
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>

namespace compositor {
void paintFill(QPainter &painter,const QPainterPath &path,const QJsonObject &fill,QSizeF size,bool normalized = false);
}
