#include "tone-brush.h"
#include <QLineF>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace compositor {
namespace {
QString s(const char *v){return QString::fromLatin1(v);}
double rangeWeight(const QString &range,double lum){
    if(range==s("shadows"))return (1.-lum)*(1.-lum);
    if(range==s("highlights"))return lum*lum;
    return 4.*lum*(1.-lum)*0.8+0.2;
}
}
ToneBrushStroke::ToneBrushStroke(const TiledImage &baseline,ToneBrushSettings settings)
    :baseline_(baseline),settings_(std::move(settings)){
    if(baseline_.isNull())throw std::runtime_error("Tone brush requires a pixel layer");
    bool invertible=false;
    inverse_=settings_.localToDocument.inverted(&invertible);
    if(!invertible)throw std::runtime_error("Layer transform is not invertible");
    settings_.diameter=std::clamp(settings_.diameter,1.,1000.);
    settings_.hardness=std::clamp(settings_.hardness,0.,1.);
    settings_.exposure=std::clamp(settings_.exposure,0.01,1.);
}
QRect ToneBrushStroke::append(TiledImage &target,QPointF documentPoint,double pressure){
    if(target.size()!=baseline_.size())throw std::runtime_error("Tone brush target size changed");
    pressure=std::clamp(pressure,0.05,1.);
    const QPointF local=inverse_.map(documentPoint);
    const double scale=std::max(1e-4,std::hypot(settings_.localToDocument.m11(),settings_.localToDocument.m12()));
    const double localRadius=std::max(0.5,settings_.diameter*0.5/scale);
    const double spacing=std::max(1.,localRadius*0.25);
    QRect dirty;
    if(!last_){
        dab(target,local,pressure,dirty);
        last_=local;carry_=0;
        return dirty;
    }
    const QPointF start=*last_;
    const double dist=QLineF(start,local).length();
    if(dist<1e-6)return {};
    double pos=spacing-carry_;
    while(pos<=dist){
        const double t=pos/dist;
        dab(target,start+(local-start)*t,pressure,dirty);
        pos+=spacing;
    }
    carry_=dist-(pos-spacing);
    last_=local;
    return dirty;
}
void ToneBrushStroke::dab(TiledImage &target,QPointF localCenter,double pressure,QRect &dirty){
    const double scale=std::max(1e-4,std::hypot(settings_.localToDocument.m11(),settings_.localToDocument.m12()));
    const double radius=std::max(0.5,settings_.diameter*0.5/scale);
    const QRect box=QRectF(localCenter.x()-radius,localCenter.y()-radius,radius*2.,radius*2.).toAlignedRect().intersected(QRect({},target.size()));
    if(box.isEmpty())return;
    const bool hasSelection=!settings_.selection.isEmpty();
    const QImage selMask=hasSelection?settings_.selection.localRegion(box,settings_.localToDocument):QImage();
    QImage region=target.region(box);
    const double edge=settings_.hardness;
    const double baseStrength=std::clamp(settings_.exposure*pressure,0.01,1.)*0.28;
    const bool isDodge=settings_.kind==s("dodge");
    const bool isBurn=settings_.kind==s("burn");
    const bool desat=settings_.spongeMode==s("desaturate");
    bool modified=false;
    for(int yy=0;yy<box.height();++yy){
        uchar *row=region.scanLine(yy);
        const uchar *selRow=hasSelection?selMask.constScanLine(yy):nullptr;
        const double dy=(box.y()+yy+0.5)-localCenter.y();
        for(int xx=0;xx<box.width();++xx){
            uchar *p=row+xx*4;
            if(!p[3])continue;
            const double dx=(box.x()+xx+0.5)-localCenter.x();
            const double distNorm=std::hypot(dx,dy)/radius;
            if(distNorm>=1.)continue;
            double falloff=1.;
            if(distNorm>edge){
                const double t=(distNorm-edge)/std::max(1e-6,1.-edge);
                falloff=1.-t*t*(3.-2.*t);
            }
            if(selRow){
                const uchar sa=selRow[xx*4+3];
                if(!sa)continue;
                falloff*=sa/255.;
            }
            const double strength=baseStrength*falloff;
            if(strength<=1e-6)continue;
            const double r=p[0]/255.,g=p[1]/255.,b=p[2]/255.;
            const double lum=0.2126*r+0.7152*g+0.0722*b;
            double nr=r,ng=g,nb=b;
            if(isDodge){
                const double w=rangeWeight(settings_.range,lum);
                const double lift=std::clamp(strength*w*1.4,0.,0.95);
                nr=r+(1.-r)*lift;ng=g+(1.-g)*lift;nb=b+(1.-b)*lift;
            }else if(isBurn){
                const double w=rangeWeight(settings_.range,lum);
                const double factor=std::clamp(1.-strength*w*1.25,0.05,1.);
                nr=r*factor;ng=g*factor;nb=b*factor;
            }else{
                const double factor=desat?std::max(0.,1.-strength*1.6):1.+strength*1.6;
                nr=std::clamp(lum+(r-lum)*factor,0.,1.);
                ng=std::clamp(lum+(g-lum)*factor,0.,1.);
                nb=std::clamp(lum+(b-lum)*factor,0.,1.);
            }
            const uchar outR=uchar(std::clamp(qRound(nr*255.),0,255));
            const uchar outG=uchar(std::clamp(qRound(ng*255.),0,255));
            const uchar outB=uchar(std::clamp(qRound(nb*255.),0,255));
            if(outR!=p[0]||outG!=p[1]||outB!=p[2]){p[0]=outR;p[1]=outG;p[2]=outB;modified=true;}
        }
    }
    if(modified){
        target.replaceRegion(box.topLeft(),region);
        dirty=dirty.united(box);
    }
}
}
