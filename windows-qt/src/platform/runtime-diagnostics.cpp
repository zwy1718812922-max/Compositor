#include "runtime-diagnostics.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSysInfo>
#include <QThread>
#include <QUuid>
#include <atomic>
#include <cstdio>
#include <exception>
#include <mutex>
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#endif

namespace compositor {
namespace {
std::mutex logMutex;
QFile *logFile=nullptr;
QString sessionDirectory;
std::atomic<QtMessageHandler> previousHandler{nullptr};
constexpr qint64 maxLogBytes=2*1024*1024;
constexpr int retainedSessions=20;

#ifdef Q_OS_WIN
// Prepared while healthy. The exception filter never enters Qt or the log mutex.
struct CrashWriter {
    HANDLE request=nullptr,done=nullptr,thread=nullptr;
    HMODULE library=nullptr;
    decltype(&MiniDumpWriteDump) dump=nullptr;
    LPTOP_LEVEL_EXCEPTION_FILTER previous=nullptr;
    std::terminate_handler previousTerminate=nullptr;
    wchar_t reportPath[32768]{},dumpPath[32768]{};
    char version[128]{};
    EXCEPTION_POINTERS *exception=nullptr;
    DWORD workerThread=0;
    volatile LONG faultThread=0,handling=0,stopping=0,active=0;
};
CrashWriter crash;

void writeBytes(HANDLE file,const char *bytes) noexcept {
    if(file==INVALID_HANDLE_VALUE)return;
    DWORD written=0;WriteFile(file,bytes,DWORD(lstrlenA(bytes)),&written,nullptr);FlushFileBuffers(file);
}
DWORD WINAPI crashWorker(void *) {
    WaitForSingleObject(crash.request,INFINITE);
    if(InterlockedCompareExchange(&crash.stopping,0,0))return 0;
    const auto file=CreateFileW(crash.dumpPath,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    BOOL success=FALSE;DWORD error=GetLastError();
    if(file!=INVALID_HANDLE_VALUE){
        MINIDUMP_EXCEPTION_INFORMATION info{DWORD(InterlockedCompareExchange(&crash.faultThread,0,0)),crash.exception,FALSE};
        if(crash.dump){success=crash.dump(GetCurrentProcess(),GetCurrentProcessId(),file,MiniDumpNormal,&info,nullptr,nullptr);error=success?0:GetLastError();}
        else error=ERROR_PROC_NOT_FOUND;
        FlushFileBuffers(file);CloseHandle(file);
        if(!success)DeleteFileW(crash.dumpPath);
    }
    const auto report=CreateFileW(crash.reportPath,FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    char status[128]{};sprintf_s(status,"minidump=%s\r\nwin32_error=%lu\r\n",success?"written":"failed",error);writeBytes(report,status);
    if(report!=INVALID_HANDLE_VALUE)CloseHandle(report);
    SetEvent(crash.done);return 0;
}
LONG WINAPI unhandledException(EXCEPTION_POINTERS *exception) {
    const DWORD currentThread=GetCurrentThreadId();
    if(InterlockedCompareExchange(&crash.handling,1,0)){
        if(!InterlockedCompareExchange(&crash.stopping,0,0)&&currentThread!=DWORD(InterlockedCompareExchange(&crash.faultThread,0,0))&&currentThread!=crash.workerThread&&crash.done)WaitForSingleObject(crash.done,8000);
        return EXCEPTION_EXECUTE_HANDLER;
    }
    crash.exception=exception;InterlockedExchange(&crash.faultThread,LONG(currentThread));
    SYSTEMTIME time{};GetSystemTime(&time);
    char report[1024]{};
    sprintf_s(report,"Prism Photo Studio crash\r\nversion=%s\r\nutc=%04u-%02u-%02uT%02u:%02u:%02uZ\r\npid=%lu\r\nthread=%lu\r\nexception=0x%08lX\r\naddress=%p\r\nminidump=requested (best effort)\r\n",crash.version,time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,GetCurrentProcessId(),currentThread,exception->ExceptionRecord->ExceptionCode,exception->ExceptionRecord->ExceptionAddress);
    const auto file=CreateFileW(crash.reportPath,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    writeBytes(file,report);if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
    SetEvent(crash.request);
    // A damaged process must not hang indefinitely while DbgHelp writes a dump.
    WaitForSingleObject(crash.done,8000);
    return EXCEPTION_EXECUTE_HANDLER;
}
[[noreturn]] void fatalException() noexcept {
    // The CRT may catch an exception raised inside std::terminate and fast-fail
    // before the OS filter runs. Capture that context explicitly instead.
    CONTEXT context{};RtlCaptureContext(&context);
    EXCEPTION_RECORD record{};record.ExceptionCode=0xE0505301;record.ExceptionFlags=EXCEPTION_NONCONTINUABLE;
#if defined(_M_X64)
    record.ExceptionAddress=reinterpret_cast<void *>(context.Rip);
#elif defined(_M_ARM64)
    record.ExceptionAddress=reinterpret_cast<void *>(context.Pc);
#else
    record.ExceptionAddress=reinterpret_cast<void *>(context.Eip);
#endif
    EXCEPTION_POINTERS pointers{&record,&context};unhandledException(&pointers);
    TerminateProcess(GetCurrentProcess(),0xE0505301);
    std::abort();
}
bool startCrashWriter(const QString &directory) {
    const auto report=QDir::toNativeSeparators(QDir(directory).filePath(QStringLiteral("crash.txt")));
    const auto dump=QDir::toNativeSeparators(QDir(directory).filePath(QStringLiteral("crash.dmp")));
    if(report.size()>=32768||dump.size()>=32768)return false;
    wcscpy_s(crash.reportPath,reinterpret_cast<const wchar_t *>(report.utf16()));
    wcscpy_s(crash.dumpPath,reinterpret_cast<const wchar_t *>(dump.utf16()));
    const auto version=QCoreApplication::applicationVersion().toUtf8();strncpy_s(crash.version,version.constData(),_TRUNCATE);
    crash.faultThread=0;crash.workerThread=0;crash.handling=0;crash.stopping=0;crash.active=0;
    crash.library=LoadLibraryExW(L"dbghelp.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(crash.library)crash.dump=reinterpret_cast<decltype(crash.dump)>(GetProcAddress(crash.library,"MiniDumpWriteDump"));
    crash.request=CreateEventW(nullptr,TRUE,FALSE,nullptr);crash.done=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(crash.request&&crash.done)crash.thread=CreateThread(nullptr,0,crashWorker,nullptr,0,&crash.workerThread);
    if(!crash.thread){
        if(crash.request)CloseHandle(crash.request);if(crash.done)CloseHandle(crash.done);
        if(crash.library)FreeLibrary(crash.library);crash.request=nullptr;crash.done=nullptr;crash.library=nullptr;crash.dump=nullptr;crash.thread=nullptr;crash.workerThread=0;return false;
    }
    ULONG stackReserve=64*1024;SetThreadStackGuarantee(&stackReserve);
    crash.previous=SetUnhandledExceptionFilter(unhandledException);
    crash.previousTerminate=std::set_terminate(fatalException);
    InterlockedExchange(&crash.active,1);
    return true;
}
void stopCrashWriter() {
    InterlockedExchange(&crash.active,0);
    SetUnhandledExceptionFilter(crash.previous);std::set_terminate(crash.previousTerminate);
    if(InterlockedCompareExchange(&crash.handling,1,0)){if(crash.done)WaitForSingleObject(crash.done,8000);return;}
    InterlockedExchange(&crash.stopping,1);SetEvent(crash.request);WaitForSingleObject(crash.thread,INFINITE);
    CloseHandle(crash.thread);CloseHandle(crash.request);CloseHandle(crash.done);crash.thread=nullptr;crash.request=nullptr;crash.done=nullptr;crash.workerThread=0;
    if(crash.library)FreeLibrary(crash.library);crash.library=nullptr;crash.dump=nullptr;
}
#endif

void qtMessage(QtMsgType type,const QMessageLogContext &context,const QString &message) {
    const char *level=type==QtWarningMsg?"warning":type==QtCriticalMsg||type==QtFatalMsg?"error":"info";
    if(type!=QtDebugMsg)RuntimeDiagnostics::record(level,type==QtFatalMsg?"qt.fatal":"qt.message",message,{{QStringLiteral("category"),QString::fromUtf8(context.category?context.category:"")}});
    if(auto previous=previousHandler.load())previous(type,context,message);
    else {const auto bytes=message.toLocal8Bit();std::fprintf(stderr,"%s\n",bytes.constData());}
#ifdef Q_OS_WIN
    if(type==QtFatalMsg&&InterlockedCompareExchange(&crash.active,0,0)&&!InterlockedCompareExchange(&crash.stopping,0,0))fatalException();
#endif
}
}

struct RuntimeDiagnostics::State {
    QString directory;
    QFile file;
    std::unique_ptr<QLockFile> lock;
    bool active=false,crashReady=false;
};

RuntimeDiagnostics::RuntimeDiagnostics(const QString &profile):state_(std::make_unique<State>()) {
    const QDir root(QDir(QFileInfo(profile).absoluteFilePath()).filePath(QStringLiteral("Diagnostics")));
    const auto name=QStringLiteral("session-")+QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmsszzz-"))+QUuid::createUuid().toString(QUuid::WithoutBraces);
    state_->directory=root.filePath(name);
    {std::lock_guard guard(logMutex);if(logFile)return;}
    if(!QDir().mkpath(state_->directory))return;
    state_->lock=std::make_unique<QLockFile>(QDir(state_->directory).filePath(QStringLiteral("session.lock")));
    state_->lock->setStaleLockTime(0);
    if(!state_->lock->tryLock())return;
    state_->file.setFileName(QDir(state_->directory).filePath(QStringLiteral("run.jsonl")));
    if(!state_->file.open(QIODevice::WriteOnly|QIODevice::Append))return;
    {std::lock_guard guard(logMutex);logFile=&state_->file;sessionDirectory=state_->directory;state_->active=true;}
    previousHandler=qInstallMessageHandler(qtMessage);
#ifdef Q_OS_WIN
    state_->crashReady=startCrashWriter(state_->directory);
#endif
    record("info","session.start",{},{{QStringLiteral("version"),QCoreApplication::applicationVersion()},{QStringLiteral("qt"),QString::fromLatin1(qVersion())},{QStringLiteral("os"),QSysInfo::prettyProductName()},{QStringLiteral("architecture"),QSysInfo::currentCpuArchitecture()},{QStringLiteral("crashHandler"),state_->crashReady}});
    if(!state_->crashReady)record("warning","crash.handler_unavailable");
    QFile marker(QDir(state_->directory).filePath(QStringLiteral("running")));
    if(marker.open(QIODevice::WriteOnly)){marker.write("running\n");marker.close();}
    else record("warning","session.marker_failed");
    // Only our own inactive session directories are eligible for retention.
    const QRegularExpression pattern(QStringLiteral("^session-[0-9]{8}-[0-9]{9}-[0-9a-f-]{36}$"));
    const auto directories=root.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name|QDir::Reversed);
    int kept=1;
    for(const auto &entry:directories){
        if(entry.isSymLink()||!pattern.match(entry.fileName()).hasMatch()||entry.absoluteFilePath()==state_->directory)continue;
        const QDir old(entry.absoluteFilePath());QLockFile lock(old.filePath(QStringLiteral("session.lock")));lock.setStaleLockTime(0);
        if(!lock.tryLock())continue;
        if(QFile::exists(old.filePath(QStringLiteral("running")))){
            const bool report=QFile::exists(old.filePath(QStringLiteral("crash.txt")));
            record("warning",report?"previous_session.crashed":"previous_session.unfinished",{},{{QStringLiteral("session"),entry.fileName()}});
            QFile::rename(old.filePath(QStringLiteral("running")),old.filePath(QStringLiteral("interrupted")));
        }
        if(++kept>retainedSessions){lock.unlock();QDir(entry.absoluteFilePath()).removeRecursively();}
    }
}

RuntimeDiagnostics::~RuntimeDiagnostics() {
    if(!state_->active)return;
    record("info","session.end");
    qInstallMessageHandler(previousHandler.load());
#ifdef Q_OS_WIN
    if(state_->crashReady)stopCrashWriter();
#endif
    {std::lock_guard guard(logMutex);logFile=nullptr;sessionDirectory.clear();state_->file.close();}
    QFile::remove(QDir(state_->directory).filePath(QStringLiteral("running")));
}
bool RuntimeDiagnostics::available() const {return state_->active;}
QString RuntimeDiagnostics::directory() const {return state_->directory;}
QString RuntimeDiagnostics::currentDirectory() {std::lock_guard guard(logMutex);return sessionDirectory;}
void RuntimeDiagnostics::record(const char *level,const char *event,const QString &message,const QJsonObject &details) noexcept {
    thread_local bool writing=false;
    if(writing)return;
    writing=true;const auto reset=qScopeGuard([&]{writing=false;});
    try {
        std::lock_guard guard(logMutex);if(!logFile||!logFile->isOpen())return;
        QJsonObject value{{QStringLiteral("utc"),QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},{QStringLiteral("level"),QString::fromLatin1(level)},{QStringLiteral("event"),QString::fromLatin1(event)},{QStringLiteral("pid"),double(QCoreApplication::applicationPid())},{QStringLiteral("thread"),QString::number(quintptr(QThread::currentThreadId()),16)}};
        if(!message.isEmpty())value.insert(QStringLiteral("message"),message.left(4096));
        if(!details.isEmpty())value.insert(QStringLiteral("details"),details);
        auto bytes=QJsonDocument(value).toJson(QJsonDocument::Compact);bytes.append('\n');
        if(bytes.size()>16*1024)return;
        if(logFile->size()+bytes.size()>maxLogBytes){
            const auto path=logFile->fileName();logFile->close();
            QFile::remove(path+QStringLiteral(".2"));QFile::rename(path+QStringLiteral(".1"),path+QStringLiteral(".2"));QFile::remove(path+QStringLiteral(".1"));
            const bool rotated=QFile::rename(path,path+QStringLiteral(".1"));
            if(!logFile->open(QIODevice::WriteOnly|(rotated?QIODevice::Append:QIODevice::Truncate)))return;
        }
        if(logFile->write(bytes)!=bytes.size()||!logFile->flush())std::fputs("Prism diagnostic log write failed\n",stderr);
    }catch(...){std::fputs("Prism diagnostic log unavailable\n",stderr);}
}
}
