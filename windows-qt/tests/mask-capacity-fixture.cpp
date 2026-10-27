#include "domain/document.h"
#include "domain/pixel-commands.h"
#include "interop/png-stream.h"
#include "persistence/project-store.h"
#include "render/compositor.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <cstdio>

using namespace compositor;
static QString s(const char *value){return QString::fromLatin1(value);}
static void require(bool condition,const char *message){if(!condition)throw std::runtime_error(message);}
static void progress(const char *stage){std::printf("%s\n",stage);std::fflush(stdout);}
static QByteArray fileHash(const QString &path){QFile file(path);require(file.open(QIODevice::ReadOnly),"Cannot hash capacity input");QCryptographicHash hash(QCryptographicHash::Sha256);while(!file.atEnd())hash.addData(file.read(1024*1024));return hash.result().toHex();}
static void png(const QString &path,const TiledImage &pixels){
    QSaveFile file(path);require(file.open(QIODevice::WriteOnly),"Cannot create mask capacity PNG");QImage strip;int first=-1;
    writePng(file,pixels.size(),[&](int y){if(first<0||y>=first+strip.height()){first=y;strip=pixels.region(QRect(0,y,pixels.width(),std::min(64,pixels.height()-y)));}return strip.copy(0,y-first,strip.width(),1);},300);require(file.commit(),"Mask PNG atomic commit failed");
}
int main(int argc,char **argv){QCoreApplication application(argc,argv);try{
    const auto args=application.arguments();require(args.size()==3,"Provide the generated styled 96MP project and a new output directory");
    const auto input=args[1],output=args[2];require(!QFileInfo::exists(output)&&QDir().mkpath(output),"Mask capacity output must be a new directory");const auto path=[&](const char *name){return QDir(output).filePath(s(name));};
    const auto inputHash=fileHash(input);auto pool=std::make_shared<PagePool>();QJsonObject report;QElapsedTimer timer;timer.start();
    const auto stamp=[&](const char *stage){report[s(stage)]=timer.restart();progress(stage);};
    QByteArray appliedHash;
    {
        auto snapshot=ProjectStore::load(input,pool);require(snapshot.size()==QSize(12000,8000)&&hasLayerEffects(snapshot),"Expected the real generated 96MP project with editable styles");auto *layer=snapshot.find(snapshot.activeId());require(layer&&!layer->pixels.isNull()&&layer->mask.isNull(),"Expected the capacity raster source without an existing mask");
        const auto id=layer->id();const auto pixelsIdentity=layer->pixels.contentIdentity();report[s("sourceRgbaSha256")]=QString::fromLatin1(layer->pixels.pixelHash().toHex());stamp("loadedAndHashedMs");
        layer->mask=TiledImage(12000,8000,pool);
        for(int y=0;y<8000;y+=512)for(int x=0;x<12000;x+=512){QImage tile(std::min(512,12000-x),std::min(512,8000-y),QImage::Format_RGBA8888);for(int yy=0;yy<tile.height();++yy){auto *row=tile.scanLine(yy);for(int xx=0;xx<tile.width();++xx){const auto gray=uchar(((x+xx)/37+(y+yy)/29)%256);row[xx*4]=row[xx*4+1]=row[xx*4+2]=gray;row[xx*4+3]=255;}}layer->mask.replaceRegion({x,y},tile);}
        layer->properties[s("mask")]=QJsonObject{{s("x"),0},{s("y"),0},{s("scale"),1},{s("scaleY"),1},{s("rotation"),0},{s("density"),.75},{s("feather"),0},{s("enabled"),true},{s("linked"),true},{s("defaultColor"),255}};
        const auto maskIdentity=layer->mask.contentIdentity();const auto properties=layer->properties;stamp("maskGenerationMs");
        {
            auto framePool=std::make_shared<PagePool>();
            {const auto before=renderTiled(snapshot,QRect({},snapshot.size()),framePool,false);report[s("beforeRgbaSha256")]=QString::fromLatin1(before.pixelHash().toHex());png(path("before.png"),before);}
            framePool->trim();require(framePool->stats().pages==0&&framePool->stats().disk==0,"Before-mask frame did not release its pages");
        }
        stamp("beforeRenderHashAndExportMs");Document document(std::move(snapshot));
        int checks=0;bool cancelled=false;try{document.edit(s("Cancelled styled mask"),[&](Snapshot &state){state=pixelCommand(state,s("applyMask"),{},Qt::black,1,false,pool,[&]{return ++checks>6;});});}catch(const std::runtime_error &error){if(!QString::fromUtf8(error.what()).contains(s("cancel"),Qt::CaseInsensitive))throw;cancelled=true;}
        require(cancelled&&checks>6&&!document.inTransaction()&&!document.dirty()&&!document.canUndo(),"Cancelled mask changed the transaction/history/save point");require(document.snapshot().find(id)->pixels.contentIdentity()==pixelsIdentity&&document.snapshot().find(id)->mask.contentIdentity()==maskIdentity&&document.snapshot().find(id)->properties==properties,"Cancelled mask changed source ownership or properties");
        report[s("cancellationChecks")]=checks;stamp("cancelledApplyMs");
        const auto reservation=pixelCommandReservation(document.snapshot(),s("applyMask"));require(reservation<=512LL*1024*1024,"Real styled mask cannot enter the shared task budget");report[s("reservationBytes")]=reservation;
        require(document.edit(s("Apply styled mask"),[&](Snapshot &state){state=pixelCommand(state,s("applyMask"),{},Qt::black,1,false,pool);}),"Mask application did not commit");
        const auto *applied=document.snapshot().find(id);require(applied->mask.isNull()&&!applied->properties.contains(s("styles"))&&!hasLayerEffects(document.snapshot())&&document.dirty(),"Applied mask retained editable mask/styles or lost dirty state");appliedHash=applied->pixels.pixelHash().toHex();const auto appliedIdentity=applied->pixels.contentIdentity();report[s("appliedRgbaSha256")]=QString::fromLatin1(appliedHash);stamp("applyAndHashMs");png(path("applied.png"),applied->pixels);stamp("appliedExportMs");
        require(document.undo()&&!document.dirty(),"Mask undo did not restore the save point");require(document.snapshot().find(id)->pixels.contentIdentity()==pixelsIdentity&&document.snapshot().find(id)->mask.contentIdentity()==maskIdentity&&document.snapshot().find(id)->properties==properties,"Mask undo did not restore original source, mask and styles");require(document.redo()&&document.snapshot().find(id)->pixels.contentIdentity()==appliedIdentity,"Mask redo lost its baked pages");
        const auto token=document.beginSave();ProjectStore::save(path("applied.ccompx"),token.snapshot);require(document.completeSave(token,path("applied.ccompx"))&&!document.dirty(),"Mask save did not establish the correct save point");stamp("undoRedoAndSaveMs");
    }
    pool->trim();require(pool->stats().pages==0&&pool->stats().resident==0&&pool->stats().disk==0,"Closed mask document retained source/history pages");
    {auto freshPool=std::make_shared<PagePool>();{const auto reopened=ProjectStore::load(path("applied.ccompx"),freshPool);const auto *active=reopened.find(reopened.activeId());require(active&&active->mask.isNull()&&!hasLayerEffects(reopened)&&active->pixels.pixelHash().toHex()==appliedHash,"Fresh reopen changed the applied result");}freshPool->trim();require(freshPool->stats().pages==0&&freshPool->stats().disk==0,"Reopened mask document retained pages");}
    stamp("freshReopenAndReleaseMs");require(fileHash(input)==inputHash,"The generated source project was modified");report[s("passed")]=true;report[s("width")]=12000;report[s("height")]=8000;report[s("inputFileSha256")]=QString::fromLatin1(inputHash);report[s("releasedPages")]=pool->stats().pages;report[s("scope")]=s("Real 96MP styled mask, full-render PNG before/after, cancellation, undo/redo, atomic save, fresh reopen and ownership release. Independent verification is required for all pixels.");QSaveFile file(path("results.json"));require(file.open(QIODevice::WriteOnly),"Cannot create mask report");file.write(QJsonDocument(report).toJson());require(file.commit(),"Cannot commit mask report");progress("96MP styled mask capacity passed");return 0;
}catch(const std::exception &error){std::fprintf(stderr,"%s\n",error.what());return 1;}}
