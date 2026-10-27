#pragma once
#include <QColor>
#include <QString>
#include <functional>
class QWidget;
namespace compositor {
QColor chooseNativeColor(const QColor &initial,QWidget *parent,const QString &title,const QString &role={},const std::function<void(QColor)> &preview={},bool screen=false);
}
