#include "ai-installation.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QTemporaryDir>
#include <QThread>
#include <QUuid>
#include <stdexcept>
#include <vector>

namespace compositor {
namespace {
QString s(const char *value){return QString::fromLatin1(value);}
void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
void check(const std::function<bool()> &cancelled){if(cancelled&&cancelled())throw std::runtime_error("AI operation cancelled");}
void copyTree(const QString &from,const QString &to,const std::function<bool()> &cancelled){
    check(cancelled);const QFileInfo info(from);require(!info.isSymLink(),"AI preparation cannot follow linked files or directories");
    if(info.isDir()){require(QDir().mkpath(to),"Cannot create AI staging directory");for(const auto &entry:QDir(from).entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System))copyTree(entry.absoluteFilePath(),QDir(to).filePath(entry.fileName()),cancelled);}
    else require(info.isFile()&&QFile::copy(from,to),"Cannot copy existing AI component into staging");
}
void verifyDestination(const QString &root,const QString &relative){
    QString current=root;for(const auto &part:relative.split(QLatin1Char('/'))){current=QDir(current).filePath(part);require(!QFileInfo(current).isSymLink(),"AI installation cannot replace a linked component directory");}
}
}
QJsonObject prepareAiInstallation(const AiConfiguration &configuration,QJsonObject job,const std::function<bool()> &cancelled,const std::function<void(QJsonObject)> &progress,const std::function<QJsonObject(const AiConfiguration &,QJsonObject)> &execute){
    check(cancelled);const bool beauty=job.value(s("task"))==s("beautyInstall");
    require(QDir().mkpath(configuration.root),"Cannot create AI component root");const auto root=QDir(configuration.root).canonicalPath();require(!root.isEmpty()&&!QDir(root).isRoot(),"Invalid AI component root");
    QLockFile lock(QDir(root).filePath(s(".compositor-prepare.lock")));require(lock.tryLock(),"Another AI preparation is using this component root");
    QTemporaryDir staging(QDir(root).filePath(s(".prepare-XXXXXX")));require(staging.isValid(),"Cannot create owned AI preparation directory");const auto stage=staging.path();require(QFileInfo(stage).absolutePath()==root&&QDir(stage).canonicalPath().startsWith(root+QLatin1Char('/')),"AI staging escaped its owned root");
    QFile owner(QDir(stage).filePath(s("owner.json")));require(owner.open(QIODevice::WriteOnly),"Cannot record AI preparation ownership");owner.write(QJsonDocument(QJsonObject{{s("root"),root},{s("task"),job.value(s("task"))},{s("stage"),stage}}).toJson());owner.close();
    const auto removeOwned=[&]{for(int attempt=0;attempt<7;++attempt){if(staging.remove())return true;if(attempt<6)QThread::msleep(20UL<<attempt);}return false;};
    try{
    if(progress)progress({{s("progress"),0},{s("stage"),QStringLiteral("正在准备独立组件工作区…")}});
    if(beauty){
        verifyDestination(root,s("runtime"));copyTree(QDir(root).filePath(s("runtime")),QDir(stage).filePath(s("runtime")),cancelled);
        for(const auto &relative:{s("models/beauty-v1"),s("cache/beauty-wheels")}){verifyDestination(root,relative);const auto source=QDir(root).filePath(relative);if(QFileInfo::exists(source))copyTree(source,QDir(stage).filePath(relative),cancelled);}
    }
    AiConfiguration isolated{stage,configuration.scripts,QDir(stage).filePath(s("temporary"))};auto result=execute(isolated,std::move(job));check(cancelled);require(result.value(s("installed")).toBool(),"AI worker did not prepare the requested components");
    struct Publication{QString relative;bool previous=false,published=false;};std::vector<Publication> entries{{s("runtime")}};if(beauty){entries.push_back({s("models/beauty-v1")});if(QFileInfo::exists(QDir(stage).filePath(s("cache/beauty-wheels"))))entries.push_back({s("cache/beauty-wheels")});}
    const auto previous=QDir(stage).filePath(s("previous"));bool hasPrevious=false;
    try{
        for(auto &entry:entries){check(cancelled);verifyDestination(root,entry.relative);const auto source=QDir(stage).filePath(entry.relative),target=QDir(root).filePath(entry.relative),backup=QDir(previous).filePath(entry.relative);require(QFileInfo(source).isDir(),"AI worker did not prepare a complete component directory");require(QDir().mkpath(QFileInfo(target).absolutePath()),"Cannot create AI component parent");
            if(QFileInfo::exists(target)){require(QFileInfo(target).isDir()&&QDir().mkpath(QFileInfo(backup).absolutePath())&&QDir().rename(target,backup),"Cannot preserve previous AI component; it may be in use");entry.previous=true;hasPrevious=true;}
            require(QDir().rename(source,target),"Cannot publish prepared AI component");entry.published=true;
        }
        check(cancelled);
        if(hasPrevious){const auto backup=QDir(root).filePath(s("ai-backup-")+QUuid::createUuid().toString(QUuid::WithoutBraces));require(QDir().rename(previous,backup),"Cannot retain previous AI components");result[s("previousComponents")]=backup;}
    }catch(...){
        bool restored=true;for(auto it=entries.rbegin();it!=entries.rend();++it){const auto target=QDir(root).filePath(it->relative),prepared=QDir(stage).filePath(it->relative),backup=QDir(previous).filePath(it->relative);if(it->published&&!QDir().rename(target,prepared))restored=false;if(it->previous&&!QDir().rename(backup,target))restored=false;}
        if(!restored){staging.setAutoRemove(false);throw std::runtime_error((s("AI component rollback needs attention; preserved preparation: ")+stage).toStdString());}throw;
    }
    // Only this newly created, owned directory is removed. Old components have
    // been restored after failure or retained as an explicit backup after success.
    if(!removeOwned()){staging.setAutoRemove(false);throw std::runtime_error((s("AI components published, but owned staging cleanup failed: ")+stage).toStdString());}return result;
    }catch(const std::exception &e){if(staging.autoRemove()&&!removeOwned()){staging.setAutoRemove(false);throw std::runtime_error((QString::fromUtf8(e.what())+s(" (owned staging could not be removed: ")+stage+s(")")).toStdString());}throw;}catch(...){if(staging.autoRemove()&&!removeOwned()){staging.setAutoRemove(false);throw std::runtime_error((s("AI preparation failed; owned staging could not be removed: ")+stage).toStdString());}throw;}
}
}
