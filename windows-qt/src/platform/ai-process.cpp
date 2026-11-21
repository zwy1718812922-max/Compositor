#include "ai-process.h"
#include "ai-installation.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcess>
#include <QProcessEnvironment>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <stdexcept>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vector>
#endif
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
#ifdef Q_OS_WIN
class AiProcessTree {
    HANDLE job_=nullptr;
    std::vector<unsigned char> storage_;
    STARTUPINFOEXW startup_{};
public:
    AiProcessTree(){
        job_=CreateJobObjectW(nullptr,nullptr);
        if(!job_)throw std::runtime_error("Cannot create AI process group");
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(!SetInformationJobObject(job_,JobObjectExtendedLimitInformation,&limits,sizeof(limits))){CloseHandle(job_);throw std::runtime_error("Cannot protect AI process group");}
        SIZE_T size=0;InitializeProcThreadAttributeList(nullptr,1,0,&size);storage_.resize(size);
        startup_.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage_.data());
        if(!InitializeProcThreadAttributeList(startup_.lpAttributeList,1,0,&size)){CloseHandle(job_);throw std::runtime_error("Cannot initialize AI process attributes");}
        if(!UpdateProcThreadAttribute(startup_.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_JOB_LIST,&job_,sizeof(job_),nullptr,nullptr)){DeleteProcThreadAttributeList(startup_.lpAttributeList);CloseHandle(job_);throw std::runtime_error("Cannot attach AI process group");}
    }
    ~AiProcessTree(){
        TerminateJobObject(job_,1);QElapsedTimer timeout;timeout.start();JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
        while(QueryInformationJobObject(job_,JobObjectBasicAccountingInformation,&accounting,sizeof(accounting),nullptr)&&accounting.ActiveProcesses&&timeout.elapsed()<10000)Sleep(5);
        CloseHandle(job_);DeleteProcThreadAttributeList(startup_.lpAttributeList);
    }
    void configure(QProcess &process){process.setCreateProcessArgumentsModifier([this](QProcess::CreateProcessArguments *arguments){
        startup_.StartupInfo=*arguments->startupInfo;startup_.StartupInfo.cb=sizeof(startup_);
        arguments->startupInfo=&startup_.StartupInfo;arguments->flags|=EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW;
    });}
};
#endif
static QJsonObject executeAi(const AiConfiguration &configuration,QJsonObject job,const std::function<bool()> &cancelled,const std::function<void(QJsonObject)> &progress){
    const auto task=job.value(s("task")).toString();if(!QStringList{s("status"),s("infer"),s("beautyStatus"),s("beautyAnalyze"),s("beautyInfer"),s("install"),s("beautyInstall")}.contains(task))throw std::runtime_error("Unknown AI task");const auto python=QDir(configuration.root).filePath(s("runtime/python.exe"));if(task!=s("install")&&!QFileInfo::exists(python)){if(task==s("status")||task==s("beautyStatus"))return {{s("installed"),false},{s("ready"),false}};throw std::runtime_error("Local AI runtime is not installed");}const auto script=QDir(configuration.scripts).filePath(task==s("install")?s("install.ps1"):task==s("beautyInstall")?s("beauty-install.py"):task.startsWith(s("beauty"))?s("beauty.py"):s("segment.py"));if(!QFileInfo::exists(script))throw std::runtime_error("AI worker script is missing");if(configuration.cache.isEmpty())throw std::runtime_error("AI cache directory is required");if(!QDir().mkpath(configuration.cache))throw std::runtime_error("AI cache directory is unavailable");
    if(cancelled&&cancelled())throw std::runtime_error("AI operation cancelled");job[s("root")]=QDir(configuration.root).absolutePath();job[s("cacheRoot")]=QDir(configuration.cache).absolutePath();const auto input=QJsonDocument(job).toJson(QJsonDocument::Compact);if(input.size()>192LL*1024*1024)throw std::runtime_error("AI input exceeds transfer budget");QProcess process;
#ifdef Q_OS_WIN
    AiProcessTree processTree;processTree.configure(process);
#endif
    auto environment=QProcessEnvironment::systemEnvironment();environment.remove(s("COMPOSITOR_AUTOMATION_PIPE"));environment.remove(s("COMPOSITOR_AUTOMATION_TOKEN"));environment.insert(s("PYTHONIOENCODING"),s("utf-8"));environment.insert(s("PYTHONDONTWRITEBYTECODE"),s("1"));environment.insert(s("OPENVINO_TELEMETRY_DISABLED"),s("1"));environment.insert(s("TEMP"),QDir(configuration.cache).absolutePath());environment.insert(s("TMP"),QDir(configuration.cache).absolutePath());process.setProcessEnvironment(environment);const auto systemRoot=qEnvironmentVariable("SystemRoot",s("C:/Windows"));if(task==s("install")){process.setProgram(QDir(systemRoot).filePath(s("System32/WindowsPowerShell/v1.0/powershell.exe")));process.setArguments({s("-NoProfile"),s("-ExecutionPolicy"),s("Bypass"),s("-File"),script,s("-Root"),QDir(configuration.root).absolutePath()});}else{process.setProgram(python);process.setArguments({script});}process.setWorkingDirectory(configuration.cache);process.start();auto cleanup=qScopeGuard([&]{if(process.state()!=QProcess::NotRunning){process.kill();process.waitForFinished(5000);}});if(!process.waitForStarted(10000))throw std::runtime_error(process.errorString().toStdString());if(task!=s("install"))process.write(input);process.closeWriteChannel();QByteArray pending,errors;QJsonObject result;bool found=false;QString failure;QElapsedTimer clock;clock.start();
    const auto consume=[&](QByteArray line){if(line.trimmed().isEmpty())return;QJsonParseError error;const auto parsed=QJsonDocument::fromJson(line,&error);if(error.error!=QJsonParseError::NoError||!parsed.isObject())throw std::runtime_error("Invalid AI worker response");const auto message=parsed.object();if(message.contains(s("progress"))&&progress)progress(message);if(message.contains(s("error")))failure=message.value(s("error")).toString();if(message.contains(s("result"))){if(found||!message.value(s("result")).isObject())throw std::runtime_error("Invalid duplicate AI result");result=message.value(s("result")).toObject();found=true;}};
    do{if(cancelled&&cancelled())throw std::runtime_error("AI operation cancelled");if(clock.elapsed()>30LL*60*1000)throw std::runtime_error("AI operation timed out");process.waitForReadyRead(50);pending+=process.readAllStandardOutput();errors+=process.readAllStandardError();if(errors.size()>65536)errors=errors.right(65536);if(pending.size()>192LL*1024*1024)throw std::runtime_error("AI output exceeds transfer budget");qsizetype newline;while((newline=pending.indexOf('\n'))>=0){const auto line=pending.left(newline);pending.remove(0,newline+1);consume(line);}}while(process.state()!=QProcess::NotRunning);pending+=process.readAllStandardOutput();errors+=process.readAllStandardError();if(errors.size()>65536)errors=errors.right(65536);if(pending.size()>192LL*1024*1024)throw std::runtime_error("AI output exceeds transfer budget");for(const auto &line:pending.split('\n'))consume(line);if(!failure.isEmpty())throw std::runtime_error(failure.toStdString());if(process.exitStatus()!=QProcess::NormalExit||process.exitCode()!=0||!found)throw std::runtime_error((s("AI worker failed: ")+QString::fromUtf8(errors.right(4096))).toStdString());return result;
}
QJsonObject runAi(const AiConfiguration &configuration,QJsonObject job,const std::function<bool()> &cancelled,const std::function<void(QJsonObject)> &progress){
    const auto task=job.value(s("task")).toString();if(task==s("install")||task==s("beautyInstall"))return prepareAiInstallation(configuration,std::move(job),cancelled,progress,[&](const AiConfiguration &isolated,QJsonObject prepared){return executeAi(isolated,std::move(prepared),cancelled,progress);});return executeAi(configuration,std::move(job),cancelled,progress);
}
}
