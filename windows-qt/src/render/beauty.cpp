#include "cancellation.h"
#include "beauty.h"
#include "canvas-rgba.h"
#include "include/c/sk_surface.h"
#include "include/c/sk_canvas.h"
#include "include/c/sk_image.h"
#include <memory>
#include <vector>
#include <QBuffer>
#include <QCryptographicHash>
#include <QImageReader>
#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static QImage decode(const QString &data,QSize expected){if(!data.startsWith(s("data:image/png;base64,"))||data.size()>32*1024*1024)throw std::runtime_error("Invalid beauty cache image");auto bytes=QByteArray::fromBase64(data.mid(22).toLatin1(),QByteArray::AbortOnBase64DecodingErrors);QBuffer buffer(&bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer,"PNG");if(reader.size()!=expected||expected.width()<1||expected.height()<1||expected.width()>4096||expected.height()>4096||qint64(expected.width())*expected.height()>4*1024*1024)throw std::runtime_error("Beauty cache dimensions are invalid");auto image=reader.read();if(image.isNull())throw std::runtime_error("Beauty cache could not be decoded");return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);}
static QImage cachedImage(const QString &data,QSize expected,BeautyRenderCache &cache){
    const auto key=QCryptographicHash::hash(data.toUtf8(),QCryptographicHash::Sha256);
    if(cache.images.contains(key))return cache.images.value(key);
    auto image=decode(data,expected);if(cache.bytes+image.sizeInBytes()>64LL*1024*1024){cache.images.clear();cache.bytes=0;}cache.bytes+=image.sizeInBytes();cache.images.insert(key,image);return image;
}
static QImage sample(const QImage &image,QRectF rectangle,QSize size){
    checkRenderCancellation();QImage pixels(size,QImage::Format_ARGB32_Premultiplied);pixels.fill(Qt::transparent);
    const sk_imageinfo_t info{nullptr,size.width(),size.height(),BGRA_8888_SK_COLORTYPE,PREMUL_SK_ALPHATYPE},sourceInfo{nullptr,image.width(),image.height(),BGRA_8888_SK_COLORTYPE,PREMUL_SK_ALPHATYPE};
    const auto surface=std::unique_ptr<sk_surface_t,decltype(&sk_surface_unref)>(sk_surface_new_raster_direct(&info,pixels.bits(),size_t(pixels.bytesPerLine()),nullptr,nullptr,nullptr),sk_surface_unref);
    const auto source=std::unique_ptr<sk_image_t,decltype(&sk_image_unref)>(sk_image_new_raster_copy(&sourceInfo,image.constBits(),size_t(image.bytesPerLine())),sk_image_unref);
    if(!surface||!source)throw std::runtime_error("Cannot allocate beauty sample surface");
    const sk_rect_t from{0,0,float(image.width()),float(image.height())},to{float(rectangle.left()),float(rectangle.top()),float(rectangle.right()),float(rectangle.bottom())};const sk_sampling_options_t sampling{0,false,{0,0},LINEAR_SK_FILTER_MODE,NONE_SK_MIPMAP_MODE};
    sk_canvas_draw_image_rect(sk_surface_get_canvas(surface.get()),source.get(),&from,&to,&sampling,nullptr);return canvasRgba(pixels);
}
QImage beautyImage(const QImage &input,const QJsonObject &values,QPoint origin,int factor,BeautyRenderCache *provided){
    BeautyRenderCache localCache;auto &cache=provided?*provided:localCache;auto output=input.convertToFormat(QImage::Format_RGBA8888);output.detach();const auto faces=values.value(s("faces")).toArray();if(faces.size()>32)throw std::runtime_error("Too many beauty faces");
    for(const auto &value:faces){
        checkRenderCancellation();const auto face=value.toObject();if(!face.value(s("enabled")).toBool()||face.value(s("blend")).toString().isEmpty())continue;
        const auto r=face.value(s("rect")).toObject();const QRect original(r.value(s("x")).toInt(),r.value(s("y")).toInt(),r.value(s("width")).toInt(),r.value(s("height")).toInt());const QRectF projected(double(original.x())/factor-origin.x(),double(original.y())/factor-origin.y(),double(original.width())/factor,double(original.height())/factor);
        const QRect affected(QPoint(int(std::ceil(projected.left())),int(std::ceil(projected.top()))),QPoint(int(std::ceil(projected.right()))-1,int(std::ceil(projected.bottom()))-1));const auto bounds=affected.intersected(input.rect());if(bounds.isEmpty())continue;
        const auto blend=sample(cachedImage(face.value(s("blend")).toString(),{512,512},cache),projected,input.size()),repair=sample(cachedImage(face.value(s("repair")).toString(),original.size(),cache),projected,input.size());
        const auto settings=face.value(s("settings")).toObject();const auto amount=[&](const char *key){return settings.value(s(key)).toDouble()/100;};
        const double blemish=amount("blemish"),even=amount("even"),smooth=amount("smooth"),brighten=amount("brighten"),redness=amount("redness");
        const bool autoScope=face.value(s("scope"))==s("auto");
        struct Area {double left,top,right,bottom;};std::vector<Area> areas;
        for(const auto &region:face.value(s("regions")).toArray()){const auto area=region.toObject();const double left=area.value(s("x")).toDouble(),top=area.value(s("y")).toDouble();areas.push_back({left,top,left+area.value(s("width")).toDouble(),top+area.value(s("height")).toDouble()});}
        for(int y=bounds.top();y<=bounds.bottom();++y){checkRenderCancellation();auto *row=output.scanLine(y);for(int x=bounds.left();x<=bounds.right();++x){
            auto *out=row+x*4;const auto *b=blend.constScanLine(y)+x*4,*p=repair.constScanLine(y)+x*4;if(!out[3]||!b[3])continue;const double gx=(origin.x()+x+.5)*factor,gy=(origin.y()+y+.5)*factor;
            bool local=autoScope;for(const auto &area:areas)local|=gx>=area.left&&gy>=area.top&&gx<area.right&&gy<area.bottom;
            const double mask=b[3]/255.,patch=local?p[3]/255.*blemish:0,mean=(b[0]+b[1]+b[2])/3.;double color[3];for(int c=0;c<3;++c)color[c]=out[c]+(p[c]-out[c])*patch;const double red=std::max(0.,color[0]-(color[1]+color[2])/2);
            for(int c=0;c<3;++c){double v=color[c]/255;const double mg=(b[c]+(mean-b[c])*even)/255,retouched=(1-2*mg)*v*v+2*mg*v;v+=(retouched-v)*mask*smooth;v+=(1-v)*mask*brighten*.25;if(c==0)v-=red/255*mask*redness*.5;out[c]=uchar(std::clamp(int(std::nearbyint(v*255)),0,255));}
        }}
    }return output;
}
}
