#include "viewport-render.h"
#include "compositor.h"
#include "cancellation.h"
#include "effects.h"
#include "filtered-raster.h"
#include <QSet>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace compositor {
namespace {
constexpr qint64 WorkspaceBudget=512LL*1024*1024;
constexpr qint64 MaximumOutputPixels=32LL*1024*1024;
QString s(const char *value){return QString::fromLatin1(value);}

int viewportHalo(const Snapshot &snapshot,double scale){
    double maximum=2;
    for(const auto &layer:snapshot.layers){
        if(!layerIsRendered(snapshot,layer))continue;
        double padding=2;const Layer *current=&layer;QSet<QString> seen;
        while(current){
            if(seen.contains(current->id()))throw std::runtime_error("Cyclic layer hierarchy");
            seen.insert(current->id());
            if(effectsEnabled(current->properties))padding+=std::ceil(effectPadding(current->properties)*scale)+2;
            const auto parent=current->properties.value(s("parentId")).toString();current=parent.isEmpty()?nullptr:snapshot.find(parent);
        }
        maximum=std::max(maximum,padding);
    }
    if(!std::isfinite(maximum)||maximum>32768)throw std::runtime_error("Viewport effect workspace exceeds budget");
    return int(std::ceil(maximum));
}
}

QImage renderViewport(const Snapshot &snapshot,QRect rectangle,double scale,const std::function<bool()> &cancelled,ViewportRenderCache *cache,bool nativeSurfaces){
    const RenderCancellationScope cancellation(cancelled);checkRenderCancellation();
    if(rectangle.isEmpty())return {};
    if(!std::isfinite(scale)||scale<=0)throw std::runtime_error("Invalid viewport scale");
    const double width=rectangle.width()*scale,height=rectangle.height()*scale;
    if(!std::isfinite(width)||!std::isfinite(height)||width>32768||height>32768)throw std::runtime_error("Viewport dimensions exceed budget");
    const QSize size(std::max(1,qRound(width)),std::max(1,qRound(height)));
    if(qint64(size.width())*size.height()>MaximumOutputPixels)throw std::runtime_error("Viewport pixels exceed budget");
    const FilterRenderSession filters;

    // These styles anchor to the full rendered alpha bounds. Retain the native
    // cache for them; a very large/group surface stays paged all the way through
    // display projection instead of assembling a full-resolution QImage.
    for(const auto &layer:snapshot.layers){
        checkRenderCancellation();
        if(!layerIsRendered(snapshot,layer)||!effectsNeedGlobalBounds(layer.properties))continue;
        bool nativeFits=false;
        if(layer.type()!=s("group")&&layer.type()!=s("adjustment")){
            auto local=layer;local.properties.remove(s("parentId"));local.properties[s("x")]=0;local.properties[s("y")]=0;
            const int padding=effectPadding(local.properties)+4;
            const auto bounds=layerTransform(local.properties).mapRect(QRectF({},layerSize(local))).toAlignedRect().adjusted(-padding,-padding,padding,padding);
            // Match nativeLayerSurface's density before it allocates its image,
            // including its full-density preference for bounded/text layers.
            double density=1;while(density/2>=std::min(1.,scale*2))density/=2;
            if(layer.type()==s("text")||qint64(bounds.width())*bounds.height()<=16LL*1024*1024)density=1;
            while(qint64(std::ceil(bounds.width()*density))*qint64(std::ceil(bounds.height()*density))>16LL*1024*1024&&density/2>=std::min(1.,scale))density/=2;
            const QSize projected(std::max(1,qCeil(bounds.width()*density)),std::max(1,qCeil(bounds.height()*density)));
            Snapshot surface;surface.layers={std::move(local)};
            nativeFits=qint64(projected.width())*projected.height()<=16LL*1024*1024&&renderReservation(surface,bounds.size(),projected,true)+qint64(size.width())*size.height()*4<=WorkspaceBudget;
        }
        if(nativeFits&&!nativeLayerSurface(layer,scale).pixels.isNull())continue;
        // Reuse the expensive global composition for camera-only changes. Keep
        // one paged source per view; closing the view releases its ownership.
        ViewportRenderCache local;auto &cached=cache?*cache:local;
        const auto key=presentationIdentity(snapshot);
        if(cached.key!=key||cached.snapshot.colorProfile!=snapshot.colorProfile||cached.pixels.isNull()){
            auto pixels=renderTiled(snapshot,QRect({},snapshot.size()),std::make_shared<PagePool>(),true,cancelled);
            checkRenderCancellation();cached={key,snapshot,std::move(pixels)};
        }
        const auto pixels=cached.pixels;
        Snapshot display;display.properties=snapshot.properties;display.properties[s("colorMode")]=s("RGB");
        display.layers={Layer{baseLayer(s("raster"),s("Display")),pixels,{}}};
        return renderViewport(display,rectangle,scale,cancelled);
    }

    const int halo=viewportHalo(snapshot,scale);
    QImage output(size,QImage::Format_ARGB32_Premultiplied);
    if(output.isNull())throw std::runtime_error("Cannot allocate viewport image");
    const qint64 available=WorkspaceBudget-output.sizeInBytes();
    std::function<void(QRect)> compose=[&](QRect tile){
        checkRenderCancellation();
        const QRect sample=tile.adjusted(-halo,-halo,halo,halo);
        const double worldWidth=std::ceil(sample.width()/scale),worldHeight=std::ceil(sample.height()/scale);
        const bool valid=worldWidth<std::numeric_limits<int>::max()-2.&&worldHeight<std::numeric_limits<int>::max()-2.;
        const bool fits=valid&&renderReservation(snapshot,QSize(int(worldWidth),int(worldHeight)),sample.size(),!nativeSurfaces)<=available;
        if(!fits){
            if(tile.width()==1&&tile.height()==1)throw std::runtime_error("Viewport workspace exceeds budget");
            if(tile.width()>=tile.height()&&tile.width()>1){
                const int first=tile.width()/2;compose(QRect(tile.topLeft(),QSize(first,tile.height())));compose(QRect(tile.topLeft()+QPoint(first,0),QSize(tile.width()-first,tile.height())));
            }else{
                const int first=tile.height()/2;compose(QRect(tile.topLeft(),QSize(tile.width(),first)));compose(QRect(tile.topLeft()+QPoint(0,first),QSize(tile.width(),tile.height()-first)));
            }
            return;
        }
        const auto pixels=render(snapshot,rectangle,scale,true,false,true,sample,nativeSurfaces);
        if(pixels.size()!=sample.size())throw std::runtime_error("Incomplete viewport render");
        for(int y=0;renderingContinues(y,tile.height());++y)
            std::memcpy(output.scanLine(tile.y()+y)+tile.x()*4,pixels.constScanLine(halo+y)+halo*4,size_t(tile.width())*4);
    };
    compose(QRect({},size));checkRenderCancellation();return output;
}
}
