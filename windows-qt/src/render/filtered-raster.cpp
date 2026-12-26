#include "canvas-rgba.h"
#include "filtered-raster.h"
#include "filters.h"
#include "beauty.h"
#include "cancellation.h"
#include <QHash>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <array>
#include <cmath>
#include <memory>
#include "include/c/sk_surface.h"
#include "include/c/sk_canvas.h"
#include "include/c/sk_image.h"
#include "include/c/sk_paint.h"

namespace compositor {
namespace {
thread_local FilterRenderSession *session=nullptr;
constexpr int Tile=256;
QString s(const char *value){return QString::fromLatin1(value);}
class Pixels {
    const TiledImage &source_;
    QHash<quint64,QImage> cache_;
public:
    explicit Pixels(const TiledImage &source):source_(source){}
    QRgb at(int x,int y){
        x=std::clamp(x,0,source_.width()-1);y=std::clamp(y,0,source_.height()-1);const int tx=x/512,ty=y/512;const auto key=(quint64(ty)<<32)|quint32(tx);
        if(!cache_.contains(key)){checkRenderCancellation();if(cache_.size()>=32)cache_.clear();cache_[key]=source_.region(QRect(tx*512,ty*512,std::min(512,source_.width()-tx*512),std::min(512,source_.height()-ty*512))).convertToFormat(QImage::Format_ARGB32_Premultiplied);}
        return reinterpret_cast<const QRgb *>(cache_[key].constScanLine(y-ty*512))[x-tx*512];
    }
};
TiledImage projection(const TiledImage &source,int factor){
    if(factor==1)return source;
    const QSize size((source.width()+factor-1)/factor,(source.height()+factor-1)/factor);TiledImage output(size.width(),size.height(),source.pool());Pixels pixels(source);
    for(int top=0;top<size.height();top+=Tile)for(int left=0;left<size.width();left+=Tile){checkRenderCancellation();const auto bounds=QRect(left,top,Tile,Tile).intersected(QRect({},size));QImage tile(bounds.size(),QImage::Format_ARGB32_Premultiplied);
        for(int y=0;renderingContinues(y,bounds.height());++y){auto *row=reinterpret_cast<QRgb *>(tile.scanLine(y));for(int x=0;x<bounds.width();++x){const int gx=left+x,gy=top+y,ix=gx*factor+factor/2-1,iy=gy*factor+factor/2-1;const std::array<QRgb,4> sample{pixels.at(ix,iy),pixels.at(ix+1,iy),pixels.at(ix,iy+1),pixels.at(ix+1,iy+1)};const double coverage=gx+.5<=double(source.width())/factor&&gy+.5<=double(source.height())/factor?1.:0.;const auto channel=[&](int shift){int sum=0;for(const auto value:sample)sum+=int((value>>shift)&255);return int(std::floor(sum/4.))*int(coverage);};row[x]=qRgba(channel(16),channel(8),channel(0),channel(24));}}
        output.replaceRegion(bounds.topLeft(),canvasRgba(tile),[]{checkRenderCancellation();return false;});
    }return output;
}
class FilteredPixels {
    const TiledImage &source_;
    const QJsonArray &filters_;
    QHash<quint64,QImage> cache_;
    FilterRenderCache &stages_;
    QCache<QByteArray,QImage> *shared_;
    QByteArray prefix_;
    int factor_;
    BeautyRenderCache beauty_;
public:
    FilteredPixels(const TiledImage &source,const QJsonArray &filters,FilterRenderCache &stages,QCache<QByteArray,QImage> *shared,QByteArray prefix,int factor):source_(source),filters_(filters),stages_(stages),shared_(shared),prefix_(std::move(prefix)),factor_(factor){}
    QImage tile(int tx,int ty){
        const auto compute=[&]{checkRenderCancellation();return filteredRenderRegion(source_,QRect(tx*Tile,ty*Tile,Tile,Tile),filters_,&stages_,factor_,&beauty_).convertToFormat(QImage::Format_ARGB32_Premultiplied);};
        if(shared_){const auto key=prefix_+':'+QByteArray::number(tx)+','+QByteArray::number(ty);if(auto *image=shared_->object(key))return *image;const auto result=compute();const int cost=int(result.sizeInBytes())+key.size()+128;shared_->insert(key,new QImage(result),cost);return result;}
        const auto key=(quint64(quint32(ty))<<32)|quint32(tx);if(!cache_.contains(key)){if(cache_.size()>=16)cache_.clear();cache_[key]=compute();}return cache_[key];
    }
};
}
FilterRenderSession::FilterRenderSession():previous_(session){session=this;}
FilterRenderSession::~FilterRenderSession(){session=previous_;}
int filterProjectionFactor(const QTransform &matrix){
    const double xx=matrix.m11()*matrix.m11()+matrix.m12()*matrix.m12(),yy=matrix.m21()*matrix.m21()+matrix.m22()*matrix.m22(),cross=matrix.m11()*matrix.m21()+matrix.m12()*matrix.m22(),maximum=std::sqrt((xx+yy+std::sqrt((xx-yy)*(xx-yy)+4*cross*cross))/2);return int(std::pow(2.,std::clamp(std::floor(std::log2(1/std::max(.000001,maximum))),0.,14.)));
}
QJsonArray projectedFilters(const QJsonArray &filters,int factor){
    QJsonArray scaled;for(const auto &entry:filters){auto filter=entry.toObject();if(!filter.value(s("enabled")).toBool(true)||filter.value(s("strength")).toDouble(1)<=0)continue;const auto kind=filter.value(s("kind")).toString();auto values=filter.value(s("values")).toObject();if(kind==s("gaussian")||kind==s("box")||kind==s("surface")||kind==s("motion")||kind==s("usm")||kind==s("highpass")||kind==s("median")){const double radius=values.value(s("radius")).toDouble()/factor;values[s("radius")]=kind==s("median")?std::max(1.,std::round(radius)):radius;filter[s("values")]=values;}scaled.append(filter);}return scaled;
}
void drawFilteredRaster(QPainter &painter,const TiledImage &source,const QJsonArray &filters,const QImage &alpha){
    checkRenderCancellation();const auto original=painter.combinedTransform();const QTransform matrix(float(original.m11()),float(original.m12()),float(original.m21()),float(original.m22()),float(original.dx()),float(original.dy()));bool valid=false;const auto inverse=matrix.inverted(&valid);if(!valid)return;
    const int factor=filterProjectionFactor(matrix);const auto scaled=projectedFilters(filters,factor);int padding=0;for(const auto &entry:filters){const auto filter=entry.toObject();const auto kind=filter.value(s("kind")).toString();if(filter.value(s("enabled")).toBool(true)&&filter.value(s("strength")).toDouble(1)>0&&(kind==s("gaussian")||kind==s("box")||kind==s("motion")))padding+=filterHalo(filter);}
    if(filterWorkspaceReservation(scaled)+qint64(painter.device()->width())*painter.device()->height()*4+40LL*1024*1024>512LL*1024*1024)throw std::runtime_error("Filter workspace exceeds budget");
    const bool crop=!scaled.isEmpty()&&scaled.last().toObject().value(s("kind"))==s("average");
    FilterRenderCache localCache;auto *stages=&localCache;QCache<QByteArray,QImage> *shared=nullptr;QByteArray prefix;
    if(session){
        const auto json=QJsonDocument(scaled).toJson(QJsonDocument::Compact);
        prefix=source.contentIdentity()+QByteArray::number(factor)+':'+QCryptographicHash::hash(json,QCryptographicHash::Sha256);shared=&session->tiles_;if(std::any_of(scaled.begin(),scaled.end(),[](const QJsonValue &entry){return entry.toObject().value(s("kind"))==s("average");})){if(!session->means_.contains(prefix)&&session->means_.size()>=64)session->means_.clear();stages=&session->means_[prefix];}
    }
    const auto reduced=projection(source,factor);FilteredPixels field(reduced,scaled,*stages,shared,std::move(prefix),factor);QImage output(QSize(painter.device()->width(),painter.device()->height()),QImage::Format_ARGB32_Premultiplied);output.fill(Qt::transparent);
    const QRectF local(-padding,-padding,source.width()+2*padding,source.height()+2*padding);const bool aligned=(matrix.m12()==0&&matrix.m21()==0)||(matrix.m11()==0&&matrix.m22()==0);
    const sk_imageinfo_t info{nullptr,output.width(),output.height(),BGRA_8888_SK_COLORTYPE,PREMUL_SK_ALPHATYPE};
    const auto surface=std::unique_ptr<sk_surface_t,decltype(&sk_surface_unref)>(sk_surface_new_raster_direct(&info,output.bits(),size_t(output.bytesPerLine()),nullptr,nullptr,nullptr),sk_surface_unref);
    const auto paint=std::unique_ptr<sk_paint_t,decltype(&sk_paint_delete)>(sk_paint_new(),sk_paint_delete);
    if(!surface||!paint)throw std::runtime_error("Cannot allocate native filter raster surface");
    auto *canvas=sk_surface_get_canvas(surface.get());
    // The C ABI exposes SkM44 storage in column order. Preserve Canvas float32 transforms.
    const sk_matrix44_t transform{float(matrix.m11()),float(matrix.m12()),0,0,float(matrix.m21()),float(matrix.m22()),0,0,0,0,1,0,float(matrix.dx()),float(matrix.dy()),0,1};
    sk_canvas_set_matrix(canvas,&transform);sk_paint_set_antialias(paint.get(),!aligned);
    const auto rect=[](const QRectF &r){return sk_rect_t{float(r.left()),float(r.top()),float(r.right()),float(r.bottom())};};
    if(!crop){const auto bounds=rect(local);sk_canvas_clip_rect_with_operation(canvas,&bounds,INTERSECT_SK_CLIPOP,true);}
    const sk_sampling_options_t sampling{0,false,{0,0},LINEAR_SK_FILTER_MODE,NONE_SK_MIPMAP_MODE};
    const auto visible=inverse.mapRect(QRectF(output.rect())).intersected(local);const int left=int(std::floor(visible.left()/factor/Tile)),top=int(std::floor(visible.top()/factor/Tile)),right=int(std::ceil(visible.right()/factor/Tile)),bottom=int(std::ceil(visible.bottom()/factor/Tile));
    // Process one bounded image at a time; Skia copies only this 256-pixel tile.
    // Cancellation is checked between tiles, including narrow export strips.
    for(int ty=top;ty<bottom;++ty)for(int tx=left;tx<right;++tx){checkRenderCancellation();const QPointF origin(double(tx)*Tile*factor,double(ty)*Tile*factor);QRectF tile(origin,QSizeF(Tile*factor,Tile*factor));if(crop)tile=tile.intersected(local);if(tile.isEmpty()||!matrix.mapRect(tile).intersects(QRectF(output.rect())))continue;auto pixels=field.tile(tx,ty);
        if(!alpha.isNull()){
            // Mix premultiplied pixels before compositing. Drawing two layers
            // with complementary opacity would darken semitransparent edges.
            auto base=reduced.region(QRect(tx*Tile,ty*Tile,pixels.width(),pixels.height())).convertToFormat(QImage::Format_ARGB32_Premultiplied);
            for(int y=0;y<pixels.height();++y){
                auto *dst=pixels.scanLine(y);const auto *src=base.constScanLine(y);
                const int ay=(ty*Tile+y)*factor+factor/2;
                for(int x=0;x<pixels.width();++x){
                    const int ax=(tx*Tile+x)*factor+factor/2;
                    int a=alpha.rect().contains(ax,ay)?alpha.constScanLine(ay)[ax]:0;
                    for(int k=x*4;k<x*4+4;++k)dst[k]=uchar((int(dst[k])*a+src[k]*(255-a)+127)/255);
                }
            }
        }
        const sk_imageinfo_t tileInfo{nullptr,pixels.width(),pixels.height(),BGRA_8888_SK_COLORTYPE,PREMUL_SK_ALPHATYPE};
        const auto image=std::unique_ptr<sk_image_t,decltype(&sk_image_unref)>(sk_image_new_raster_copy(&tileInfo,pixels.constBits(),size_t(pixels.bytesPerLine())),sk_image_unref);
        if(!image)throw std::runtime_error("Cannot allocate native filter tile");
        const auto sourceRect=rect(QRectF((tile.topLeft()-origin)/factor,tile.size()/factor)),destinationRect=rect(tile);
        sk_canvas_draw_image_rect(canvas,image.get(),&sourceRect,&destinationRect,&sampling,paint.get());
    }checkRenderCancellation();painter.save();painter.resetTransform();painter.drawImage(0,0,output);painter.restore();
}
}
