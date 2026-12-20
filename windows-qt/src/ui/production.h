#pragma once
#include "domain/document.h"
namespace compositor {
void updateLinkedLayers(Snapshot &snapshot,const QStringList &ids,const QStringList &paths,
                        std::shared_ptr<PagePool> pool,const std::shared_ptr<std::atomic_bool> &cancel);
void arrangeBoard(Snapshot &snapshot,int columns,int margin,int gap,bool hero);
void styleRange(QJsonObject &p,int start,int length,QJsonObject style);
QStringList printWarnings(const Snapshot &snapshot);
void writePrintPdf(const Snapshot &snapshot,const QByteArray &icc,const QString &path,const std::function<bool()> &cancelled);
}
