#include "studio-language.h"
#include "studio-update.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QSaveFile>

namespace compositor {
static QString s(const char *text){return QString::fromLatin1(text);}
static QString repo(){return s("zwy1718812922-max/Compositor");}
StudioRelease studioRelease(const QJsonObject &entry){
    if(entry.value(s("draft")).toBool()||entry.value(s("prerelease")).toBool())return {};
    auto tag=entry.value(s("tag_name")).toString();
    auto m=QRegularExpression(s("^windows-v([0-9]+\\.[0-9]+\\.[0-9]+)$")).match(tag);
    if(!m.hasMatch())return {};
    auto file=s("PrismPhotoStudio-")+m.captured(1)+s("-x64-Native-Setup.exe");
    auto url=s("https://github.com/")+repo()+s("/releases/download/")+tag+s("/")+file;
    for(auto v:entry.value(s("assets")).toArray()){
        auto a=v.toObject();
        if(a.value(s("name"))!=file||a.value(s("browser_download_url"))!=url)continue;
        auto digest=a.value(s("digest")).toString();
        if(!QRegularExpression(s("^sha256:[0-9a-f]{64}$")).match(digest).hasMatch())return {};
        return {QVersionNumber::fromString(m.captured(1)),QUrl(url),digest.mid(7).toLatin1(),file};
    }
    return {};
}
static void download(QWidget *w,QNetworkAccessManager *manager,const StudioRelease &asset,const QString &folder){
    auto *dialog=new QProgressDialog(QStringLiteral("下载并校验 Windows 安装包"),QStringLiteral("取消"),0,100,w);
    dialog->setAttribute(Qt::WA_DeleteOnClose,false);dialog->setAutoClose(false);dialog->setMinimumDuration(0);
    QNetworkRequest req(asset.url);req.setTransferTimeout(60000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
    auto *reply=manager->get(req);
    QObject::connect(dialog,&QProgressDialog::canceled,reply,&QNetworkReply::abort);
    QObject::connect(reply,&QNetworkReply::downloadProgress,dialog,[reply,dialog](qint64 read,qint64 total){
        if(read>256LL*1024*1024){reply->abort();return;}
        if(total>0)dialog->setValue(int(99*read/total));
    });
    QObject::connect(reply,&QNetworkReply::finished,w,[manager,w,reply,dialog,asset,folder]{
        dialog->hide();dialog->deleteLater();manager->deleteLater();
        if(reply->error()==QNetworkReply::OperationCanceledError)return;
        auto bytes=reply->readAll();
        QDir dir(folder);
        QString path=dir.absoluteFilePath(asset.file);
        QSaveFile out(path);
        if(reply->error()!=QNetworkReply::NoError||!bytes.startsWith("MZ")||
            QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()!=asset.digest||
            !dir.mkpath(s("."))||!out.open(QIODevice::WriteOnly)||out.write(bytes)!=bytes.size()||!out.commit()){
            QMessageBox::warning(w,QStringLiteral("版本管理"),QStringLiteral("下载或校验失败，未更改当前安装。"));return;
        }
        if(QMessageBox::question(w,QStringLiteral("校验通过"),
            studioLabel(w,QStringLiteral("安装 %1 并退出？请先保存工作。旧版本可能无法读取新工程。")).arg(asset.version.toString()),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        if(!w->close())return;
        // Launch the checked NSIS package only after all document close prompts.
        if(!QProcess::startDetached(path,{s("/WAITPID=")+QString::number(QCoreApplication::applicationPid())})){
            w->show();QMessageBox::warning(w,QStringLiteral("版本管理"),QStringLiteral("无法启动安装器。"));
        }
    });
}
void checkStudioRelease(QWidget *owner,bool rollback,bool automatic,const QString &folder){
    auto *manager=new QNetworkAccessManager(owner);
    QNetworkRequest request(QUrl(s("https://api.github.com/repos/")+repo()+s("/releases?per_page=50")));
    request.setTransferTimeout(15000);
    auto *reply=manager->get(request);
    QObject::connect(reply,&QNetworkReply::finished,owner,[owner,manager,reply,rollback,automatic,folder]{
        auto list=QJsonDocument::fromJson(reply->readAll()).array();reply->deleteLater();
        const auto installed=QVersionNumber::fromString(QApplication::applicationVersion());
        QList<StudioRelease> versions;
        for(auto item:list){
            auto release=studioRelease(item.toObject());
            if(release.version.isNull())continue;
            if(rollback?release.version<installed:release.version>installed)versions.append(release);
        }
        std::sort(versions.begin(),versions.end(),[](auto &a,auto &b){return a.version>b.version;});
        if(versions.isEmpty()){
            manager->deleteLater();
            if(!automatic)QMessageBox::information(owner,QStringLiteral("版本管理"),
               list.isEmpty()?QStringLiteral("未取得发布列表。"):QStringLiteral("未找到带可验证摘要的目标版本。"));
            return;
        }
        int index=0;
        if(rollback){
            QStringList options;for(const auto &release:versions)options<<release.version.toString();
            index=options.indexOf(QInputDialog::getItem(owner,QStringLiteral("版本回退"),QStringLiteral("选择历史版本"),options,0,false));
            if(index<0){manager->deleteLater();return;}
        }else if(!automatic&&QMessageBox::question(owner,QStringLiteral("更新"),
                 studioLabel(owner,QStringLiteral("下载并校验 %1？")).arg(versions.first().version.toString()))!=QMessageBox::Yes){manager->deleteLater();return;}
        download(owner,manager,versions[index],folder);
    });
}
}
