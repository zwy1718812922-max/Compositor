#pragma once
#include "domain/document.h"
#include <QWidget>
#include <functional>
#include <optional>
class QSettings;
class QFormLayout;

namespace compositor {
class Scheduler;
using BeautyEditor=std::function<std::optional<QJsonObject>(const TiledImage &,QJsonObject)>;
void editFilters(QWidget *parent,Document &document,const QString &addKind,const std::function<void()> &notify,const BeautyEditor &beautyEditor={},QSettings *settings=nullptr,Scheduler *scheduler=nullptr);
void adjustmentFields(QFormLayout *form,const QJsonObject &definition,QJsonObject values,const std::function<void(QJsonObject)> &change,const QString &kind={});
QJsonObject editableAdjustmentValues(const QString &kind,QJsonObject values);
bool editParameterLayer(QWidget *parent,std::shared_ptr<Document> document,Snapshot prepared,const std::function<void()> &notify,const std::function<bool()> &contextValid={});
void editStyles(QWidget *parent,Document &document,const std::function<void()> &notify,QSettings &settings,Scheduler &scheduler,QColor foreground=Qt::black);
}
