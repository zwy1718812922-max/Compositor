#include "layer-commands.h"
#include "affine.h"
#include "artboards.h"
#include "free-transform.h"
#include "persistence/project-store.h"
#include <QJsonArray>
#include <QHash>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
static QString parentOf(const Layer &layer){return layer.properties.value(s("parentId")).toString();}
static QStringList children(const Snapshot &snapshot,const QString &parent){QStringList result;for(const auto &layer:snapshot.layers)if(parentOf(layer)==parent)result.append(layer.id());return result;}
static QStringList ancestors(const Snapshot &snapshot,const Layer &layer){QStringList result;auto parent=parentOf(layer);while(!parent.isEmpty()){require(!result.contains(parent)&&result.size()<11,"Invalid layer hierarchy");result.append(parent);const auto *p=snapshot.find(parent);require(p,"Layer parent is missing");parent=parentOf(*p);}return result;}
static QStringList descendants(const Snapshot &snapshot,const QString &parent){QStringList result;for(const auto &id:children(snapshot,parent)){const auto *layer=snapshot.find(id);if(layer->type()==s("group"))result.append(descendants(snapshot,id));result.append(id);}return result;}
bool layerLocked(const Snapshot &snapshot,const Layer &layer){if(layer.properties.value(s("locked")).toBool())return true;for(const auto &id:ancestors(snapshot,layer))if(snapshot.find(id)->properties.value(s("locked")).toBool())return true;return false;}
bool layerVisible(const Snapshot &snapshot,const Layer &layer){if(!layer.properties.value(s("visible")).toBool(true))return false;for(const auto &id:ancestors(snapshot,layer))if(!snapshot.find(id)->properties.value(s("visible")).toBool(true))return false;return true;}
void canonicalizeLayers(Snapshot &snapshot){std::vector<Layer> ordered;ordered.reserve(snapshot.layers.size());QSet<QString> visited;std::function<void(const QString &)> visit=[&](const QString &parent){bool base=false;for(const auto &id:children(snapshot,parent)){require(!visited.contains(id),"Cyclic layer hierarchy");visited.insert(id);auto layer=*snapshot.find(id);if(layer.properties.value(s("clipping")).toBool()&&(!base||(layer.type()==s("group")&&layer.properties.value(s("blend"))==s("pass-through"))))layer.properties[s("clipping")]=false;if(!layer.properties.value(s("clipping")).toBool())base=!(layer.type()==s("group")&&layer.properties.value(s("blend"))==s("pass-through"));if(layer.type()==s("group"))visit(id);ordered.push_back(std::move(layer));}};visit({});require(ordered.size()==snapshot.layers.size(),"Orphaned layer hierarchy");snapshot.layers=std::move(ordered);}
static QStringList selectedRoots(const Snapshot &snapshot){auto selected=snapshot.selectedLayers;if(!selected.contains(snapshot.activeId()))selected={snapshot.activeId()};QStringList result;for(const auto &layer:snapshot.layers)if(selected.contains(layer.id())){bool nested=false;for(const auto &id:ancestors(snapshot,layer))nested|=selected.contains(id);if(!nested)result.append(layer.id());}return result;}
static void select(Snapshot &snapshot,const QString &id,const QSet<QString> &selection={}){snapshot.properties[s("activeId")]=id;snapshot.selectedLayers=selection.isEmpty()?QSet<QString>{id}:selection;}
bool applyLayerCommand(Document &document,const QString &command,const QString &destination,const QString &before){return document.edit(QStringLiteral("图层操作"),[&](Snapshot &snapshot){auto *active=snapshot.find(snapshot.activeId());require(active,"No active layer");require(!layerLocked(snapshot,*active),"Unlock this layer and its parent groups first");const auto activeId=active->id(),parent=parentOf(*active);const auto roots=selectedRoots(snapshot);
    if(command==s("duplicate")){QHash<QString,QString> ids;QStringList subtree;for(const auto &id:roots){subtree.append(descendants(snapshot,id));subtree.append(id);}for(const auto &id:subtree){require(!layerLocked(snapshot,*snapshot.find(id)),"Selected subtree contains a locked layer");ids[id]=QUuid::createUuid().toString(QUuid::WithoutBraces);}const auto originals=snapshot;QHash<QString,std::vector<Layer>> copies;QHash<QString,QString> tops;for(const auto &id:roots){auto tree=descendants(originals,id);tree.append(id);const auto group=parentOf(*originals.find(id));tops[group]=id;for(const auto &source:tree){auto copy=*originals.find(source);copy.properties[s("id")]=ids[source];if(ids.contains(parentOf(copy)))copy.properties[s("parentId")]=ids[parentOf(copy)];if(source==id)copy.properties[s("name")]=(copy.properties.value(s("name")).toString()+QStringLiteral(" 副本")).left(200);copies[group].push_back(std::move(copy));}}std::vector<Layer> output;for(const auto &layer:originals.layers){output.push_back(layer);for(auto it=tops.begin();it!=tops.end();++it)if(it.value()==layer.id())for(const auto &copy:copies[it.key()])output.push_back(copy);}snapshot.layers=std::move(output);QSet<QString> selection;for(const auto &id:roots)selection.insert(ids[id]);select(snapshot,ids.value(activeId,ids[roots.last()]),selection);}
    else if(command==s("deleteLayer")){QSet<QString> removed;for(const auto &id:roots){removed.insert(id);for(const auto &child:descendants(snapshot,id))removed.insert(child);}bool artboard=false;std::shared_ptr<PagePool> pool;QSize replacement;for(const auto &id:removed){const auto *layer=snapshot.find(id);require(!layerLocked(snapshot,*layer),"Selected subtree contains a locked layer");if(!layer->pixels.isNull())pool=layer->pixels.pool();const auto board=layer->properties.value(s("artboard")).toObject();if(!board.isEmpty()){artboard=true;replacement={board.value(s("width")).toInt(),board.value(s("height")).toInt()};}}require(removed.size()<qsizetype(snapshot.layers.size())||artboard,"Keep at least one layer");std::erase_if(snapshot.layers,[&](const Layer &layer){return removed.contains(layer.id());});if(snapshot.layers.empty()){if(!pool)pool=std::make_shared<PagePool>();auto blank=blankDocument(replacement,pool);snapshot.layers=std::move(blank.layers);snapshot.properties[s("width")]=replacement.width();snapshot.properties[s("height")]=replacement.height();}select(snapshot,snapshot.layers.back().id());}
    else if(command==s("group")){require(!roots.isEmpty(),"Select layers to group");const auto siblings=children(snapshot,parent);QList<int> indices;for(const auto &id:roots){const auto *layer=snapshot.find(id);require(parentOf(*layer)==parent&&!layerLocked(snapshot,*layer),"Select unlocked siblings to group");require(!layer->properties.contains(s("artboard")),"Artboards must remain at the document root");indices.append(siblings.indexOf(id));}std::sort(indices.begin(),indices.end());require(indices.last()-indices.first()+1==indices.size(),"Select adjacent layers to preserve stacking order");require(!snapshot.find(siblings[indices.first()])->properties.value(s("clipping")).toBool(),"Include the clipping chain base before grouping");Layer group{baseLayer(s("group"),QStringLiteral("图层组")),{}, {}};group.properties[s("parentId")]=parent.isEmpty()?QJsonValue():QJsonValue(parent);group.properties[s("blend")]=s("pass-through");group.properties[s("collapsed")]=false;const auto id=group.id();for(const auto &root:roots)snapshot.find(root)->properties[s("parentId")]=id;const auto top=roots.last();auto where=std::find_if(snapshot.layers.begin(),snapshot.layers.end(),[&](const Layer &layer){return layer.id()==top;});snapshot.layers.insert(where+1,std::move(group));select(snapshot,id);}
    else if(command==s("ungroup")){require(active->type()==s("group")&&!active->properties.contains(s("artboard")),"Select a regular layer group");const auto &p=active->properties;bool effects=false;const auto styles=p.value(s("styles")).toObject();for(auto it=styles.begin();it!=styles.end();++it)effects|=it.value().toObject().value(s("enabled")).toBool();require(active->mask.isNull()&&!effects&&p.value(s("fillOpacity")).toDouble(1)==1&&p.value(s("opacity")).toDouble(1)==1&&p.value(s("blend"))==s("pass-through")&&p.value(s("visible")).toBool(true)&&!p.value(s("clipping")).toBool(),"Restore pass-through, full opacity and remove group masks/styles before ungrouping");const auto list=children(snapshot,activeId);require(snapshot.layers.size()>1,"Keep at least one layer");for(const auto &id:list)snapshot.find(id)->properties[s("parentId")]=parent.isEmpty()?QJsonValue():QJsonValue(parent);std::erase_if(snapshot.layers,[&](const Layer &layer){return layer.id()==activeId;});select(snapshot,list.isEmpty()?snapshot.layers.back().id():list.last(),QSet<QString>(list.begin(),list.end()));}
    else if(command==s("raise")||command==s("lower")){const auto siblings=children(snapshot,parent);const auto index=siblings.indexOf(activeId),next=index+(command==s("raise")?1:-1);if(next<0||next>=siblings.size())return;const auto other=siblings[next];require(!layerLocked(snapshot,*snapshot.find(other)),"The adjacent layer is locked");auto a=std::find_if(snapshot.layers.begin(),snapshot.layers.end(),[&](const Layer &layer){return layer.id()==activeId;}),b=std::find_if(snapshot.layers.begin(),snapshot.layers.end(),[&](const Layer &layer){return layer.id()==other;});std::iter_swap(a,b);}
    else if(command==s("clipping")){const auto siblings=children(snapshot,parent);const auto index=siblings.indexOf(activeId);require(index>0,"A clipping layer needs a layer below it");const bool clip=!active->properties.value(s("clipping")).toBool();const Layer *base=nullptr;for(qsizetype i=index-1;i>=0;--i)if(!snapshot.find(siblings[i])->properties.value(s("clipping")).toBool()){base=snapshot.find(siblings[i]);break;}if(clip){require(base,"A clipping layer needs a base");require((active->type()!=s("group")||active->properties.value(s("blend"))!=s("pass-through"))&&(base->type()!=s("group")||base->properties.value(s("blend"))!=s("pass-through")),"Set clipping groups to normal blending first");}active->properties[s("clipping")]=clip;}
    else if(command==s("reparent")||command==s("relocate")){if(!destination.isEmpty()){const auto *target=snapshot.find(destination);require(target&&target->type()==s("group")&&!layerLocked(snapshot,*target),"Drop into an unlocked layer group");}for(const auto &id:roots){auto *layer=snapshot.find(id);require(!layerLocked(snapshot,*layer)&&!layer->properties.contains(s("artboard")),"Unlock selected layers; artboards stay at the root");require(destination!=id&&!descendants(snapshot,id).contains(destination),"Cannot put a group inside itself");layer->properties[s("parentId")]=destination.isEmpty()?QJsonValue():QJsonValue(destination);}if(command==s("relocate")){QSet<QString> moving;for(const auto &id:roots){moving.insert(id);for(const auto &child:descendants(snapshot,id))moving.insert(child);}std::vector<Layer> block,remaining;for(const auto &layer:snapshot.layers)(moving.contains(layer.id())?block:remaining).push_back(layer);auto where=before.isEmpty()?remaining.end():std::find_if(remaining.begin(),remaining.end(),[&](const Layer &layer){return layer.id()==before;});if(!before.isEmpty())require(where!=remaining.end()&&parentOf(*where)==destination,"Invalid layer insertion position");remaining.insert(where,block.begin(),block.end());snapshot.layers=std::move(remaining);}}

    else throw std::runtime_error("Unknown layer command");
    canonicalizeLayers(snapshot);if(command==s("duplicate")||command==s("deleteLayer"))normalizeArtboards(snapshot);validateMetadata(ProjectStore::metadata(snapshot));});}
