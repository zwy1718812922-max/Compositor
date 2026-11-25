#pragma once
#include "document.h"
#include <QJsonArray>

namespace compositor {
QJsonObject rulerSettings(const Snapshot &snapshot);
bool guideCommand(Snapshot &snapshot,const QString &command,const QString &unit={});
QString addGuide(Snapshot &snapshot,const QString &axis,double position);
void moveGuide(Snapshot &snapshot,const QString &id,double position);
void deleteGuide(Snapshot &snapshot,const QString &id);
void setRulerOrigin(Snapshot &snapshot,QPointF origin);
double rulerPixelsPerUnit(const Snapshot &snapshot);
struct GuideLayoutOptions {
    int columns=0,rows=0;
    double gutterX=20,gutterY=20;
    double marginTop=0,marginBottom=0,marginLeft=0,marginRight=0;
    bool clearExisting=false;
};
int applyGuideLayout(Snapshot &snapshot,const GuideLayoutOptions &options);
}
