#include "artboards.h"
#include "affine.h"
#include "layer-commands.h"
#include "persistence/project-store.h"
#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
bool isArtboard(const Layer &layer){return layer.type()==s("group")&&layer.properties.contains(s("artboard"));}
static bool descendant(const Snapshot &snapshot,const Layer &layer,const QString &id){const Layer *current=&layer;while(current){const auto parent=current->properties.value(s("parentId")).toString();if(parent==id)return true;current=parent.isEmpty()?nullptr:snapshot.find(parent);}return false;}
static void offset(Layer &layer,QPointF delta){auto &p=layer.properties;if(layer.type()!=s("group")||isArtboard(layer)){p[s("x")]=p.value(s("x")).toDouble()+delta.x();p[s("y")]=p.value(s("y")).toDouble()+delta.y();}if(!layer.mask.isNull()){auto mask=p.value(s("mask")).toObject();mask[s("x")]=mask.value(s("x")).toDouble()+delta.x();mask[s("y")]=mask.value(s("y")).toDouble()+delta.y();p[s("mask")]=mask;}}
static void offsetReferences(Snapshot &snapshot,QPointF delta){if(snapshot.properties.contains(s("guides"))){auto guides=snapshot.properties.value(s("guides")).toArray();for(qsizetype i=0;i<guides.size();++i){auto g=guides[i].toObject();g[s("position")]=g.value(s("position")).toDouble()+(g.value(s("axis"))==s("x")?delta.x():delta.y());guides[i]=g;}snapshot.properties[s("guides")]=guides;}if(snapshot.properties.contains(s("ruler"))){auto ruler=snapshot.properties.value(s("ruler")).toObject(),origin=ruler.value(s("origin")).toObject();origin[s("x")]=origin.value(s("x")).toDouble()+delta.x();origin[s("y")]=origin.value(s("y")).toDouble()+delta.y();ruler[s("origin")]=origin;snapshot.properties[s("ruler")]=ruler;}}
QPointF normalizeArtboards(Snapshot &snapshot){
    double left=0,top=0,right=-INFINITY,bottom=-INFINITY;bool any=false;for(const auto &layer:snapshot.layers)if(isArtboard(layer)){const auto p=layer.properties,board=p.value(s("artboard")).toObject();const double x=p.value(s("x")).toDouble(),y=p.value(s("y")).toDouble();left=std::min(left,x);top=std::min(top,y);right=std::max(right,x+board.value(s("width")).toDouble());bottom=std::max(bottom,y+board.value(s("height")).toDouble());any=true;}if(!any)return {};const QSize size(int(std::ceil(right-left)),int(std::ceil(bottom-top)));require(size.width()>=1&&size.width()<=16384&&size.height()>=1&&size.height()<=16384,"Artboard layout exceeds 16384 pixels");const QPointF delta(-left,-top);if(!delta.isNull()){for(auto &layer:snapshot.layers)offset(layer,delta);offsetReferences(snapshot,delta);}snapshot.properties[s("width")]=size.width();snapshot.properties[s("height")]=size.height();validateMetadata(ProjectStore::metadata(snapshot));return delta;
}
QString createArtboard(Snapshot &snapshot,QRect rectangle,const QString &background,const QString &copySource){
    require(rectangle.width()>=1&&rectangle.height()>=1&&rectangle.width()<=16384&&rectangle.height()<=16384,"Invalid artboard dimensions");const auto original=snapshot;int count=0;for(const auto &layer:snapshot.layers)count+=isArtboard(layer);Layer board{baseLayer(s("group"),QStringLiteral("画板 %1").arg(count+1)),{}, {}};board.properties[s("x")]=rectangle.x();board.properties[s("y")]=rectangle.y();board.properties[s("blend")]=s("pass-through");board.properties[s("collapsed")]=false;board.properties[s("parentId")]=QJsonValue();board.properties[s("artboard")]=QJsonObject{{s("width"),rectangle.width()},{s("height"),rectangle.height()},{s("background"),background}};const auto id=board.id();
    if(!count)for(auto &layer:snapshot.layers)if(layer.properties.value(s("parentId")).toString().isEmpty())layer.properties[s("parentId")]=id;snapshot.layers.push_back(board);snapshot.properties[s("activeId")]=id;snapshot.selectedLayers={id};
    if(!copySource.isEmpty()){const auto *source=original.find(copySource);require(source&&isArtboard(*source),"Choose an unlocked source artboard");QHash<QString,QString> ids{{copySource,id}};for(const auto &layer:original.layers)if(descendant(original,layer,copySource)){ids[layer.id()]=QUuid::createUuid().toString(QUuid::WithoutBraces);}const QPointF delta=rectangle.topLeft()-QPointF(source->properties.value(s("x")).toDouble(),source->properties.value(s("y")).toDouble());for(const auto &layer:original.layers)if(descendant(original,layer,copySource)){auto copy=layer;copy.properties[s("id")]=ids[layer.id()];copy.properties[s("parentId")]=ids.value(layer.properties.value(s("parentId")).toString());copy.properties[s("locked")]=false;offset(copy,delta);snapshot.layers.push_back(std::move(copy));}}
    // Carry page furniture into new boards, preserving the distance from the footer to the bottom.
    for(const auto &source:original.layers)if(isArtboard(source)&&source.properties.value(s("sharedBackground")).toBool()){
        const auto spec=source.properties.value(s("artboard")).toObject();
        auto &p=snapshot.find(id)->properties;
        auto target=p.value(s("artboard")).toObject();
        target[s("background")]=spec.value(s("background"));p[s("artboard")]=target;p[s("sharedBackground")]=true;
        if(copySource.isEmpty())for(const auto &layer:original.layers){
            if(layer.type()!=s("text")||!layer.properties.value(s("pageMaster")).toBool()||
                layer.properties.value(s("parentId"))!=source.id())continue;
            auto copy=layer;auto &fields=copy.properties;
            fields[s("id")]=QUuid::createUuid().toString(QUuid::WithoutBraces);fields[s("parentId")]=id;
            auto delta=QPointF(rectangle.topLeft())-QPointF(source.properties.value(s("x")).toDouble(),source.properties.value(s("y")).toDouble());
            if(fields.value(s("masterRole"))==s("footer"))delta.ry()+=rectangle.height()-spec.value(s("height")).toDouble();
            offset(copy,delta);snapshot.layers.push_back(std::move(copy));
        }
        break;
    }
    canonicalizeLayers(snapshot);
    QMap<QString,int> numbers;int page=0;
    for(auto &layer:snapshot.layers)if(isArtboard(layer))numbers[layer.id()]=++page;
    for(auto &layer:snapshot.layers){
        auto &p=layer.properties;
        const auto parent=p.value(s("parentId")).toString();
        if(layer.type()!=s("text")||!p.value(s("pageMaster")).toBool()||!numbers.contains(parent)||
            !p.contains(s("pageTemplate"))||layerLocked(snapshot,layer))continue;
        const auto text=p.value(s("pageTemplate")).toString().replace(s("{n}"),QString::number(numbers[parent]));
        if(p.value(s("text"))!=text){p[s("text")]=text;p.remove(s("textRuns"));}
    }
    normalizeArtboards(snapshot);return id;
}
void resizeArtboard(Snapshot &snapshot,const QString &id,QRectF rectangle){auto *layer=snapshot.find(id);require(layer&&isArtboard(*layer)&&!layerLocked(snapshot,*layer),"Choose an unlocked artboard");require(rectangle.width()>=1&&rectangle.height()>=1&&rectangle.width()<=16384&&rectangle.height()<=16384&&rectangle.width()==std::floor(rectangle.width())&&rectangle.height()==std::floor(rectangle.height()),"Invalid artboard dimensions");layer->properties[s("x")]=rectangle.x();layer->properties[s("y")]=rectangle.y();auto board=layer->properties.value(s("artboard")).toObject();board[s("width")]=rectangle.width();board[s("height")]=rectangle.height();layer->properties[s("artboard")]=board;normalizeArtboards(snapshot);}
void positionArtboard(Snapshot &snapshot,const QString &id,QPointF position){const auto *layer=snapshot.find(id);require(layer&&isArtboard(*layer),"Choose an artboard");const auto selected=snapshot.selectedLayers;const auto active=snapshot.activeId();snapshot.selectedLayers={id};snapshot.properties[s("activeId")]=id;translateSelection(snapshot,position-QPointF(layer->properties.value(s("x")).toDouble(),layer->properties.value(s("y")).toDouble()));snapshot.selectedLayers=selected;snapshot.properties[s("activeId")]=active;normalizeArtboards(snapshot);}
Snapshot artboardProject(Snapshot snapshot,const QString &id){const auto *layer=snapshot.find(id);require(layer&&isArtboard(*layer),"Choose an artboard");const auto board=layer->properties.value(s("artboard")).toObject();const QPointF origin(layer->properties.value(s("x")).toDouble(),layer->properties.value(s("y")).toDouble());const QSize size(board.value(s("width")).toInt(),board.value(s("height")).toInt());const auto source=snapshot;std::erase_if(snapshot.layers,[&](const Layer &entry){return entry.id()!=id&&!descendant(source,entry,id);});for(auto &entry:snapshot.layers){offset(entry,-origin);if(entry.type()==s("group")&&!isArtboard(entry)){entry.properties[s("x")]=0;entry.properties[s("y")]=0;}if(entry.id()==id)entry.properties[s("parentId")]=QJsonValue();}auto guides=snapshot.properties.value(s("guides")).toArray();for(qsizetype i=guides.size();i-->0;){const auto guide=guides[i].toObject();const bool x=guide.value(s("axis"))==s("x");const double pos=guide.value(s("position")).toDouble(),start=x?origin.x():origin.y();if(pos<start||pos>start+(x?size.width():size.height()))guides.removeAt(i);}if(snapshot.properties.contains(s("guides")))snapshot.properties[s("guides")]=guides;offsetReferences(snapshot,-origin);snapshot.properties[s("width")]=size.width();snapshot.properties[s("height")]=size.height();snapshot.properties[s("activeId")]=id;snapshot.selectedLayers={id};validateMetadata(ProjectStore::metadata(snapshot));return snapshot;}
}
