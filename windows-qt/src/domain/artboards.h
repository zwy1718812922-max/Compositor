#pragma once
#include "document.h"
#include <QRectF>

namespace compositor {
bool isArtboard(const Layer &layer);
QPointF normalizeArtboards(Snapshot &snapshot);
QString createArtboard(Snapshot &snapshot,QRect rectangle,const QString &background,const QString &copySource={});
void resizeArtboard(Snapshot &snapshot,const QString &id,QRectF rectangle);
void positionArtboard(Snapshot &snapshot,const QString &id,QPointF position);
Snapshot artboardProject(Snapshot snapshot,const QString &id);
}
