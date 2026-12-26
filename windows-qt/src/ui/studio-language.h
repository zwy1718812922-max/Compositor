#pragma once
#include <QString>
class QWidget;
namespace compositor {
QString studioLabel(const QWidget *owner,const QString &text);
void installStudioLanguage(QWidget *owner,bool english);
}
