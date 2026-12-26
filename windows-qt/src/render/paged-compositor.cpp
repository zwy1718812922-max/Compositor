#include "cancellation.h"
#include "compositor.h"
#include "effects.h"
#include "filters.h"
#include "filtered-raster.h"
#include "raster/pixel-read-scope.h"
#include <QJsonArray>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <QCache>
#include <QMutexLocker>
#include <QScopedValueRollback>
#include <QSet>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <deque>
#include <future>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
static thread_local bool presentationCacheActive=false;
struct SourceSurfaceCapture {const Snapshot *owner=nullptr;SourcePresentationStats *stats=nullptr;qint64 bytes=0;};
static thread_local SourceSurfaceCapture *sourceSurfaceCapture=nullptr;
static QMutex effectCacheMutex;
static QCache<QByteArray,TiledImage> effectPageCache(96*1024*1024);
void clearEffectCache(){QMutexLocker guard(&effectCacheMutex);effectPageCache.clear();}
static bool hasEffects(const Layer &layer){return effectsEnabled(layer.properties);}
bool layerIsRendered(const Snapshot &snapshot,const Layer &layer){
    const Layer *current=&layer;QSet<QString> seen;
    while(current){
        if(!current->properties.value(s("visible")).toBool(true)||current->properties.value(s("opacity")).toDouble(1)==0)return false;
        if(seen.contains(current->id()))throw std::runtime_error("Cyclic layer hierarchy");seen.insert(current->id());const auto parent=current->properties.value(s("parentId")).toString();if(parent.isEmpty())break;current=snapshot.find(parent);if(!current)throw std::runtime_error("Layer parent is missing");
    }
    return true;
}
bool hasLayerEffects(const Snapshot &snapshot){return std::any_of(snapshot.layers.begin(),snapshot.layers.end(),[&](const Layer &layer){return hasEffects(layer)&&layerIsRendered(snapshot,layer);});}
static int maskHalo(const Snapshot &snapshot){
    int halo=2;for(const auto &layer:snapshot.layers)if(layerIsRendered(snapshot,layer))halo=std::max(halo,int(std::ceil(layer.properties.value(s("mask")).toObject().value(s("feather")).toDouble()*3))+2);return halo;
}
static QRect surfaceBounds(const Snapshot &snapshot,const Layer &layer,QSet<QString> seen={}){
    if(seen.contains(layer.id()))throw std::runtime_error("Cyclic layer hierarchy");
    seen.insert(layer.id());
    const auto properties=layer.properties;
    const auto mask=properties.value(s("mask")).toObject();
    const double maskPad=!layer.mask.isNull()&&mask.value(s("enabled")).toBool(true)?mask.value(s("feather")).toDouble()*3:0;
    if(layer.type()==s("group")){
        QRectF bounds;bool first=true;
        if(properties.contains(s("artboard")))bounds=QRectF({properties.value(s("x")).toDouble(),properties.value(s("y")).toDouble()},layerSize(layer));
        else for(const auto &child:snapshot.layers)if(child.properties.value(s("parentId")).toString()==layer.id()&&child.type()!=s("adjustment")&&child.properties.value(s("visible")).toBool(true)&&child.properties.value(s("opacity")).toDouble(1)>0){const auto rectangle=surfaceBounds(snapshot,child,seen);bounds=first?QRectF(rectangle):bounds.united(rectangle);first=false;}
        const double pad=effectPadding(properties)+maskPad;return bounds.adjusted(-pad,-pad,pad,pad).toAlignedRect();
    }
    QRectF local(QPointF(),layerSize(layer));double stroke=0;
    if(layer.type()==s("shape")){const auto shape=properties.value(s("shape")).toObject();local=shapePath(shape).boundingRect();if(shape.value(s("stroke")).toString()!=s("none"))stroke=shape.value(s("strokeWidth")).toDouble(1)*(shape.value(s("lineJoin"))==s("miter")?10:1);}
    double filters=0;for(const auto &entry:properties.value(s("filters")).toArray()){const auto filter=entry.toObject();if(filter.value(s("enabled")).toBool(true))filters+=filterHalo(filter);}
    const double scale=std::max(properties.value(s("scale")).toDouble(1),properties.value(s("scaleY")).toDouble(properties.value(s("scale")).toDouble(1)));
    const double text=layer.type()==s("text")&&layer.pixels.isNull()?properties.value(s("fontSize")).toDouble()*scale:2;
    const double pad=effectPadding(properties)+filters*scale+maskPad+text;
    return layerTransform(properties).mapRect(local.adjusted(-stroke,-stroke,stroke,stroke)).adjusted(-pad,-pad,pad,pad).toAlignedRect();
}
QByteArray presentationIdentity(const Snapshot &snapshot){
    auto properties=snapshot.properties;properties.remove(s("activeId"));QCryptographicHash hash(QCryptographicHash::Sha256);hash.addData(QJsonDocument(properties).toJson(QJsonDocument::Compact));
    hash.addData(snapshot.colorProfile?QByteArray("icc:")+snapshot.colorProfile->digest():QByteArray("icc:none"));
    for(const auto &layer:snapshot.layers){auto p=layer.properties;for(const auto &key:{s("name"),s("locked"),s("collapsed")})p.remove(key);hash.addData(QJsonDocument(p).toJson(QJsonDocument::Compact));hash.addData(layer.pixels.contentIdentity());hash.addData(layer.mask.contentIdentity());for(auto it=layer.attachments.cbegin();it!=layer.attachments.cend();++it)if(it.key().startsWith(s("pattern/"))){hash.addData(it.key().toUtf8());hash.addData(it.value());}}return hash.result();
}
static QRect presentationDamage(const Snapshot &before,const Snapshot &after){
    const QRect full({},after.size());auto a=before.properties,b=after.properties;a.remove(s("activeId"));b.remove(s("activeId"));if(a!=b||before.colorProfile!=after.colorProfile||before.layers.size()!=after.layers.size())return full;
    bool translationOnly=true;for(size_t i=0;i<after.layers.size()&&translationOnly;++i){const auto &old=before.layers[i],&layer=after.layers[i];auto ap=old.properties,bp=layer.properties;for(const auto *key:{"x","y"}){ap.remove(s(key));bp.remove(s(key));}auto am=ap.value(s("mask")).toObject(),bm=bp.value(s("mask")).toObject();if(am.value(s("linked")).toBool()&&bm.value(s("linked")).toBool()){for(const auto *key:{"x","y"}){am.remove(s(key));bm.remove(s(key));}ap[s("mask")]=am;bp[s("mask")]=bm;}translationOnly=ap==bp&&old.pixels.sameContent(layer.pixels)&&old.mask.sameContent(layer.mask)&&old.attachments==layer.attachments;}
    QRect dirty;for(size_t i=0;i<after.layers.size();++i){const auto &old=before.layers[i],&layer=after.layers[i];if(old.id()!=layer.id())return full;if(old.properties==layer.properties&&old.pixels.sameContent(layer.pixels)&&old.mask.sameContent(layer.mask)&&old.attachments==layer.attachments)continue;
        if(layer.type()==s("adjustment")||old.type()==s("adjustment"))return full;
        // Pixel-only edits on a plain raster affect its changed pages, not the
        // full layer. Keep global filters, effects and group dependencies conservative.
        if(layer.type()==s("raster")&&!layer.properties.contains(s("smartObject"))&&old.properties==layer.properties&&old.attachments==layer.attachments&&old.mask.sameContent(layer.mask)&&layer.properties.value(s("parentId")).toString().isEmpty()&&!hasEffects(layer)&&layer.properties.value(s("filters")).toArray().isEmpty()){
            const auto local=layer.pixels.changedTileBounds(old.pixels);
            if(!local.isEmpty()){const auto transform=layerTransform(layer.properties);const bool aligned=transform.m11()==1&&transform.m22()==1&&transform.m12()==0&&transform.m21()==0&&transform.dx()==std::floor(transform.dx())&&transform.dy()==std::floor(transform.dy());const auto bounds=aligned?transform.mapRect(local):transform.mapRect(QRectF(local).adjusted(-2,-2,2,2)).toAlignedRect().adjusted(-2,-2,2,2);dirty=dirty.united(bounds);}
            continue;
        }
        dirty=dirty.united(surfaceBounds(before,old).adjusted(-2,-2,2,2)).united(surfaceBounds(after,layer).adjusted(-2,-2,2,2));
        // A pure translation preserves the clipping graph. Only ancestor effects
        // can spread this change beyond the moved content's old/new bounds.
        for(const auto *scene:{&before,&after}){const Layer *parent=scene->find(layer.id());while(parent){const auto id=parent->properties.value(s("parentId")).toString();parent=id.isEmpty()?nullptr:scene->find(id);if(parent&&(!translationOnly||hasEffects(*parent)))dirty=dirty.united(surfaceBounds(*scene,*parent).adjusted(-2,-2,2,2));}}
    }
    // Adjustment filters above the changed object can spread pixels globally.
    if(!dirty.isEmpty())for(const auto *scene:{&before,&after})for(const auto &layer:scene->layers)if(layerIsRendered(*scene,layer)&&(layer.type()==s("adjustment")||layer.type()==s("fill")||(layer.properties.value(s("clipping")).toBool()&&!translationOnly)))return full;
    return dirty.intersected(full);
}
// A transparent, ordinary source-over layer outside this tile cannot affect
// its pixels. Keep clipping bases, adjustments and artboards conservative.
class PresentationPlan {
    struct Node {int parent=-1;QRect bounds;bool outsideCanBeRemoved=false,emptyCanBeRemoved=false;};
    const Snapshot &snapshot_;
    std::vector<Node> nodes_;
public:
    explicit PresentationPlan(const Snapshot &snapshot):snapshot_(snapshot){
        QHash<QString,QString> bases;QSet<QString> protectedBases;QHash<QString,int> indices;
        for(size_t i=0;i<snapshot.layers.size();++i){const auto &layer=snapshot.layers[i];indices[layer.id()]=int(i);const auto parent=layer.properties.value(s("parentId")).toString();if(layer.properties.value(s("clipping")).toBool())protectedBases.insert(bases.value(parent));else bases[parent]=layer.id();}
        for(const auto &layer:snapshot.layers){checkRenderCancellation();const auto type=layer.type(),blend=layer.properties.value(s("blend")).toString(s("source-over"));const bool clipped=layer.properties.value(s("clipping")).toBool()||protectedBases.contains(layer.id());Node node;node.parent=indices.value(layer.properties.value(s("parentId")).toString(),-1);node.outsideCanBeRemoved=type!=s("group")&&type!=s("adjustment")&&type!=s("fill")&&!clipped&&blend==s("source-over");if(node.outsideCanBeRemoved)node.bounds=surfaceBounds(snapshot,layer);node.emptyCanBeRemoved=type==s("group")&&!clipped&&!layer.properties.contains(s("artboard"))&&!hasEffects(layer)&&(blend==s("source-over")||blend==s("pass-through"));nodes_.push_back(node);}
    }
    Snapshot tile(QRect region)const{
        std::vector<bool> keep(nodes_.size());std::vector<int> children(nodes_.size(),0),empty;
        for(size_t i=0;i<nodes_.size();++i){keep[i]=!nodes_[i].outsideCanBeRemoved||nodes_[i].bounds.intersects(region);if(keep[i]&&nodes_[i].parent>=0)++children[nodes_[i].parent];}
        for(size_t i=0;i<nodes_.size();++i)if(keep[i]&&nodes_[i].emptyCanBeRemoved&&!children[i])empty.push_back(int(i));
        while(!empty.empty()){const int i=empty.back();empty.pop_back();if(!keep[i])continue;keep[i]=false;const int parent=nodes_[i].parent;if(parent>=0&&!--children[parent]&&keep[parent]&&nodes_[parent].emptyCanBeRemoved)empty.push_back(parent);}
        Snapshot result{snapshot_.properties,{},snapshot_.colorProfile,snapshot_.selectedLayers};result.layers.reserve(nodes_.size());for(size_t i=0;i<nodes_.size();++i)if(keep[i])result.layers.push_back(snapshot_.layers[i]);return result;
    }
};
template<class Compose> static void composeSourcePages(TiledImage &output,bool parallel,const std::function<bool()> &cancelled,Compose compose){
    QMutex cancelMutex;const auto stopped=[&]{QMutexLocker guard(&cancelMutex);return cancelled&&cancelled();};const RenderCancellationScope joinedScope(stopped);
    const auto work=[&](QRect part){const RenderCancellationScope workerScope(stopped);const PixelReadScope reads(true);checkRenderCancellation();return compose(part);};
    struct Pending {QRect part;std::future<QImage> image;};std::deque<Pending> pending;
    const auto publish=[&]{auto next=std::move(pending.front());pending.pop_front();const auto image=next.image.get();checkRenderCancellation();output.replaceRegion(next.part.topLeft(),image,stopped);};
    for(int y=0;y<output.height();y+=512)for(int x=0;x<output.width();x+=512){checkRenderCancellation();const QRect part(x,y,std::min(512,output.width()-x),std::min(512,output.height()-y));
        if(parallel){pending.push_back({part,std::async(std::launch::async,work,part)});if(pending.size()==2)publish();}
        else output.replaceRegion(part.topLeft(),work(part),stopped);
    }
    while(!pending.empty())publish();
}
TiledImage renderPresentationSource(const Snapshot &snapshot,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled,SourcePresentationStats *stats,const Snapshot *previous,const TiledImage *previousPixels,double displayDensity){
    const QScopedValueRollback<bool> cacheScope(presentationCacheActive,true);const RenderCancellationScope scope(cancelled);checkRenderCancellation();SourcePresentationStats measured;SourceSurfaceCapture capture{&snapshot,&measured,0};const QScopedValueRollback<SourceSurfaceCapture *> surfaceScope(sourceSurfaceCapture,&capture);
    // An unchanged, full-canvas raster already is the exact composited source.
    // Share its immutable pages instead of duplicating a 16K image for display.
    if(snapshot.layers.size()==1&&!snapshot.colorProfile&&snapshot.properties.value(s("colorMode")).toString(s("RGB"))==s("RGB")){
        const auto &layer=snapshot.layers.front();const auto p=layer.properties;
        if(layer.type()==s("raster")&&layer.pixels.size()==snapshot.size()&&layer.mask.isNull()&&layerIsRendered(snapshot,layer)&&layerTransform(p).isIdentity()&&p.value(s("parentId")).toString().isEmpty()&&p.value(s("opacity")).toDouble(1)==1&&p.value(s("fillOpacity")).toDouble(1)==1&&p.value(s("blend")).toString(s("source-over"))==s("source-over")&&!p.value(s("clipping")).toBool()&&!hasEffects(layer)&&p.value(s("filters")).toArray().isEmpty()&&!p.contains(s("smartObject"))&&!p.contains(s("cornerRadii"))&&p.value(s("cornerRadius")).toDouble()==0){
            measured.reused=true;
            if(previous&&previousPixels&&!previousPixels->isNull()&&previousPixels->size()==snapshot.size()){const auto dirty=presentationDamage(*previous,snapshot);if(dirty!=QRect({},snapshot.size())){measured.incremental=true;measured.damage=dirty;}}
            if(stats)*stats=measured;return layer.pixels;
        }
    }
    if(!previous){const PixelReadScope reads(true);for(const auto &layer:snapshot.layers){checkRenderCancellation();if(!layer.pixels.isNull())layer.pixels.contentBounds(qint64(layer.pixels.width())*layer.pixels.height()>8LL*1024*1024);}}
    bool reusable=snapshot.properties.value(s("colorMode")).toString(s("RGB"))==s("RGB");qint64 bytes=0;
    for(const auto &layer:snapshot.layers){if(!layerIsRendered(snapshot,layer))continue;if(layer.type()==s("group")){if(hasEffects(layer))reusable=false;continue;}if(layer.type()!=s("raster")&&(layer.type()!=s("text")||layer.pixels.isNull())){reusable=false;continue;}
        const auto props=layer.properties;const double x=props.value(s("x")).toDouble(),y=props.value(s("y")).toDouble();if(x!=std::floor(x)||y!=std::floor(y))reusable=false;
        auto local=props;local[s("x")]=0;local[s("y")]=0;const int padding=effectPadding(props)+4;const auto bounds=layerTransform(local).mapRect(QRectF({},layerSize(layer))).toAlignedRect().adjusted(-padding,-padding,padding,padding);const qint64 pixels=qint64(bounds.width())*bounds.height();if(pixels>16LL*1024*1024){if(hasEffects(layer)||!layer.mask.isNull()||!props.value(s("filters")).toArray().isEmpty())reusable=false;continue;}bytes+=pixels*4;if(bytes>192LL*1024*1024)reusable=false;
    }
    // Prepare each native surface once, then reuse it for the sharp source and
    // subsequent gestures. Complex or oversized documents keep the paged path.
    // Oversized plain rasters also warm the density needed by the current view.
    // The composited source remains full resolution; the first drag reuses this cache.
    QHash<QString,NativeLayerSurface> preparedSurfaces;
    const auto warm=[&]{QElapsedTimer timer;timer.start();const PixelReadScope reads(true);qint64 held=0;for(const auto &layer:snapshot.layers)if(layerIsRendered(snapshot,layer)){checkRenderCancellation();if(measured.layerSurfaces.contains(layer.id()))continue;auto surface=nativeLayerSurface(layer,1);if(surface.pixels.isNull()&&displayDensity>0&&displayDensity<1&&layer.type()==s("raster")&&layer.mask.isNull()&&!hasEffects(layer)&&layer.properties.value(s("filters")).toArray().isEmpty())nativeLayerSurface(layer,displayDensity);if(reusable&&held+surface.pixels.sizeInBytes()<=192LL*1024*1024){preparedSurfaces.insert(layer.id(),surface);held+=surface.pixels.sizeInBytes();}}measured.warmMs=timer.nsecsElapsed()/1e6;};
    if(previous&&previousPixels&&!previousPixels->isNull()&&previousPixels->size()==snapshot.size()){
        auto dirty=presentationDamage(*previous,snapshot);const QRect full({},snapshot.size());
        if(dirty!=full){if(reusable&&!dirty.isEmpty())warm();QElapsedTimer elapsed;elapsed.start();auto output=*previousPixels;
            if(!dirty.isEmpty()){
                dirty=QRect(QPoint(dirty.left()/512*512,dirty.top()/512*512),QPoint((dirty.right()/512+1)*512-1,(dirty.bottom()/512+1)*512-1)).intersected(full);TiledImage patch;
                if(reusable){
                    patch=TiledImage(dirty.width(),dirty.height(),pool);const int halo=maskHalo(snapshot);const QSize expanded(512+2*halo,512+2*halo);const qint64 allowance=renderReservation(snapshot)+std::min(qint64(snapshot.size().width())*snapshot.size().height(),24LL*1024*1024)*6;const bool parallel=2*renderReservation(snapshot,expanded,expanded)+8LL*1024*1024<=allowance;const PresentationPlan plan(snapshot);
                    composeSourcePages(patch,parallel,cancelled,[&](QRect part){const auto region=part.translated(dirty.topLeft()).adjusted(-halo,-halo,halo,halo);return render(plan.tile(region),region,1,true,false,true,{},true,&preparedSurfaces).copy(halo,halo,part.width(),part.height());});measured.reused=true;
                }else {
                    // Discard off-page siblings before preparing style surfaces.
                    // The plan retains masks, groups and non-local dependencies.
                    const auto subset=PresentationPlan(snapshot).tile(dirty.adjusted(-2,-2,2,2));
                    patch=renderTiled(subset,dirty,pool,true,cancelled);
                }
                checkRenderCancellation();
                if(!output.shareAlignedTiles(dirty.topLeft(),patch)){
                    for(int y=0;y<dirty.height();y+=512){
                        checkRenderCancellation();
                        output.replaceRegion(dirty.topLeft()+QPoint(0,y),
                            patch.region(QRect(0,y,dirty.width(),std::min(512,dirty.height()-y))),cancelled);
                    }
                }
            }
            measured.incremental=true;measured.damage=dirty;measured.composeMs=elapsed.nsecsElapsed()/1e6;if(stats)*stats=measured;return output;
        }
    }
    TiledImage output;QElapsedTimer timer;if(reusable){
        warm();timer.start();output=TiledImage(snapshot.size().width(),snapshot.size().height(),pool);const int halo=maskHalo(snapshot);const PresentationPlan plan(snapshot);
        // Preparation and mip construction are sequential phases of the same
        // reservation. Reuse its mip allowance for a second bounded tile worker.
        const qint64 mipAllowance=std::min(qint64(snapshot.size().width())*snapshot.size().height(),24LL*1024*1024)*6;
        const QSize expanded(512+2*halo,512+2*halo);
        const auto tileReservation=renderReservation(snapshot,expanded,expanded);
        const bool parallel=2*tileReservation+8LL*1024*1024<=renderReservation(snapshot)+mipAllowance;
        composeSourcePages(output,parallel,cancelled,[&](QRect part){const auto region=part.adjusted(-halo,-halo,halo,halo);return render(plan.tile(region),region,1,true,false,true,{},true,&preparedSurfaces).copy(halo,halo,part.width(),part.height());});
        measured.reused=true;measured.composeMs=timer.nsecsElapsed()/1e6;measured.finalTilesMs=measured.composeMs;
    }
    else{timer.start();output=renderTiled(snapshot,QRect({},snapshot.size()),pool,true,cancelled);measured.composeMs=timer.nsecsElapsed()/1e6;warm();}checkRenderCancellation();if(stats)*stats=measured;return output;
}
QImage renderRetouchRegion(const Snapshot &snapshot,QRect rectangle){
    return renderSampleRegion(snapshot,rectangle,std::make_shared<PagePool>(),false);
}
QImage renderSampleRegion(const Snapshot &snapshot,QRect rectangle,std::shared_ptr<PagePool> pool,bool proof,const std::function<bool()> &cancelled){
    const QScopedValueRollback<bool> cacheScope(presentationCacheActive,true);
    return renderTiled(snapshot,rectangle,std::move(pool),proof,cancelled).region(QRect({},rectangle.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
TiledImage renderTiled(const Snapshot &snapshot,QRect rectangle,std::shared_ptr<PagePool> pool,bool proof,const std::function<bool()> &cancelled,bool whiteBackground){
    const RenderCancellationScope cancellation(cancelled);const auto check=[]{checkRenderCancellation();};check();
    const FilterRenderSession filterSession;
    const PixelReadScope reads(presentationCacheActive);
    if(rectangle.isEmpty())throw std::runtime_error("Empty composition rectangle");
    auto prepared=snapshot;std::vector<std::pair<int,QString>> styled;
    for(const auto &layer:snapshot.layers)if(hasEffects(layer)&&layerIsRendered(snapshot,layer)){
        int depth=0;auto parent=layer.properties.value(s("parentId")).toString();QSet<QString> seen;
        while(!parent.isEmpty()){if(seen.contains(parent))throw std::runtime_error("Cyclic layer hierarchy");seen.insert(parent);const auto *ancestor=snapshot.find(parent);if(!ancestor)break;++depth;parent=ancestor->properties.value(s("parentId")).toString();}
        styled.push_back({depth,layer.id()});
    }
    std::stable_sort(styled.begin(),styled.end(),[](const auto &a,const auto &b){return a.first>b.first;});
    for(const auto &[depth,id]:styled){
        Q_UNUSED(depth);check();const auto *found=prepared.find(id);if(!found)continue;const auto owner=*found;
        auto raw=prepared;QSet<QString> members;
        for(const auto &layer:prepared.layers){const Layer *current=&layer;QSet<QString> seen;while(current&&current->id()!=id){if(seen.contains(current->id()))throw std::runtime_error("Cyclic layer hierarchy");seen.insert(current->id());current=prepared.find(current->properties.value(s("parentId")).toString());}if(current)members.insert(layer.id());}
        if(presentationCacheActive&&owner.properties.value(s("parentId")).toString().isEmpty()&&std::none_of(prepared.layers.begin(),prepared.layers.end(),[](const Layer &layer){return layer.type()==s("adjustment")||layer.properties.value(s("clipping")).toBool();})&&!surfaceBounds(prepared,owner).intersects(rectangle.adjusted(-maskHalo(prepared),-maskHalo(prepared),maskHalo(prepared),maskHalo(prepared)))){std::erase_if(prepared.layers,[&](const Layer &layer){return members.contains(layer.id());});continue;}
        std::erase_if(raw.layers,[&](const Layer &layer){return !members.contains(layer.id());});auto *root=raw.find(id);
        root->properties[s("parentId")]=QJsonValue();root->properties[s("stylesEnabled")]=false;root->properties[s("opacity")]=1;root->properties[s("fillOpacity")]=1;root->properties[s("blend")]=s("source-over");root->properties[s("visible")]=true;root->properties[s("clipping")]=false;
        auto bounds=surfaceBounds(prepared,owner);
        // Match the existing editor's bounded local surfaces and its document fallback.
        if(bounds.isEmpty()||bounds.width()>16384||bounds.height()>16384||qint64(bounds.width())*bounds.height()>32LL*1024*1024)bounds=QRect({},snapshot.size());
        const auto effectKey=presentationIdentity(raw)+QJsonDocument(owner.properties).toJson(QJsonDocument::Compact)+QByteArray(":")+QByteArray::number(pool?pool->storageIdentity():0,16);TiledImage effected;{QMutexLocker guard(&effectCacheMutex);if(presentationCacheActive)if(auto *cached=effectPageCache.object(effectKey))effected=*cached;}
        if(effected.isNull()){
        QElapsedTimer stageTimer;stageTimer.start();const int halo=maskHalo(raw);TiledImage pixels(bounds.width(),bounds.height(),pool);
        for(int y=0;y<bounds.height();y+=512)for(int x=0;x<bounds.width();x+=512){check();const auto part=QRect(x,y,512,512).intersected(QRect({},bounds.size()));const auto region=part.translated(bounds.topLeft()).adjusted(-halo,-halo,halo,halo);pixels.replaceRegion(part.topLeft(),render(raw,region,1,false).copy(halo,halo,part.width(),part.height()));}
        if(sourceSurfaceCapture&&sourceSurfaceCapture->owner==&snapshot)sourceSurfaceCapture->stats->rawLayersMs+=stageTimer.nsecsElapsed()/1e6;stageTimer.restart();
        effected=applyEffectsTiled(pixels,owner.properties,pool,bounds.topLeft(),cancelled,owner.attachments);
        if(sourceSurfaceCapture&&sourceSurfaceCapture->owner==&snapshot)sourceSurfaceCapture->stats->effectsMs+=stageTimer.nsecsElapsed()/1e6;
        const qint64 cost=qint64(effected.width())*effected.height()*4;if(presentationCacheActive&&cost<=96LL*1024*1024){QMutexLocker guard(&effectCacheMutex);effectPageCache.insert(effectKey,new TiledImage(effected),int(cost));}
        }
        // Reuse the exact already-rendered effect pages for the first move;
        // do not recompute the same shadow in the final native warm-up pass.
        if(sourceSurfaceCapture&&sourceSurfaceCapture->owner==&snapshot&&owner.type()!=s("group")&&owner.type()!=s("adjustment")){
            const qint64 cost=qint64(effected.width())*effected.height()*4;
            if(cost<=16LL*1024*1024*4&&sourceSurfaceCapture->bytes+cost<=64LL*1024*1024){sourceSurfaceCapture->stats->layerSurfaces.insert(id,{effected,bounds});sourceSurfaceCapture->bytes+=cost;}
        }
        Layer replacement{baseLayer(s("raster"),owner.properties.value(s("name")).toString()),std::move(effected),{}};
        for(const auto *key:{"id","parentId","opacity","blend","visible","locked","clipping"})if(owner.properties.contains(s(key)))replacement.properties[s(key)]=owner.properties.value(s(key));
        replacement.properties[s("x")]=bounds.x();replacement.properties[s("y")]=bounds.y();
        std::erase_if(prepared.layers,[&](const Layer &layer){return layer.id()!=id&&members.contains(layer.id());});*prepared.find(id)=std::move(replacement);
    }
    QElapsedTimer finalTimer;finalTimer.start();const int halo=maskHalo(prepared);const auto plan=presentationCacheActive?std::make_unique<PresentationPlan>(prepared):nullptr;TiledImage output(rectangle.width(),rectangle.height(),pool);
    if(presentationCacheActive){
        // Styled layers are already flattened above. Their former workspace can
        // now cover a second exact tile, using the original source-job allowance.
        const QSize expanded(512+2*halo,512+2*halo);const qint64 allowance=renderReservation(snapshot)+std::min(qint64(snapshot.size().width())*snapshot.size().height(),24LL*1024*1024)*6;
        const bool parallel=snapshot.properties.value(s("colorMode")).toString(s("RGB"))==s("RGB")&&2*renderReservation(prepared,expanded,expanded)+8LL*1024*1024<=allowance;
        composeSourcePages(output,parallel,cancelled,[&](QRect part){const auto region=part.translated(rectangle.topLeft()).adjusted(-halo,-halo,halo,halo);return render(plan->tile(region),region,1,proof,whiteBackground).copy(halo,halo,part.width(),part.height());});
    }else{
    for(int y=0;y<rectangle.height();y+=512)for(int x=0;x<rectangle.width();x+=512){check();const auto part=QRect(x,y,512,512).intersected(QRect({},rectangle.size()));const auto region=part.translated(rectangle.topLeft()).adjusted(-halo,-halo,halo,halo);output.replaceRegion(part.topLeft(),render(plan?plan->tile(region):prepared,region,1,proof,whiteBackground).copy(halo,halo,part.width(),part.height()));}
    }
    if(sourceSurfaceCapture&&sourceSurfaceCapture->owner==&snapshot)sourceSurfaceCapture->stats->finalTilesMs+=finalTimer.nsecsElapsed()/1e6;
    check();return output;
}
}
