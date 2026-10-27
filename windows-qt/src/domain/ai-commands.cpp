#include "ai-commands.h"
#include "layer-commands.h"
#include "interop/png-stream.h"
#include "render/compositor.h"
#include "render/canvas-blur.h"
#include "persistence/project-store.h"
#include <QBuffer>
#include <cmath>
#include <algorithm>
#include <array>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void check(const std::function<bool()> &cancelled){if(cancelled&&cancelled())throw std::runtime_error("AI operation cancelled");}
static int shiftedGray(const QImage &image,int x,int y,QPointF shift){
    const float px=float(x)-float(shift.x()),py=float(y)-float(shift.y());
    if(px<-.5f||py<-.5f||px>=image.width()-.5f||py>=image.height()-.5f)return -1;
    const int ix=int(std::floor(px)),iy=int(std::floor(py));
    const int fx=std::clamp(int((px-ix)*16),0,15),fy=std::clamp(int((py-iy)*16),0,15);
    int value=0;for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx)value+=qRed(image.pixel(std::clamp(ix+dx,0,image.width()-1),std::clamp(iy+dy,0,image.height()-1)))*(dx?fx:16-fx)*(dy?fy:16-fy);
    return value/256;
}
QString aiImageData(const TiledImage &pixels,const std::function<bool()> &cancelled){if(pixels.isNull()||qint64(pixels.width())*pixels.height()>64LL*1024*1024)throw std::runtime_error("AI input exceeds the existing 64MP limit");QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);writePng(buffer,pixels.size(),[&](int y){if(bytes.size()>128LL*1024*1024)throw std::runtime_error("AI input PNG exceeds 128MiB");return pixels.region({0,y,pixels.width(),1});},300,{},cancelled);if(bytes.size()>128LL*1024*1024)throw std::runtime_error("AI input PNG exceeds 128MiB");return s("data:image/png;base64,")+QString::fromLatin1(bytes.toBase64());}
TiledImage refinedSubjectMask(const Snapshot &source,const QString &layerId,const QImage &mask,double feather,int edge,bool combine,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){const auto *layer=source.find(layerId);if(!layer||layer->type()!=s("raster")||layerLocked(source,*layer)||mask.size()!=layer->pixels.size()||!std::isfinite(feather)||feather<0||feather>20||edge< -20||edge>20)throw std::runtime_error("Invalid subject mask target or refinement");const auto transform=layerTransform(layer->properties),inverse=transform.inverted();const int pad=canvasBlurRadius(feather)+std::abs(edge)+2;const double extent=std::max(std::abs(transform.m11())+std::abs(transform.m21()),std::abs(transform.m12())+std::abs(transform.m22()));const int tile=combine&&!layer->mask.isNull()?std::clamp(int(1024/std::max(1.,extent)),1,512):512;TiledImage result(mask.width(),mask.height(),pool);
    for(int y=0;y<mask.height();y+=tile)for(int x=0;x<mask.width();x+=tile){check(cancelled);const auto area=QRect(x,y,tile,tile).intersected(QRect({},mask.size()));const auto expanded=area.adjusted(-pad,-pad,pad,pad);QImage refined(expanded.size(),QImage::Format_ARGB32_Premultiplied);refined.fill(Qt::transparent);const auto clipped=expanded.intersected(QRect({},mask.size()));
        for(int gy=clipped.top();gy<=clipped.bottom();++gy){check(cancelled);auto *row=reinterpret_cast<QRgb *>(refined.scanLine(gy-expanded.y()));for(int gx=clipped.left();gx<=clipped.right();++gx){int gray=qRed(mask.pixel(gx,gy));if(edge)for(const auto &direction:std::array<QPointF,8>{{{1,0},{-1,0},{0,1},{0,-1},{.707,.707},{-.707,.707},{.707,-.707},{-.707,-.707}}}){const int sample=shiftedGray(mask,gx,gy,direction*std::abs(edge));if(sample>=0)gray=edge>0?std::max(gray,sample):std::min(gray,sample);}row[gx-expanded.x()]=qRgb(gray,gray,gray);}}
        if(feather){auto blurred=canvasBlur(refined,feather);refined.fill(Qt::black);QPainter painter(&refined);painter.drawImage(0,0,blurred);}auto pixels=refined.copy(pad,pad,area.width(),area.height()).convertToFormat(QImage::Format_RGBA8888);
        if(combine&&!layer->mask.isNull()&&layer->properties.value(s("mask")).toObject().value(s("enabled")).toBool(true)){const auto world=transform.mapRect(QRectF(area)).toAlignedRect().adjusted(-2,-2,2,2).intersected(QRect({},source.size()));QImage alpha(area.size(),QImage::Format_ARGB32_Premultiplied);alpha.fill(Qt::transparent);if(!world.isEmpty()){const auto surface=renderMask(*layer,world);QPainter painter(&alpha);painter.setRenderHint(QPainter::Antialiasing,std::abs(transform.m12())+std::abs(transform.m21())>1e-9);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.translate(-area.x(),-area.y());painter.setTransform(inverse,true);painter.drawImage(world.topLeft(),surface);}for(int yy=0;yy<area.height();++yy){auto *row=pixels.scanLine(yy);for(int xx=0;xx<area.width();++xx){const auto gray=uchar(std::clamp(int(std::nearbyint(row[xx*4]*qAlpha(alpha.pixel(xx,yy))/255.)),0,255));row[xx*4]=row[xx*4+1]=row[xx*4+2]=gray;row[xx*4+3]=255;}}}result.replaceRegion(area.topLeft(),pixels);
    }return result;
}
Snapshot applySubjectMask(Snapshot source,const QString &layerId,TiledImage mask){auto *layer=source.find(layerId);if(!layer||layerLocked(source,*layer)||mask.size()!=layer->pixels.size())throw std::runtime_error("Subject mask target changed");QJsonObject properties{{s("enabled"),true},{s("linked"),true},{s("defaultColor"),0},{s("density"),1},{s("feather"),0}};for(const auto *key:{"x","y","scale","scaleY","rotation","skew","flipX","flipY"})if(layer->properties.contains(s(key)))properties[s(key)]=layer->properties.value(s(key));layer->properties[s("mask")]=properties;layer->mask=std::move(mask);validateMetadata(ProjectStore::metadata(source));return source;}
Selection subjectSelection(const Snapshot &source,const QString &layerId,const TiledImage &mask,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){const auto updated=applySubjectMask(source,layerId,mask);const auto *layer=updated.find(layerId);const auto bounds=layerTransform(layer->properties).mapRect(QRectF({},mask.size())).toAlignedRect().intersected(QRect({},source.size()));if(bounds.isEmpty())return {};TiledImage alpha(bounds.width(),bounds.height(),pool);for(int y=0;y<bounds.height();y+=512)for(int x=0;x<bounds.width();x+=512){check(cancelled);const auto area=QRect(x,y,512,512).intersected(QRect({},bounds.size()));alpha.replaceRegion(area.topLeft(),renderMask(*layer,area.translated(bounds.topLeft())));}return Selection::fromAlpha(std::move(alpha),bounds.topLeft());}
}
