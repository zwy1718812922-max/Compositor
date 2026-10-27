#pragma once
#include "document.h"
namespace compositor {
bool layerLocked(const Snapshot &snapshot,const Layer &layer);
bool layerVisible(const Snapshot &snapshot,const Layer &layer);
void canonicalizeLayers(Snapshot &snapshot);
bool applyLayerCommand(Document &document,const QString &command,const QString &parent={},const QString &before={});
}
