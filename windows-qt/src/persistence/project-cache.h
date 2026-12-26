#pragma once
#include "raster/tiled-image.h"
#include <atomic>
#include <functional>
namespace compositor {
struct DecodeCache {
    DecodeCache(QString root,std::shared_ptr<std::atomic_int> counter);
    ~DecodeCache();
    DecodeCache(const DecodeCache &)=delete;
    struct Entry {
        QString path,id;
        std::shared_ptr<std::atomic_int> counter;
        TiledImage read(QSize size,const std::shared_ptr<PagePool> &pool,const std::function<bool()> &stop)const;
        TiledImage decode(QIODevice &input,qint64 length,QSize size,const std::shared_ptr<PagePool> &pool,const std::function<bool()> &stop)const;
    };
    static Entry entry(const QString &id,QSize size);
private:
    QString previous;
    std::shared_ptr<std::atomic_int> oldHits;
};
}
