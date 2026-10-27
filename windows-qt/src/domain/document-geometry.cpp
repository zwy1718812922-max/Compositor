#include "document-geometry.h"
#include "persistence/project-store.h"
#include <QJsonArray>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static Snapshot relocate(Snapshot snapshot,QSize size,QPoint offset){
    if(size.width()<1||size.height()<1||size.width()>16384||size.height()>16384)throw std::runtime_error("Canvas dimensions must be 1 to 16384 pixels");
    snapshot.properties[s("width")]=size.width();snapshot.properties[s("height")]=size.height();
    for(auto &layer:snapshot.layers){const bool movable=layer.type()!=s("group")||layer.properties.contains(s("artboard"));layer.properties[s("x")]=movable?layer.properties.value(s("x")).toDouble()+offset.x():0;layer.properties[s("y")]=movable?layer.properties.value(s("y")).toDouble()+offset.y():0;
        if(!layer.mask.isNull()){auto mask=layer.properties.value(s("mask")).toObject();mask[s("x")]=mask.value(s("x")).toDouble()+offset.x();mask[s("y")]=mask.value(s("y")).toDouble()+offset.y();layer.properties[s("mask")]=mask;}}
    if(snapshot.properties.contains(s("guides"))){auto guides=snapshot.properties.value(s("guides")).toArray();for(qsizetype i=0;i<guides.size();++i){auto guide=guides[i].toObject();guide[s("position")]=guide.value(s("position")).toDouble()+(guide.value(s("axis"))==s("x")?offset.x():offset.y());guides[i]=guide;}snapshot.properties[s("guides")]=guides;}
    if(snapshot.properties.contains(s("ruler"))){auto ruler=snapshot.properties.value(s("ruler")).toObject();auto origin=ruler.value(s("origin")).toObject();origin[s("x")]=origin.value(s("x")).toDouble()+offset.x();origin[s("y")]=origin.value(s("y")).toDouble()+offset.y();ruler[s("origin")]=origin;snapshot.properties[s("ruler")]=ruler;}
    validateMetadata(ProjectStore::metadata(snapshot));return snapshot;
}
Snapshot resizeCanvas(Snapshot snapshot,QSize size,QPointF anchor){
    if(size.width()<1||size.height()<1||size.width()>16384||size.height()>16384)throw std::runtime_error("Canvas dimensions must be 1 to 16384 pixels");
    if(!std::isfinite(anchor.x())||!std::isfinite(anchor.y())||anchor.x()<0||anchor.x()>1||anchor.y()<0||anchor.y()>1)throw std::runtime_error("Canvas anchor is invalid");const auto old=snapshot.size();
    // Math.round in the original editor rounds negative half values upward.
    const QPoint offset(int(std::floor((size.width()-old.width())*anchor.x()+.5)),int(std::floor((size.height()-old.height())*anchor.y()+.5)));return relocate(std::move(snapshot),size,offset);
}
Snapshot cropCanvas(Snapshot snapshot,QRect rectangle){if(std::abs(qint64(rectangle.x()))>100000||std::abs(qint64(rectangle.y()))>100000)throw std::runtime_error("Crop origin is outside the coordinate range");return relocate(std::move(snapshot),rectangle.size(),-rectangle.topLeft());}
}
