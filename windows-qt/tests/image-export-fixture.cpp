#include "persistence/project-store.h"
#include "interop/image-export.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <cstdio>

using namespace compositor;
static QString s(const char *value){return QString::fromLatin1(value);}
static void require(bool condition,const char *message){if(!condition)throw std::runtime_error(message);}
static void report(const QJsonObject &value){const auto bytes=QJsonDocument(value).toJson(QJsonDocument::Compact);std::printf("%s\n",bytes.constData());std::fflush(stdout);}
int main(int argc,char **argv){QCoreApplication application(argc,argv);try{
    const auto args=application.arguments();require(args.size()==5,"Provide project, new JPEG output, quality, and new report file");const auto input=QFileInfo(args[1]).absoluteFilePath(),output=QFileInfo(args[2]).absoluteFilePath(),evidence=QFileInfo(args[4]).absoluteFilePath();require(input!=output&&!QFileInfo::exists(output)&&!QFileInfo::exists(evidence),"Output and evidence must be new files");bool valid=false;const int quality=args[3].toInt(&valid);require(valid&&quality>=10&&quality<=100,"Invalid JPEG quality");auto pool=std::make_shared<PagePool>();QJsonObject result;QElapsedTimer timer;timer.start();
    {const auto snapshot=ProjectStore::load(input,pool);require(snapshot.size()==QSize(12000,8000),"Expected the real 96MP project");const auto *active=snapshot.find(snapshot.activeId());require(active&&!active->pixels.isNull(),"Expected the capacity raster source");result[s("sourceRgbaSha256")]=QString::fromLatin1(active->pixels.pixelHash().toHex());result[s("loadAndHashMs")]=timer.restart();report({{s("stage"),s("loaded")},{s("loadAndHashMs"),result.value(s("loadAndHashMs"))}});
        QSaveFile file(output);require(file.open(QIODevice::WriteOnly),"Cannot create JPEG output");writeRenderedImage(file,snapshot,s("jpeg"),quality);require(file.commit(),"Cannot commit JPEG output");result[s("exportMs")]=timer.restart();result[s("width")]=snapshot.size().width();result[s("height")]=snapshot.size().height();result[s("resolution")]=snapshot.properties.value(s("resolution"));result[s("quality")]=quality;result[s("outputBytes")]=QFileInfo(output).size();const auto stats=pool->stats();result[s("retainedResidentBytes")]=stats.resident;result[s("retainedBackingBytes")]=stats.disk;report({{s("stage"),s("exported")},{s("exportMs"),result.value(s("exportMs"))}});
    }
    pool->trim();const auto released=pool->stats();require(released.pages==0&&released.resident==0&&released.disk==0,"Export fixture retained source pages after closing");result[s("releasedPages")]=released.pages;result[s("passed")]=true;QSaveFile file(evidence);require(file.open(QIODevice::WriteOnly),"Cannot create export report");file.write(QJsonDocument(result).toJson());require(file.commit(),"Cannot commit export report");return 0;
}catch(const std::exception &error){std::fprintf(stderr,"%s\n",error.what());return 1;}}
