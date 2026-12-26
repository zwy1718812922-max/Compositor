#pragma once
#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QTemporaryDir>
#include <memory>
#include <functional>
#include <vector>
#include <list>

namespace compositor {
class PagePoolStorage;
struct Page {
    quint64 id = 0;
    QSize extent{512,512};
    QByteArray bytes;
    QByteArray encodedReplica;
    bool compressedResident=false;
    QString backing;
    qint64 diskBytes = 0;
    quint64 lastUse = 0;
    QRect alphaBounds;
    bool boundsComputed=false;
    std::shared_ptr<PagePoolStorage> storage;
    quint64 ownerId=0;
    Page *retiredNext=nullptr;
    std::list<std::weak_ptr<Page>>::iterator lruPosition;
    bool inLru=false;
};

class PagePool {
public:
    explicit PagePool(qint64 residentLimit = 192LL * 1024 * 1024,
                      qint64 diskLimit = 2LL * 1024 * 1024 * 1024);
    std::shared_ptr<Page> create(const QByteArray &bytes);
    QByteArray read(const std::shared_ptr<Page> &page);
    QRect alphaBounds(const std::shared_ptr<Page> &page);
    void trim();
    // Operate on the shared production pool including pages created by workers.
    void trimShared(const std::function<bool()> &cancelled);
    static constexpr qint64 MemoryBudget=192LL*1024*1024,DiskBudget=2LL*1024*1024*1024;
    struct Stats { qint64 resident = 0, disk = 0; int pages = 0, pendingDeletes = 0; };
    Stats stats();
    static Stats globalStats();
    static Stats cachedStats();
    quint64 identity()const{return identity_;}
    quint64 storageIdentity()const;
private:
    friend class TiledImage;
    std::shared_ptr<Page> create(const QByteArray &bytes,QSize extent);
    void collect();
    void spill(const std::shared_ptr<Page> &page,bool compact=false);
    void makeRoom(qint64 bytes,const std::shared_ptr<Page> &exclude={});
    std::shared_ptr<PagePoolStorage> storage_;
    std::vector<std::weak_ptr<Page>> pages_;
    quint64 identity_=0;
};

class TiledImage {
public:
    static constexpr int TileSize = 512;
    TiledImage() = default;
    TiledImage(int width, int height, std::shared_ptr<PagePool> pool);
    static TiledImage fromImage(const QImage &image, std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
    int width() const { return width_; }
    int height() const { return height_; }
    bool isNull() const { return width_ <= 0 || height_ <= 0; }
    QSize size() const { return {width_, height_}; }
    QColor pixel(int x, int y) const;
    void setPixel(int x, int y, QColor color);
    QImage region(QRect rectangle) const;
    bool shareAlignedTiles(QPoint origin,const TiledImage &source);
    void replaceRegion(QPoint origin, const QImage &image,const std::function<bool()> &cancelled={});
    void paintSegment(QPointF from, QPointF to, double diameter, double hardness,
                      QColor color, double opacity, bool erase, const QImage &selection = {});
    QByteArray pixelHash() const;
    QByteArray contentIdentity()const;
    QRect contentBounds(bool sparse=false)const;
    bool sameContent(const TiledImage &other) const;
    QRect changedTileBounds(const TiledImage &other) const;
    int allocatedTiles() const { return pages_.size(); }
    std::shared_ptr<PagePool> pool() const { return pool_; }
private:
    int key(int x, int y) const { return y * columns_ + x; }
    int width_ = 0, height_ = 0, columns_ = 0;
    std::shared_ptr<PagePool> pool_;
    struct Identity {QMutex mutex;QByteArray value;};
    std::shared_ptr<Identity> identity_=std::make_shared<Identity>();
    QHash<int, std::shared_ptr<Page>> pages_;
};
}
