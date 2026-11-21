#include "domain/document.h"
#include "jobs/scheduler.h"
#include "persistence/project-store.h"
#include "persistence/recovery-store.h"
#include <QCryptographicHash>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QtTest>
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif

using namespace compositor;
namespace {
QString s(const char *text){return QString::fromLatin1(text);}
QByteArray hash(const QString &path){QFile file(path);if(!file.open(QIODevice::ReadOnly))return {};return QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256);}
Snapshot fixture(std::shared_ptr<PagePool> pool){auto state=blankDocument({513,519},pool);QImage pixels(state.size(),QImage::Format_RGBA8888);pixels.fill(QColor(31,71,131,173));state.layers[0].pixels=TiledImage::fromImage(pixels,pool);return state;}
#ifdef Q_OS_WIN
struct HeldFile {HANDLE handle;explicit HeldFile(const QString &path):handle(CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)){}~HeldFile(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}};
#endif
}
class StorageFaultTests:public QObject {
    Q_OBJECT
private slots:
    void canceledWritesKeepExistingFile_data(){QTest::addColumn<int>("at");for(int at:{1,4,30,200,400})QTest::newRow(qPrintable(QString::number(at)))<<at;}
    void canceledWritesKeepExistingFile(){
        QFETCH(int,at);QTemporaryDir directory;auto pool=std::make_shared<PagePool>();const auto original=fixture(pool);const auto path=directory.filePath(s("owned.ccompx"));ProjectStore::save(path,original);const auto before=hash(path);auto changed=original;changed.layers[0].pixels.setPixel(512,518,Qt::red);int calls=0;
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,ProjectStore::save(path,changed,false,[&]{return ++calls>=at;}));QCOMPARE(hash(path),before);QCOMPARE(ProjectStore::load(path,pool).layers[0].pixels.pixelHash(),original.layers[0].pixels.pixelHash());QCOMPARE(QDir(directory.path()).entryList(QDir::Files|QDir::Hidden),QStringList{s("owned.ccompx")});
    }
    void replacementFailurePreservesDestination(){
#ifdef Q_OS_WIN
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();auto state=fixture(pool);const auto path=directory.filePath(s("locked.ccompx"));ProjectStore::save(path,state);const auto before=hash(path);state.layers[0].pixels.setPixel(0,0,Qt::red);
        {HeldFile held(path);QVERIFY(held.handle!=INVALID_HANDLE_VALUE);QVERIFY_THROWS_EXCEPTION(std::runtime_error,ProjectStore::save(path,state));}
        QCOMPARE(hash(path),before);QCOMPARE(QDir(directory.path()).entryList(QDir::Files|QDir::Hidden),QStringList{s("locked.ccompx")});
#endif
    }
    void saveInterleavingsKeepLatestRevision_data(){QTest::addColumn<bool>("close");QTest::newRow("newer-save")<<false;QTest::newRow("closed-document")<<true;}
    void saveInterleavingsKeepLatestRevision(){
        QFETCH(bool,close);QTemporaryDir directory;auto pool=std::make_shared<PagePool>();auto initial=fixture(pool);const auto baseline=pool->stats().pages;
        for(quint32 seed:{7u,30u,127u,520u}){
            const auto path=directory.filePath(QString::number(seed)+s(".ccompx"));ProjectStore::save(path,initial);const auto before=hash(path);std::weak_ptr<Document> lifetime;
            {Scheduler jobs(nullptr,1,128LL*1024*1024);auto document=std::make_shared<Document>(initial);lifetime=document;document->edit(s("First"),[&](Snapshot &state){state.layers[0].pixels.setPixel(0,0,QColor(seed%255,20,30));});const auto first=document->beginSave();const auto oldTicket=ProjectStore::beginWrite(path);std::weak_ptr<Document> weak=document;auto gate=std::make_shared<QSemaphore>();int firstCalls=0,secondCalls=0;bool latestSaved=false;
                const auto firstJob=jobs.submit(document->id(),s("First save"),8LL*1024*1024,[first,oldTicket,path,gate](const Scheduler::Cancellation &cancel)->QVariant{while(!cancel->load()&&!gate->tryAcquire(1,10)){}if(cancel->load())return false;ProjectStore::save(path,first.snapshot,false,[&]{return cancel->load();},oldTicket);return true;},[&firstCalls,weak,first,path](const Scheduler::Result &result){++firstCalls;if(auto current=weak.lock()){if(!result.cancelled&&result.error.isEmpty())current->completeSave(first,path);else current->cancelSave(first);}});
                document->edit(s("Latest"),[&](Snapshot &state){state.layers[0].pixels.setPixel(1,1,QColor(17,seed%255,71));});const auto latest=document->beginSave();const auto newest=ProjectStore::beginWrite(path);const auto expected=document->snapshot().layers[0].pixels.pixelHash();
                jobs.submit(document->id(),s("Latest save"),8LL*1024*1024,[latest,newest,path](const Scheduler::Cancellation &cancel)->QVariant{ProjectStore::save(path,latest.snapshot,false,[&]{return cancel->load();},newest);return true;},[&secondCalls,&latestSaved,weak,latest,path](const Scheduler::Result &result){++secondCalls;if(auto current=weak.lock()){if(!result.cancelled&&result.error.isEmpty())latestSaved=current->completeSave(latest,path);else current->cancelSave(latest);}});
                if(close){jobs.cancelOwner(document->id());document.reset();}else if(seed&1)jobs.cancel(firstJob);gate->release();QTRY_COMPARE_WITH_TIMEOUT(jobs.pending(),0,5000);QCOMPARE(jobs.reserved(),qint64(0));QCOMPARE(firstCalls,1);QCOMPARE(secondCalls,1);
                if(close){QVERIFY(lifetime.expired());QCOMPARE(hash(path),before);QVERIFY(!latestSaved);}else{QVERIFY(latestSaved);QVERIFY(!document->dirty());QVERIFY(!document->isSaving());QCOMPARE(ProjectStore::load(path,pool).layers[0].pixels.pixelHash(),expected);}
            }
            QVERIFY(lifetime.expired());QCOMPARE(pool->stats().pages,baseline);
        }
    }
    void canceledCheckpointAndJournalFailureKeepRecoverableState(){
        QTemporaryDir profile;auto pool=std::make_shared<PagePool>();const auto original=fixture(pool);Document document(original,true);
        {RecoveryStore store(profile.path());store.checkpoint(document.id(),original,store.epoch(document.id()));QDirIterator journals(profile.path(),{s("*.journal")},QDir::Files,QDirIterator::Subdirectories);QVERIFY(journals.hasNext());const auto journal=journals.next();const auto before=hash(journal);auto changed=original;changed.layers[0].pixels.setPixel(0,0,Qt::red);int calls=0;
            QVERIFY_THROWS_EXCEPTION(std::runtime_error,store.checkpoint(document.id(),changed,store.epoch(document.id()),[&]{return ++calls>100;}));QCOMPARE(hash(journal),before);
#ifdef Q_OS_WIN
            {HeldFile held(journal);QVERIFY(held.handle!=INVALID_HANDLE_VALUE);QVERIFY_THROWS_EXCEPTION(std::runtime_error,store.checkpoint(document.id(),changed,store.epoch(document.id())));}QCOMPARE(hash(journal),before);
#endif
        }
        RecoveryStore reopened(profile.path());const auto candidates=reopened.candidates();QCOMPARE(candidates.size(),size_t(1));const auto recovered=reopened.recover(candidates[0],pool);QCOMPARE(recovered.layers[0].pixels.pixelHash(),original.layers[0].pixels.pixelHash());reopened.releaseRecovered(candidates[0],false);
    }
    void abruptExitAndDamagedLatestGeneration(){
        QTemporaryDir profile;QProcess child;child.start(QCoreApplication::applicationDirPath()+s("/recovery_fixture.exe"),{profile.path()});QVERIFY(child.waitForStarted());QVERIFY(child.waitForFinished(10000));QCOMPARE(child.exitCode(),23);RecoveryStore store(profile.path());auto candidates=store.candidates();QCOMPARE(candidates.size(),size_t(1));const auto latest=candidates[0].path;
        {QFile damage(latest);QVERIFY(damage.open(QIODevice::WriteOnly|QIODevice::Truncate));QCOMPARE(damage.write("torn"),qint64(4));}candidates=store.candidates();QCOMPARE(candidates.size(),size_t(1));QVERIFY(candidates[0].previousGeneration);auto pool=std::make_shared<PagePool>();const auto recovered=store.recover(candidates[0],pool);QCOMPARE(recovered.layers[0].pixels.pixel(1,1),QColor(Qt::red));store.releaseRecovered(candidates[0],false);
    }
    void recoveryRejectsExternalRootAndSymlinks(){
        QTemporaryDir profile,external;auto pool=std::make_shared<PagePool>();const auto original=fixture(pool);
        const auto extPath=external.filePath(s("escaped.ccompx"));ProjectStore::save(extPath,original);
        Document doc(original,true);
        {RecoveryStore writer(profile.path());writer.checkpoint(doc.id(),original,writer.epoch(doc.id()));}
        RecoveryStore store(profile.path());const auto candidates=store.candidates();QCOMPARE(candidates.size(),size_t(1));
        auto escapedSession=candidates[0];escapedSession.session=external.path();escapedSession.path=extPath;
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,store.recover(escapedSession,pool));
        auto escapedPath=candidates[0];escapedPath.path=extPath;
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,store.recover(escapedPath,pool));
        auto badId=candidates[0];badId.document=s("../escape");
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,store.recover(badId,pool));
        const auto linkPath=QDir(candidates[0].session).filePath(s("symlink-escape.lnk"));
        if(QFile::link(extPath,linkPath)){
            auto symCandidate=candidates[0];symCandidate.path=linkPath;
            QVERIFY(QFileInfo(linkPath).isSymLink());
            QVERIFY_THROWS_EXCEPTION(std::runtime_error,store.recover(symCandidate,pool));
        }
        QTemporaryDir otherProfile;RecoveryStore otherStore(otherProfile.path());
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,otherStore.recover(candidates[0],pool));
        auto missingSession=candidates[0];missingSession.session=QDir(profile.path()).filePath(s("Recovery/does-not-exist"));missingSession.path=QDir(missingSession.session).filePath(s("missing.ccompx"));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,store.recover(missingSession,pool));
        const auto blockedRoot=otherProfile.filePath(s("blocked-file"));{QFile f(blockedRoot);QVERIFY(f.open(QIODevice::WriteOnly));f.write("x");}
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,RecoveryStore{blockedRoot});
    }
};
QTEST_GUILESS_MAIN(StorageFaultTests)
#include "storage-fault-tests.moc"
