#include "domain/document.h"
#include "domain/pixel-commands.h"
#include "interop/image-import.h"
#include "interop/png-stream.h"
#include "persistence/project-store.h"
#include "render/compositor.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <cstdio>

using namespace compositor;
static QString s(const char *value){return QString::fromLatin1(value);}
static void require(bool condition,const char *message){if(!condition)throw std::runtime_error(message);}
static void progress(const char *stage){std::printf("%s\n",stage);std::fflush(stdout);}
static QByteArray fileHash(const QString &path){QFile file(path);require(file.open(QIODevice::ReadOnly),"Cannot hash evidence file");QCryptographicHash hash(QCryptographicHash::Sha256);while(!file.atEnd())hash.addData(file.read(1024*1024));return hash.result().toHex();}
static TiledImage noise(QSize size,std::shared_ptr<PagePool> pool,quint32 random){
    TiledImage image(size.width(),size.height(),pool);
    for(int y=0;y<size.height();y+=512)for(int x=0;x<size.width();x+=512){QImage tile(std::min(512,size.width()-x),std::min(512,size.height()-y),QImage::Format_RGBA8888);for(int row=0;row<tile.height();++row){auto *pixels=tile.scanLine(row);for(int column=0;column<tile.width();++column){for(int channel=0;channel<3;++channel){random^=random<<13;random^=random>>17;random^=random<<5;pixels[column*4+channel]=uchar(random);}pixels[column*4+3]=255;}}image.replaceRegion({x,y},tile);}
    return image;
}
static void png(const QString &path,const TiledImage &pixels,const std::function<bool()> &cancelled={}){
    QSaveFile file(path);require(file.open(QIODevice::WriteOnly),"Cannot create lifecycle PNG");QImage strip;int first=-1;
    writePng(file,pixels.size(),[&](int y){if(first<0||y>=first+strip.height()){first=y;strip=pixels.region({0,y,pixels.width(),std::min(64,pixels.height()-y)});}return strip.copy(0,y-first,strip.width(),1);},300,{},cancelled);require(file.commit(),"Atomic lifecycle PNG commit failed");
}
static QJsonObject lifecycle(const QString &output){
    const QSize size(12000,8000);const QRect selection(500,500,40,36);const QColor editColor(17,93,201);QJsonObject report;QElapsedTimer timer;timer.start();
    const auto path=[&](const char *name){return QDir(output).filePath(s(name));};const auto stamp=[&](const char *name){report[s(name)]=timer.restart();progress(name);};
    QByteArray sourceHash,editedHash;progress("Generating independent 96MP RGB24 source");
    {auto pool=std::make_shared<PagePool>();const auto image=noise(size,pool,0x739b124f);sourceHash=image.pixelHash().toHex();png(path("96mp-input.png"),image);}
    const auto originalInputHash=fileHash(path("96mp-input.png"));stamp("inputGenerationAndEncodingMs");
    auto pool=std::make_shared<PagePool>();
    {
        const std::vector<ImageSource> sources{{path("96mp-input.png"),s("96MP imported source"),{},size}};const auto reservation=imageImportReservation(sources);require(reservation<=512LL*1024*1024,"Real import cannot enter the existing shared task budget");report[s("importReservationBytes")]=reservation;
        auto imported=importImages(blankDocument(size,pool),sources,pool);const auto id=imported.activeId();require(imported.find(id)->pixels.pixelHash().toHex()==sourceHash,"Real PNG import changed the 96MP source");stamp("importAndPixelHashMs");
        Document document(std::move(imported));const auto originalIdentity=document.snapshot().find(id)->pixels.contentIdentity();
        require(document.edit(s("Selection fill"),[&](Snapshot &snapshot){snapshot=pixelCommand(snapshot,s("fillSelection"),Selection(selection),editColor,1,false,pool);}),"Selection edit did not commit");
        const auto editedIdentity=document.snapshot().find(id)->pixels.contentIdentity();require(editedIdentity!=originalIdentity,"Selection edit did not create COW pages");editedHash=document.snapshot().find(id)->pixels.pixelHash().toHex();
        require(document.undo(),"96MP undo failed");require(document.snapshot().find(id)->pixels.pixelHash().toHex()==sourceHash&&!document.dirty(),"96MP undo changed source pixels or save point");require(document.redo(),"96MP redo failed");require(document.snapshot().find(id)->pixels.contentIdentity()==editedIdentity,"96MP redo lost edited pages");
        const auto revision=document.revision();int checks=0;bool cancelled=false;try{document.edit(s("Cancelled fill"),[&](Snapshot &snapshot){snapshot=pixelCommand(snapshot,s("fillSelection"),{},Qt::green,1,false,pool,[&]{return ++checks>10;});});}catch(const std::runtime_error &){cancelled=true;}
        require(cancelled&&checks>10&&!document.inTransaction()&&document.revision()==revision&&document.snapshot().find(id)->pixels.contentIdentity()==editedIdentity,"Cancelled large edit did not roll back");stamp("editUndoRedoAndCancelMs");
        const auto token=document.beginSave();ProjectStore::save(path("96mp.ccompx"),token.snapshot);require(document.completeSave(token,path("96mp.ccompx"))&&!document.dirty(),"96MP save point did not complete");stamp("projectSaveMs");
        const auto before=fileHash(path("96mp.ccompx"));checks=0;cancelled=false;try{ProjectStore::save(path("96mp.ccompx"),document.snapshot(),false,[&]{return ++checks>12;});}catch(const std::runtime_error &){cancelled=true;}
        require(cancelled&&before==fileHash(path("96mp.ccompx")),"Cancelled save changed the existing 96MP project");
        QImage small(1,1,QImage::Format_RGBA8888);small.fill(Qt::magenta);require(small.save(path("cancelled-export.png"),"PNG"),"Cannot prepare protected output");const auto oldPng=fileHash(path("cancelled-export.png"));checks=0;cancelled=false;try{png(path("cancelled-export.png"),document.snapshot().find(id)->pixels,[&]{return ++checks>6;});}catch(const std::runtime_error &){cancelled=true;}
        require(cancelled&&oldPng==fileHash(path("cancelled-export.png")),"Cancelled PNG export changed its existing target");stamp("cancelledFileProtectionMs");
    }
    pool->trim();require(pool->stats().pages==0&&pool->stats().resident==0&&pool->stats().disk==0,"Closing the imported document retained owned pages");pool.reset();
    {
        auto fresh=std::make_shared<PagePool>();auto reopened=ProjectStore::load(path("96mp.ccompx"),fresh);require(reopened.find(reopened.activeId())->pixels.pixelHash().toHex()==editedHash,"Closing and reopening changed 96MP edited pixels");stamp("freshProjectLoadAndHashMs");
        png(path("96mp-export.png"),reopened.find(reopened.activeId())->pixels);stamp("editedExportMs");
        reopened.find(reopened.activeId())->properties[s("styles")]=QJsonObject{{s("colorOverlay"),QJsonObject{{s("enabled"),true},{s("color"),s("#27659f")},{s("opacity"),.25},{s("blend"),s("source-over")}}}};ProjectStore::save(path("96mp-effects.ccompx"),reopened);stamp("editableEffectsProjectSaveMs");
    }
    {
        auto fresh=std::make_shared<PagePool>();const auto reopened=ProjectStore::load(path("96mp-effects.ccompx"),fresh);require(reopened.find(reopened.activeId())->properties.value(s("styles")).toObject().value(s("colorOverlay")).toObject().value(s("opacity"))==.25,"Editable 96MP effect parameters did not reopen");
        auto framePool=std::make_shared<PagePool>();progress("Rendering 96MP editable effect with paged composition");const auto pixels=renderTiled(reopened,QRect({},size),framePool,false);report[s("effectsRgbaSha256")]=QString::fromLatin1(pixels.pixelHash().toHex());stamp("pagedEffectsAndHashMs");png(path("96mp-effects-export.png"),pixels);stamp("effectsExportMs");const auto stats=framePool->stats();report[s("effectResidentBytes")]=stats.resident;report[s("effectBackingBytes")]=stats.disk;
    }
    require(originalInputHash==fileHash(path("96mp-input.png")),"The imported input PNG was modified");
    report[s("passed")]=true;report[s("width")]=size.width();report[s("height")]=size.height();report[s("pixels")]=qint64(size.width())*size.height();report[s("sourceRgbaSha256")]=QString::fromLatin1(sourceHash);report[s("editedRgbaSha256")]=QString::fromLatin1(editedHash);report[s("inputFileSha256")]=QString::fromLatin1(originalInputHash);report[s("selection")]=QJsonArray{selection.x(),selection.y(),selection.width(),selection.height()};report[s("editColor")]=editColor.name();report[s("effectColor")]=s("#27659f");report[s("effectOpacity")]=.25;report[s("projectBytes")]=QFileInfo(path("96mp.ccompx")).size();report[s("effectsProjectBytes")]=QFileInfo(path("96mp-effects.ccompx")).size();report[s("scope")]=s("Actual 96MP PNG import, selection edit, undo/redo/cancel, atomic project save, close/fresh reopen, PNG export, editable paged effect save/reopen/export. Native hashes require independent decoding.");return report;
}
static QJsonObject multipleSources(){
    const std::vector<std::shared_ptr<PagePool>> pools{std::make_shared<PagePool>(),std::make_shared<PagePool>(),std::make_shared<PagePool>()};std::vector<TiledImage> images;std::vector<QByteArray> hashes;QSet<QByteArray> unique;bool refused=false;QElapsedTimer timer;timer.start();
    for(int index=0;index<64;++index){try{auto image=noise({4096,4096},pools[size_t(index)%pools.size()],0x739b124f+quint32(index)*0x9e3779b9);const auto hash=image.pixelHash();require(!unique.contains(hash),"Independent sources unexpectedly share full pixel hashes");unique.insert(hash);hashes.push_back(hash);images.push_back(std::move(image));std::printf("Retained independent 4096x4096 source %d\n",index+1);std::fflush(stdout);}catch(const std::runtime_error &error){if(!QString::fromUtf8(error.what()).contains(QStringLiteral("磁盘准入")))throw;refused=true;break;}}
    require(refused&&images.size()>=24,"Independent-source run did not cover the old 24-source comparison and quota boundary");const auto generation=timer.restart();
    for(size_t index=0;index<images.size();++index)require(images[index].pixelHash()==hashes[index],"An existing independent source became unreadable after quota refusal");
    bool editAccepted=false;try{auto copy=images[0];copy.setPixel(511,511,Qt::red);require(copy.pixel(511,511)==QColor(Qt::red),"COW edit did not apply");editAccepted=true;}catch(const std::runtime_error &error){if(!QString::fromUtf8(error.what()).contains(QStringLiteral("磁盘准入")))throw;}
    require(images[0].pixelHash()==hashes[0],"COW or quota failure modified the original independent source");QJsonArray ownership;for(const auto &pool:pools){const auto owned=pool->stats();ownership.append(QJsonObject{{s("pages"),owned.pages},{s("residentBytes"),owned.resident},{s("backingBytes"),owned.disk}});}const auto stats=PagePool::globalStats();require(stats.resident<=192LL*1024*1024&&stats.disk<=2LL*1024*1024*1024,"Independent sources exceeded process paging budgets");QJsonArray values;for(const auto &hash:hashes)values.append(QString::fromLatin1(hash.toHex()));const auto count=int(images.size());images.clear();for(const auto &pool:pools){pool->trim();require(pool->stats().pages==0,"An independent pool retained source pages");}const auto released=PagePool::globalStats();require(released.pages==0&&released.resident==0&&released.disk==0,"Independent source teardown retained process data");
    return {{s("passed"),true},{s("sources"),count},{s("pagePools"),3},{s("poolOwnership"),ownership},{s("sourceWidth"),4096},{s("sourceHeight"),4096},{s("sourceHashes"),values},{s("quotaRefused"),refused},{s("cowAtQuotaAccepted"),editAccepted},{s("generationAndHashMs"),generation},{s("readbackAndReleaseMs"),timer.elapsed()},{s("retainedResidentBytes"),stats.resident},{s("retainedBackingBytes"),stats.disk},{s("releasedPages"),released.pages},{s("scope"),s("Separate generated sources across three production pools, shared process quota refusal, complete pixel readback and COW preservation. This does not promise arbitrary 24-layer project-save admission.")}};
}
int main(int argc,char **argv){QCoreApplication app(argc,argv);try{const auto args=app.arguments();require(args.size()==2||args.size()==3,"Provide a new output directory and optional --multi");const auto output=args[1];require(!QFileInfo::exists(output)&&QDir().mkpath(output),"Lifecycle output must be a new directory");const auto report=args.size()==3&&args[2]==s("--multi")?multipleSources():lifecycle(output);QFile file(QDir(output).filePath(s("results.json")));require(file.open(QIODevice::WriteOnly),"Cannot write lifecycle report");file.write(QJsonDocument(report).toJson(QJsonDocument::Indented));progress("Lifecycle verification passed");return 0;}catch(const std::exception &error){std::fprintf(stderr,"%s\n",error.what());return 1;}}
