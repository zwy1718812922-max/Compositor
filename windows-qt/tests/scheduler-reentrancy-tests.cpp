#include "jobs/scheduler.h"
#include <QSemaphore>
#include <QtTest>
#include <atomic>

using compositor::Scheduler;

static Scheduler::Work hold(const std::shared_ptr<QSemaphore> &release){
    return [release](const Scheduler::Cancellation &cancel)->QVariant{
        while(!cancel->load()&&!release->tryAcquire(1,10)){}
        return true;
    };
}

class SchedulerReentrancyTests:public QObject {
    Q_OBJECT
private slots:
    void cancelledCompletionCanCancelQueuedWork_data(){
        QTest::addColumn<bool>("byOwner");
        QTest::newRow("cancel")<<false;
        QTest::newRow("cancel-owner")<<true;
    }
    void cancelledCompletionCanCancelQueuedWork(){
        QFETCH(bool,byOwner);
        Scheduler scheduler(nullptr,1,1024);
        auto release=std::make_shared<QSemaphore>();
        int blockerCompletions=0,firstCompletions=0,secondCompletions=0;
        std::atomic_int cancelledRuns=0;
        const auto blocker=scheduler.submit(QStringLiteral("blocker"),QStringLiteral("Hold admission"),1024,hold(release),[&](const auto &){++blockerCompletions;});
        quint64 second=0;
        const auto first=scheduler.submit(QStringLiteral("first"),QStringLiteral("Cancel from completion"),1024,[&](const auto &)->QVariant{++cancelledRuns;return true;},[&](const auto &result){
            ++firstCompletions;QVERIFY(result.cancelled);
            if(byOwner)scheduler.cancelOwner(QStringLiteral("second"));else scheduler.cancel(second);
        });
        second=scheduler.submit(QStringLiteral("second"),QStringLiteral("Queued cancellation"),1024,[&](const auto &)->QVariant{++cancelledRuns;return true;},[&](const auto &result){++secondCompletions;QVERIFY(result.cancelled);});
        scheduler.cancel(first);
        QCOMPARE(firstCompletions,1);QCOMPARE(secondCompletions,1);
        QCOMPARE(cancelledRuns.load(),0);QCOMPARE(scheduler.pending(),1);QCOMPARE(scheduler.reserved(),qint64(1024));
        scheduler.cancel(first);scheduler.cancel(second);scheduler.cancelOwner(QStringLiteral("second"));
        QCOMPARE(firstCompletions,1);QCOMPARE(secondCompletions,1);
        scheduler.cancel(blocker);
        QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,5000);
        QCOMPARE(blockerCompletions,1);QCOMPARE(scheduler.reserved(),qint64(0));
    }
    void cancelledCompletionCanSubmitAndPreserveAdmissionOrder(){
        Scheduler scheduler(nullptr,1,1024);
        auto release=std::make_shared<QSemaphore>();
        QStringList completed;
        bool withinBudget=true;
        scheduler.changed=[&]{withinBudget&=scheduler.reserved()>=0&&scheduler.reserved()<=1024;};
        scheduler.submit(QStringLiteral("same"),QStringLiteral("Hold admission"),1024,hold(release),[&](const auto &result){QVERIFY(!result.cancelled);completed.append(QStringLiteral("blocker"));});
        const auto enqueue=[&](const QString &owner,const QString &label,Scheduler::Priority priority=Scheduler::Priority::Normal){
            return scheduler.submit(owner,label,1024,[](const auto &)->QVariant{return true;},[&,label](const auto &result){QVERIFY(!result.cancelled);QVERIFY(result.error.isEmpty());completed.append(label);},priority);
        };
        const auto cancelled=scheduler.submit(QStringLiteral("cancelled"),QStringLiteral("Submit from completion"),1024,[](const auto &)->QVariant{return true;},[&](const auto &result){
            QVERIFY(result.cancelled);
            enqueue(QStringLiteral("same"),QStringLiteral("same-second"));
            enqueue(QStringLiteral("same"),QStringLiteral("interactive"),Scheduler::Priority::Interactive);
            QCOMPARE(scheduler.reserved(),qint64(1024));
        });
        enqueue(QStringLiteral("same"),QStringLiteral("same-first"));
        enqueue(QStringLiteral("other"),QStringLiteral("other"));
        scheduler.cancel(cancelled);
        QCOMPARE(scheduler.pending(),5);QVERIFY(completed.isEmpty());
        release->release();
        QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,5000);
        const QStringList expected{QStringLiteral("blocker"),QStringLiteral("interactive"),QStringLiteral("other"),QStringLiteral("same-first"),QStringLiteral("same-second")};
        QCOMPARE(completed,expected);QVERIFY(withinBudget);QCOMPARE(scheduler.reserved(),qint64(0));
    }
    void finishedCompletionCanCancelAndReplaceQueuedWork(){
        Scheduler scheduler(nullptr,1,1024);
        auto release=std::make_shared<QSemaphore>();
        int finished=0,cancelled=0,replacement=0;
        std::atomic_int cancelledRuns=0;
        scheduler.submit(QStringLiteral("first"),QStringLiteral("Finish and replace"),1024,hold(release),[&](const auto &result){
            ++finished;QVERIFY(!result.cancelled);
            scheduler.cancelOwner(QStringLiteral("queued"));
            scheduler.submit(QStringLiteral("replacement"),QStringLiteral("Replacement"),1024,[](const auto &)->QVariant{return true;},[&](const auto &outcome){++replacement;QVERIFY(!outcome.cancelled);QVERIFY(outcome.error.isEmpty());});
        });
        scheduler.submit(QStringLiteral("queued"),QStringLiteral("Cancelled before execution"),1024,[&](const auto &)->QVariant{++cancelledRuns;return true;},[&](const auto &result){++cancelled;QVERIFY(result.cancelled);});
        release->release();
        QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,5000);
        QCOMPARE(finished,1);QCOMPARE(cancelled,1);QCOMPARE(replacement,1);QCOMPARE(cancelledRuns.load(),0);QCOMPARE(scheduler.reserved(),qint64(0));
    }
};

QTEST_GUILESS_MAIN(SchedulerReentrancyTests)
#include "scheduler-reentrancy-tests.moc"
