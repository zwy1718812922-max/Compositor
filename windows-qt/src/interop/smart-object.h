#pragma once
#include "psd-metadata.h"

namespace compositor {
struct EmbeddedSource { QString name; QByteArray data; std::shared_ptr<QTemporaryFile> storage; };
using EmbeddedSources = QMap<QString, EmbeddedSource>;
EmbeddedSources readEmbeddedSources(const psd::Blocks &blocks);
void importSmartObject(Layer &layer, const psd::Blocks &blocks, const EmbeddedSources &sources, QStringList &warnings);
QByteArray exportSmartObject(const Layer &layer);
QByteArray exportEmbeddedSources(const Snapshot &snapshot);
Snapshot openSmartObject(const Layer &layer, std::shared_ptr<PagePool> pool);
// Replaces all instances of the source in a snapshot as a single undoable edit.
void replaceSmartObject(Snapshot &parent, const QString &layerId, const Snapshot &content, std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
}
