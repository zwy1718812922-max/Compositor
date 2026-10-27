#include "domain/document.h"
#include "render/compositor.h"
#include "raster/selection.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QImageReader>
#include <QPainter>
#include <cstdio>

using namespace compositor;
static QString s(const char *v){return QString::fromLatin1(v);}
int main(int argc,char **argv){QCoreApplication app(argc,argv);try{
    if(argc<3)throw std::runtime_error("Expected --tiled output or --reference source output");const auto mode=QString::fromLocal8Bit(argv[1]);const QDir out(QString::fromLocal8Bit(argv[argc-1]));if(out.exists()||!QDir().mkpath(out.path()))throw std::runtime_error("Output must be a new directory");const QSize size(12000,8000);constexpr double scale=1024./12000;QJsonObject report;QElapsedTimer timer;timer.start();QImage preview;
    if(mode==s("--reference")){
        if(argc!=4)throw std::runtime_error("Expected --reference source output");QImageReader reader(QString::fromLocal8Bit(argv[2]));reader.setAllocationLimit(1100);QImage source=reader.read();if(source.size()!=size)throw std::runtime_error((s("Reference dimensions/read failure: ")+reader.errorString()).toStdString());source=source.convertToFormat(QImage::Format_RGBA8888);preview=QImage({1024,qRound(8000*scale)},QImage::Format_ARGB32_Premultiplied);preview.fill(Qt::transparent);{QPainter painter(&preview);painter.setRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.scale(scale,scale);painter.drawImage(0,0,source);}report[s("referenceMs")]=timer.elapsed();
    }else if(mode==s("--tiled")){
        auto pool=std::make_shared<PagePool>(32LL*1024*1024);auto snapshot=blankDocument(size,pool);quint32 random=0x739b124f;
        for(int y=0;y<size.height();y+=512)for(int x=0;x<size.width();x+=512){QImage tile(std::min(512,size.width()-x),std::min(512,size.height()-y),QImage::Format_RGBA8888);for(int yy=0;yy<tile.height();++yy)for(int xx=0;xx<tile.width();++xx){auto *pixel=tile.scanLine(yy)+xx*4;for(int c=0;c<3;++c){random^=random<<13;random^=random>>17;random^=random<<5;pixel[c]=uchar(random);}pixel[3]=255;}snapshot.layers[0].pixels.replaceRegion({x,y},tile);}
        report[s("sourceRgbaSha256")]=QString::fromLatin1(snapshot.layers[0].pixels.pixelHash().toHex());report[s("generationAndHashMs")]=timer.restart();preview=render(snapshot,QRect({},size),scale);report[s("sampleMs")]=timer.restart();
        const auto alpha=colorSelection(preview,{{400,300}},32,true);report[s("sampleMaskSha256")]=QString::fromLatin1(QCryptographicHash::hash(alpha,QCryptographicHash::Sha256).toHex());const auto selected=Selection::fromAlpha(scaleSelectionAlpha(alpha,preview.size(),size,pool));const auto bounds=selected.bounds();report[s("selectedBounds")]=QJsonObject{{s("x"),bounds.x()},{s("y"),bounds.y()},{s("width"),bounds.width()},{s("height"),bounds.height()}};report[s("selectionMs")]=timer.restart();const auto stats=pool->stats();report[s("residentBytes")]=stats.resident;report[s("pageDiskBytes")]=stats.disk;report[s("residentLimit")]=32LL*1024*1024;
    }else throw std::runtime_error("Unknown sampling mode");
    if(!preview.save(out.filePath(s("preview.png")),"PNG"))throw std::runtime_error("Cannot save sampling preview");QFile file(out.filePath(s("report.json")));if(!file.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot write sampling report");file.write(QJsonDocument(report).toJson(QJsonDocument::Indented));return 0;
}catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
