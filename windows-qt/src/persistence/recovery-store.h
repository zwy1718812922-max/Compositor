#pragma once
#include "domain/document.h"
#include <QLockFile>
#include <QMutex>
#include <memory>

namespace compositor {
class RecoveryStore {
public:
    struct Candidate { QString session,document,path,name; bool previousGeneration = false; int unrankedSlot = -1; };
    explicit RecoveryStore(const QString &profile,qint64 quota = 2LL*1024*1024*1024);
    ~RecoveryStore();
    quint64 epoch(const QString &document);
    void invalidate(const QString &document);
    void checkpoint(const QString &document,const Snapshot &snapshot,quint64 expectedEpoch,
                    const std::function<bool()> &cancelled = {});
    std::vector<Candidate> candidates() const;
    Snapshot recover(const Candidate &candidate,std::shared_ptr<PagePool> pool) const;
    void releaseRecovered(const Candidate &candidate,bool discard);
    void discardOwned(const QString &document);
private:
    QString root_,session_;
    qint64 quota_;
    std::unique_ptr<QLockFile> lock_;
    mutable QMutex mutex_;
    QHash<QString,quint64> epochs_;
    mutable QHash<QString,std::shared_ptr<QLockFile>> claims_;
};
}
