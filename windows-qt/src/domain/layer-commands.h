#pragma once
#include "document.h"
#include <QRectF>
namespace compositor {
enum class LayerAlignment { Left, HorizontalCenter, Right, Top, VerticalCenter, Bottom, DistributeHorizontal, DistributeVertical };
bool layerLocked(const Snapshot &snapshot,const Layer &layer);
bool layerVisible(const Snapshot &snapshot,const Layer &layer);
void canonicalizeLayers(Snapshot &snapshot);
bool applyLayerCommand(Document &document,const QString &command,const QString &parent={},const QString &before={});
bool canAlignLayers(const Snapshot &snapshot,LayerAlignment operation,const QRectF &referenceBounds={});
bool alignLayers(Document &document,LayerAlignment operation,const QRectF &referenceBounds={});
}
