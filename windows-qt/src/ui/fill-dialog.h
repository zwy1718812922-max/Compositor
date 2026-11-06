#pragma once
#include <QJsonObject>
#include <QSizeF>
#include <QColor>
#include <optional>
#include <functional>
class QWidget;
namespace compositor {
std::optional<QJsonObject> editFill(QWidget *parent,QJsonObject fill,QSizeF size,bool normalized=false,const std::function<void(const QJsonObject &)> &preview={},QColor foreground=Qt::black,bool gradientOnly=false,QString *colorSource=nullptr);
}
