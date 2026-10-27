#include "domain/document.h"
#include "interop/image-export.h"
#include "jobs/scheduler.h"
#include "persistence/project-store.h"
#include "ui/quick-adjust-dialog.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QSaveFile>
#include <QThread>
#include <QTimer>
#include <cstdio>

using namespace compositor;
static QString s(const char *value){return QString::fromLatin1(value);}
static void require(bool condition,const char *message){if(!condition)throw std::runtime_error(message);}
static QByteArray fileHash(const QString &path){QFile file(path);require(file.open(QIODevice::ReadOnly),"Cannot hash adjustment input");QCryptographicHash hash(QCryptographicHash::Sha256);while(!file.atEnd())hash.addData(file.read(1024*1024));return hash.result().toHex();}
static void released(const std::shared_ptr<PagePool> &pool){pool->trim();const auto stats=pool->stats();require(!stats.pages&&!stats.resident&&!stats.disk&&!stats.pendingDeletes,"Adjustment pages/backing were not released");}
int main(int argc,char **argv){QApplication application(argc,argv);application.setQuitOnLastWindowClosed(false);try{
    const auto args=application.arguments();require(args.size()==3,"Provide a generated 96MP project and a new output directory");const auto input=args[1],output=args[2];require(!QFileInfo::exists(output)&&QDir().mkpath(output),"Output must be a new directory");const auto path=[&](const char *name){return QDir(output).filePath(s(name));};
    QJsonObject report;QElapsedTimer timer;timer.start();const auto stamp=[&](const char *stage){report[s(stage)]=timer.restart();std::printf("%s\n",stage);std::fflush(stdout);};const auto inputHash=fileHash(input);auto pool=std::make_shared<PagePool>();QByteArray adjustedHash;QJsonObject originalProperties,layerProperties;
    {
        auto document=std::make_shared<Document>(ProjectStore::load(input,pool));const auto &original=document->snapshot();require(original.size()==QSize(12000,8000)&&original.layers.size()==2,"Expected the generated two-layer 96MP project");const auto id=original.activeId();const auto *layer=original.find(id);require(layer&&!layer->pixels.isNull(),"Missing active capacity raster");originalProperties=original.properties;layerProperties=layer->properties;const auto identity=layer->pixels.contentIdentity(),sourceHash=layer->pixels.pixelHash().toHex();report[s("sourceRgbaSha256")]=QString::fromLatin1(sourceHash);const auto baseline=pool->stats().pages;stamp("loadedAndHashedMs");
        Scheduler scheduler(nullptr,1);QWidget parent;
        const auto runDialog=[&](bool cancel){
            bool started=false,partial=false;QString error;QElapsedTimer elapsed;elapsed.start();QTimer poll;poll.setInterval(20);
            QObject::connect(&poll,&QTimer::timeout,&parent,[&]{
                auto *dialog=parent.findChild<QDialog*>(s("quick-adjust-dialog"));if(!dialog)return;
                if(elapsed.elapsed()>300000){error=s("Adjustment dialog exceeded 300 seconds");dialog->reject();return;}
                if(!started){started=true;for(const auto &[key,value]:std::vector<std::pair<const char*,double>>{{"brightness",137},{"contrast",166},{"invert",13}}){auto *control=dialog->findChild<QDoubleSpinBox*>(s("adjust-")+s(key));if(!control){error=s("Missing real adjustment control");dialog->reject();return;}control->setValue(value);}return;}
                auto *apply=dialog->findChild<QPushButton*>(s("quick-adjust-apply"));if(!apply){error=s("Missing real Apply control");dialog->reject();return;}
                if(cancel){if(dialog->property("previewPending").toBool()&&scheduler.pending()>0&&pool->stats().pages>baseline){partial=true;report[s("cancelPendingJobs")]=scheduler.pending();report[s("cancelCandidateExtraPages")]=pool->stats().pages-baseline;dialog->reject();}}
                else if(!dialog->property("previewPending").toBool()){if(apply->isEnabled())apply->click();else{const auto *status=dialog->findChild<QLabel*>(s("quick-adjust-status"));error=status?status->text():s("Adjustment preview failed");dialog->reject();}}
            });
            poll.start();const bool result=editQuickAdjustment(&parent,document,{},scheduler,[]{});poll.stop();require(error.isEmpty(),error.toUtf8().constData());require(started&&(!cancel||partial),"Cancellation did not interrupt partially generated COW pages");return result;
        };
        require(!runDialog(true),"Cancelled adjustment committed");QElapsedTimer drain;drain.start();while(scheduler.pending()&&drain.elapsed()<300000){application.processEvents();QThread::msleep(5);}application.processEvents();require(!scheduler.pending()&&!scheduler.reserved(),"Cancelled jobs/reservations did not drain");require(!document->inTransaction()&&!document->dirty()&&!document->canUndo(),"Cancelled adjustment changed history/save point");require(document->snapshot().find(id)->pixels.contentIdentity()==identity&&document->snapshot().find(id)->pixels.pixelHash().toHex()==sourceHash&&pool->stats().pages==baseline,"Cancelled adjustment changed pixels or retained candidate pages");stamp("partialPreviewCancelAndDrainMs");
        require(runDialog(false)&&document->dirty()&&!document->inTransaction(),"Real Apply did not commit");require(!scheduler.pending()&&!scheduler.reserved(),"Applied preview retained jobs/reservations");const auto appliedIdentity=document->snapshot().find(id)->pixels.contentIdentity();adjustedHash=document->snapshot().find(id)->pixels.pixelHash().toHex();require(adjustedHash!=sourceHash,"Adjustment did not change actual pixels");report[s("adjustedRgbaSha256")]=QString::fromLatin1(adjustedHash);stamp("applyAndHashMs");
        require(document->undo()&&!document->dirty()&&!document->canUndo()&&document->snapshot().find(id)->pixels.contentIdentity()==identity,"Adjustment did not undo in one history entry");require(document->redo()&&document->dirty()&&document->snapshot().find(id)->pixels.contentIdentity()==appliedIdentity,"Redo lost adjusted source");require(document->snapshot().properties==originalProperties&&document->snapshot().find(id)->properties==layerProperties,"Adjustment changed editable metadata");const auto token=document->beginSave();ProjectStore::save(path("adjusted.ccompx"),token.snapshot);require(document->completeSave(token,path("adjusted.ccompx"))&&!document->dirty(),"Save point is incorrect");stamp("undoRedoAndSaveMs");QSaveFile file(path("adjusted.png"));require(file.open(QIODevice::WriteOnly),"Cannot create PNG");writeRenderedImage(file,document->snapshot(),s("png"),92,false);require(file.commit(),"PNG atomic commit failed");stamp("renderAndExportMs");
    }
    released(pool);{auto fresh=std::make_shared<PagePool>();{const auto reopened=ProjectStore::load(path("adjusted.ccompx"),fresh);require(reopened.layers.size()==2&&reopened.properties==originalProperties&&reopened.find(reopened.activeId())->properties==layerProperties&&reopened.find(reopened.activeId())->pixels.pixelHash().toHex()==adjustedHash,"Fresh reopen lost metadata/pixels");}released(fresh);}stamp("freshReopenAndReleaseMs");require(fileHash(input)==inputHash,"Input project was modified");const auto global=PagePool::globalStats();require(!global.pages&&!global.resident&&!global.disk&&!global.pendingDeletes,"Global page storage did not release");report[s("passed")]=true;report[s("inputFileSha256")]=QString::fromLatin1(inputHash);report[s("releasedPages")]=global.pages;report[s("width")]=12000;report[s("height")]=8000;report[s("scope")]=s("Actual Qt adjustment dialog, partially generated preview cancellation, brightness137/contrast166/invert13, single undo/redo, save/reopen, full PNG export and release; independent all-pixel verification required.");QSaveFile file(path("results.json"));require(file.open(QIODevice::WriteOnly),"Cannot create report");file.write(QJsonDocument(report).toJson());require(file.commit(),"Cannot commit report");std::puts("96MP adjustment lifecycle passed");return 0;
}catch(const std::exception &error){std::fprintf(stderr,"%s\n",error.what());return 1;}}
