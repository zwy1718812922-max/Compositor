#pragma once
#include "domain/document.h"
#include <QIODevice>
#include <QImage>
#include <QSet>
#include <QSize>
#include <functional>

namespace compositor {
struct ImageExportOptions {
    QString format=QStringLiteral("png");
    int quality=92;
    bool webpLossless=false;
    QSize targetSize={};
    bool proof=true;
};
bool supportsWebpExport();
QImage renderImageExportStrip(const Snapshot &snapshot,QRect rectangle,bool proof,bool white=false);
void writeRenderedImage(QIODevice &device,const Snapshot &snapshot,const ImageExportOptions &options,const std::function<bool()> &cancelled={});
void writeRenderedImage(QIODevice &device,const Snapshot &snapshot,const QString &format,int quality=92,bool proof=true,const std::function<bool()> &cancelled={});
Snapshot selectedLayersExportSnapshot(const Snapshot &snapshot,const QSet<QString> &selectedIds,bool trimTransparent=true,const std::function<bool()> &cancelled={});
qint64 estimateExportBytes(const QImage &previewSample,QSize targetSize,const ImageExportOptions &options);
struct BatchExportItem {
    QString id,name;
    bool isArtboard=false;
};
struct BatchExportPlan {
    QString outputDir;
    QString prefix,suffix;
    QString format=QStringLiteral("png");
    int quality=92;
    bool webpLossless=false;
    bool trimTransparent=true;
    std::vector<double> scales{1.};
    std::vector<BatchExportItem> items;
};
struct BatchExportResult {
    int exportedFiles=0;
    QStringList writtenPaths;
};
QString sanitizeExportFileName(QString name);
BatchExportResult executeBatchExport(const Snapshot &snapshot,const BatchExportPlan &plan,const std::function<void(int done,int total,const QString &currentName)> &progress={},const std::function<bool()> &cancelled={});
}
