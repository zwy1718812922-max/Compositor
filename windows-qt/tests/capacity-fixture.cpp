#include "domain/document.h"
#include "persistence/project-store.h"
#include "render/compositor.h"
#include "interop/png-stream.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <cstdio>

using namespace compositor;
int main(int argc,char *argv[]){QCoreApplication application(argc,argv);try{
    if(application.arguments().size()!=2)throw std::runtime_error("Provide a new output directory");const auto output=application.arguments()[1];if(QFileInfo::exists(output)||!QDir().mkpath(output))throw std::runtime_error("Capacity output must be a new directory");
    const QSize size(12000,8000);auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument(size,pool);QElapsedTimer timer;timer.start();quint32 random=0x739b124f;
    for(int y=0;y<size.height();y+=512)for(int x=0;x<size.width();x+=512){QImage tile(std::min(512,size.width()-x),std::min(512,size.height()-y),QImage::Format_RGBA8888);for(int yy=0;yy<tile.height();++yy)for(int xx=0;xx<tile.width();++xx){auto *pixel=tile.scanLine(yy)+xx*4;for(int c=0;c<3;++c){random^=random<<13;random^=random>>17;random^=random<<5;pixel[c]=uchar(random);}pixel[3]=255;}snapshot.layers[0].pixels.replaceRegion({x,y},tile);}
    const auto sourceHash=snapshot.layers[0].pixels.pixelHash().toHex();const qint64 generationMs=timer.restart();const auto project=QDir(output).filePath(QStringLiteral("96mp.ccompx"));ProjectStore::save(project,snapshot);const qint64 saveMs=timer.restart();
    snapshot=Snapshot();pool->trim();auto loaded=ProjectStore::load(project,pool);const auto loadedHash=loaded.layers[0].pixels.pixelHash().toHex();if(loadedHash!=sourceHash)throw std::runtime_error("96MP source pixels changed after project reopen");const qint64 loadMs=timer.restart();
    QSaveFile png(QDir(output).filePath(QStringLiteral("96mp-export.png")));if(!png.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot create capacity export");QImage strip;int start=-1;
    writePng(png,size,[&](int y){if(start<0||y>=start+strip.height()){start=y;strip=compositor::render(loaded,QRect(0,y,size.width(),std::min(64,size.height()-y)));}return strip.copy(0,y-start,strip.width(),1);});if(!png.commit())throw std::runtime_error("Capacity PNG commit failed");const qint64 exportMs=timer.restart();
    const auto stats=pool->stats();const QJsonObject report{{QStringLiteral("result"),QStringLiteral("passed")},{QStringLiteral("width"),size.width()},{QStringLiteral("height"),size.height()},{QStringLiteral("pixels"),qint64(size.width())*size.height()},{QStringLiteral("content"),QStringLiteral("Independent RGB24 xorshift noise, alpha 255; all source pixels checked")},{QStringLiteral("sourceRgbaSha256"),QString::fromLatin1(sourceHash)},{QStringLiteral("reopenedRgbaSha256"),QString::fromLatin1(loadedHash)},{QStringLiteral("generationMs"),generationMs},{QStringLiteral("saveMs"),saveMs},{QStringLiteral("loadAndHashMs"),loadMs},{QStringLiteral("exportMs"),exportMs},{QStringLiteral("projectBytes"),QFileInfo(project).size()},{QStringLiteral("residentBytes"),stats.resident},{QStringLiteral("pageDiskBytes"),stats.disk},{QStringLiteral("note"),QStringLiteral("One correctness/capacity run, not a statistically valid old/new performance comparison")}};
    QFile results(QDir(output).filePath(QStringLiteral("results.json")));if(!results.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot write capacity report");results.write(QJsonDocument(report).toJson(QJsonDocument::Indented));std::printf("96MP native save/reopen/export completed\n");return 0;
}catch(const std::exception &error){std::fprintf(stderr,"%s\n",error.what());return 1;}}
