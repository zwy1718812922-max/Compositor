#pragma once
#include "domain/document.h"
#include <functional>

class QSaveFile;

namespace compositor {
class WriteTicket {
public:
    WriteTicket()=default;
    bool valid() const {return bool(state_);}
    bool current() const;
    void protectDestination(const QString &path, const QByteArray &version);
    bool commit(QSaveFile &file) const;
private:
    struct State;
    std::shared_ptr<State> state_;
    quint64 serial_=0;
    QString protectedPath_;
    QByteArray protectedVersion_;
    friend class ProjectStore;
};
class ProjectStore {
public:
    // Scoped to a single worker. Nested reads restore their caller's progress.
    struct Progress {
        explicit Progress(std::shared_ptr<std::atomic_int> percent);
        ~Progress();
        Progress(const Progress &)=delete;
        private: std::shared_ptr<std::atomic_int> previous;
    };
    static void clearSaveCache();
    static int saveCacheBytes();
    static QString pathKey(const QString &path);
    static QByteArray diskVersion(const QString &path);
    static WriteTicket beginWrite(const QString &path);
    static qint64 loadReservation(const QString &path);
    static Snapshot load(const QString &path, std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
    static void save(const QString &path, const Snapshot &snapshot, bool legacy = false,
                     const std::function<bool()> &cancelled = {},const WriteTicket &ticket = {});
    static QJsonObject metadata(const Snapshot &snapshot);
};
}
