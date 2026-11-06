#pragma once
#include "domain/document.h"
#include "persistence/project-store.h"
#include <QStringList>

namespace compositor {
struct PsdImport {Snapshot snapshot;TiledImage preview;QStringList warnings;bool needsConfirmation=false;};
class PsdStore {
public:
    static PsdImport load(const QString &path,std::shared_ptr<PagePool> pool,const QByteArray &fallbackCmykProfile={},const std::function<bool()> &cancelled={},const std::function<void(int)> &progress={},bool includeMergedPreview=false,bool embeddedSource=false,bool previewOnWarnings=true);
    static QStringList save(const QString &path,const Snapshot &snapshot,const std::function<bool()> &cancelled={},const WriteTicket &ticket={});
    static QStringList exportWarnings(const Snapshot &snapshot);
};
}
