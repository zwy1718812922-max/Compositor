#pragma once
#include "domain/document.h"
#include "raster/selection.h"
#include "jobs/scheduler.h"
#include <QWidget>

namespace compositor {
bool editQuickAdjustment(QWidget *parent,std::shared_ptr<Document> document,Selection selection,Scheduler &scheduler,const std::function<void()> &notify);
bool editRasterAdjustment(QWidget *parent,std::shared_ptr<Document> document,Selection selection,Scheduler &scheduler,const QString &kind,const QJsonObject &definition,const std::function<void()> &notify,const std::function<bool()> &contextValid={});
}
