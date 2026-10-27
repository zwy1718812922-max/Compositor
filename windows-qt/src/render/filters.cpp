#include "canvas-rgba.h"
#include "cancellation.h"
#include "filters.h"
#include "beauty.h"
#include <QColor>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace compositor {
static QString s(const char *v) { return QString::fromLatin1(v); }
static int byte(double value) {
    value = std::clamp(value,0.,255.); const double floor = std::floor(value), fraction = value-floor;
    return int(floor + (fraction > .5 || (fraction == .5 && (int(floor)&1)) ? 1 : 0));
}
static double parameter(const QJsonObject &object, const char *key, double fallback = 0) { return object.value(s(key)).toDouble(fallback); }
static double curve(const QJsonArray &points, double x) {
    if (points.isEmpty()) return x;
    int j = 0; while (j < points.size()-2 && x > points[j+1].toArray()[0].toDouble()) ++j;
    const auto a = points[j].toArray(), b = points[j+1].toArray(); if (a.size()!=2 || b.size()!=2) throw std::runtime_error("Invalid curve points");
    return a[1].toDouble()+(b[1].toDouble()-a[1].toDouble())*(x-a[0].toDouble())/(b[0].toDouble()-a[0].toDouble());
}
QImage adjustImage(const QImage &input, const QString &kind, const QJsonObject &p,const std::function<bool()> &cancelled) {
    const RenderCancellationScope cancellation(cancelled);checkRenderCancellation();
    auto image = input.convertToFormat(QImage::Format_RGBA8888); image.detach();
    const QColor start(p.value(s("color")).toString(s("#ec8d32"))), end(p.value(s("color2")).toString(s("#ffffff")));
    const auto points = p.value(s("points")).toObject();
    for (int y=0;renderingContinues(y,image.height());++y) {for (int x=0;x<image.width();++x) {
        auto *pixel = image.scanLine(y)+x*4; const double r=pixel[0],g=pixel[1],b=pixel[2],l=r*.2126+g*.7152+b*.0722; std::array<double,3> rgb{r,g,b};
        auto map = [&](auto function) { for (auto &value : rgb) value = function(value); };
        if (kind == s("brightness")) map([&](double v) { return (v-127.5)*(100+parameter(p,"contrast"))/100+127.5+parameter(p,"brightness"); });
        else if (kind == s("levels")) map([&](double v) { return std::pow(std::clamp((v-parameter(p,"black"))/std::max(1.,parameter(p,"white",255)-parameter(p,"black")),0.,1.),1/parameter(p,"gamma",1))*255; });
        else if (kind == s("curves")) {
            if (!points.isEmpty()) {
                const std::array<QString,3> channels{s("red"),s("green"),s("blue")};
                for (int c=0;c<3;++c) { const double value = curve(points.value(s("rgb")).toArray(),rgb[c]); const auto low = std::floor(value), high = std::min(255.,low+1), fraction = value-low; rgb[c] = curve(points.value(channels[c]).toArray(),low)*(1-fraction)+curve(points.value(channels[c]).toArray(),high)*fraction; }
            } else map([&](double v) { const double value = v/255; return 255*(value+parameter(p,"amount")/100*(3*value*value-2*value*value*value-value)); });
        }
        else if (kind == s("exposure")) map([&](double v) { return std::pow(std::max(0.,v/255*std::pow(2.,parameter(p,"exposure"))+parameter(p,"offset")),1/parameter(p,"gamma",1))*255; });
        else if (kind == s("vibrance")) { const double chroma = (*std::max_element(rgb.begin(),rgb.end())-*std::min_element(rgb.begin(),rgb.end()))/255, amount = 1+parameter(p,"saturation")/100+parameter(p,"vibrance")/100*(1-chroma); map([&](double v) { return l+(v-l)*amount; }); }
        else if (kind == s("hue")) {
            const double angle=parameter(p,"hue")*std::numbers::pi/180, co=std::cos(angle),si=std::sin(angle), saturation=1+parameter(p,"saturation")/100, lightness=parameter(p,"lightness")/100;
            rgb={(.213+.787*co-.213*si)*r+(.715-.715*co-.715*si)*g+(.072-.072*co+.928*si)*b,(.213-.213*co+.143*si)*r+(.715+.285*co+.140*si)*g+(.072-.072*co-.283*si)*b,(.213-.213*co-.787*si)*r+(.715-.715*co+.715*si)*g+(.072+.928*co+.072*si)*b};
            map([&](double v) { return (l+(v-l)*saturation)*(1-std::abs(lightness))+(lightness>0?255*lightness:0); });
        }
        else if (kind == s("balance")) rgb={r+parameter(p,"red"),g+parameter(p,"green"),b+parameter(p,"blue")};
        else if (kind == s("bw")) rgb.fill((r*parameter(p,"red",21.26)+g*parameter(p,"green",71.52)+b*parameter(p,"blue",7.22))/100);
        else if (kind == s("photo")) { const std::array<double,3> colors{double(start.red()),double(start.green()),double(start.blue())}; for(int c=0;c<3;++c) rgb[c]=rgb[c]*(1-parameter(p,"density",25)/100)+colors[c]*parameter(p,"density",25)/100; }
        else if (kind == s("mixer")) rgb={r*parameter(p,"red",100)/100,g*parameter(p,"green",100)/100,b*parameter(p,"blue",100)/100};
        else if (kind == s("lookup") || kind == s("lut")) {
            const auto lut = p.value(s("lut")).toObject();
            if (!lut.isEmpty()) {
                const int n=lut.value(s("size")).toInt(); const auto data=lut.value(s("data")).toArray(), low=lut.value(s("min")).toArray(),high=lut.value(s("max")).toArray();
                if(n<2 || n>65 || data.size()!=n*n*n*3 || low.size()!=3 || high.size()!=3) throw std::runtime_error("Invalid LUT");
                std::array<double,3> position{},fraction{},out{}; std::array<int,3> base{};
                for(int c=0;c<3;++c){ position[c]=std::clamp((rgb[c]/255-low[c].toDouble())/(high[c].toDouble()-low[c].toDouble())*(n-1),0.,double(n-1));base[c]=int(position[c]);fraction[c]=position[c]-base[c]; }
                for(int z=0;z<2;++z)for(int yy=0;yy<2;++yy)for(int xx=0;xx<2;++xx){const double weight=(xx?fraction[0]:1-fraction[0])*(yy?fraction[1]:1-fraction[1])*(z?fraction[2]:1-fraction[2]);const int at=((std::min(n-1,base[2]+z)*n+std::min(n-1,base[1]+yy))*n+std::min(n-1,base[0]+xx))*3;for(int c=0;c<3;++c)out[c]+=data[at+c].toDouble()*255*weight;}
                const double amount=parameter(p,"amount",100)/100;for(int c=0;c<3;++c)rgb[c]=rgb[c]*(1-amount)+std::clamp(out[c],0.,255.)*amount;
            } else if(kind==s("lookup")) {const double amount=parameter(p,"amount",50)/100;rgb={r+(255-r)*.10*amount,g+(127-g)*.06*amount,b*(1-.15*amount)};}
        }
        else if (kind == s("invert")) map([](double v) { return 255-v; });
        else if (kind == s("posterize")) map([&](double v) { const double levels=parameter(p,"levels",4)-1;return std::round(v/255*levels)*255/levels; });
        else if (kind == s("threshold")) rgb.fill(l>=parameter(p,"level",128)?255:0);
        else if (kind == s("gradientMap")) {const std::array<double,3> a{double(start.red()),double(start.green()),double(start.blue())},bcol{double(end.red()),double(end.green()),double(end.blue())};for(int c=0;c<3;++c)rgb[c]=a[c]+(bcol[c]-a[c])*l/255;}
        else if (kind == s("selective")) {const auto range=p.value(s("range")).toString();const double weight=range==s("reds")?std::max(0.,(r-std::max(g,b))/255):range==s("blacks")?1-l/255:range==s("whites")?l/255:1-(*std::max_element(rgb.begin(),rgb.end())-*std::min_element(rgb.begin(),rgb.end()))/255;rgb={r-(parameter(p,"cyan")+parameter(p,"black"))*2.55*weight,g-(parameter(p,"magenta")+parameter(p,"black"))*2.55*weight,b-(parameter(p,"yellow")+parameter(p,"black"))*2.55*weight};}
        else throw std::runtime_error("Unknown adjustment");
        for(int c=0;c<3;++c)pixel[c]=uchar(byte(rgb[c]));
    }} return image;
}
int filterHalo(const QJsonObject &filter) {
    const auto kind=filter.value(s("kind")).toString(); const auto p=filter.value(s("values")).toObject(); const double r=parameter(p,"radius");
    if(kind==s("gaussian") || kind==s("usm") || kind==s("highpass"))return r?3*std::max(1,int(std::round(std::sqrt(4*r*r+1)/2-.5))):0;
    if(kind==s("box") || kind==s("surface") || kind==s("motion") || kind==s("median"))return int(std::ceil(r));
    return 0;
}
qint64 filterWorkspaceReservation(const QJsonArray &filters,int tileSize){
    // Prefix evaluation retains no ordinary parent image while recursing. The
    // largest expanded tile bounds its byte images and two float RGBA buffers.
    // Radial prefixes can retain 32 decoded 512-pixel tiles at each stack level.
    double halo=0,retained=0;bool active=false;
    for(const auto &entry:filters){const auto filter=entry.toObject();if(!filter.value(s("enabled")).toBool(true)||parameter(filter,"strength",1)<=0)continue;active=true;const auto kind=filter.value(s("kind")).toString();halo+=filterHalo(filter);if(kind==s("radial"))retained+=32.*512*512*4;if(kind==s("beauty"))retained+=128.*1024*1024;}
    if(!active)return 0;
    const double side=std::max(512,tileSize)+2*halo,bytes=side*side*64+retained;
    return qint64(std::min(bytes,double(1LL<<60)));
}
static std::vector<float> boxPass(const std::vector<float> &src,int w,int h,int radius,bool horizontal,double threshold) {
    std::vector<float> out(src.size()); const int length=horizontal?w:h,lines=horizontal?h:w,step=horizontal?4:w*4;
    for(int line=0;renderingContinues(line,lines);++line){const int start=horizontal?line*w*4:line*4;std::array<double,4> sum{};
        if(!threshold){for(int k=-radius;k<=radius;++k){const int at=start+std::clamp(k,0,length-1)*step;for(int c=0;c<4;++c)sum[c]+=src[at+c];}
            for(int x=0;x<length;++x){const int at=start+x*step;for(int c=0;c<4;++c)out[at+c]=float(sum[c]/(2*radius+1));const int remove=start+std::max(0,x-radius)*step,add=start+std::min(length-1,x+radius+1)*step;for(int c=0;c<4;++c)sum[c]+=double(src[add+c])-src[remove+c];}
        } else for(int x=0;x<length;++x){const int at=start+x*step;std::array<double,4> weighted{};double total=0;for(int k=-radius;k<=radius;++k){const int next=start+std::clamp(x+k,0,length-1)*step;double distance=0;for(int c=0;c<3;++c)distance=std::max(distance,double(std::abs(double(src[at+c])-src[next+c])));if(distance>threshold)continue;const double weight=std::exp(-k*k/(2*std::max(1.,radius*radius/4.)));total+=weight;for(int c=0;c<4;++c)weighted[c]+=src[next+c]*weight;}for(int c=0;c<4;++c)out[at+c]=float(weighted[c]/total);}
    }return out;
}
QImage filterImage(const QImage &input,const QJsonObject &filter,QPoint origin,int factor,BeautyRenderCache *beauty) {
    checkRenderCancellation();
    if(!filter.value(s("enabled")).toBool(true) || parameter(filter,"strength",1)<=0)return input;
    if(qint64(input.width())*input.height()*64>512LL*1024*1024)throw std::runtime_error("Filter workspace exceeds budget");
    const auto kind=filter.value(s("kind")).toString();const auto p=filter.value(s("values")).toObject();const auto data=input.convertToFormat(QImage::Format_RGBA8888);QImage result;
    if(kind==s("curves") || kind==s("lut"))result=adjustImage(data,kind,p);
    else if(kind==s("beauty"))result=beautyImage(data,p,origin,factor,beauty);
    else if(kind==s("usm") || kind==s("highpass")) {
        const auto smooth=filterImage(data,{{s("kind"),s("gaussian")},{s("values"),QJsonObject{{s("radius"),parameter(p,"radius")}}}});result=data.copy();
        for(int y=0;renderingContinues(y,data.height());++y)for(int x=0;x<data.width();++x){const auto *before=data.constScanLine(y)+x*4,*blurred=smooth.constScanLine(y)+x*4;auto *out=result.scanLine(y)+x*4;for(int c=0;c<3;++c){const double difference=int(before[c])-int(blurred[c]);out[c]=uchar(byte(kind==s("highpass")?128+difference:std::abs(difference)>=parameter(p,"threshold",3)?before[c]+difference*parameter(p,"amount",100)/100:before[c]));}}
    } else if(kind==s("median")) {
        result=data.copy();const int r=int(parameter(p,"radius",1));std::vector<int> values;values.reserve((2*r+1)*(2*r+1));
        for(int y=0;renderingContinues(y,data.height());++y)for(int x=0;x<data.width();++x)if(data.constScanLine(y)[x*4+3])for(int c=0;c<3;++c){values.clear();for(int yy=std::max(0,y-r);yy<=std::min(data.height()-1,y+r);++yy)for(int xx=std::max(0,x-r);xx<=std::min(data.width()-1,x+r);++xx)if(data.constScanLine(yy)[xx*4+3])values.push_back(data.constScanLine(yy)[xx*4+c]);if(!values.empty()){std::nth_element(values.begin(),values.begin()+values.size()/2,values.end());result.scanLine(y)[x*4+c]=uchar(values[values.size()/2]);}}
    } else {
        const int w=data.width(),h=data.height();const double r=std::clamp(parameter(p,"radius"),0.,kind==s("surface")?20.:250.);
        if(!r && kind!=s("average"))return data;
        std::vector<float> src(size_t(w)*h*4);for(int y=0;renderingContinues(y,h);++y)for(int x=0;x<w;++x){const auto *pixel=data.constScanLine(y)+x*4;const size_t at=(size_t(y)*w+x)*4;for(int c=0;c<3;++c)src[at+c]=float(pixel[c]*pixel[3]/255.);src[at+3]=pixel[3];}
        if(kind==s("gaussian") || kind==s("box") || kind==s("surface")){const int rounds=kind==s("gaussian")?3:1,radius=kind==s("gaussian")?std::max(1,int(std::round(std::sqrt(4*r*r+1)/2-.5))):std::max(1,int(std::round(r)));for(int n=0;n<rounds;++n){src=boxPass(src,w,h,radius,true,kind==s("surface")?parameter(p,"threshold",20):0);src=boxPass(src,w,h,radius,false,kind==s("surface")?parameter(p,"threshold",20):0);}}
        else if(kind==s("average")){std::array<double,4> sums{};for(size_t i=0;renderingContinues(i,src.size(),4096);++i)sums[i%4]+=src[i];for(size_t i=0;renderingContinues(i,src.size(),4096);++i)src[i]=float(sums[i%4]/(w*h));}
        else if(kind==s("motion") || kind==s("radial")) {
            std::vector<float> output(src.size());const int samples=std::min(96,std::max(8,int(std::ceil(r*2))));const double angle=parameter(p,"angle")*std::numbers::pi/180,cx=parameter(p,"centerX",50)/100*(w-1),cy=parameter(p,"centerY",50)/100*(h-1);
            for(int y=0;renderingContinues(y,h);++y)for(int x=0;x<w;++x){std::array<double,4> sum{};for(int sample=0;sample<samples;++sample){const double t=double(sample)/(samples-1)-.5;double px,py;
                if(kind==s("motion")){px=x+std::cos(angle)*r*t;py=y+std::sin(angle)*r*t;}
                else if(p.value(s("method"))==s("zoom")){px=cx+(x-cx)*(1+r/100*t);py=cy+(y-cy)*(1+r/100*t);}
                else {const double a=r*std::numbers::pi/180*t;px=cx+(x-cx)*std::cos(a)-(y-cy)*std::sin(a);py=cy+(x-cx)*std::sin(a)+(y-cy)*std::cos(a);}
                px=std::clamp(px,0.,double(w-1));py=std::clamp(py,0.,double(h-1));const int xx=int(px),yy=int(py);const double fx=px-xx,fy=py-yy;
                for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx){const double weight=(dx?fx:1-fx)*(dy?fy:1-fy)/samples;const size_t at=(size_t(std::min(h-1,yy+dy))*w+std::min(w-1,xx+dx))*4;for(int c=0;c<4;++c)sum[c]+=src[at+c]*weight;}
            }const size_t at=(size_t(y)*w+x)*4;for(int c=0;c<4;++c)output[at+c]=float(sum[c]);}src=std::move(output);
        }else throw std::runtime_error("Unknown filter");
        result=QImage(w,h,QImage::Format_RGBA8888);for(int y=0;renderingContinues(y,h);++y)for(int x=0;x<w;++x){const size_t at=(size_t(y)*w+x)*4;auto *out=result.scanLine(y)+x*4;const double a=src[at+3]/255;for(int c=0;c<3;++c)out[c]=uchar(byte(a?src[at+c]/a:0));out[3]=uchar(byte(src[at+3]));}
    }
    const double strength=parameter(filter,"strength",1);
    if(strength<1)for(int y=0;renderingContinues(y,result.height());++y)for(int x=0;x<result.width();++x){const auto *before=data.constScanLine(y)+x*4;auto *after=result.scanLine(y)+x*4;const double a=before[3]*(1-strength),b=after[3]*strength,total=a+b;for(int c=0;c<3;++c)after[c]=uchar(byte(total?(before[c]*a+after[c]*b)/total:0));after[3]=uchar(byte(total));}
    return result;
}
static QImage clampedRegion(const TiledImage &source,QRect rectangle) {
    QImage output(rectangle.size(),QImage::Format_RGBA8888);
    const int first=std::clamp(rectangle.left(),0,source.width()-1),last=std::clamp(rectangle.right(),0,source.width()-1);
    int previousY=-1; QImage row;
    for(int y=0;renderingContinues(y,rectangle.height());++y){const int sy=std::clamp(rectangle.y()+y,0,source.height()-1);if(sy!=previousY){row=source.region(QRect(first,sy,last-first+1,1));previousY=sy;}
        auto *dest=output.scanLine(y);for(int x=0;x<rectangle.width();++x){const int sx=std::clamp(rectangle.x()+x,first,last)-first;memcpy(dest+x*4,row.constBits()+sx*4,4);}}
    return output;
}
static QImage filteredRegionImpl(const TiledImage &source,QRect rectangle,const QJsonArray &filters,bool transparent,int tileSize,FilterRenderCache *cache=nullptr,int factor=1,BeautyRenderCache *beauty=nullptr) {
    if(filterWorkspaceReservation(filters,tileSize)+qint64(rectangle.width())*rectangle.height()*4>512LL*1024*1024)throw std::runtime_error("Filter workspace exceeds budget");
    std::vector<QJsonObject> stack;for(const auto &value:filters){const auto filter=value.toObject();if(filter.value(s("enabled")).toBool(true)&&parameter(filter,"strength",1)>0)stack.push_back(filter);}
    FilterRenderCache localCache;auto &means=cache?cache->means:localCache.means;
    BeautyRenderCache localBeauty;if(!beauty)beauty=&localBeauty;
    std::function<QImage(int,QRect)> evaluate;
    evaluate=[&](int count,QRect bounds)->QImage {checkRenderCancellation();
        if(!count)return transparent?canvasRgba(source.region(bounds)):clampedRegion(source,bounds);
        const auto &filter=stack[size_t(count-1)];const auto kind=filter.value(s("kind")).toString();const auto params=filter.value(s("values")).toObject();
        const double strength=parameter(filter,"strength",1);
        if(kind==s("average")) {
            if(!means.contains(count)){
            std::array<double,4> sum{};
            for(int ty=0;ty<source.height();ty+=512)for(int tx=0;tx<source.width();tx+=512){const auto part=evaluate(count-1,QRect(tx,ty,std::min(512,source.width()-tx),std::min(512,source.height()-ty)));
                for(int y=0;renderingContinues(y,part.height());++y)for(int x=0;x<part.width();++x){const auto *p=part.constScanLine(y)+x*4;for(int c=0;c<3;++c)sum[c]+=float(p[c]*p[3]/255.);sum[3]+=p[3];}}
            const double pixels=double(source.width())*source.height(),alpha=sum[3]/pixels;QColor color=QColor::fromRgb(byte(alpha?sum[0]/pixels/(alpha/255):0),byte(alpha?sum[1]/pixels/(alpha/255):0),byte(alpha?sum[2]/pixels/(alpha/255):0),byte(alpha));
            means.insert(count,color);}
            QImage output(bounds.size(),QImage::Format_RGBA8888);output.fill(means.value(count));
            if(strength<1){const auto before=evaluate(count-1,bounds);for(int y=0;renderingContinues(y,output.height());++y)for(int x=0;x<output.width();++x){auto *p=output.scanLine(y)+x*4;const auto *q=before.constScanLine(y)+x*4;const double a=q[3]*(1-strength),b=p[3]*strength,total=a+b;for(int c=0;c<3;++c)p[c]=uchar(byte(total?(q[c]*a+p[c]*b)/total:0));p[3]=uchar(byte(total));}}
            return output;
        }
        if(kind==s("radial")) {
            QHash<quint64,QImage> cache;auto sample=[&](int x,int y){if(!transparent){x=std::clamp(x,0,source.width()-1);y=std::clamp(y,0,source.height()-1);}const int tx=int(std::floor(double(x)/512)),ty=int(std::floor(double(y)/512));const auto key=(quint64(quint32(ty))<<32)|quint32(tx);if(!cache.contains(key)){if(cache.size()>=32)cache.clear();cache[key]=evaluate(count-1,QRect(tx*512,ty*512,transparent?512:std::min(512,source.width()-tx*512),transparent?512:std::min(512,source.height()-ty*512)));}return cache[key].pixelColor(x-tx*512,y-ty*512);};
            const double radius=parameter(params,"radius",5),cx=parameter(params,"centerX",50)/100*(source.width()-1),cy=parameter(params,"centerY",50)/100*(source.height()-1);const int samples=std::min(96,std::max(8,int(std::ceil(radius*2))));QImage output(bounds.size(),QImage::Format_RGBA8888);
            for(int y=0;renderingContinues(y,bounds.height());++y)for(int x=0;x<bounds.width();++x){std::array<double,4> sum{};const int gx=x+bounds.x(),gy=y+bounds.y();
                for(int n=0;n<samples;++n){const double t=double(n)/(samples-1)-.5;double px,py;if(params.value(s("method"))==s("zoom")){px=cx+(gx-cx)*(1+radius/100*t);py=cy+(gy-cy)*(1+radius/100*t);}else{const double a=radius*std::numbers::pi/180*t;px=cx+(gx-cx)*std::cos(a)-(gy-cy)*std::sin(a);py=cy+(gx-cx)*std::sin(a)+(gy-cy)*std::cos(a);}if(!transparent){px=std::clamp(px,0.,double(source.width()-1));py=std::clamp(py,0.,double(source.height()-1));}const int xx=int(std::floor(px)),yy=int(std::floor(py));const double fx=px-xx,fy=py-yy;
                    for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx){const auto color=sample(xx+dx,yy+dy);const double weight=(dx?fx:1-fx)*(dy?fy:1-fy)/samples;sum[0]+=(transparent?color.red()*color.alpha()/255.:float(color.red()*color.alpha()/255.))*weight;sum[1]+=(transparent?color.green()*color.alpha()/255.:float(color.green()*color.alpha()/255.))*weight;sum[2]+=(transparent?color.blue()*color.alpha()/255.:float(color.blue()*color.alpha()/255.))*weight;sum[3]+=color.alpha()*weight;}}
                const auto before=sample(gx,gy);const double a=before.alpha()*(1-strength),b=sum[3]*strength,total=a+b;auto *p=output.scanLine(y)+x*4;for(int c=0;c<3;++c){const double old=c==0?before.red():c==1?before.green():before.blue();p[c]=uchar(byte(total?(old*a+sum[c]*255*strength)/total:0));}p[3]=uchar(byte(total));}
            return output;
        }
        const int halo=filterHalo(filter);
        auto expanded=bounds.adjusted(-halo,-halo,halo,halo);if(!transparent)expanded=expanded.intersected(QRect({},source.size()));
        const auto input=evaluate(count-1,expanded);
        auto result=filterImage(input,filter,expanded.topLeft(),factor,beauty).copy(bounds.x()-expanded.x(),bounds.y()-expanded.y(),bounds.width(),bounds.height());return transparent?canvasRgba(result):result;
    };
    if(stack.empty())return source.region(rectangle);
    QImage output(rectangle.size(),QImage::Format_RGBA8888);
    for(int y=0;renderingContinues(y,rectangle.height());y+=tileSize)for(int x=0;x<rectangle.width();x+=tileSize){const auto bounds=QRect(rectangle.x()+x,rectangle.y()+y,std::min(tileSize,rectangle.width()-x),std::min(tileSize,rectangle.height()-y));const auto part=evaluate(int(stack.size()),bounds);for(int row=0;row<part.height();++row)memcpy(output.scanLine(y+row)+x*4,part.constScanLine(row),size_t(part.width())*4);}
    return output;
}
QImage filteredRegion(const TiledImage &source,QRect rectangle,const QJsonArray &filters){return filteredRegionImpl(source,rectangle,filters,false,512);}
QImage filteredRenderRegion(const TiledImage &source,QRect rectangle,const QJsonArray &filters,FilterRenderCache *cache,int factor,BeautyRenderCache *beauty){return filteredRegionImpl(source,rectangle,filters,true,256,cache,factor,beauty);}

}
