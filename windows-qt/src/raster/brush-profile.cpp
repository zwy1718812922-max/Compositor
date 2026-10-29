#include "brush-profile.h"
#include "brush-stroke.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>
#include <algorithm>

static void initializeBrushResources(){Q_INIT_RESOURCE(brushes);}
namespace compositor {
double BrushProfile::mappedPressure(double raw)const{
    const double low=std::isfinite(pressureMin)?std::clamp(pressureMin,0.,.95):0;
    const double high=std::isfinite(pressureMax)?std::clamp(pressureMax,low+.05,1.):1;
    const double gamma=std::isfinite(pressureGamma)?std::clamp(pressureGamma,.2,3.):1;
    return std::pow(std::clamp(((std::isfinite(raw)?raw:0)-low)/(high-low),0.,1.),gamma);
}
QJsonObject BrushProfile::toJson()const{
    QJsonObject j{{QStringLiteral("id"),id},{QStringLiteral("name"),name},{QStringLiteral("category"),category},{QStringLiteral("source"),QString::fromUtf8(source)}};
#define NUMBER(field) j[QStringLiteral(#field)]=field
    NUMBER(diameter);NUMBER(hardness);NUMBER(opacity);NUMBER(flow);NUMBER(spacing);NUMBER(smoothing);NUMBER(roundness);NUMBER(angle);NUMBER(scatter);NUMBER(grain);NUMBER(minSize);NUMBER(pressureGamma);NUMBER(sprayRate);
    j[QStringLiteral("tipPng")]=QString::fromLatin1(tipPng.toBase64());NUMBER(useDevicePressure);
    NUMBER(pressureMin);NUMBER(pressureMax);NUMBER(pressureSize);NUMBER(pressureFlow);NUMBER(pressureOpacity);NUMBER(spray);
#undef NUMBER
    return j;
}
BrushProfile BrushProfile::fromJson(const QJsonObject &j){
    BrushProfile p;p.id=j.value(QStringLiteral("id")).toString(p.id).left(100);p.name=j.value(QStringLiteral("name")).toString(p.name).left(60);p.category=j.value(QStringLiteral("category")).toString(p.category).left(30);p.source=j.value(QStringLiteral("source")).toString().toUtf8();if(p.source.size()>256*1024)p.source.clear();
    const auto number=[&](const char *key,double fallback,double low,double high){const auto v=j.value(QString::fromLatin1(key)).toDouble(fallback);return std::isfinite(v)?std::clamp(v,low,high):fallback;};
#define NUMBER(field,low,high) p.field=number(#field,p.field,low,high)
    NUMBER(diameter,1,1000);NUMBER(hardness,0,1);NUMBER(opacity,0,1);NUMBER(flow,0,1);NUMBER(spacing,.03,2);NUMBER(smoothing,0,1);NUMBER(roundness,.1,1);NUMBER(angle,-180,180);NUMBER(scatter,0,3);NUMBER(grain,0,1);NUMBER(minSize,.01,1);NUMBER(pressureGamma,.2,3);NUMBER(sprayRate,1,60);
#undef NUMBER
    p.pressureMin=number("pressureMin",0,0,.95);p.pressureMax=number("pressureMax",1,.05,1);
    if(p.pressureMax-p.pressureMin<.05-1e-9){p.pressureMin=0;p.pressureMax=1;}
    p.useDevicePressure=j.value(QStringLiteral("useDevicePressure")).toBool(p.pressureMin==0&&p.pressureMax==1);
    const auto encoded=j.value(QStringLiteral("tipPng")).toString();if(encoded.size()<=2*1024*1024)p.tipPng=QByteArray::fromBase64(encoded.toLatin1());
    p.pressureSize=j.value(QStringLiteral("pressureSize")).toBool();p.pressureFlow=j.value(QStringLiteral("pressureFlow")).toBool();p.pressureOpacity=j.value(QStringLiteral("pressureOpacity")).toBool();p.spray=j.value(QStringLiteral("spray")).toBool();return p;
}
std::vector<BrushProfile> builtinBrushes(){
    static const auto profiles=[] {
        initializeBrushResources();std::vector<BrushProfile> result;BrushProfile hard;result.push_back(hard);
        auto soft=hard;soft.id=QStringLiteral("round-soft");soft.name=QStringLiteral("柔边圆");soft.hardness=0;soft.diameter=100;result.push_back(soft);
        auto spray=soft;spray.id=QStringLiteral("airbrush");spray.name=QStringLiteral("柔雾喷枪");spray.category=QStringLiteral("喷涂");spray.flow=.12;spray.spray=true;result.push_back(spray);
        auto flat=hard;flat.id=QStringLiteral("flat");flat.name=QStringLiteral("扁平刷");flat.category=QStringLiteral("书法");flat.roundness=.22;flat.angle=-35;flat.diameter=48;flat.pressureSize=true;result.push_back(flat);
        QFile file(QStringLiteral(":/brushes/catalog.json"));file.open(QIODevice::ReadOnly);
        for(const auto &value:QJsonDocument::fromJson(file.readAll()).array()){
            const auto j=value.toObject();BrushProfile p;p.id=j.value(QStringLiteral("id")).toString();p.name=j.value(QStringLiteral("name")).toString();p.category=j.value(QStringLiteral("category")).toString();p.diameter=j.value(QStringLiteral("diameter")).toDouble(32);p.pressureSize=true;if(p.category==QStringLiteral("墨线")||p.category==QStringLiteral("书法"))p.spacing=.06;
            QFile source(QStringLiteral(":/brushes/")+p.id+QStringLiteral(".myb"));if(!source.open(QIODevice::ReadOnly))continue;p.source=source.readAll();const auto settings=QJsonDocument::fromJson(p.source).object().value(QStringLiteral("settings")).toObject();p.hardness=std::clamp(settings.value(QStringLiteral("hardness")).toObject().value(QStringLiteral("base_value")).toDouble(.8),0.,1.);
            if(p.category==QStringLiteral("素描")||p.id==QStringLiteral("dry_brush")||p.id==QStringLiteral("textured_ink"))p.grain=.35;
            result.push_back(p);
        }return result;
    }();return profiles;
}
QImage brushPreview(const BrushProfile &profile,QSize size,QColor color){
    auto pool=std::make_shared<PagePool>(8LL*1024*1024);TiledImage pixels(size.width(),size.height(),pool);BrushSettings settings;settings.profile=profile;settings.diameter=std::min(profile.diameter,double(size.height())*.6);settings.hardness=profile.hardness;settings.opacity=profile.opacity;settings.color=color;
    BrushStroke stroke(pixels,settings);for(int i=0;i<=72;++i){const double t=i/72.;stroke.append(pixels,{16+(size.width()-32)*t,size.height()*.5+std::sin(t*6.283)*size.height()*.16},.15+.85*std::sin(t*3.14159265),.012,{},true);}return pixels.region(QRect(QPoint(),size));
}
}
