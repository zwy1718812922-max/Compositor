#include "color-sampler.h"
#include "canvas-rgba.h"
#include "cancellation.h"
#include "compositor.h"
#include "domain/layer-commands.h"
#include <QJsonArray>
#include <QSet>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <QList>
#include <cmath>

namespace compositor {
ColorSample sampleDocumentColor(const Snapshot &snapshot,QPointF position,int size,const QString &scope,bool mask,const std::function<bool()> &cancelled,std::shared_ptr<PagePool> sharedPool){
    const auto s=[](const char *value){return QString::fromLatin1(value);};const RenderCancellationScope cancellation(cancelled);checkRenderCancellation();ColorSample result;result.point={int(std::floor(position.x())),int(std::floor(position.y()))};
    if(!QRect({},snapshot.size()).contains(result.point)){result.reason=QStringLiteral("画布外，未取色");return result;}
    if(!QList<int>{1,3,5,11,31,51}.contains(size)||!QStringList{s("visible"),s("current"),s("below")}.contains(scope))throw std::runtime_error("Invalid color sampling options");
    const auto *active=snapshot.find(snapshot.activeId());auto scene=snapshot;
    if(scope!=s("visible")){
        if(!active||!layerVisible(snapshot,*active)){result.reason=QStringLiteral("当前图层不可见，未取色");return result;}if(scope==s("current")&&active->type()==s("adjustment")){result.reason=QStringLiteral("调整图层没有独立颜色，请使用合并可见图层");return result;}
        QSet<QString> included,ancestors;auto parent=active->properties.value(s("parentId")).toString();while(!parent.isEmpty()){ancestors.insert(parent);const auto *layer=snapshot.find(parent);if(!layer)break;parent=layer->properties.value(s("parentId")).toString();}
        for(const auto &layer:snapshot.layers){if(scope==s("below")){included.insert(layer.id());if(layer.id()==active->id())break;}else{const Layer *item=&layer;while(item&&item->id()!=active->id())item=snapshot.find(item->properties.value(s("parentId")).toString());if(item)included.insert(layer.id());}}
        included.unite(ancestors);std::erase_if(scene.layers,[&](const Layer &layer){return !included.contains(layer.id());});if(scope==s("current"))for(auto &layer:scene.layers)if(layer.id()==active->id()||ancestors.contains(layer.id()))layer.properties[s("clipping")]=false;
    }
    const int x=result.point.x(),y=result.point.y(),tx=x/128*128,ty=y/128*128,half=size/2;result.region=QRect(tx-32,ty-32,192,192).intersected(QRect({},snapshot.size()));result.rectangle=QRect(x-half,y-half,size,size).intersected(QRect({},snapshot.size()));
    if(renderReservation(scene,result.region.size())>512LL*1024*1024)throw std::runtime_error("Color sampling workspace exceeds budget");
    if(scope==s("current")&&mask&&active&&!active->mask.isNull()){auto layer=*active;auto properties=layer.properties.value(s("mask")).toObject();properties[s("enabled")]=true;layer.properties[s("mask")]=properties;const auto source=renderMask(layer,result.region);result.pixels=QImage(source.size(),QImage::Format_RGBA8888);for(int row=0;renderingContinues(row,source.height());++row)for(int col=0;col<source.width();++col){const int gray=qAlpha(source.pixel(col,row));result.pixels.setPixelColor(col,row,QColor(gray,gray,gray));}}
    else if(sharedPool&&hasLayerEffects(scene))result.pixels=canvasRgba(renderSampleRegion(scene,result.region,sharedPool,true,cancelled));
    else if(hasLayerEffects(scene)){const auto pixels=renderTiled(scene,result.region,std::make_shared<PagePool>(),true,cancelled);result.pixels=canvasRgba(pixels.region(QRect({},pixels.size())));}
    else result.pixels=canvasRgba(render(scene,result.region,1,true));
    std::array<quint64,3> sums{};quint64 alpha=0;for(int gy=result.rectangle.top();gy<=result.rectangle.bottom();++gy){checkRenderCancellation();const auto *row=result.pixels.constScanLine(gy-result.region.y());for(int gx=result.rectangle.left();gx<=result.rectangle.right();++gx){const auto *p=row+(gx-result.region.x())*4;alpha+=p[3];for(int c=0;c<3;++c)sums[size_t(c)]+=quint64(p[c])*p[3];}}
    if(!alpha){result.reason=QStringLiteral("透明区域，未取色");return result;}result.color=QColor(int(std::floor(double(sums[0])/alpha+.5)),int(std::floor(double(sums[1])/alpha+.5)),int(std::floor(double(sums[2])/alpha+.5)),int(std::floor(double(alpha)/(result.rectangle.width()*result.rectangle.height())+.5)));return result;
}
}
