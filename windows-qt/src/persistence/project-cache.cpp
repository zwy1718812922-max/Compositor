#include "project-cache.h"
#include "interop/png-reader.h"
#include <QBuffer>
#include "interop/png-stream.h"
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QMutex>
#include <QMutexLocker>
#include <QtEndian>

namespace compositor {
namespace {
thread_local QString directory;
thread_local std::shared_ptr<std::atomic_int> hits;
constexpr qint64 MiB=1024*1024;
constexpr qint64 budget=512*MiB;
QMutex admission;

// Store only verified, complete PNG decodes. Pixel rows are tightly packed.
// A cached stream never substitutes for checking the original asset digest.
QByteArray header(QSize size,const QString &id){
    QByteArray bytes(8,0);
    qToLittleEndian<quint32>(size.width(),bytes.data());
    qToLittleEndian<quint32>(size.height(),bytes.data()+4);
    return QByteArrayLiteral("RGBA02")+id.toLatin1()+bytes;
}
bool admit(const QDir &dir,qint64 count){
    qint64 bytes=0;
    for(const auto &entry:dir.entryInfoList({QStringLiteral("*.rgba")},QDir::Files|QDir::NoSymLinks,QDir::Time)){
        if(entry.completeBaseName().size()!=64)continue;
        bytes+=entry.size();
        if(bytes+count>budget&&QFile::remove(entry.absoluteFilePath()))bytes-=entry.size();
    }
    return count+bytes<=budget;
}
}
DecodeCache::DecodeCache(QString root,std::shared_ptr<std::atomic_int> counter)
    :previous(directory),oldHits(hits){
    directory=QDir().mkpath(root)?root:QString{};
    hits=std::move(counter);
}
DecodeCache::~DecodeCache(){directory=previous;hits=oldHits;}
DecodeCache::Entry DecodeCache::entry(const QString &id,QSize size){
    auto bytes=qint64(size.width())*size.height()*4;
    if(directory.isEmpty()||bytes<MiB||bytes>96*MiB)return {};
    return {QDir(directory).filePath(id+QStringLiteral(".rgba")),id,hits};
}
TiledImage DecodeCache::Entry::read(QSize size,const std::shared_ptr<PagePool> &pool,const std::function<bool()> &stop)const{
    if(path.isEmpty())return {};
    QFile f(path);
    const auto meta=header(size,id);
    if(!f.open(QIODevice::ReadOnly)||f.size()!=meta.size()+qint64(size.width())*size.height()*4+4||
       f.read(meta.size())!=meta)return {};
    TiledImage pixels(size.width(),size.height(),pool);
    auto checksum=crc32Bytes(meta);
    for(int y=0;y<size.height();y+=512){
        if(stop())throw std::runtime_error("Cancelled");
        QImage strip(size.width(),std::min(512,size.height()-y),QImage::Format_RGBA8888);
        if(strip.isNull()||f.read(reinterpret_cast<char*>(strip.bits()),strip.sizeInBytes())!=strip.sizeInBytes())return {};
        checksum=crc32Bytes(QByteArrayView(reinterpret_cast<const char*>(strip.constBits()),strip.sizeInBytes()),checksum);
        pixels.replaceRegion({0,y},strip,stop);
    }
    auto footer=f.read(4);if(footer.size()!=4||qFromLittleEndian<quint32>(footer.constData())!=checksum)return {};
    if(counter)++*counter;
    return pixels;
}
TiledImage DecodeCache::Entry::decode(QIODevice &input,qint64 length,QSize size,const std::shared_ptr<PagePool> &pool,const std::function<bool()> &stop)const{
    if(path.isEmpty())return readPng(input,0,length,size,pool,stop);
    auto cached=read(size,pool,stop);
    if(!cached.isNull())return cached;
    QSaveFile out(path);
    auto meta=header(size,id);
    bool writing=out.open(QIODevice::WriteOnly)&&out.write(meta)==meta.size();
    auto checksum=crc32Bytes(meta);
    const auto capture=[&](const QImage &band){
        if(!writing)return;
        QByteArrayView view(reinterpret_cast<const char*>(band.constBits()),band.sizeInBytes());
        checksum=crc32Bytes(view,checksum);writing=out.write(view.data(),view.size())==view.size();
    };
    auto result=readPng(input,0,length,size,pool,stop,nullptr,capture);
    auto footer=qToLittleEndian(checksum);
    if(writing&&out.pos()==meta.size()+qint64(size.width())*size.height()*4&&out.write(reinterpret_cast<const char*>(&footer),4)==4&&!stop()){
        QMutexLocker lock(&admission);
        if(admit(QFileInfo(path).dir(),out.pos()))out.commit();
    }
    return result;
}
}
