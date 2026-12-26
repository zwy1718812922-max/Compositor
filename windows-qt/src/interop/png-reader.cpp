#include "png-reader.h"
#include "png-decoder.h"
#include <cstring>
#include <exception>
#include <stdexcept>

namespace compositor {
namespace {
struct Reader {
    QIODevice &device;
    qint64 remaining;
    TiledImage pixels;
    const std::function<bool()> &cancelled;
    const std::function<void(const QImage &)> &capture;
    PngReadStats stats;
    std::exception_ptr failure;
    QImage band;
    int first=-1,pass=-1;
    void check(){if(cancelled&&cancelled())throw std::runtime_error("Project load canceled");}
    int input(unsigned char *bytes,size_t length)noexcept{try{
        check();if(length>quint64(remaining))throw std::runtime_error("Truncated PNG input");stats.maxReadBytes=std::max(stats.maxReadBytes,qint64(length));
        size_t at=0;while(at<length){check();const auto count=device.read(reinterpret_cast<char *>(bytes+at),qint64(length-at));if(count<=0)throw std::runtime_error("PNG input read failed");at+=size_t(count);remaining-=count;}return 1;
    }catch(...){failure=std::current_exception();return 0;}}
    int row(unsigned char *bytes,size_t length,unsigned y,int currentPass,bool load)noexcept{try{
        check();const int start=int(y)/512*512;
        if(first!=start||pass!=currentPass){first=start;pass=currentPass;const QRect area(0,first,pixels.width(),std::min(512,pixels.height()-first));if(load||band.size()!=area.size()){band={};band=load?pixels.region(area):QImage(area.size(),QImage::Format_RGBA8888);}if(band.isNull())throw std::runtime_error("Cannot allocate PNG band");stats.maxBandBytes=std::max(stats.maxBandBytes,qint64(band.sizeInBytes()));}
        auto *line=band.scanLine(int(y)-first);if(load)std::memcpy(bytes,line,length);else{std::memcpy(line,bytes,length);++stats.rows;stats.passes=std::max(stats.passes,currentPass+1);if(int(y)==first+band.height()-1){pixels.replaceRegion({0,first},band,cancelled);if(capture)capture(band);}}return 1;
    }catch(...){failure=std::current_exception();return 0;}}
};
}
TiledImage readPng(QIODevice &device,qint64 offset,qint64 length,QSize expected,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled,PngReadStats *stats,const std::function<void(const QImage &)> &capture){
    if(offset<0||length<45||length>512LL*1024*1024||!device.seek(offset))throw std::runtime_error("Invalid PNG input range");
    Reader reader{device,length,TiledImage(expected.width(),expected.height(),std::move(pool)),cancelled,capture};reader.check();char error[256]{};
    const bool ok=compositor_png_decode(unsigned(expected.width()),unsigned(expected.height()),[](void *owner,unsigned char *bytes,size_t size){return static_cast<Reader *>(owner)->input(bytes,size);},[](void *owner,unsigned char *bytes,size_t size,unsigned y,int pass,int load){return static_cast<Reader *>(owner)->row(bytes,size,y,pass,load!=0);},&reader,error,sizeof(error))!=0;
    if(reader.failure)std::rethrow_exception(reader.failure);if(!ok)throw std::runtime_error(error);reader.check();if(reader.remaining)throw std::runtime_error("Trailing PNG input");if(stats)*stats=reader.stats;return std::move(reader.pixels);
}
}
