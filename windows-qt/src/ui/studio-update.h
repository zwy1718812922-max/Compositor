#pragma once
#include <QJsonObject>
#include <QUrl>
#include <QVersionNumber>
class QWidget;
namespace compositor {
struct StudioRelease {QVersionNumber version;QUrl url;QByteArray digest;QString file;};
StudioRelease studioRelease(const QJsonObject &entry);
void checkStudioRelease(QWidget *owner,bool rollback,bool automatic,const QString &folder);
}
