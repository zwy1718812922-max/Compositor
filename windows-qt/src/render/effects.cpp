#include "cancellation.h"
// Native port of the MIT Windows editor's distance-field layer effects.
#include "effects.h"
#include "effect-blend.h"
#include "compositor.h"
#include "filters.h"
#include "canvas-blur.h"
#include "domain/generated/parameter-schema.h"
#include <QJsonArray>
#include <QBuffer>
#include <QCache>
#include <QCryptographicHash>
#include <QImageReader>
#include <QJsonDocument>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static double clamp(double value){return std::clamp(value,0.,1.);}
static int byte(double value){value=std::clamp(value,0.,255.);const double low=std::floor(value),fraction=value-low;return int(low+(fraction>.5||(fraction==.5&&(int(low)&1))?1:0));}
static double param(const QJsonObject &value,const char *key,double fallback=0){return value.value(s(key)).toDouble(fallback);}
static QImage patternImage(const QMap<QString,QByteArray> &assets,const QString &id){
    const auto bytes=assets.value(s("pattern/")+id);if(bytes.isEmpty())return {};const auto key=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);static QMutex mutex;static QCache<QByteArray,QImage> cache(64*1024*1024);{QMutexLocker lock(&mutex);if(auto *image=cache.object(key))return *image;}
    QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer,"PNG");const auto size=reader.size();if(!size.isValid()||size.width()>8192||size.height()>8192||qint64(size.width())*size.height()>16LL*1024*1024)return {};const auto image=reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);if(!image.isNull()){QMutexLocker lock(&mutex);cache.insert(key,new QImage(image),int(image.sizeInBytes()));}return image;
}
QJsonArray effectInstances(const QJsonObject &style){if(style.isEmpty())return {};auto first=style;first.remove(s("additional"));QJsonArray out{first};for(const auto &entry:style.value(s("additional")).toArray())out.append(entry);return out;}
bool effectsEnabled(const QJsonObject &layer){if(!layer.value(s("stylesEnabled")).toBool(true))return false;const auto styles=layer.value(s("styles")).toObject();for(auto it=styles.begin();it!=styles.end();++it)for(const auto &value:effectInstances(it.value().toObject()))if(value.toObject().value(s("enabled")).toBool())return true;return false;}
bool effectsNeedGlobalBounds(const QJsonObject &layer){
    if(!layer.value(s("stylesEnabled")).toBool(true))return false;
    const auto styles=layer.value(s("styles")).toObject();
    for(const auto *key:{"gradientOverlay","stroke","bevel"})for(const auto &value:effectInstances(styles.value(s(key)).toObject())){
        const auto effect=value.toObject();if(!effect.value(s("enabled")).toBool())continue;
        if(s(key)==s("gradientOverlay")||(s(key)==s("stroke")&&effect.value(s("strokeFill"))==s("gradient"))||(s(key)==s("bevel")&&effect.value(s("texture")).toBool()))return true;
    }
    return false;
}
int effectPadding(const QJsonObject &layer){int padding=2;if(layer.value(s("type"))==s("text")){const auto warp=layer.value(s("textWarp")).toObject();const auto st=warp.value(s("style")).toString(s("none"));if(st!=s("none"))padding=std::max(padding,int(std::ceil(layer.value(s("fontSize")).toDouble(64)*1.8+48)));}if(!layer.value(s("stylesEnabled")).toBool(true))return padding;const auto styles=layer.value(s("styles")).toObject();for(auto it=styles.begin();it!=styles.end();++it){for(const auto &value:effectInstances(it.value().toObject())){const auto e=value.toObject();if(e.value(s("enabled")).toBool())padding=std::max(padding,int(std::ceil(param(e,"distance")+param(e,"size")*3+2)));}}return padding;}
static std::vector<float> distance(const std::vector<float> &alpha,int w,int h,bool foreground){std::vector<float> out(size_t(w)*h),f(size_t(std::max(w,h))),d(f.size());std::vector<int> v(f.size());std::vector<double> z(f.size()+1);
    auto pass=[&](int n){int k=0;v[0]=0;z[0]=-INFINITY;z[1]=INFINITY;for(int q=1;q<n;++q){const auto intersect=[&](int vk){return (double(f[size_t(q)])+double(q)*q-f[size_t(vk)]-double(vk)*vk)/(2.*(q-vk));};double intersection=intersect(v[size_t(k)]);while(intersection<=z[size_t(k)]){--k;intersection=intersect(v[size_t(k)]);}v[size_t(++k)]=q;z[size_t(k)]=intersection;z[size_t(k+1)]=INFINITY;}k=0;for(int q=0;q<n;++q){while(z[size_t(k+1)]<q)++k;const double dq=q-v[size_t(k)];d[size_t(q)]=float(dq*dq+f[size_t(v[size_t(k)])]);}};
    for(int x=0;renderingContinues(x,w);++x){for(int y=0;y<h;++y)f[size_t(y)]=((alpha[size_t(y)*w+x]>=.5)==foreground)?0:1e12f;pass(h);for(int y=0;y<h;++y)out[size_t(y)*w+x]=d[size_t(y)];}
    for(int y=0;renderingContinues(y,h);++y){for(int x=0;x<w;++x)f[size_t(x)]=out[size_t(y)*w+x];pass(w);for(int x=0;x<w;++x){const double value=std::sqrt(d[size_t(x)]);out[size_t(y)*w+x]=float(foreground?value:std::min({value,double(x+1),double(y+1),double(w-x),double(h-y)}));}}return out;
}
std::vector<float> effectAlphaBlur(const std::vector<float> &alpha,int w,int h,double size,double dx,double dy,bool inverse){
    if(w<1||h<1||alpha.size()!=size_t(w)*h)throw std::runtime_error("Invalid effect alpha field");
    if(std::abs(dx-std::round(dx))<1e-7)dx=std::round(dx);if(std::abs(dy-std::round(dy))<1e-7)dy=std::round(dy);
    const double sigma=std::max(0.,size/2);const int pad=canvasBlurRadius(sigma)+int(std::ceil(std::max(std::abs(dx),std::abs(dy))))+2;
    QImage shifted(w+2*pad,h+2*pad,QImage::Format_Alpha8);if(shifted.isNull())throw std::runtime_error("Effect alpha allocation failed");
    // Canvas rasterizes the translated alpha image before applying its blur.
    // Preserve the baseline's four-bit bilinear weights and integer truncation.
    std::vector<int> bytes(alpha.size());for(size_t i=0;renderingContinues(i,alpha.size(),4096);++i)bytes[i]=byte(alpha[i]*255);
    for(int y=0;renderingContinues(y,shifted.height());++y){auto *row=shifted.scanLine(y);const double sy=y-pad-dy;const int iy=int(std::floor(sy)),fy=std::clamp(int((sy-iy)*16),0,15);
        for(int x=0;x<shifted.width();++x){const double sx=x-pad-dx;const int ix=int(std::floor(sx)),fx=std::clamp(int((sx-ix)*16),0,15);int sum=0;
            for(int yy=0;yy<2;++yy)for(int xx=0;xx<2;++xx){const int px=ix+xx,py=iy+yy;if(px>=0&&py>=0&&px<w&&py<h)sum+=bytes[size_t(py)*w+px]*(xx?fx:16-fx)*(yy?fy:16-fy);}
            row[x]=uchar(sum/256);
        }
    }
    const auto blurred=canvasBlurAlpha(shifted,sigma);std::vector<float> result(alpha.size());for(int y=0;renderingContinues(y,h);++y)for(int x=0;x<w;++x){const double value=blurred.constScanLine(y+pad)[x+pad]/255.;result[size_t(y)*w+x]=float(inverse?1-value:value);}return result;
}
static QImage applyEffectsWorkspace(const QImage &raw,const QJsonObject &layer,double scale,QPointF origin,QRectF fullInk={},const QMap<QString,QByteArray> &assets={}){const auto styles=layer.value(s("stylesEnabled")).toBool(true)?layer.value(s("styles")).toObject():QJsonObject();const bool enabled=effectsEnabled(layer);const double fill=layer.value(s("fillOpacity")).toDouble(1);if(!enabled&&fill==1)return raw;
    const auto image=raw.convertToFormat(QImage::Format_RGBA8888);int left=image.width(),top=image.height(),right=-1,bottom=-1;
    for(int y=0;renderingContinues(y,image.height());++y){const auto *row=image.constScanLine(y);int first=0;while(first<image.width()&&!row[first*4+3])++first;if(first==image.width())continue;int last=image.width()-1;while(last>first&&!row[last*4+3])--last;left=std::min(left,first);right=std::max(right,last);top=std::min(top,y);bottom=y;}
    if(right<0)return raw;const QRect ink(QPoint(left,top),QPoint(right,bottom));
    const auto gradientInk=fullInk.isNull()?QRectF(ink):fullInk;
    const int pad=int(std::ceil(effectPadding(layer)*scale));const auto bounds=ink.adjusted(-pad,-pad,pad,pad).intersected(image.rect());const auto source=image.copy(bounds);const int w=source.width(),h=source.height();if(qint64(w)*h>16LL*1024*1024)throw std::runtime_error("Layer effect workspace exceeds budget");
    std::vector<float> alpha(size_t(w)*h);for(int y=0;renderingContinues(y,h);++y){const auto *row=source.constScanLine(y);for(int x=0;x<w;++x)alpha[size_t(y)*w+x]=float(row[x*4+3]/255.);}
    std::vector<float> outer,inner;auto distances=[&]{if(outer.empty()){outer=distance(alpha,w,h,true);inner=distance(alpha,w,h,false);}};
    static const auto definitions=QJsonDocument::fromJson(CompositorParameterSchema).object().value(s("effects")).toObject();
    auto effects=[&](const char *key){QJsonArray out;for(const auto &value:effectInstances(styles.value(s(key)).toObject())){const auto given=value.toObject();if(!given.value(s("enabled")).toBool())continue;auto result=definitions.value(s(key)).toObject().value(s("defaults")).toObject();for(auto it=given.begin();it!=given.end();++it)result[it.key()]=it.value();for(auto parameter:{"size","distance","soften"})if(result.contains(s(parameter)))result[s(parameter)]=result.value(s(parameter)).toDouble()*scale;out.prepend(result);}return out;};
    QImage result(w,h,QImage::Format_ARGB32_Premultiplied);result.fill(Qt::transparent);
    // Decode invariant effect parameters once per surface, outside the pixel loop.
    // Keep division, contour interpolation and noise in their original order.
    const auto responseFor=[&](const QJsonObject &e){
        const double range=std::max(.01,param(e,"range",100)/100),noise=param(e,"noise")/100;
        std::vector<QPointF> curve;for(const auto &entry:e.value(s("fxContour")).toArray()){const auto point=entry.toObject();curve.emplace_back(point.value(s("x")).toDouble(),point.value(s("y")).toDouble());}
        return [&,range,noise,curve=std::move(curve)](double value,int x,int y){
            if(value<=0)return 0.;value=clamp(value/range);
            if(curve.size()>=2){size_t i=1;while(i<curve.size()-1&&curve[i].x()<value)++i;const auto &a=curve[i-1],&b=curve[i];const double lo=a.x(),hi=b.x(),t=hi>lo?clamp((value-lo)/(hi-lo)):0;value=a.y()*(1-t)+b.y()*t;}
            if(noise>0){quint32 seed=quint32(std::floor((x+bounds.x()+origin.x())/scale))*0x9e3779b1U^quint32(std::floor((y+bounds.y()+origin.y())/scale))*0x85ebca6bU;seed^=seed>>16;seed*=0x7feb352dU;seed^=seed>>15;value*=1-noise+noise*(seed&65535)/65535.;}return clamp(value);
        };
    };
    auto paint=[&](const std::vector<float> &field,QColor color,double opacity,const QString &mode,const QJsonObject &e=QJsonObject(),const std::function<QColor(double,double)> &colorAt={}){const auto response=responseFor(e);QImage surface(w,h,QImage::Format_RGBA8888);for(int y=0;renderingContinues(y,h);++y){auto *row=surface.scanLine(y);for(int x=0;x<w;++x){auto *pixel=row+x*4;const auto c=colorAt?colorAt(x+bounds.x(),y+bounds.y()):color;pixel[0]=uchar(c.red());pixel[1]=uchar(c.green());pixel[2]=uchar(c.blue());pixel[3]=uchar(byte(clamp(response(field[size_t(y)*w+x],x,y)*opacity*c.alphaF())*255));}}compositeEffectSurface(result,surface,mode);};
    for(auto key:{"dropShadow","outerGlow"})for(const auto &entry:effects(key)){const auto e=entry.toObject();const double spread=param(e,"size")*param(e,"spread")/100;std::vector<float> grown;const auto *field=&alpha;
        // With zero spread, the old distance expression is exactly alpha:
        // foreground alpha is >= .5, and every other pixel is >= 1 pixel away.
        if(spread!=0){distances();grown.resize(alpha.size());for(size_t i=0;renderingContinues(i,alpha.size(),4096);++i)grown[i]=float(std::max(double(alpha[i]),clamp(spread+.5-outer[i])));field=&grown;}
        const double angle=param(e,"angle")*std::numbers::pi/180;const bool shadow=s(key)==s("dropShadow");paint(effectAlphaBlur(*field,w,h,param(e,"size")-spread,shadow?-std::cos(angle)*param(e,"distance"):0,shadow?std::sin(angle)*param(e,"distance"):0),QColor(e.value(s("color")).toString()),param(e,"opacity"),e.value(s("blend")).toString(),e);}
    auto inside=source.copy();for(int y=0;renderingContinues(y,h);++y){auto *row=inside.scanLine(y);for(int x=0;x<w;++x)row[x*4+3]=uchar(byte(row[x*4+3]*fill));}
    auto overlay=[&](const QJsonObject &e,const auto &colorAt,const auto &strength){
        const double opacity=param(e,"opacity");const auto mode=e.value(s("blend")).toString();
        for(int y=0;renderingContinues(y,h);++y){auto *row=inside.scanLine(y);for(int x=0;x<w;++x){const size_t n=size_t(y)*w+x;if(!alpha[n])continue;auto *pixel=row+x*4;const auto color=colorAt(x+bounds.x(),y+bounds.y());const double amount=clamp(opacity*strength(n,x,y)*color.alphaF()),base=pixel[3]/255./alpha[n],a=amount+base*(1-amount);if(!a)continue;const std::array<int,3> colors{color.red(),color.green(),color.blue()};const auto mixed=blendEffectColor({pixel[0]/255.,pixel[1]/255.,pixel[2]/255.},{colors[0]/255.,colors[1]/255.,colors[2]/255.},mode);for(int c=0;c<3;++c){const double cb=pixel[c]/255.,cs=colors[size_t(c)]/255.;pixel[c]=uchar(byte(255*(amount*(1-base)*cs+amount*base*mixed[c]+base*(1-amount)*cb)/a));}pixel[3]=uchar(byte(alpha[n]*a*255));}}
    };
    const auto gradientSampler=[&](const QJsonObject &e){
        const QColor c1(e.value(s("color")).toString()),c2(e.value(s("color2")).toString(e.value(s("color")).toString()));
        const auto gradient=e.value(s("gradient")).toObject();const auto type=gradient.value(s("type")).toString(e.value(s("gradientType")).toString(s("linear")));
        const bool linear=type==s("linear"),radial=type==s("radial"),angular=type==s("angle"),reflected=type==s("reflected"),reverse=e.value(s("reverse")).toBool(),innerReverse=gradient.value(s("reverse")).toBool(),useOpacity=gradient.value(s("useOpacity")).toBool(true);
        const double angle=param(e,"angle")*std::numbers::pi/180,cosine=std::cos(angle),sine=std::sin(angle),radius=std::max(1.,std::hypot(gradientInk.width(),gradientInk.height())/2),denominator=std::max(1.,std::abs(gradientInk.width()*cosine)+std::abs(gradientInk.height()*sine));
        struct Stop { double position,opacity;QColor color; };std::vector<Stop> stops;
        for(const auto &entry:gradient.value(s("stops")).toArray()){const auto stop=entry.toObject();stops.push_back({stop.value(s("position")).toDouble(),useOpacity?stop.value(s("opacity")).toDouble(1):1,QColor(stop.value(s("color")).toString())});}
        const double factor=std::max(.01,param(e,"gradientScale",100)/100),offsetX=param(e,"offsetX"),offsetY=param(e,"offsetY");
        return [=,&gradientInk](double x,double y){
            const double dx=(x-gradientInk.x()-gradientInk.width()*(.5+offsetX/100))/factor,dy=(y-gradientInk.y()-gradientInk.height()*(.5+offsetY/100))/factor;
            double t=radial?std::hypot(dx,dy)/radius:.5+(dx*cosine-dy*sine)/denominator;
            if(!linear&&!radial){const double u=(dx*cosine-dy*sine)/radius,v=(dx*sine+dy*cosine)/radius;t=angular?std::fmod(std::atan2(v,u)/(2*std::numbers::pi)+1,1):reflected?std::abs(u):std::abs(u)+std::abs(v);}t=clamp(t);if(reverse)t=1-t;
            if(stops.empty())return QColor(byte(c1.red()+(c2.red()-c1.red())*t),byte(c1.green()+(c2.green()-c1.green())*t),byte(c1.blue()+(c2.blue()-c1.blue())*t));
            if(innerReverse)t=1-t;size_t index=0;while(index<stops.size()&&stops[index].position<=t)++index;
            const auto &a=stops[index?index-1:0],&b=stops[std::min(stops.size()-1,index)];
            const double fraction=b.position==a.position?0:clamp((t-a.position)/(b.position-a.position)),aa=a.opacity,ab=b.opacity,alphaValue=aa+(ab-aa)*fraction;
            auto channel=[&](int first,int last){return byte(alphaValue?(first*aa*(1-fraction)+last*ab*fraction)/alphaValue:first+(last-first)*fraction);};
            return QColor(channel(a.color.red(),b.color.red()),channel(a.color.green(),b.color.green()),channel(a.color.blue(),b.color.blue()),byte(alphaValue*255));
        };
    };
    for(auto key:{"colorOverlay","gradientOverlay","patternOverlay"})
        for(const auto &entry:effects(key)){const auto e=entry.toObject();
        const QColor c1(e.value(s("color")).toString()),c2(e.value(s("color2")).toString(e.value(s("color")).toString()));
        const auto unit=[](size_t,int,int){return 1.;};
        if(s(key)==s("colorOverlay")){overlay(e,[&](double,double){return c1;},unit);continue;}
        if(s(key)==s("patternOverlay")){
            const auto id=e.value(s("patternId")).toString(e.value(s("_psd")).toObject().value(s("Ptrn")).toObject().value(s("Idnt")).toString());const auto bitmap=patternImage(assets,id);
            if(!id.isEmpty()&&e.value(s("pattern"))==s("image")){if(bitmap.isNull())continue;const double factor=std::max(.01,param(e,"patternScale",100)/100)*scale,angle=param(e,"patternAngle")*std::numbers::pi/180,c=std::cos(angle),sn=std::sin(angle),phaseX=param(e,"phaseX"),phaseY=param(e,"phaseY");overlay(e,[&](double x,double y){x=(x+origin.x()-phaseX*scale)/factor;y=(y+origin.y()-phaseY*scale)/factor;const int px=int(std::floor(x*c+y*sn)),py=int(std::floor(-x*sn+y*c));return bitmap.pixelColor((px%bitmap.width()+bitmap.width())%bitmap.width(),(py%bitmap.height()+bitmap.height())%bitmap.height());},unit);continue;}
            const double size=std::max(1.,param(e,"size"));const auto pattern=e.value(s("pattern")).toString();
            const bool stripes=pattern==s("stripes"),dots=pattern==s("dots");
            overlay(e,[&](double x,double y){const double px=(x+origin.x())/size,py=(y+origin.y())/size;const bool a=stripes?int(std::floor(px+py))%2!=0:dots?std::hypot(px-std::floor(px)-.5,py-std::floor(py)-.5)<.25:int(std::floor(px)+std::floor(py))%2!=0;return a?c1:c2;},unit);continue;
        }
        const auto sampler=gradientSampler(e);overlay(e,sampler,unit);
    }
    for(auto key:{"innerShadow","innerGlow","satin"})for(const auto &entry:effects(key)){const auto e=entry.toObject();distances();std::vector<float> field(alpha.size());if(s(key)==s("innerGlow")){const double size=std::max(1.,param(e,"size"));const bool center=e.value(s("source"))==s("center");for(size_t i=0;renderingContinues(i,field.size(),4096);++i){field[i]=float(clamp(1-(inner[i]-.5)/size));if(center)field[i]=1-field[i];}}
        else{const double angle=param(e,"angle")*std::numbers::pi/180,dx=-std::cos(angle)*param(e,"distance"),dy=std::sin(angle)*param(e,"distance");if(s(key)==s("innerShadow"))field=effectAlphaBlur(alpha,w,h,param(e,"size"),dx,dy,true);else{const auto a=effectAlphaBlur(alpha,w,h,param(e,"size"),dx,dy),b=effectAlphaBlur(alpha,w,h,param(e,"size"),-dx,-dy);const bool invert=e.value(s("invert")).toBool();for(size_t i=0;renderingContinues(i,field.size(),4096);++i)field[i]=invert?1-std::abs(a[i]-b[i]):std::abs(a[i]-b[i]);}}
        const QColor color(e.value(s("color")).toString());const auto response=responseFor(e);overlay(e,[&](double,double){return color;},[&](size_t n,int x,int y){return response(field[n],x,y);});}
    for(const auto &entry:effects("bevel")){const auto bevel=entry.toObject();if(!param(bevel,"size"))continue;
        distances();std::vector<float> heights(alpha.size()),shade(alpha.size());
        const double size=param(bevel,"size"),depth=param(bevel,"depth"),textureDepth=param(bevel,"textureDepth");
        const auto bevelStyle=bevel.value(s("bevelStyle")).toString(s("InrB"));
        const bool cone=bevel.value(s("contour"))==s("cone"),ring=bevel.value(s("contour"))==s("ring"),texture=bevel.value(s("texture")).toBool(),down=bevel.value(s("direction"))==s("down");
        const auto textureImage=patternImage(assets,bevel.value(s("patternId")).toString());
        const double bevelFactor=std::max(.01,param(bevel,"patternScale",100)/100)*scale,bevelPhaseX=param(bevel,"phaseX"),bevelPhaseY=param(bevel,"phaseY");
        for(size_t i=0;renderingContinues(i,heights.size(),4096);++i){double value=clamp((inner[i]-.5)/size);if(bevelStyle==s("OtrB"))value=alpha[i]>0?1:1-clamp((outer[i]-.5)/size);else if(bevelStyle==s("Embs"))value=alpha[i]>0?.5+.5*clamp((inner[i]-.5)/(size/2)):.5*(1-clamp((outer[i]-.5)/(size/2)));else if(bevelStyle==s("PlEb"))value=alpha[i]>0?-clamp(1-(inner[i]-.5)/size):0;if(cone)value=std::sin(value*std::numbers::pi/2);if(ring)value=.5-.5*std::cos(value*std::numbers::pi*2);if(texture){if(!textureImage.isNull()){const int px=int(std::floor((i%size_t(w)+bounds.x()+origin.x()-bevelPhaseX*scale)/bevelFactor)),py=int(std::floor((i/size_t(w)+bounds.y()+origin.y()-bevelPhaseY*scale)/bevelFactor));value+=(qGray(textureImage.pixel((px%textureImage.width()+textureImage.width())%textureImage.width(),(py%textureImage.height()+textureImage.height())%textureImage.height()))/127.5-1)*textureDepth/100;}else value+=((((int(i%size_t(w))+bounds.x()-int(gradientInk.x())+pad)&7)<4)==(((int(i/size_t(w))+bounds.y()-int(gradientInk.y())+pad)&7)<4)?1:-1)*textureDepth/100;}heights[i]=float(value*size*depth/100*(down?-1:1));}
        if(param(bevel,"soften")>0){const double amplitude=size*depth/100;std::vector<float> normalized=heights;if(amplitude>0){for(auto &v:normalized)v=float(std::abs(v)/amplitude);normalized=effectAlphaBlur(normalized,w,h,param(bevel,"soften")*2);for(size_t i=0;i<heights.size();++i)heights[i]=float(normalized[i]*amplitude*(down?-1:1));}}
        const double angle=param(bevel,"angle")*std::numbers::pi/180,altitude=param(bevel,"altitude")*std::numbers::pi/180;const std::array<double,3> light{-std::cos(angle)*std::cos(altitude),-std::sin(angle)*std::cos(altitude),std::sin(altitude)};for(int y=1;renderingContinues(y,h-1);++y)for(int x=1;x<w-1;++x){const size_t n=size_t(y)*w+x;const double dx=(heights[n+1]-heights[n-1])/2,dy=(heights[n+w]-heights[n-w])/2;shade[n]=float((-dx*light[0]-dy*light[1]+light[2])/std::sqrt(dx*dx+dy*dy+1)-light[2]);}
        const QColor lightColor(bevel.value(s("color")).toString()),darkColor(bevel.value(s("color2")).toString());
        auto highlight=bevel;highlight[s("blend")]=bevel.value(s("highlightBlend")).toString(s("screen"));if(bevelStyle!=s("OtrB"))overlay(highlight,[&](double,double){return lightColor;},[&](size_t n,int,int){return std::max(0.f,shade[n])*2;});auto shadow=bevel;shadow[s("blend")]=bevel.value(s("shadowBlend")).toString(s("multiply"));shadow[s("opacity")]=bevel.value(s("shadowOpacity"));if(bevelStyle!=s("OtrB"))overlay(shadow,[&](double,double){return darkColor;},[&](size_t n,int,int){return std::max(0.f,-shade[n])*2;});
        if(bevelStyle==s("OtrB")||bevelStyle==s("Embs")){std::vector<float> light(alpha.size()),dark(alpha.size());for(size_t i=0;i<alpha.size();++i){const double coverage=(1-alpha[i])*clamp(size+1-outer[i]);light[i]=float(std::max(0.f,shade[i])*2*coverage);dark[i]=float(std::max(0.f,-shade[i])*2*coverage);}paint(light,lightColor,param(bevel,"opacity"),highlight.value(s("blend")).toString());paint(dark,darkColor,param(bevel,"shadowOpacity"),shadow.value(s("blend")).toString());}

    }
    {QPainter painter(&result);painter.drawImage(0,0,inside);}
    for(const auto &entry:effects("stroke")){const auto stroke=entry.toObject();if(!param(stroke,"size"))continue;
        distances();std::vector<float> field(alpha.size());const auto position=stroke.value(s("position")).toString();const bool inside=position==s("inside"),center=position==s("center");const double size=param(stroke,"size");
        const double coverageBias=stroke.contains(s("_psd"))?1.:.5;for(size_t i=0;renderingContinues(i,field.size(),4096);++i)field[i]=float(inside?alpha[i]*clamp(size+coverageBias-inner[i]):center?(alpha[i]?alpha[i]*clamp(size/2+coverageBias-inner[i]):clamp(size/2+coverageBias-outer[i])):(1-alpha[i])*clamp(size+coverageBias-outer[i]));
        std::function<QColor(double,double)> colorAt;
        if(stroke.value(s("strokeFill"))==s("gradient"))colorAt=gradientSampler(stroke);
        const auto patternId=stroke.value(s("patternId")).toString();const auto bitmap=patternImage(assets,patternId);const double strokeFactor=std::max(.01,param(stroke,"patternScale",100)/100)*scale,strokePhaseX=param(stroke,"phaseX"),strokePhaseY=param(stroke,"phaseY");if(!patternId.isEmpty()&&stroke.value(s("strokeFill"))!=s("color")&&stroke.value(s("strokeFill"))!=s("gradient"))colorAt=[&](double x,double y){if(bitmap.isNull())return QColor(Qt::transparent);const int px=int(std::floor((x+origin.x()-strokePhaseX*scale)/strokeFactor)),py=int(std::floor((y+origin.y()-strokePhaseY*scale)/strokeFactor));return bitmap.pixelColor((px%bitmap.width()+bitmap.width())%bitmap.width(),(py%bitmap.height()+bitmap.height())%bitmap.height());};
        paint(field,QColor(stroke.value(s("color")).toString()),param(stroke,"opacity"),stroke.value(s("blend")).toString(),stroke,colorAt);
    }
    QImage output(raw.size(),QImage::Format_ARGB32_Premultiplied);output.fill(Qt::transparent);QPainter painter(&output);painter.drawImage(bounds.topLeft(),result);return output;
}
QImage applyEffects(const QImage &raw,const QJsonObject &layer,double scale,QPointF origin,const QMap<QString,QByteArray> &assets){
    const bool enabled=effectsEnabled(layer);
    if(!enabled)return applyEffectsWorkspace(raw,layer,scale,origin,{},assets);
    const int pad=int(std::ceil(effectPadding(layer)*scale));const QSize size=raw.size()+QSize(2*pad,2*pad);
    if(qint64(size.width())*size.height()>16LL*1024*1024)throw std::runtime_error("Layer effect workspace exceeds budget");
    QImage expanded(size,QImage::Format_ARGB32_Premultiplied);expanded.fill(Qt::transparent);{QPainter painter(&expanded);painter.drawImage(pad,pad,raw);}
    return applyEffectsWorkspace(expanded,layer,scale,origin-QPointF(pad,pad),{},assets).copy(pad,pad,raw.width(),raw.height());
}
TiledImage applyEffectsTiled(const TiledImage &raw,const QJsonObject &layer,std::shared_ptr<PagePool> pool,QPoint origin,const std::function<bool()> &cancelled,const QMap<QString,QByteArray> &assets){
    const RenderCancellationScope cancellation(cancelled);const auto check=[]{checkRenderCancellation();};check();
    if(raw.isNull())return {};const auto ink=raw.contentBounds();if(ink.isEmpty())return raw;
    const int pad=effectPadding(layer)+2;TiledImage output(raw.width(),raw.height(),pool);
    for(int y=0;renderingContinues(y,raw.height());y+=512)for(int x=0;x<raw.width();x+=512){check();const auto tile=QRect(x,y,512,512).intersected(QRect({},raw.size()));const auto expanded=tile.adjusted(-pad,-pad,pad,pad);
        if(qint64(expanded.width())*expanded.height()>16LL*1024*1024)throw std::runtime_error("Layer effect tile exceeds budget");
        const auto source=raw.region(expanded);const auto result=applyEffectsWorkspace(source,layer,1,origin+expanded.topLeft(),QRectF(ink.translated(-expanded.topLeft())),assets);
        output.replaceRegion(tile.topLeft(),result.copy(pad,pad,tile.width(),tile.height()));
    }check();return output;
}

}
