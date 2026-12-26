#include "tiled-image.h"
#include "interop/png-stream.h"
#include <QtEndian>
#include "pixel-read-scope.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QRecursiveMutex>
#include <QThread>
#include <QPainter>
#include <QSaveFile>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <stdexcept>
#include <atomic>
#include <QtEndian>

namespace compositor {
class PageQuotaExceeded final:public std::runtime_error {
public:PageQuotaExceeded():std::runtime_error(QStringLiteral("像素分页达到磁盘准入上限。").toUtf8().constData()){}
};
static void fail(const QString &message) { throw std::runtime_error(message.toUtf8().constData()); }
static qint64 residentBytes(const Page &page){return page.bytes.size()+page.encodedReplica.size();}
struct PixelReadScope::State {
    struct Entry {std::shared_ptr<Page> page;QByteArray bytes;qint64 cost;};
    std::list<Entry> entries;
    qint64 used=0;
    QByteArray find(const std::shared_ptr<Page> &page){for(auto it=entries.begin();it!=entries.end();++it)if(it->page==page){const auto bytes=it->bytes;entries.splice(entries.end(),entries,it);return bytes;}return {};}
    void keep(const std::shared_ptr<Page> &page,const QByteArray &bytes){
        constexpr qint64 limit=16LL*1024*1024;const qint64 cost=std::max(bytes.size(),bytes.capacity());if(cost>limit)return;
        while(!entries.empty()&&(used+cost>limit||entries.size()>=64)){used-=entries.front().cost;entries.pop_front();}
        entries.push_back({page,bytes,cost});used+=cost;
    }
};
thread_local PixelReadScope::State *PixelReadScope::current_=nullptr;
PixelReadScope::PixelReadScope(bool enabled):previous_(current_){if(enabled&&!current_){state_=std::make_unique<State>();current_=state_.get();}}
PixelReadScope::~PixelReadScope(){current_=previous_;}
class PagePoolStorage {
public:
    QTemporaryDir directory;
    qint64 residentLimit,diskLimit,resident=0;
    quint64 id=0,serial=0,clock=0;
    std::vector<std::weak_ptr<Page>> pages;
    QRecursiveMutex mutex;
    QMutex ioMutex;
    std::list<std::weak_ptr<Page>> lru;
    QMutex retiredMutex;
    Page *retiredHead=nullptr;
    std::atomic<qint64> physicalDisk{0};
    PagePoolStorage(qint64 memory,qint64 disk):residentLimit(memory),diskLimit(disk){static std::atomic<quint64> nextId{0};id=++nextId;if(!directory.isValid())fail(QStringLiteral("无法建立像素分页工作区。"));}
    ~PagePoolStorage(){while(retiredHead){auto *page=retiredHead;retiredHead=page->retiredNext;QFile::remove(page->backing);delete page;}}
};
static constexpr qint64 DefaultResidentLimit=PagePool::MemoryBudget,DefaultDiskLimit=PagePool::DiskBudget;
static QMutex defaultStorageMutex;
static std::shared_ptr<PagePoolStorage> defaultStorage;
static qint64 residentBudget=DefaultResidentLimit;
qint64 pixelPageBudget(){return residentBudget;}
void configurePixelBudget(qint64 requested){
    QMutexLocker guard(&defaultStorageMutex);
    if(!defaultStorage)residentBudget=std::clamp(requested,DefaultResidentLimit,512LL*1024*1024);
}
static std::shared_ptr<PagePoolStorage> productionStorage(){
    QMutexLocker guard(&defaultStorageMutex);if(defaultStorage)return defaultStorage;
    auto storage=std::make_shared<PagePoolStorage>(residentBudget,DefaultDiskLimit);defaultStorage=storage;return storage;
}
static void collectStorage(PagePoolStorage &storage){
    {
        QMutexLocker guard(&storage.retiredMutex);auto **link=&storage.retiredHead;
        while(*link){auto *page=*link;if(QFile::remove(page->backing)||!QFileInfo::exists(page->backing)){*link=page->retiredNext;storage.physicalDisk.fetch_sub(page->diskBytes);delete page;}else link=&page->retiredNext;}
    }
    std::erase_if(storage.pages,[](const auto &page){return page.expired();});
}
PagePool::PagePool(qint64 residentLimit,qint64 diskLimit){
    if(residentLimit<1024*1024||diskLimit<1024*1024)fail(QStringLiteral("像素分页预算无效。"));
    static std::atomic<quint64> identity{0};identity_=++identity;
    // Production pools share one process budget. Explicit lower-limit stores
    // remain isolated for quota and I/O fault injection.
    storage_=residentLimit==DefaultResidentLimit&&diskLimit==DefaultDiskLimit?productionStorage():std::make_shared<PagePoolStorage>(residentLimit,diskLimit);
}
quint64 PagePool::storageIdentity()const{return storage_->id;}
void PagePool::collect(){
    collectStorage(*storage_);std::erase_if(pages_,[](const auto &page){return page.expired();});
}
// ioMutex serializes cold-page admission. Resident reads only take the short
// metadata lock, never waiting for compression or disk traffic under that lock.
// Incompressible photo pages otherwise spend most of their eviction time
// under the I/O lock in deflate. Sample across the page before committing to it.
// A zero decoded size cannot occur for a real page in Qt's compressed format.
static QByteArray encodePage(const QByteArray &bytes,bool allowRaw){
    if(allowRaw&&bytes.size()>=65536){
        QByteArray probe;probe.reserve(8192);
        for(int i=0;i<8;++i)probe.append(bytes.constData()+bytes.size()*i/8,1024);
        if(qCompress(probe,1).size()>probe.size()/2){
            QByteArray raw(8,0);qToBigEndian<quint32>(crc32Bytes(bytes),raw.data()+4);
            raw.append(bytes);return raw;
        }
    }
    return qCompress(bytes,1);
}
static QByteArray decodePage(const QByteArray &encoded,qint64 size){
    if(encoded.size()<8)return {};
    const auto n=qFromBigEndian<quint32>(encoded.constData());
    if(n)return n==size?qUncompress(encoded):QByteArray{};
    if(encoded.size()!=size+8||qFromBigEndian<quint32>(encoded.constData()+4)!=crc32Bytes(QByteArrayView(encoded).sliced(8)))return {};
    return encoded.sliced(8);
}
void PagePool::spill(const std::shared_ptr<Page> &page,bool compact){
    QByteArray bytes,replica;QString backing;bool compressed=false;{QMutexLocker guard(&storage_->mutex);bytes=page->bytes;replica=page->encodedReplica;backing=page->backing;compressed=page->compressedResident;}if(bytes.isEmpty())return;
    qint64 diskBytes=0;if(backing.isEmpty()){
        auto encoded=compressed?bytes:replica.isEmpty()?encodePage(bytes,storage_->residentLimit==residentBudget&&storage_->diskLimit==DefaultDiskLimit&&storage_->physicalDisk.load()+bytes.size()*3<storage_->diskLimit):replica;if(encoded.isEmpty())fail(QStringLiteral("像素分页压缩失败，当前图像保留。"));
        // Retain compressible cold pages inside the same resident budget before
        // paying for temporary-file I/O.
        if(compact&&!compressed&&encoded.size()<=bytes.size()/4){
            if(encoded.capacity()>encoded.size())encoded.squeeze();
            QMutexLocker guard(&storage_->mutex);storage_->resident+=encoded.size()-residentBytes(*page);page->bytes=encoded;page->encodedReplica.clear();page->compressedResident=true;
            if(page->inLru)storage_->lru.splice(storage_->lru.end(),storage_->lru,page->lruPosition);return;
        }
        if(storage_->physicalDisk.load()+encoded.size()*2>storage_->diskLimit)throw PageQuotaExceeded();
        backing=storage_->directory.filePath(QString::number(page->id)+QStringLiteral(".page"));QFile file(backing);
        // Private scratch paths have a single writer and are published only
        // after the complete page is closed. No durable rename is necessary.
        if(!file.open(QIODevice::WriteOnly|QIODevice::NewOnly))fail(QStringLiteral("无法创建像素分页。"));
        const bool written=file.write(encoded)==encoded.size()&&file.flush();file.close();
        if(!written||file.error()!=QFileDevice::NoError){file.remove();fail(QStringLiteral("像素分页写入失败，当前图像保留。"));}
        diskBytes=encoded.size();
    }
    QMutexLocker guard(&storage_->mutex);if(page->backing.isEmpty()){page->backing=backing;page->diskBytes=diskBytes;storage_->physicalDisk.fetch_add(diskBytes);}storage_->resident-=residentBytes(*page);page->bytes.clear();page->encodedReplica.clear();page->compressedResident=false;if(page->inLru){storage_->lru.erase(page->lruPosition);page->inLru=false;}
}
void PagePool::makeRoom(qint64 bytes,const std::shared_ptr<Page> &exclude){
    for(;;){std::shared_ptr<Page> oldest;bool retiring=false;{QMutexLocker guard(&storage_->mutex);if(storage_->resident+bytes<=storage_->residentLimit)return;
        // Reclaim an expanded page before evicting many tiny compressed ones.
        for(auto it=storage_->lru.begin();it!=storage_->lru.end();){auto page=it->lock();if(!page){retiring=true;++it;continue;}if(page!=exclude&&!page->bytes.isEmpty()){if(!oldest)oldest=page;if(!page->compressedResident){oldest=std::move(page);break;}}++it;}}
        if(!oldest&&retiring){QThread::yieldCurrentThread();continue;}if(!oldest)fail(QStringLiteral("像素驻留预算不足。"));spill(oldest,true);
    }
}
std::shared_ptr<Page> PagePool::create(const QByteArray &bytes){
    return create(bytes,{TiledImage::TileSize,TiledImage::TileSize});
}
std::shared_ptr<Page> PagePool::create(const QByteArray &bytes,QSize extent){
    if(extent.width()<1||extent.height()<1||extent.width()>TiledImage::TileSize||extent.height()>TiledImage::TileSize||bytes.size()!=qint64(extent.width())*extent.height()*4)fail(QStringLiteral("像素分页尺寸无效。"));
    QMutexLocker admission(&storage_->ioMutex);makeRoom(bytes.size());
    auto *raw=new Page;raw->storage=storage_;raw->extent=extent;auto page=std::shared_ptr<Page>(raw,[](Page *page){
        auto storage=page->storage;
        {QMutexLocker guard(&storage->mutex);storage->resident-=residentBytes(*page);if(page->inLru)storage->lru.erase(page->lruPosition);page->inLru=false;}
        if(!page->backing.isEmpty()){
            if(!QFile::remove(page->backing)&&QFileInfo::exists(page->backing)){
                page->bytes.clear();page->encodedReplica.clear();page->storage.reset();QMutexLocker guard(&storage->retiredMutex);page->retiredNext=storage->retiredHead;storage->retiredHead=page;return;
            }
            storage->physicalDisk.fetch_sub(page->diskBytes);
        }
        delete page;
    });
    QMutexLocker guard(&storage_->mutex);page->storage=storage_;page->ownerId=identity_;page->id=++storage_->serial;page->lastUse=++storage_->clock;page->bytes=bytes;storage_->resident+=bytes.size();storage_->pages.push_back(page);pages_.push_back(page);storage_->lru.push_back(page);page->lruPosition=std::prev(storage_->lru.end());page->inLru=true;
    if(storage_->serial%256==0)collect();return page;
}
QByteArray PagePool::read(const std::shared_ptr<Page> &page){
    if(!page||page->storage!=storage_)fail(QStringLiteral("像素分页不属于当前资源存储。"));
    if(auto *scope=PixelReadScope::current_){
        auto bytes=scope->find(page);if(!bytes.isEmpty())return bytes;
        QByteArray encoded;QString backing;
        {QMutexLocker guard(&storage_->mutex);if(!page->compressedResident&&!page->bytes.isEmpty())return page->bytes;if(page->compressedResident)encoded=page->bytes;backing=page->backing;}
        // A held Page owns its immutable backing file. No admission or eviction
        // is needed for this bounded read-only workspace.
        if(encoded.isEmpty()){QFile file(backing);if(!file.open(QIODevice::ReadOnly))fail(QStringLiteral("无法读取像素分页。"));encoded=file.readAll();}
        bytes=decodePage(encoded,qint64(page->extent.width())*page->extent.height()*4);if(bytes.size()!=qint64(page->extent.width())*page->extent.height()*4)fail(QStringLiteral("像素分页损坏。"));scope->keep(page,bytes);return bytes;
    }
    const auto resident=[&](){QMutexLocker guard(&storage_->mutex);page->lastUse=++storage_->clock;if(page->inLru)storage_->lru.splice(storage_->lru.end(),storage_->lru,page->lruPosition);return page->compressedResident?QByteArray():page->bytes;};
    auto bytes=resident();if(!bytes.isEmpty())return bytes;QMutexLocker admission(&storage_->ioMutex);bytes=resident();if(!bytes.isEmpty())return bytes;
    QByteArray encoded;QString backing;qint64 retained=0;{QMutexLocker guard(&storage_->mutex);backing=page->backing;retained=residentBytes(*page);if(page->compressedResident)encoded=page->bytes;}
    if(encoded.isEmpty()){QFile file(backing);if(!file.open(QIODevice::ReadOnly))fail(QStringLiteral("无法读取像素分页。"));encoded=file.readAll();}bytes=decodePage(encoded,qint64(page->extent.width())*page->extent.height()*4);
    if(bytes.size()!=qint64(page->extent.width())*page->extent.height()*4)fail(QStringLiteral("像素分页损坏。"));
    // Pages are immutable: preserve their compact representation while hot so
    // another eviction can reuse it. Both allocations count against the budget.
    const bool keepEncoded=backing.isEmpty()&&bytes.size()+encoded.size()<=storage_->residentLimit;
    try{makeRoom(bytes.size()+(keepEncoded?encoded.size():0)-retained,page);}catch(const PageQuotaExceeded &){return bytes;}
    QMutexLocker guard(&storage_->mutex);storage_->resident+=bytes.size()+(keepEncoded?encoded.size():0)-residentBytes(*page);page->bytes=bytes;page->encodedReplica=keepEncoded?encoded:QByteArray();page->compressedResident=false;if(page->inLru)storage_->lru.splice(storage_->lru.end(),storage_->lru,page->lruPosition);else{storage_->lru.push_back(page);page->lruPosition=std::prev(storage_->lru.end());page->inLru=true;}return bytes;
}
QRect PagePool::alphaBounds(const std::shared_ptr<Page> &page){
    if(!page||page->storage!=storage_)fail(QStringLiteral("像素分页不属于当前资源存储。"));
    {QMutexLocker guard(&storage_->mutex);if(page->boundsComputed)return page->alphaBounds;}
    const auto bytes=read(page);const int width=page->extent.width(),height=page->extent.height();QRect bounds;int left=width,top=height,right=-1,bottom=-1;
    // Only the first and last nonzero alpha in each row can extend its bounds.
    // Dense pages avoid visiting every interior pixel; alpha 1 still counts.
    for(int y=0;y<height;++y){const auto *row=reinterpret_cast<const uchar *>(bytes.constData())+qint64(y)*width*4;int first=0;while(first<width&&!row[first*4+3])++first;if(first==width)continue;int last=width-1;while(last>first&&!row[last*4+3])--last;left=std::min(left,first);right=std::max(right,last);top=std::min(top,y);bottom=y;}
    if(right>=left)bounds=QRect(QPoint(left,top),QPoint(right,bottom));QMutexLocker guard(&storage_->mutex);page->alphaBounds=bounds;page->boundsComputed=true;return bounds;
}
void PagePool::trimShared(const std::function<bool()> &cancelled){
    std::vector<std::weak_ptr<Page>> pages;
    {QMutexLocker guard(&storage_->mutex);pages=storage_->pages;}
    for(const auto &weak:pages){
        if(cancelled&&cancelled())break;
        if(auto page=weak.lock()){
            QMutexLocker admission(&storage_->ioMutex);
            spill(page);
        }
    }
}
PagePool::Stats PagePool::cachedStats(){
    std::shared_ptr<PagePoolStorage> storage;
    {QMutexLocker guard(&defaultStorageMutex);storage=defaultStorage;}
    if(!storage)return {};
    QMutexLocker guard(&storage->mutex);
    return {storage->resident,storage->physicalDisk.load(),int(storage->pages.size())};
}
void PagePool::trim(){
    QMutexLocker admission(&storage_->ioMutex);std::vector<std::shared_ptr<Page>> pages;{QMutexLocker guard(&storage_->mutex);collect();for(const auto &weak:pages_)if(auto page=weak.lock())pages.push_back(std::move(page));}for(const auto &page:pages)spill(page);
}
PagePool::Stats PagePool::stats(){
    QMutexLocker guard(&storage_->mutex);collect();Stats result{0,0,int(pages_.size())};for(const auto &weak:pages_)if(const auto page=weak.lock()){result.resident+=residentBytes(*page);result.disk+=page->diskBytes;}
    QMutexLocker retiredGuard(&storage_->retiredMutex);for(auto *page=storage_->retiredHead;page;page=page->retiredNext)if(page->ownerId==identity_){result.disk+=page->diskBytes;++result.pendingDeletes;}return result;
}
PagePool::Stats PagePool::globalStats(){
    std::shared_ptr<PagePoolStorage> storage;{QMutexLocker guard(&defaultStorageMutex);storage=defaultStorage;}if(!storage)return {};
    QMutexLocker guard(&storage->mutex);collectStorage(*storage);Stats result{storage->resident,storage->physicalDisk.load(),int(storage->pages.size())};
    QMutexLocker retiredGuard(&storage->retiredMutex);for(auto *page=storage->retiredHead;page;page=page->retiredNext)++result.pendingDeletes;return result;
}
TiledImage::TiledImage(int width, int height, std::shared_ptr<PagePool> pool)
    : width_(width), height_(height), columns_((width + TileSize - 1) / TileSize), pool_(std::move(pool)) {
    if (width < 1 || height < 1 || width > 16384 || height > 16384 || !pool_)
        fail(QStringLiteral("像素源尺寸或资源池无效。"));
}
TiledImage TiledImage::fromImage(const QImage &image, std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled) {
    TiledImage result(image.width(), image.height(), std::move(pool));
    result.replaceRegion({}, image,cancelled);
    return result;
}
QImage TiledImage::region(QRect rectangle) const {
    if (isNull() || rectangle.width() < 1 || rectangle.height() < 1) return {};
    QImage result(rectangle.size(), QImage::Format_RGBA8888);
    if (result.isNull()) fail(QStringLiteral("像素区域超出可用内存。"));
    result.fill(Qt::transparent);
    const auto clipped = rectangle.intersected(QRect({}, size()));
    if (clipped.isEmpty()) return result;
    for (int ty = clipped.top() / TileSize; ty <= clipped.bottom() / TileSize; ++ty)
        for (int tx = clipped.left() / TileSize; tx <= clipped.right() / TileSize; ++tx) {
            auto it = pages_.constFind(key(tx, ty));
            if (it == pages_.cend()) continue;
            const auto bytes = pool_->read(it.value());
            const int stride=it.value()->extent.width();
            const auto part = clipped.intersected(QRect(tx * TileSize, ty * TileSize, TileSize, TileSize));
            for (int y = part.top(); y <= part.bottom(); ++y)
                memcpy(result.scanLine(y - rectangle.y()) + (part.x() - rectangle.x()) * 4,
                       bytes.constData() + ((y - ty * TileSize) * stride + part.x() - tx * TileSize) * 4,
                       size_t(part.width()) * 4);
        }
    return result;
}
// Presentation patches have already been rendered into immutable pages.
// Only whole, identically sized destination tiles can share their backing.
bool TiledImage::shareAlignedTiles(QPoint origin,const TiledImage &source){
    if(isNull()||source.isNull()||pool_->storageIdentity()!=source.pool_->storageIdentity()||
       origin.x()<0||origin.y()<0||origin.x()%TileSize||origin.y()%TileSize||
       source.width()>width_-origin.x()||source.height()>height_-origin.y()||
       (source.width()%TileSize&&origin.x()+source.width()!=width_)||
       (source.height()%TileSize&&origin.y()+source.height()!=height_))return false;
    auto next=pages_;
    for(int y=0;y<source.height();y+=TileSize)for(int x=0;x<source.width();x+=TileSize){
        const auto tile=source.pages_.value(source.key(x/TileSize,y/TileSize));
        const int destination=key((x+origin.x())/TileSize,(y+origin.y())/TileSize);
        if(tile)next.insert(destination,tile);
        else next.remove(destination);
    }
    if(next!=pages_){identity_=std::make_shared<Identity>();pages_=std::move(next);}
    return true;
}
void TiledImage::replaceRegion(QPoint origin, const QImage &input,const std::function<bool()> &cancelled) {
    const auto check=[&]{if(cancelled&&cancelled())throw std::runtime_error("Pixel copy canceled");};check();
    const auto image = input.convertToFormat(QImage::Format_RGBA8888);
    const auto clipped = QRect(origin, image.size()).intersected(QRect({}, size()));
    if (clipped.isEmpty()) return;
    auto next = pages_;
    for (int ty = clipped.top() / TileSize; ty <= clipped.bottom() / TileSize; ++ty)
        for (int tx = clipped.left() / TileSize; tx <= clipped.right() / TileSize; ++tx) {
            check();const int index = key(tx, ty);
            // Edge pages keep only real source pixels; small layers do not need
            // a 512-square allocation or compression of transparent padding.
            const QSize extent(std::min(TileSize,width_-tx*TileSize),std::min(TileSize,height_-ty*TileSize));
            const QRect pageRectangle(QPoint(tx*TileSize,ty*TileSize),extent);
            const auto part = clipped.intersected(pageRectangle);
            // Every byte of a completely covered compact page is copied below.
            // Partial updates still preserve the old bytes or transparent padding.
            const bool hasExisting = pages_.contains(index);
            const QByteArray existing = hasExisting ? pool_->read(pages_[index]) : QByteArray();
            auto bytes = part==pageRectangle ? QByteArray(qint64(extent.width())*extent.height()*4,Qt::Uninitialized)
                : hasExisting ? existing : QByteArray(qint64(extent.width())*extent.height()*4, '\0');
            for (int y = part.top(); y <= part.bottom(); ++y)
                memcpy(bytes.data() + ((y - ty * TileSize) * extent.width() + part.x() - tx * TileSize) * 4,
                       image.constScanLine(y - origin.y()) + (part.x() - origin.x()) * 4, size_t(part.width()) * 4);
            if (hasExisting && bytes == existing) continue;
            // Comparing against the first byte lets the CRT vectorize the
            // common transparent-page check without discarding hidden RGB.
            if(bytes.front()==0&&std::memcmp(bytes.constData(),bytes.constData()+1,size_t(bytes.size()-1))==0){
                next.remove(index);continue;
            }
            next[index] = pool_->create(bytes,extent);
        }
    check();if(next!=pages_){identity_=std::make_shared<Identity>();pages_=std::move(next);}
}
QColor TiledImage::pixel(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return Qt::transparent;
    return region(QRect(x, y, 1, 1)).pixelColor(0, 0);
}
void TiledImage::setPixel(int x, int y, QColor color) {
    QImage image(1, 1, QImage::Format_RGBA8888); image.fill(color); replaceRegion({x, y}, image);
}
void TiledImage::paintSegment(QPointF from, QPointF to, double diameter, double hardness,
                             QColor color, double opacity, bool erase, const QImage &selection) {
    if (!std::isfinite(from.x()) || !std::isfinite(from.y()) || !std::isfinite(to.x()) || !std::isfinite(to.y()) ||
        !std::isfinite(diameter) || !std::isfinite(hardness) || !std::isfinite(opacity) ||
        diameter <= 0 || diameter > 2000 || hardness < 0 || hardness > 1 || opacity < 0 || opacity > 1)
        fail(QStringLiteral("画笔参数无效。"));
    const double radius = diameter / 2;
    const auto bounds = QRectF(from, to).normalized().adjusted(-radius - 1, -radius - 1, radius + 1, radius + 1)
        .toAlignedRect().intersected(QRect({}, size()));
    if (bounds.isEmpty()) return;
    auto regionImage = region(bounds);
    const auto delta = to - from;
    const double length2 = delta.x() * delta.x() + delta.y() * delta.y();
    for (int y = bounds.top(); y <= bounds.bottom(); ++y) for (int x = bounds.left(); x <= bounds.right(); ++x) {
        const QPointF p(x + .5, y + .5);
        const double t = length2 > 0 ? std::clamp(QPointF::dotProduct(p - from, delta) / length2, 0., 1.) : 0;
        const double distance = QLineF(p, from + t * delta).length();
        if (distance >= radius) continue;
        double coverage = distance <= radius * hardness ? 1 : (radius - distance) / std::max(.00001, radius * (1 - hardness));
        if (!selection.isNull()) coverage *= selection.rect().contains(x, y) ? selection.pixelColor(x, y).alphaF() : 0.;
        const auto old = regionImage.pixelColor(x - bounds.x(), y - bounds.y());
        const double alpha = coverage * opacity * color.alphaF();
        QColor out;
        if (erase) { out = old; out.setAlphaF(old.alphaF() * (1 - alpha)); }
        else {
            const double a = alpha + old.alphaF() * (1 - alpha);
            out = QColor::fromRgbF(a ? (color.redF() * alpha + old.redF() * old.alphaF() * (1 - alpha)) / a : 0,
                                  a ? (color.greenF() * alpha + old.greenF() * old.alphaF() * (1 - alpha)) / a : 0,
                                  a ? (color.blueF() * alpha + old.blueF() * old.alphaF() * (1 - alpha)) / a : 0, a);
        }
        regionImage.setPixelColor(x - bounds.x(), y - bounds.y(), out);
    }
    replaceRegion(bounds.topLeft(), regionImage);
}
QByteArray TiledImage::pixelHash() const {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    // A full tile-height strip reads each spilled page once, even when quota
    // prevents retaining decoded pages. The largest strip is bounded at 32 MiB.
    for (int y = 0; y < height_; y += TileSize) {
        const auto strip = region(QRect(0, y, width_, std::min(TileSize, height_ - y)));
        hash.addData(QByteArrayView(reinterpret_cast<const char *>(strip.constBits()), qint64(width_) * strip.height() * 4));
    }
    return hash.result();
}
QByteArray TiledImage::contentIdentity()const{QMutexLocker lock(&identity_->mutex);if(!identity_->value.isEmpty())return identity_->value;QCryptographicHash hash(QCryptographicHash::Sha256);const auto add=[&](quint64 n){char b[8];qToLittleEndian(n,b);hash.addData(QByteArrayView(b,8));};add(pool_?pool_->identity():0);add(width_);add(height_);auto keys=pages_.keys();std::sort(keys.begin(),keys.end());for(const auto key:keys){add(key);add(pages_[key]->id);}identity_->value=hash.result();return identity_->value;}
QRect TiledImage::contentBounds(bool sparse)const{QRect result;for(auto it=pages_.cbegin();it!=pages_.cend();++it){const QPoint origin((it.key()%columns_)*TileSize,(it.key()/columns_)*TileSize);const auto part=(sparse?QRect(0,0,TileSize,TileSize):pool_->alphaBounds(it.value())).translated(origin).intersected(QRect({},size()));if(!part.isEmpty())result=result.united(part);}return result;}
QRect TiledImage::changedTileBounds(const TiledImage &other) const {
    if(size()!=other.size())return QRect({},size()).united(QRect({},other.size()));
    QRect changed;
    const auto include=[&](int index){changed=changed.united(QRect(index%columns_*TileSize,index/columns_*TileSize,TileSize,TileSize));};
    for(auto it=pages_.cbegin();it!=pages_.cend();++it)if(other.pages_.value(it.key())!=it.value())include(it.key());
    for(auto it=other.pages_.cbegin();it!=other.pages_.cend();++it)if(!pages_.contains(it.key()))include(it.key());
    return changed.intersected(QRect({},size()));
}
bool TiledImage::sameContent(const TiledImage &other) const {
    if(identity_==other.identity_&&size()==other.size())return true;
    if (size() != other.size() || pages_.size() != other.pages_.size()) return false;
    for (auto it = pages_.cbegin(); it != pages_.cend(); ++it) if (it.value() != other.pages_.value(it.key())) return false;
    return true;
}
}