namespace {
struct AlignmentItem {QString id;QRectF box;};
std::vector<AlignmentItem> collectAlignableItems(const Snapshot &snapshot,bool throwOnError){
    const auto roots=selectedRoots(snapshot);
    std::vector<AlignmentItem> items;
    if(roots.isEmpty()){if(throwOnError)throw std::runtime_error("Select unlocked layers to align");return {};}
    Snapshot probe=snapshot;
    for(const auto &id:roots){
        const auto *layer=snapshot.find(id);
        if(!layer)continue;
        if(layerLocked(snapshot,*layer)){if(throwOnError)throw std::runtime_error("Choose unlocked layers to align");return {};}
        if(layer->type()==s("group"))for(const auto &child:descendants(snapshot,id))if(const auto *c=snapshot.find(child);c&&layerLocked(snapshot,*c)){if(throwOnError)throw std::runtime_error("Selected group contains locked layers");return {};}
        probe.selectedLayers={id};probe.properties[s("activeId")]=id;
        if(const auto frame=transformFrame(probe)){
            const auto box=frame->transform.mapRect(QRectF({},frame->size));
            if(!box.isEmpty())items.push_back({id,box});
        }
    }
    return items;
}
}
bool canAlignLayers(const Snapshot &snapshot,LayerAlignment operation,const QRectF &referenceBounds){
    Q_UNUSED(referenceBounds);
    const auto items=collectAlignableItems(snapshot,false);
    if(operation==LayerAlignment::DistributeHorizontal||operation==LayerAlignment::DistributeVertical)return items.size()>=3;
    return !items.empty();
}
bool alignLayers(Document &document,LayerAlignment operation,const QRectF &referenceBounds){
    require(!document.inTransaction(),"Finish the current canvas operation first");
    const Snapshot current=document.snapshot();
    auto items=collectAlignableItems(current,true);
    const bool distribute=operation==LayerAlignment::DistributeHorizontal||operation==LayerAlignment::DistributeVertical;
    if(distribute)require(items.size()>=3,"Select at least three unlocked layers to distribute");
    else require(!items.empty(),"Select at least one unlocked visible layer to align");
    QRectF bounds;
    for(const auto &item:items)bounds=bounds.isNull()?item.box:bounds.united(item.box);
    if(items.size()==1)bounds=!referenceBounds.isEmpty()?referenceBounds:QRectF(QPointF(),current.size());
    std::vector<std::pair<QString,QPointF>> moves;
    moves.reserve(items.size());
    if(distribute){
        const bool horizontal=operation==LayerAlignment::DistributeHorizontal;
        std::stable_sort(items.begin(),items.end(),[horizontal](const AlignmentItem &a,const AlignmentItem &b){
            const double pa=horizontal?a.box.left():a.box.top(),pb=horizontal?b.box.left():b.box.top();
            if(std::abs(pa-pb)>1e-6)return pa<pb;
            return horizontal?a.box.center().x()<b.box.center().x():a.box.center().y()<b.box.center().y();
        });
        const double startEdge=horizontal?items.front().box.left():items.front().box.top();
        const double endEdge=horizontal?items.back().box.right():items.back().box.bottom();
        double totalExtent=0;
        for(const auto &item:items)totalExtent+=horizontal?item.box.width():item.box.height();
        const double gap=((endEdge-startEdge)-totalExtent)/double(items.size()-1);
        double cursor=startEdge;
        for(size_t i=0;i<items.size();++i){
            const auto &item=items[i];
            QPointF delta;
            if(i>0&&i+1<items.size()){
                if(horizontal)delta.setX(cursor-item.box.left());
                else delta.setY(cursor-item.box.top());
            }
            cursor+=(horizontal?item.box.width():item.box.height())+gap;
            if(std::abs(delta.x())>1e-6||std::abs(delta.y())>1e-6)moves.emplace_back(item.id,delta);
        }
    }else{
        for(const auto &item:items){
            QPointF delta;
            switch(operation){
            case LayerAlignment::Left:delta.setX(bounds.left()-item.box.left());break;
            case LayerAlignment::HorizontalCenter:delta.setX(bounds.center().x()-item.box.center().x());break;
            case LayerAlignment::Right:delta.setX(bounds.right()-item.box.right());break;
            case LayerAlignment::Top:delta.setY(bounds.top()-item.box.top());break;
            case LayerAlignment::VerticalCenter:delta.setY(bounds.center().y()-item.box.center().y());break;
            case LayerAlignment::Bottom:delta.setY(bounds.bottom()-item.box.bottom());break;
            default:break;
            }
            if(std::abs(delta.x())>1e-6||std::abs(delta.y())>1e-6)moves.emplace_back(item.id,delta);
        }
    }
    if(moves.empty())return false;
    return document.edit(distribute?QStringLiteral("等距分布图层"):QStringLiteral("对齐图层"),[&moves](Snapshot &state){
        const auto originalSelection=state.selectedLayers;
        const auto originalActive=state.activeId();
        for(const auto &[id,delta]:moves){
            state.selectedLayers={id};state.properties[s("activeId")]=id;
            translateSelection(state,delta);
        }
        state.selectedLayers=originalSelection;state.properties[s("activeId")]=originalActive;
        validateMetadata(ProjectStore::metadata(state));
    });
}
LayerStyleClipboard copyLayerStyle(const Snapshot &snapshot,const QString &layerId){
    const auto *layer=snapshot.find(layerId);
    if(!layer)throw std::runtime_error("Selected layer was not found");
    const auto styles=layer->properties.value(s("styles")).toObject();
    if(styles.isEmpty())throw std::runtime_error("Selected layer has no layer styles to copy");
    LayerStyleClipboard result;
    result.styles=styles;
    result.stylesEnabled=layer->properties.value(s("stylesEnabled")).toBool(true);
    if(layer->properties.contains(s("fillOpacity")))result.fillOpacity=layer->properties.value(s("fillOpacity")).toDouble(1);
    for(auto it=layer->attachments.cbegin();it!=layer->attachments.cend();++it)if(it.key().startsWith(s("pattern/"))||it.key().startsWith(s("psdPattern/"))){
        // The source document may own the only mapping of these bytes.
        result.patternAttachments.insert(it.key(),QByteArray(it.value().constData(),it.value().size()));
    }
    return result;
}
bool pasteLayerStyle(Document &document,const LayerStyleClipboard &clipboard){
    if(clipboard.isEmpty())throw std::runtime_error("No copied layer style available");
    const auto &snap=document.snapshot();
    auto ids=snap.selectedLayers;
    if(ids.isEmpty()&&!snap.activeId().isEmpty())ids.insert(snap.activeId());
    QStringList targets;
    for(const auto &id:ids){
        const auto *layer=snap.find(id);
        if(!layer||layer->type()==s("adjustment"))continue;
        if(layerLocked(snap,*layer))throw std::runtime_error("Unlock selected layers before pasting layer styles");
        targets.append(id);
    }
    if(targets.isEmpty())throw std::runtime_error("Choose at least one unlocked non-adjustment layer");
    return document.edit(QStringLiteral("粘贴图层样式"),[&](Snapshot &state){
        for(const auto &id:targets){
            auto *layer=state.find(id);if(!layer)continue;
            layer->properties[s("styles")]=clipboard.styles;
            layer->properties[s("stylesEnabled")]=clipboard.stylesEnabled;
            layer->properties[s("stylesModified")]=true;
            layer->properties.remove(s("psdEffects"));
            if(clipboard.fillOpacity.has_value())layer->properties[s("fillOpacity")]=*clipboard.fillOpacity;
            for(auto it=clipboard.patternAttachments.cbegin();it!=clipboard.patternAttachments.cend();++it)setLayerAttachment(*layer,it.key(),it.value());
        }
        validateMetadata(ProjectStore::metadata(state));
    });
}
bool setLayerLabelColor(Document &document,const QSet<QString> &layerIds,const QString &colorTag){
    static const QStringList allowed{QString(),s("red"),s("orange"),s("yellow"),s("green"),s("blue"),s("purple")};
    if(!allowed.contains(colorTag))throw std::runtime_error("Unknown layer color label");
    const auto &snap=document.snapshot();
    auto ids=layerIds;
    if(ids.isEmpty()&&!snap.activeId().isEmpty())ids.insert(snap.activeId());
    QStringList targets;
    for(const auto &id:ids){
        const auto *layer=snap.find(id);if(!layer)continue;
        if(layerLocked(snap,*layer))throw std::runtime_error("Unlock selected layers before changing color labels");
        targets.append(id);
    }
    if(targets.isEmpty())return false;
    return document.edit(QStringLiteral("设置图层颜色标签"),[&](Snapshot &state){
        for(const auto &id:targets){
            auto *layer=state.find(id);if(!layer)continue;
            if(colorTag.isEmpty())layer->properties.remove(s("labelColor"));
            else layer->properties[s("labelColor")]=colorTag;
        }
        validateMetadata(ProjectStore::metadata(state));
    });
}
}
