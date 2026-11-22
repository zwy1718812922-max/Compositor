#include "effect-blend.h"
#include "compositor.h"
#include "cancellation.h"
#include <QPainter>
#include <QStringList>
#include <stdexcept>
#include <algorithm>
#include <cmath>

namespace compositor {
namespace {
using Color=std::array<double,3>;
double clamp(double v){return std::clamp(v,0.,1.);}
double lum(Color c){return .3*c[0]+.59*c[1]+.11*c[2];}
double sat(Color c){return *std::max_element(c.begin(),c.end())-*std::min_element(c.begin(),c.end());}
Color setLum(Color c,double value){const double shift=value-lum(c);for(auto &v:c)v+=shift;const double l=lum(c),low=*std::min_element(c.begin(),c.end()),high=*std::max_element(c.begin(),c.end());if(low<0)for(auto &v:c)v=l+(v-l)*l/(l-low);if(high>1)for(auto &v:c)v=l+(v-l)*(1-l)/(high-l);return c;}
Color setSat(Color c,double value){std::array<int,3> order{0,1,2};std::sort(order.begin(),order.end(),[&](int a,int b){return c[a]<c[b];});const double lo=c[order[0]],hi=c[order[2]];if(hi>lo){c[order[1]]=(c[order[1]]-lo)*value/(hi-lo);c[order[2]]=value;}else c[order[1]]=c[order[2]]=0;c[order[0]]=0;return c;}
double dodge(double b,double s){return b<=0?0:s>=1?1:std::min(1.,b/(1-s));}
double burn(double b,double s){return b>=1?1:s<=0?0:1-std::min(1.,(1-b)/s);}
}
std::array<double,3> blendEffectColor(Color b,Color source,const QString &mode){
    // Non-separable modes and alpha composition follow W3C Compositing Level 1.
    if(mode==QStringLiteral("hue"))return setLum(setSat(source,sat(b)),lum(b));
    if(mode==QStringLiteral("saturation"))return setLum(setSat(b,sat(source)),lum(b));
    if(mode==QStringLiteral("color"))return setLum(source,lum(b));
    if(mode==QStringLiteral("luminosity"))return setLum(b,lum(source));
    if(mode==QStringLiteral("darker-color"))return lum(b)<lum(source)?b:source;
    if(mode==QStringLiteral("lighter-color"))return lum(b)>lum(source)?b:source;
    Color result=source;for(int c=0;c<3;++c){const double cb=b[c],cs=source[c];double value=cs;
        if(mode==QStringLiteral("multiply"))value=cb*cs;
        else if(mode==QStringLiteral("screen"))value=cb+cs-cb*cs;
        else if(mode==QStringLiteral("overlay"))value=cb<=.5?2*cb*cs:1-2*(1-cb)*(1-cs);
        else if(mode==QStringLiteral("hard-light"))value=cs<=.5?2*cb*cs:1-2*(1-cb)*(1-cs);
        else if(mode==QStringLiteral("soft-light"))value=cs<=.5?cb-(1-2*cs)*cb*(1-cb):cb+(2*cs-1)*((cb<=.25?((16*cb-12)*cb+4)*cb:std::sqrt(cb))-cb);
        else if(mode==QStringLiteral("darken"))value=std::min(cb,cs);
        else if(mode==QStringLiteral("lighten"))value=std::max(cb,cs);
        else if(mode==QStringLiteral("difference"))value=std::abs(cb-cs);
        else if(mode==QStringLiteral("exclusion"))value=cb+cs-2*cb*cs;
        else if(mode==QStringLiteral("color-dodge"))value=dodge(cb,cs);
        else if(mode==QStringLiteral("color-burn"))value=burn(cb,cs);
        else if(mode==QStringLiteral("linear-dodge"))value=cb+cs;
        else if(mode==QStringLiteral("linear-burn"))value=cb+cs-1;
        else if(mode==QStringLiteral("subtract"))value=cb-cs;
        else if(mode==QStringLiteral("divide"))value=cs<=0?1:cb/cs;
        else if(mode==QStringLiteral("linear-light"))value=cb+2*cs-1;
        else if(mode==QStringLiteral("pin-light"))value=cs<=.5?std::min(cb,2*cs):std::max(cb,2*cs-1);
        else if(mode==QStringLiteral("vivid-light")||mode==QStringLiteral("hard-mix")){value=cs<=.5?burn(cb,2*cs):dodge(cb,2*cs-1);if(mode==QStringLiteral("hard-mix"))value=value<.5?0:1;}
        result[c]=clamp(value);
    }return result;
}
bool isNativeQtBlendMode(const QString &mode){
    static const QStringList qtModes{QStringLiteral("source-over"),QStringLiteral("multiply"),QStringLiteral("screen"),QStringLiteral("overlay"),QStringLiteral("hard-light"),QStringLiteral("soft-light"),QStringLiteral("darken"),QStringLiteral("lighten"),QStringLiteral("difference")};
    return mode.isEmpty()||qtModes.contains(mode);
}
void compositeLayerSurface(QImage &backdrop,const QImage &source,const QString &mode,double opacity,QPoint offset){
    opacity=std::clamp(opacity,0.,1.);
    if(opacity<=0||backdrop.isNull()||source.isNull())return;
    if(isNativeQtBlendMode(mode)){
        QPainter painter(&backdrop);
        painter.setOpacity(opacity);
        painter.setCompositionMode(blendMode(mode));
        painter.drawImage(offset,source);
        return;
    }
    const QRect area=QRect(offset,source.size()).intersected(backdrop.rect());
    if(area.isEmpty())return;
    auto base=backdrop.copy(area).convertToFormat(QImage::Format_RGBA8888);
    const auto top=source.copy(area.translated(-offset)).convertToFormat(QImage::Format_RGBA8888);
    for(int y=0;renderingContinues(y,area.height());++y){
        auto *a=base.scanLine(y);const auto *b=top.constScanLine(y);
        for(int x=0;x<area.width();++x,a+=4,b+=4){
            if(!b[3])continue;
            const double ab=a[3]/255.,as=(b[3]/255.)*opacity,alpha=as+ab*(1-as);
            if(alpha<=0)continue;
            const Color cb{a[0]/255.,a[1]/255.,a[2]/255.},cs{b[0]/255.,b[1]/255.,b[2]/255.};
            const auto mixed=blendEffectColor(cb,cs,mode);
            for(int c=0;c<3;++c)a[c]=uchar(std::clamp(qRound(255*(as*(1-ab)*cs[c]+as*ab*mixed[c]+ab*(1-as)*cb[c])/alpha),0,255));
            a[3]=uchar(std::clamp(qRound(alpha*255),0,255));
        }
    }
    QPainter painter(&backdrop);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(area.topLeft(),base.convertToFormat(QImage::Format_ARGB32_Premultiplied));
}
void compositeEffectSurface(QImage &backdrop,const QImage &source,const QString &mode){
    if(backdrop.size()!=source.size()&&!isNativeQtBlendMode(mode))throw std::runtime_error("Effect blend surfaces differ");
    compositeLayerSurface(backdrop,source,mode,1,{});
}
}
