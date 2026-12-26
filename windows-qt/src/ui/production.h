#pragma once
#include "domain/document.h"
#include <QPainterPath>
namespace compositor {
void updateLinkedLayers(Snapshot &snapshot,const QStringList &ids,const QStringList &paths,
                        std::shared_ptr<PagePool> pool,const std::shared_ptr<std::atomic_bool> &cancel);
void applyStudioStep(Snapshot &state,const QJsonObject &op);
void arrangeBoard(Snapshot &snapshot,int columns,int margin,int gap,bool hero);
QList<QStringList> designRows(QString text);
QList<QPainterPath> shapeRegions(const QList<QPainterPath> &paths);
void importSvgShapes(Snapshot &state,const QByteArray &xml,const QString &parent);
void replaceTypeText(Layer &layer,const QString &from,const QString &to);
void styleRange(QJsonObject &p,int start,int length,QJsonObject style);
QStringList printWarnings(const Snapshot &snapshot,double bleedMm=0,bool english=false);
void writePrintPages(const Snapshot &project,const QByteArray &icc,const QString &path,const std::function<bool()> &cancelled,bool boards,int trim);
void writePrintPdf(const Snapshot &snapshot,const QByteArray &icc,const QString &path,const std::function<bool()> &cancelled);
}
