#include "guides.h"
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void position(double value){if(!std::isfinite(value)||std::abs(value)>100000)throw std::runtime_error("Guide position exceeds its range");}
QJsonObject rulerSettings(const Snapshot &snapshot){const auto existing=snapshot.properties.value(s("ruler")).toObject();return existing.isEmpty()?QJsonObject{{s("unit"),s("px")},{s("visible"),true},{s("guidesVisible"),true},{s("locked"),false},{s("origin"),QJsonObject{{s("x"),0},{s("y"),0}}}}:existing;}
bool guideCommand(Snapshot &snapshot,const QString &command,const QString &unit){auto ruler=rulerSettings(snapshot);if(command==s("toggleRulers"))ruler[s("visible")]=!ruler.value(s("visible")).toBool();else if(command==s("toggleGuides"))ruler[s("guidesVisible")]=!ruler.value(s("guidesVisible")).toBool();else if(command==s("lockGuides"))ruler[s("locked")]=!ruler.value(s("locked")).toBool();else if(command==s("clearGuides"))snapshot.properties[s("guides")]=QJsonArray();else if(command==s("resetRulerOrigin"))ruler[s("origin")]=QJsonObject{{s("x"),0},{s("y"),0}};else if(command==s("rulerUnit")){if(!QStringList{s("px"),s("in"),s("cm"),s("mm"),s("pt")}.contains(unit))throw std::runtime_error("Unknown ruler unit");ruler[s("unit")]=unit;}else return false;snapshot.properties[s("ruler")]=ruler;return true;}
static void editable(const Snapshot &snapshot){if(rulerSettings(snapshot).value(s("locked")).toBool())throw std::runtime_error("Guides are locked");}
QString addGuide(Snapshot &snapshot,const QString &axis,double value){editable(snapshot);position(value);if(axis!=s("x")&&axis!=s("y"))throw std::runtime_error("Unknown guide axis");auto guides=snapshot.properties.value(s("guides")).toArray();if(guides.size()>=200)throw std::runtime_error("A document supports up to 200 guides");const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);guides.append(QJsonObject{{s("id"),id},{s("axis"),axis},{s("position"),value}});snapshot.properties[s("guides")]=guides;return id;}
void moveGuide(Snapshot &snapshot,const QString &id,double value){editable(snapshot);position(value);auto guides=snapshot.properties.value(s("guides")).toArray();for(qsizetype i=0;i<guides.size();++i){auto guide=guides[i].toObject();if(guide.value(s("id"))==id){guide[s("position")]=value;guides[i]=guide;snapshot.properties[s("guides")]=guides;return;}}throw std::runtime_error("Guide is unavailable");}
void deleteGuide(Snapshot &snapshot,const QString &id){editable(snapshot);auto guides=snapshot.properties.value(s("guides")).toArray();for(qsizetype i=0;i<guides.size();++i)if(guides[i].toObject().value(s("id"))==id){guides.removeAt(i);snapshot.properties[s("guides")]=guides;return;}}
void setRulerOrigin(Snapshot &snapshot,QPointF origin){editable(snapshot);position(origin.x());position(origin.y());auto ruler=rulerSettings(snapshot);ruler[s("origin")]=QJsonObject{{s("x"),origin.x()},{s("y"),origin.y()}};snapshot.properties[s("ruler")]=ruler;}
double rulerPixelsPerUnit(const Snapshot &snapshot){const auto unit=rulerSettings(snapshot).value(s("unit")).toString();const double dpi=snapshot.properties.value(s("resolution")).toDouble(300);return unit==s("in")?dpi:unit==s("cm")?dpi/2.54:unit==s("mm")?dpi/25.4:unit==s("pt")?dpi/72:1.;}
int applyGuideLayout(Snapshot &snapshot,const GuideLayoutOptions &options){
    editable(snapshot);
    const QSize sz=snapshot.size();
    if(!sz.isValid()||sz.isEmpty())throw std::runtime_error("Invalid document size");
    const int cols=std::clamp(options.columns,0,64),rows=std::clamp(options.rows,0,64);
    const double gx=std::clamp(options.gutterX,0.,double(sz.width()));
    const double gy=std::clamp(options.gutterY,0.,double(sz.height()));
    const double mL=std::clamp(options.marginLeft,0.,double(sz.width()));
    const double mR=std::clamp(options.marginRight,0.,double(sz.width()));
    const double mT=std::clamp(options.marginTop,0.,double(sz.height()));
    const double mB=std::clamp(options.marginBottom,0.,double(sz.height()));
    if(mL+mR>=sz.width()&&cols>0)throw std::runtime_error("Horizontal margins exceed canvas width");
    if(mT+mB>=sz.height()&&rows>0)throw std::runtime_error("Vertical margins exceed canvas height");
    std::vector<std::pair<QString,double>> planned;
    auto pushUnique=[&](const QString &axis,double pos){
        pos=std::round(pos*100.)/100.;
        if(!std::isfinite(pos)||pos<0||(axis==s("x")?pos>sz.width():pos>sz.height()))return;
        for(const auto &[a,p]:planned)if(a==axis&&std::abs(p-pos)<1e-2)return;
        planned.emplace_back(axis,pos);
    };
    if(mL>0)pushUnique(s("x"),mL);
    if(mR>0)pushUnique(s("x"),sz.width()-mR);
    if(mT>0)pushUnique(s("y"),mT);
    if(mB>0)pushUnique(s("y"),sz.height()-mB);
    if(cols>0){
        const double innerW=sz.width()-mL-mR-gx*(cols-1);
        if(innerW<=0)throw std::runtime_error("Column gutters exceed available width");
        const double colW=innerW/double(cols);
        for(int i=0;i<cols;++i){
            const double start=mL+i*(colW+gx);
            if(i>0||mL>0)pushUnique(s("x"),start);
            if(i<cols-1||mR>0)pushUnique(s("x"),start+colW);
        }
    }
    if(rows>0){
        const double innerH=sz.height()-mT-mB-gy*(rows-1);
        if(innerH<=0)throw std::runtime_error("Row gutters exceed available height");
        const double rowH=innerH/double(rows);
        for(int i=0;i<rows;++i){
            const double start=mT+i*(rowH+gy);
            if(i>0||mT>0)pushUnique(s("y"),start);
            if(i<rows-1||mB>0)pushUnique(s("y"),start+rowH);
        }
    }
    auto guides=options.clearExisting?QJsonArray():snapshot.properties.value(s("guides")).toArray();
    int added=0;
    for(const auto &[axis,pos]:planned){
        bool exists=false;
        for(const auto &entry:guides){const auto g=entry.toObject();if(g.value(s("axis"))==axis&&std::abs(g.value(s("position")).toDouble()-pos)<1e-2){exists=true;break;}}
        if(exists)continue;
        if(guides.size()>=200)throw std::runtime_error("A document supports up to 200 guides");
        guides.append(QJsonObject{{s("id"),QUuid::createUuid().toString(QUuid::WithoutBraces)},{s("axis"),axis},{s("position"),pos}});
        ++added;
    }
    snapshot.properties[s("guides")]=guides;
    auto ruler=rulerSettings(snapshot);
    ruler[s("guidesVisible")]=true;
    snapshot.properties[s("ruler")]=ruler;
    return added;
}
}
