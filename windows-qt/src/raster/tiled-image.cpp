#include "tiled-image.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QPainter>
#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <atomic>
#include <QtEndian>

namespace compositor {
class PageQuotaExceeded final:public std::runtime_error {
public:PageQuotaExceeded():std::runtime_error(QStringLiteral("像素分页达到磁盘准入上限。").toUtf8().constData()){}
};
static void fail(const QString &message) { throw std::runtime_error(message.toUtf8().constData()); }
class PagePoolStorage {
public:
    QTemporaryDir directory;
    qint64 residentLimit,diskLimit,resident=0;
    quint64 serial=0,clock=0;
    std::vector<std::weak_ptr<Page>> pages;
    QMutex mutex;
    QMutex retiredMutex;
    Page *retiredHead=nullptr;
    std::atomic<qint64> physicalDisk{0};
    PagePoolStorage(qint64 memory,qint64 disk):residentLimit(memory),diskLimit(disk){if(!directory.isValid())fail(QStringLiteral("无法建立像素分页工作区。"));}
    ~PagePoolStorage(){while(retiredHead){auto *page=retiredHead;retiredHead=page->retiredNext;QFile::remove(page->backing);delete page;}}
};
static constexpr qint64 DefaultResidentLimit=192LL*1024*1024,DefaultDiskLimit=2LL*1024*1024*1024;
static QMutex defaultStorageMutex;
static std::shared_ptr<PagePoolStorage> defaultStorage;
static std::shared_ptr<PagePoolStorage> productionStorage(){
    QMutexLocker guard(&defaultStorageMutex);if(defaultStorage)return defaultStorage;
    auto storage=std::make_shared<PagePoolStorage>(DefaultResidentLimit,DefaultDiskLimit);defaultStorage=storage;return storage;
}
static void collectStorage(PagePoolStorage &storage){
    {
        QMutexLocker guard(&storage.retiredMutex);auto **link=&storage.retiredHead;
        while(*link){auto *page=*link;if(QFile::remove(page->backing)||!QFileInfo::exists(page->backing)){*link=page->retiredNext;storage.physicalDisk.fetch_sub(page->diskBytes);delete page;}else link=&page->retiredNext;}
    }
    storage.resident=0;std::erase_if(storage.pages,[](const auto &page){return page.expired();});
    for(const auto &weak:storage.pages)if(const auto page=weak.lock())storage.resident+=page->bytes.size();
}
PagePool::PagePool(qint64 residentLimit,qint64 diskLimit){
    if(residentLimit<1024*1024||diskLimit<1024*1024)fail(QStringLiteral("像素分页预算无效。"));
    static std::atomic<quint64> identity{0};identity_=++identity;
    // Production pools share one process budget. Explicit lower-limit stores
    // remain isolated for quota and I/O fault injection.
    storage_=residentLimit==DefaultResidentLimit&&diskLimit==DefaultDiskLimit?productionStorage():std::make_shared<PagePoolStorage>(residentLimit,diskLimit);
}
void PagePool::collect(){
    collectStorage(*storage_);std::erase_if(pages_,[](const auto &page){return page.expired();});
}
void PagePool::spill(const std::shared_ptr<Page> &page){
    if(page->bytes.isEmpty())return;
    if(page->backing.isEmpty()){
        const auto encoded=qCompress(page->bytes,1);const auto disk=storage_->physicalDisk.load();
        if(disk+encoded.size()*2>storage_->diskLimit)throw PageQuotaExceeded();
        const auto path=storage_->directory.filePath(QString::number(page->id)+QStringLiteral(".page"));QSaveFile file(path);
        if(!file.open(QIODevice::WriteOnly)||file.write(encoded)!=encoded.size()||!file.commit())fail(QStringLiteral("像素分页写入失败，当前图像保留。"));
        page->backing=path;page->diskBytes=encoded.size();storage_->physicalDisk.fetch_add(page->diskBytes);
    }
    storage_->resident-=page->bytes.size();page->bytes.clear();
}
std::shared_ptr<Page> PagePool::create(const QByteArray &bytes){
    QMutexLocker guard(&storage_->mutex);collect();
    while(storage_->resident+bytes.size()>storage_->residentLimit){
        std::shared_ptr<Page> oldest;for(const auto &weak:storage_->pages)if(const auto page=weak.lock();page&&!page->bytes.isEmpty())if(!oldest||page->lastUse<oldest->lastUse)oldest=page;
        if(!oldest)fail(QStringLiteral("像素驻留预算不足。"));spill(oldest);
    }
    auto page=std::shared_ptr<Page>(new Page,[](Page *page){
        auto storage=page->storage;
        if(!page->backing.isEmpty()){
            if(!QFile::remove(page->backing)&&QFileInfo::exists(page->backing)){
                // Keep the exact owned path charged until deletion succeeds.
                // The intrusive queue allocates nothing in the deleter and has
                // no strong reference back to its owning storage.
                page->bytes.clear();page->storage.reset();QMutexLocker guard(&storage->retiredMutex);page->retiredNext=storage->retiredHead;storage->retiredHead=page;return;
            }
            storage->physicalDisk.fetch_sub(page->diskBytes);
        }
        delete page;
    });
    page->storage=storage_;page->ownerId=identity_;page->id=++storage_->serial;page->lastUse=++storage_->clock;page->bytes=bytes;storage_->resident+=bytes.size();storage_->pages.push_back(page);pages_.push_back(page);return page;
}
QByteArray PagePool::read(const std::shared_ptr<Page> &page){
    if(!page||page->storage!=storage_)fail(QStringLiteral("像素分页不属于当前资源存储。"));
    QMutexLocker guard(&storage_->mutex);page->lastUse=++storage_->clock;if(!page->bytes.isEmpty())return page->bytes;
    QFile file(page->backing);if(!file.open(QIODevice::ReadOnly))fail(QStringLiteral("无法读取像素分页。"));const auto bytes=qUncompress(file.readAll());
    if(bytes.size()!=TiledImage::TileSize*TiledImage::TileSize*4)fail(QStringLiteral("像素分页损坏。"));collect();
    while(storage_->resident+bytes.size()>storage_->residentLimit){
        std::shared_ptr<Page> oldest;for(const auto &weak:storage_->pages)if(const auto candidate=weak.lock();candidate&&candidate!=page&&!candidate->bytes.isEmpty())if(!oldest||candidate->lastUse<oldest->lastUse)oldest=candidate;
        if(!oldest)fail(QStringLiteral("像素分页读取超过驻留预算。"));
        try{spill(oldest);}catch(const PageQuotaExceeded &){
            // Preserve read access at quota without retaining the decoded page.
            return bytes;
        }
    }
    page->bytes=bytes;storage_->resident+=bytes.size();return page->bytes;
}
QRect PagePool::alphaBounds(const std::shared_ptr<Page> &page){
    if(!page||page->storage!=storage_)fail(QStringLiteral("像素分页不属于当前资源存储。"));
    {QMutexLocker guard(&storage_->mutex);if(page->boundsComputed)return page->alphaBounds;}
    const auto bytes=read(page);QRect bounds;int left=512,top=512,right=-1,bottom=-1;for(int y=0;y<512;++y)for(int x=0;x<512;++x)if(uchar(bytes[(y*512+x)*4+3])){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x);bottom=std::max(bottom,y);}if(right>=left)bounds=QRect(QPoint(left,top),QPoint(right,bottom));QMutexLocker guard(&storage_->mutex);page->alphaBounds=bounds;page->boundsComputed=true;return bounds;
}
void PagePool::trim(){
    QMutexLocker guard(&storage_->mutex);collect();for(const auto &weak:pages_)if(const auto page=weak.lock())spill(page);
}
PagePool::Stats PagePool::stats(){
    QMutexLocker guard(&storage_->mutex);collect();Stats result{0,0,int(pages_.size())};for(const auto &weak:pages_)if(const auto page=weak.lock()){result.resident+=page->bytes.size();result.disk+=page->diskBytes;}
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
    result.fill(Qt::transparent);
    const auto clipped = rectangle.intersected(QRect({}, size()));
    if (clipped.isEmpty()) return result;
    for (int ty = clipped.top() / TileSize; ty <= clipped.bottom() / TileSize; ++ty)
        for (int tx = clipped.left() / TileSize; tx <= clipped.right() / TileSize; ++tx) {
            auto it = pages_.constFind(key(tx, ty));
            if (it == pages_.cend()) continue;
            const auto bytes = pool_->read(it.value());
            const auto part = clipped.intersected(QRect(tx * TileSize, ty * TileSize, TileSize, TileSize));
            for (int y = part.top(); y <= part.bottom(); ++y)
                memcpy(result.scanLine(y - rectangle.y()) + (part.x() - rectangle.x()) * 4,
                       bytes.constData() + ((y - ty * TileSize) * TileSize + part.x() - tx * TileSize) * 4,
                       size_t(part.width()) * 4);
        }
    return result;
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
            auto bytes = pages_.contains(index) ? pool_->read(pages_[index]) : QByteArray(TileSize * TileSize * 4, '\0');
            const auto part = clipped.intersected(QRect(tx * TileSize, ty * TileSize, TileSize, TileSize));
            for (int y = part.top(); y <= part.bottom(); ++y)
                memcpy(bytes.data() + ((y - ty * TileSize) * TileSize + part.x() - tx * TileSize) * 4,
                       image.constScanLine(y - origin.y()) + (part.x() - origin.x()) * 4, size_t(part.width()) * 4);
            if (pages_.contains(index) && bytes == pool_->read(pages_[index])) continue;
            if (std::all_of(bytes.cbegin(),bytes.cend(),[](char value) { return value == 0; })) { next.remove(index); continue; }
            next[index] = pool_->create(bytes);
        }
    check();pages_ = std::move(next);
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
    if (!std::isfinite(diameter) || diameter <= 0 || diameter > 2000 || hardness < 0 || hardness > 1 || opacity < 0 || opacity > 1)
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
        if (!selection.isNull()) coverage *= selection.pixelColor(x, y).alphaF();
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
QByteArray TiledImage::contentIdentity()const{QCryptographicHash hash(QCryptographicHash::Sha256);const auto add=[&](quint64 n){char b[8];qToLittleEndian(n,b);hash.addData(QByteArrayView(b,8));};add(pool_?pool_->identity():0);add(width_);add(height_);auto keys=pages_.keys();std::sort(keys.begin(),keys.end());for(const auto key:keys){add(key);add(pages_[key]->id);}return hash.result();}
QRect TiledImage::contentBounds(bool sparse)const{QRect result;for(auto it=pages_.cbegin();it!=pages_.cend();++it){const QPoint origin((it.key()%columns_)*TileSize,(it.key()/columns_)*TileSize);const auto part=(sparse?QRect(0,0,TileSize,TileSize):pool_->alphaBounds(it.value())).translated(origin).intersected(QRect({},size()));if(!part.isEmpty())result=result.united(part);}return result;}
bool TiledImage::sameContent(const TiledImage &other) const {
    if (size() != other.size() || pages_.size() != other.pages_.size()) return false;
    for (auto it = pages_.cbegin(); it != pages_.cend(); ++it) if (it.value() != other.pages_.value(it.key())) return false;
    return true;
}
}
