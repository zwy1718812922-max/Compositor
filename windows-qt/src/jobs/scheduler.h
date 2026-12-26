#pragma once
#include <QFuture>
#include <QThreadPool>
#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QVariant>
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>

namespace compositor {
class Scheduler : public QObject {
public:
    using Cancellation = std::shared_ptr<std::atomic_bool>;
    struct Result { QVariant value; QString error; bool cancelled = false; };
    using Work = std::function<QVariant(const Cancellation &)>;
    using Completion = std::function<void(const Result &)>;
    explicit Scheduler(QObject *parent = nullptr,int concurrency = 2,qint64 budget = 512LL*1024*1024);
    ~Scheduler() override;
    enum class Priority {Background=-1,Normal=0,Interactive=1};
    quint64 submit(const QString &owner,const QString &label,qint64 reservation,Work work,Completion completion,Priority priority=Priority::Normal);
    void cancel(quint64 id);
    void cancelOwner(const QString &owner);
    struct Status {quint64 id;QString owner,label;bool running,cancelled;int progress=-1;QString retryCommand;};
    void track(quint64 id,const QString &retryCommand,std::shared_ptr<std::atomic_int> progress={});
    void dismiss(quint64 id);
    std::vector<Status> tasks()const;
    int pending() const { return int(queue_.size()+active_.size()); }
    qint64 reserved() const { return reserved_; }
    std::function<void()> changed;
    std::function<void(const QString &)> completionError;
private:
    struct Job { quint64 id; QString owner,label; qint64 reservation; Work work; Completion completion; Cancellation cancel;Priority priority; };
    struct Active { std::shared_ptr<Job> job; QFutureWatcher<Result> *watcher; };
    QThreadPool pool_;
    struct Tracking {QString command;std::shared_ptr<std::atomic_int> progress;};
    std::map<quint64,Tracking> tracked_;
    std::deque<Status> failed_;
    std::deque<std::shared_ptr<Job>> queue_;
    std::map<quint64,Active> active_;
    quint64 serial_ = 0;
    int concurrency_;
    qint64 budget_, reserved_ = 0;
    QString lastOwner_;
    bool closing_ = false, pumping_ = false;
    void pump();
    void deliver(const std::shared_ptr<Job> &job,const Result &result);
};
}
