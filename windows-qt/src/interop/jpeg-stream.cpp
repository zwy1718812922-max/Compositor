#include "jpeg-stream.h"
#include "jpeg-encoder.h"
#include <algorithm>
#include <cmath>
#include <exception>
#include <memory>
#include <stdexcept>
#include <vector>

namespace compositor {
void writeJpeg(QIODevice &device,QSize size,const std::function<QImage(int)> &row,int quality,double resolution,const QByteArray &icc,const std::function<bool()> &cancelled){
    if(size.width()<1||size.height()<1||size.width()>16384||size.height()>16384||quality<1||quality>100||!std::isfinite(resolution)||resolution<1||resolution>9600||icc.size()>4*1024*1024)throw std::runtime_error("Invalid JPEG dimensions, quality, resolution, or ICC size");
    const auto check=[&]{if(cancelled&&cancelled())throw std::runtime_error("JPEG export cancelled");};check();
    struct Destination{QIODevice &device;std::exception_ptr failure;};Destination output{device,{}};
    const auto write=[](void *owner,const unsigned char *bytes,size_t length)->int{auto &output=*static_cast<Destination *>(owner);try{qint64 offset=0;while(offset<qint64(length)){const auto count=output.device.write(reinterpret_cast<const char *>(bytes)+offset,qint64(length)-offset);if(count<=0)throw std::runtime_error("JPEG output write failed");offset+=count;}return 1;}catch(...){output.failure=std::current_exception();return 0;}};
    std::unique_ptr<compositor_jpeg_encoder,decltype(&compositor_jpeg_destroy)> encoder(compositor_jpeg_create(),compositor_jpeg_destroy);if(!encoder)throw std::runtime_error("Cannot allocate JPEG encoder");
    const auto require=[&](int success){if(success)return;if(output.failure)std::rethrow_exception(output.failure);throw std::runtime_error(compositor_jpeg_error(encoder.get()));};
    require(compositor_jpeg_start(encoder.get(),unsigned(size.width()),unsigned(size.height()),quality,unsigned(std::floor(resolution+.5)),reinterpret_cast<const unsigned char *>(icc.constData()),unsigned(icc.size()),write,&output));
    std::vector<unsigned char> rgb(size_t(size.width())*3);
    for(int y=0;y<size.height();++y){check();const auto image=row(y).convertToFormat(QImage::Format_RGBA8888_Premultiplied);if(image.width()!=size.width()||image.height()!=1)throw std::runtime_error("JPEG row has unexpected dimensions");const auto *pixels=image.constScanLine(0);for(int x=0;x<size.width();++x)for(int channel=0;channel<3;++channel)rgb[size_t(x)*3+channel]=static_cast<unsigned char>(std::clamp(int(pixels[x*4+channel])+255-int(pixels[x*4+3]),0,255));require(compositor_jpeg_row(encoder.get(),rgb.data()));}
    check();require(compositor_jpeg_finish(encoder.get()));check();
}
}
