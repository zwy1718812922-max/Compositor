#pragma once
#include "psd-metadata.h"
namespace compositor {
struct PsdPattern { QByteArray definition, png; };
QMap<QString,PsdPattern> readPsdPatterns(const psd::Blocks &blocks,QStringList &warnings);
void importPsdPatterns(Layer &layer,const QMap<QString,PsdPattern> &patterns,QStringList &warnings);
QByteArray encodePsdPattern(const QString &id,const QString &name,const QImage &image);
QByteArray exportPsdPatterns(const Snapshot &snapshot);
}
