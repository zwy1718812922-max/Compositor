#include "platform/runtime-diagnostics.h"
#include "jobs/scheduler.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>
#include <thread>
#include <vector>
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#endif

using compositor::RuntimeDiagnostics;
static QByteArray read(const QString &path){QFile file(path);if(!file.open(QIODevice::ReadOnly))return {};return file.readAll();}
static QStringList sessions(const QString &profile){return QDir(QDir(profile).filePath(QStringLiteral("Diagnostics"))).entryList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name);}
static QString sessionPath(const QString &profile,const QString &session){return QDir(profile).filePath(QStringLiteral("Diagnostics/")+session);}

class DiagnosticsTests:public QObject {
    Q_OBJECT
private slots:
    void normalAndConcurrentLogging(){
        QTemporaryDir profile;QVERIFY(profile.isValid());QString path;
        {
            RuntimeDiagnostics diagnostics(profile.path());QVERIFY(diagnostics.available());path=diagnostics.directory();
            QCOMPARE(RuntimeDiagnostics::currentDirectory(),path);
            RuntimeDiagnostics::record("error","fixture.error",QStringLiteral("错误\nquoted \"text\""));
            qWarning("fixture Qt warning");
            std::vector<std::thread> workers;
            for(int i=0;i<4;++i)workers.emplace_back([]{for(int j=0;j<100;++j)RuntimeDiagnostics::record("info","fixture.thread");});
            for(auto &worker:workers)worker.join();
            compositor::Scheduler scheduler;bool delivered=false;
            scheduler.submit(QStringLiteral("fixture"),QStringLiteral("fixture failure"),1,[](const auto &)->QVariant{throw std::runtime_error("worker error");},[&](const auto &){delivered=true;throw std::runtime_error("completion error");});
            QTRY_VERIFY(delivered);
        }
        QVERIFY(RuntimeDiagnostics::currentDirectory().isEmpty());QVERIFY(!QFile::exists(QDir(path).filePath(QStringLiteral("running"))));
        const auto bytes=read(QDir(path).filePath(QStringLiteral("run.jsonl")));int threads=0;
        for(const auto &line:bytes.split('\n')){if(line.isEmpty())continue;QJsonParseError error;const auto object=QJsonDocument::fromJson(line,&error).object();QCOMPARE(error.error,QJsonParseError::NoError);if(object.value(QStringLiteral("event")).toString()==QStringLiteral("fixture.thread"))++threads;QVERIFY(!object.contains(QStringLiteral("durationMs")));}
        QCOMPARE(threads,400);QVERIFY(bytes.contains("session.start"));QVERIFY(bytes.contains("session.end"));QVERIFY(bytes.contains("qt.message"));QVERIFY(bytes.contains("task.failed"));QVERIFY(bytes.contains("task.completion_failed"));
    }
    void boundedRotationAndRetention(){
        QTemporaryDir profile;QVERIFY(profile.isValid());QString path;
        {RuntimeDiagnostics diagnostics(profile.path());path=diagnostics.directory();for(int i=0;i<2200;++i)RuntimeDiagnostics::record("warning","fixture.large",QString(4096,QLatin1Char('x')));}
        const QDir dir(path);QVERIFY(QFile::exists(dir.filePath(QStringLiteral("run.jsonl.2"))));
        for(const auto &file:dir.entryInfoList({QStringLiteral("run.jsonl*")},QDir::Files))QVERIFY(file.size()<=2*1024*1024);
        const auto unrelated=QDir(profile.path()).filePath(QStringLiteral("Diagnostics/my-files"));QVERIFY(QDir().mkpath(unrelated));
        for(int i=0;i<22;++i){RuntimeDiagnostics diagnostics(profile.path());QVERIFY(diagnostics.available());}
        QCOMPARE(sessions(profile.path()).size(),21);QVERIFY(QDir(unrelated).exists());
    }
    void unavailableDirectory(){
        QTemporaryDir profile;const auto blocked=QDir(profile.path()).filePath(QStringLiteral("blocked"));QFile file(blocked);QVERIFY(file.open(QIODevice::WriteOnly));file.close();
        RuntimeDiagnostics diagnostics(blocked);QVERIFY(!diagnostics.available());RuntimeDiagnostics::record("error","ignored");QVERIFY(RuntimeDiagnostics::currentDirectory().isEmpty());
    }
    void interruptedAndActiveSessions(){
        QTemporaryDir profile;QProcess child;child.start(QCoreApplication::applicationFilePath(),{QStringLiteral("--child"),QStringLiteral("hold"),profile.path()});QVERIFY(child.waitForStarted());QVERIFY(child.waitForReadyRead(10000));QVERIFY(child.readAllStandardOutput().contains("ready"));
        const auto first=sessions(profile.path()).first();
        {RuntimeDiagnostics diagnostics(profile.path());QVERIFY(!read(QDir(diagnostics.directory()).filePath(QStringLiteral("run.jsonl"))).contains("previous_session"));}
        child.kill();QVERIFY(child.waitForFinished(10000));
        {RuntimeDiagnostics diagnostics(profile.path());const auto bytes=read(QDir(diagnostics.directory()).filePath(QStringLiteral("run.jsonl")));QVERIFY(bytes.contains("previous_session.unfinished"));QVERIFY(bytes.contains(first.toUtf8()));}
        {RuntimeDiagnostics diagnostics(profile.path());QVERIFY(!read(QDir(diagnostics.directory()).filePath(QStringLiteral("run.jsonl"))).contains("previous_session"));}
    }
    void crashReports_data(){QTest::addColumn<QString>("mode");QTest::newRow("seh")<<QStringLiteral("seh");QTest::newRow("worker-seh")<<QStringLiteral("worker-seh");QTest::newRow("terminate")<<QStringLiteral("terminate");QTest::newRow("fatal")<<QStringLiteral("fatal");}
    void crashReports(){
#ifdef Q_OS_WIN
        QFETCH(QString,mode);QTemporaryDir profile;QProcess child;child.start(QCoreApplication::applicationFilePath(),{QStringLiteral("--child"),mode,profile.path()});QVERIFY(child.waitForStarted());QVERIFY(child.waitForFinished(20000));QVERIFY(child.exitStatus()==QProcess::CrashExit||child.exitCode()!=0);
        const auto dirs=sessions(profile.path());QCOMPARE(dirs.size(),1);const QDir directory(sessionPath(profile.path(),dirs.first()));
        const auto report=read(directory.filePath(QStringLiteral("crash.txt")));QVERIFY2(report.contains("minidump=written"),report.constData());QVERIFY(report.contains("version=diagnostics-test"));
        const auto dump=read(directory.filePath(QStringLiteral("crash.dmp")));QVERIFY(dump.startsWith("MDMP"));QVERIFY(dump.size()>=sizeof(MINIDUMP_HEADER));
        MINIDUMP_HEADER header{};memcpy(&header,dump.constData(),sizeof(header));bool exceptionFound=false;
        for(ULONG i=0;i<header.NumberOfStreams;++i){const quint64 offset=quint64(header.StreamDirectoryRva)+i*sizeof(MINIDUMP_DIRECTORY);QVERIFY(offset+sizeof(MINIDUMP_DIRECTORY)<=quint64(dump.size()));MINIDUMP_DIRECTORY stream{};memcpy(&stream,dump.constData()+offset,sizeof(stream));if(stream.StreamType!=ExceptionStream)continue;QVERIFY(quint64(stream.Location.Rva)+sizeof(MINIDUMP_EXCEPTION_STREAM)<=quint64(dump.size()));MINIDUMP_EXCEPTION_STREAM exception{};memcpy(&exception,dump.constData()+stream.Location.Rva,sizeof(exception));QCOMPARE(exception.ExceptionRecord.ExceptionCode,mode.contains(QStringLiteral("seh"))?ULONG32(EXCEPTION_ACCESS_VIOLATION):ULONG32(0xE0505301));QVERIFY(report.contains(QByteArray("thread=")+QByteArray::number(exception.ThreadId)+"\r\n"));exceptionFound=true;}
        QVERIFY(exceptionFound);QVERIFY(QFile::exists(directory.filePath(QStringLiteral("running"))));QVERIFY(!read(directory.filePath(QStringLiteral("run.jsonl"))).contains("session.end"));
        {RuntimeDiagnostics diagnostics(profile.path());QVERIFY(read(QDir(diagnostics.directory()).filePath(QStringLiteral("run.jsonl"))).contains("previous_session.crashed"));}
#else
        QSKIP("Windows minidumps");
#endif
    }
    void repeatedLifecycleWithConcurrentLogging(){
        QTemporaryDir profile;QVERIFY(profile.isValid());
        std::atomic_bool stop{false};
        std::vector<std::thread> writers;
        for(int t=0;t<3;++t)writers.emplace_back([&stop,t]{
            int n=0;while(!stop.load(std::memory_order_relaxed)){RuntimeDiagnostics::record("info","lifecycle.tick",QString::number(t*10000+(++n)));if((n&31)==0)std::this_thread::yield();}
        });
        QStringList created;
        for(int cycle=0;cycle<5;++cycle){
            RuntimeDiagnostics diagnostics(profile.path());QVERIFY(diagnostics.available());
            created<<diagnostics.directory();
            QCOMPARE(RuntimeDiagnostics::currentDirectory(),diagnostics.directory());
            RuntimeDiagnostics::record("info","lifecycle.cycle",QString::number(cycle));
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
        stop.store(true,std::memory_order_relaxed);
        for(auto &w:writers)w.join();
        QVERIFY(RuntimeDiagnostics::currentDirectory().isEmpty());
        for(const auto &dir:created){
            QVERIFY(!QFile::exists(QDir(dir).filePath(QStringLiteral("running"))));
            const auto bytes=read(QDir(dir).filePath(QStringLiteral("run.jsonl")));
            QVERIFY(bytes.contains("session.start"));QVERIFY(bytes.contains("session.end"));
            for(const auto &line:bytes.split('\n')){if(line.isEmpty())continue;QJsonParseError err;QJsonDocument::fromJson(line,&err);QCOMPARE(err.error,QJsonParseError::NoError);}
        }
    }
};

int main(int argc,char **argv){
    QCoreApplication application(argc,argv);application.setApplicationVersion(QStringLiteral("diagnostics-test"));
    const auto args=application.arguments();
    if(args.size()==4&&args[1]==QStringLiteral("--child")){
#ifdef Q_OS_WIN
        SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
#endif
        RuntimeDiagnostics diagnostics(args[3]);if(!diagnostics.available())return 9;
        if(args[2]==QStringLiteral("hold")){std::puts("ready");std::fflush(stdout);return application.exec();}
        if(args[2]==QStringLiteral("fatal"))qFatal("fixture fatal");
        if(args[2]==QStringLiteral("terminate"))std::terminate();
#ifdef Q_OS_WIN
        if(args[2]==QStringLiteral("worker-seh")){std::thread worker([]{RaiseException(EXCEPTION_ACCESS_VIOLATION,EXCEPTION_NONCONTINUABLE,0,nullptr);});worker.join();}
        else RaiseException(EXCEPTION_ACCESS_VIOLATION,EXCEPTION_NONCONTINUABLE,0,nullptr);
#endif
        return 8;
    }
    DiagnosticsTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "diagnostics-tests.moc"
