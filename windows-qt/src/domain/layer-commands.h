#pragma once
#include "document.h"
#include <QMap>
#include <QRectF>
#include <optional>
namespace compositor {
enum class LayerAlignment { Left, HorizontalCenter, Right, Top, VerticalCenter, Bottom, DistributeHorizontal, DistributeVertical };
struct LayerStyleClipboard {
    QJsonObject styles;
    bool stylesEnabled=true;
    std::optional<double> fillOpacity;
    QMap<QString,QByteArray> patternAttachments;
    bool isEmpty()const{return styles.isEmpty();}
};
bool layerLocked(const Snapshot &snapshot,const Layer &layer);
bool layerVisible(const Snapshot &snapshot,const Layer &layer);
void canonicalizeLayers(Snapshot &snapshot);
bool applyLayerCommand(Document &document,const QString &command,const QString &parent={},const QString &before={});
bool canAlignLayers(const Snapshot &snapshot,LayerAlignment operation,const QRectF &referenceBounds={});
bool alignLayers(Document &document,LayerAlignment operation,const QRectF &referenceBounds={});
LayerStyleClipboard copyLayerStyle(const Snapshot &snapshot,const QString &layerId);
bool pasteLayerStyle(Document &document,const LayerStyleClipboard &clipboard);
bool setLayerLabelColor(Document &document,const QSet<QString> &layerIds,const QString &colorTag);
}
