#include "render/cancellation.h"
#include "render/filtered-raster.h"
#include "image-export.h"
#include "png-stream.h"
#include "jpeg-stream.h"
#include "render/compositor.h"
#include <stdexcept>
#include <QJsonArray>
#include <cmath>

namespace compositor {
QImage renderImageExportStrip(const Snapshot &scene,QRect rectangle,bool proof,bool white){
    const auto key=[](const char *value){return QString::fromLatin1(value);};bool filtered=false;int padding=2;
    for(const auto &layer:scene.layers){if(!layerIsRendered(scene,layer))continue;for(const auto &entry:layer.properties.value(key("filters")).toArray()){const auto f=entry.toObject();filtered|=f.value(key("enabled")).toBool(true)&&f.value(key("strength")).toDouble(1)>0;}int halo=0;const Layer *current=&layer;while(current){const auto mask=current->properties.value(key("mask")).toObject();if(!current->mask.isNull()&&mask.value(key("enabled")).toBool(true))halo+=int(std::ceil(mask.value(key("feather")).toDouble()*3));current=scene.find(current->properties.value(key("parentId")).toString());}padding=std::max(padding,halo+2);}
    if(!filtered)return render(scene,rectangle,1,proof,white);
    // Match the existing exporter's 512x64 document grid and padded windows.
    // Antialiasing a rotated image depends on the raster window's clip bounds.
    QImage output(rectangle.size(),QImage::Format_ARGB32_Premultiplied);output.fill(Qt::transparent);
    for(int y=rectangle.top();y<=rectangle.bottom();){const int bottom=std::min(rectangle.bottom()+1,(y/64+1)*64);for(int x=rectangle.left();x<=rectangle.right();){checkRenderCancellation();const int right=std::min(rectangle.right()+1,(x/512+1)*512);const QRect grid(x/512*512,y/64*64,std::min(512,scene.size().width()-x/512*512),std::min(64,scene.size().height()-y/64*64)),window=grid.adjusted(-padding,-padding,padding,padding).intersected(QRect({},scene.size()));const auto image=render(scene,window,1,proof,white);for(int row=y;row<bottom;++row)memcpy(output.scanLine(row-rectangle.y())+(x-rectangle.x())*4,image.constScanLine(row-window.y())+(x-window.x())*4,size_t(right-x)*4);x=right;}y=bottom;}return output;
}
void writeRenderedImage(QIODevice &device,const Snapshot &snapshot,const QString &format,int quality,bool proof,const std::function<bool()> &cancelled){
    const RenderCancellationScope cancellation(cancelled);checkRenderCancellation();
    const FilterRenderSession filterSession;
    if(format!=QStringLiteral("png")&&format!=QStringLiteral("jpeg"))throw std::runtime_error("Unsupported rendered output format");
    const auto &scene=snapshot;const bool white=format==QStringLiteral("jpeg");
    TiledImage composed;if(hasLayerEffects(scene))composed=renderTiled(scene,QRect({},scene.size()),std::make_shared<PagePool>(),proof,cancelled,white);
    QImage strip;int first=-1;
    const auto row=[&](int y){if(cancelled&&cancelled())throw std::runtime_error("Image export cancelled");if(first<0||y>=first+strip.height()){first=y;const QRect region(0,y,scene.size().width(),std::min(64,scene.size().height()-y));strip=composed.isNull()?renderImageExportStrip(scene,region,proof,white):composed.region(region);}return strip.copy(0,y-first,strip.width(),1);};
    const double resolution=snapshot.properties.value(QStringLiteral("resolution")).toDouble(300);
    if(format==QStringLiteral("png"))writePng(device,snapshot.size(),row,resolution,{},cancelled);else writeJpeg(device,snapshot.size(),row,quality,resolution,{},cancelled);
}
}
