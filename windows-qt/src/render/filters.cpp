#include "tone-curve.h"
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
QImage adjustImage(const QImage &input, const QString &kind, const QJsonObject &p,const std::function<bool()> &cancelled) {
    const RenderCancellationScope cancellation(cancelled);checkRenderCancellation();
    auto image = input.convertToFormat(QImage::Format_RGBA8888); image.detach();
    const QColor start(p.value(s("color")).toString(s("#ec8d32"))), end(p.value(s("color2")).toString(s("#ffffff")));
    const bool hasMidColor=p.contains(s("midColor"))&&QColor(p.value(s("midColor")).toString()).isValid();
    const QColor midColor=hasMidColor?QColor(p.value(s("midColor")).toString()):QColor();
    const bool gradReverse=p.value(s("reverse")).toBool(false);
    const auto points = p.value(s("points")).toObject();
    std::array<std::array<double,256>,3> curveMap{};
    const bool hasCurvePoints = !points.isEmpty();
    if(kind==s("curves")&&hasCurvePoints){const bool smooth=p.value(s("interpolation"))==s("smooth");ToneCurve master(points.value(s("rgb")).toArray(),smooth);const std::array<QString,3> names{s("red"),s("green"),s("blue")};for(int c=0;c<3;++c){ToneCurve channel(points.value(names[c]).toArray(),smooth);for(int i=0;i<256;++i){const double value=master(i),low=std::floor(value),high=std::min(255.,low+1),fraction=value-low;curveMap[c][i]=channel(low)*(1-fraction)+channel(high)*fraction;}}}
    const double contrast=parameter(p,"contrast"),brightness=parameter(p,"brightness");
    const double black=parameter(p,"black"),white=parameter(p,"white",255),gamma=std::max(1e-4,parameter(p,"gamma",1));
    const double amount=parameter(p,"amount"),exposure=parameter(p,"exposure"),offset=parameter(p,"offset");
    const double saturation=parameter(p,"saturation"),vibrance=parameter(p,"vibrance");
    const double hueAngle=parameter(p,"hue")*std::numbers::pi/180,hueCo=std::cos(hueAngle),hueSi=std::sin(hueAngle),hueSat=1+saturation/100,hueLight=parameter(p,"lightness")/100;
    const double redParam=parameter(p,"red"),greenParam=parameter(p,"green"),blueParam=parameter(p,"blue");
    const double bwRed=parameter(p,"red",21.26),bwGreen=parameter(p,"green",71.52),bwBlue=parameter(p,"blue",7.22);
    const double density=parameter(p,"density",25),mixRed=parameter(p,"red",100),mixGreen=parameter(p,"green",100),mixBlue=parameter(p,"blue",100);
    const double posterizeLevels=std::max(1.,parameter(p,"levels",4)-1),thresholdLevel=parameter(p,"level",128);
    const QString selectiveRange=p.value(s("range")).toString();
    const double selCyan=parameter(p,"cyan"),selMagenta=parameter(p,"magenta"),selYellow=parameter(p,"yellow"),selBlack=parameter(p,"black");
    int lutSize=0;std::vector<double> lutData;std::array<double,3> lutLow{},lutHigh{};bool hasLut=false;
    if(kind==s("lookup")||kind==s("lut")){
        const auto lut=p.value(s("lut")).toObject();
        if(!lut.isEmpty()){
            hasLut=true;lutSize=lut.value(s("size")).toInt();const auto data=lut.value(s("data")).toArray(),low=lut.value(s("min")).toArray(),high=lut.value(s("max")).toArray();
            if(lutSize<2||lutSize>65||data.size()!=lutSize*lutSize*lutSize*3||low.size()!=3||high.size()!=3)throw std::runtime_error("Invalid LUT");
            lutData.resize(size_t(data.size()));for(qsizetype i=0;i<data.size();++i)lutData[size_t(i)]=data[i].toDouble();
            for(int c=0;c<3;++c){lutLow[c]=low[c].toDouble();lutHigh[c]=high[c].toDouble();}
        }
    }
    const double lutAmount=parameter(p,"amount",hasLut?100:50)/100;
    double wbRGain=1.,wbGGain=1.,wbBGain=1.;
    if(kind==s("whiteBalance")){
        const double temp=std::clamp(parameter(p,"temperature",0),-100.,100.)/100.;
        const double tnt=std::clamp(parameter(p,"tint",0),-100.,100.)/100.;
        wbRGain=std::max(0.2,1.+temp*0.28+tnt*0.08);
        wbGGain=std::max(0.2,1.-tnt*0.22);
        wbBGain=std::max(0.2,1.-temp*0.28+tnt*0.08);
        const double norm=1./(0.2126*wbRGain+0.7152*wbGGain+0.0722*wbBGain);
        wbRGain*=norm;wbGGain*=norm;wbBGain*=norm;
    }
    std::array<std::array<double,3>,3> cgTint{};
    std::array<double,3> cgLum{};
    double cgBlend=0.5,cgBalance=0.;
    bool cgActive=false;
    if(kind==s("colorGrading")){
        cgBlend=std::clamp(parameter(p,"blending",50),0.,100.)/100.;
        cgBalance=std::clamp(parameter(p,"balance",0),-100.,100.)/100.;
        static const std::array<const char *,3> zoneKeys{"shadows","midtones","highlights"};
        const auto wheelsObj=p.value(s("wheels")).toObject();
        for(size_t i=0;i<3;++i){
            const auto arr=wheelsObj.value(s(zoneKeys[i])).toArray();
            if(arr.size()==3){
                const double h=std::fmod(std::clamp(arr[0].toDouble(),0.,360.),360.);
                const double sat=std::clamp(arr[1].toDouble(),0.,100.)/100.;
                const double lumShift=std::clamp(arr[2].toDouble(),-100.,100.)/100.;
                if(sat>1e-6||std::abs(lumShift)>1e-6)cgActive=true;
                const QColor c=QColor::fromHsvF(float(h/360.),1.f,1.f);
                const double cr=c.red()/255.,cg=c.green()/255.,cb=c.blue()/255.;
                const double cl=0.2126*cr+0.7152*cg+0.0722*cb;
                const double scale=sat*0.50*255.;
                cgTint[i]={(cr-cl)*scale,(cg-cl)*scale,(cb-cl)*scale};
                cgLum[i]=lumShift*55.;
            }
        }
    }
    std::array<std::array<double,3>,8> hslBands{};
    bool hslMixerActive=false;
    if(kind==s("hslMixer")){
        static const std::array<const char *,8> bandKeys{"red","orange","yellow","green","cyan","blue","purple","magenta"};
        const auto bandsObj=p.value(s("bands")).toObject();
        for(size_t i=0;i<8;++i){
            const auto arr=bandsObj.value(s(bandKeys[i])).toArray();
            if(arr.size()==3){
                hslBands[i]={std::clamp(arr[0].toDouble(),-180.,180.),std::clamp(arr[1].toDouble(),-100.,100.),std::clamp(arr[2].toDouble(),-100.,100.)};
                if(std::abs(hslBands[i][0])>1e-6||std::abs(hslBands[i][1])>1e-6||std::abs(hslBands[i][2])>1e-6)hslMixerActive=true;
            }
        }
    }

    for (int y=0;renderingContinues(y,image.height());++y) {for (int x=0;x<image.width();++x) {
        auto *pixel = image.scanLine(y)+x*4; const double r=pixel[0],g=pixel[1],b=pixel[2],l=r*.2126+g*.7152+b*.0722; std::array<double,3> rgb{r,g,b};
        auto map = [&](auto function) { for (auto &value : rgb) value = function(value); };
        if (kind == s("brightness")) map([&](double v) { return (v-127.5)*(100+contrast)/100+127.5+brightness; });
        else if (kind == s("levels")) map([&](double v) { return std::pow(std::clamp((v-black)/std::max(1.,white-black),0.,1.),1/gamma)*255; });
        else if (kind == s("curves")) {
            if (hasCurvePoints) {
                for(int c=0;c<3;++c)rgb[c]=curveMap[c][int(rgb[c])];
            } else map([&](double v) { const double value = v/255; return 255*(value+amount/100*(3*value*value-2*value*value*value-value)); });
        }
        else if (kind == s("exposure")) map([&](double v) { return std::pow(std::max(0.,v/255*std::pow(2.,exposure)+offset),1/gamma)*255; });
        else if (kind == s("vibrance")) { const double chroma = (*std::max_element(rgb.begin(),rgb.end())-*std::min_element(rgb.begin(),rgb.end()))/255, vibAmount = 1+saturation/100+vibrance/100*(1-chroma); map([&](double v) { return l+(v-l)*vibAmount; }); }
        else if (kind == s("hue")) {
            rgb={(.213+.787*hueCo-.213*hueSi)*r+(.715-.715*hueCo-.715*hueSi)*g+(.072-.072*hueCo+.928*hueSi)*b,(.213-.213*hueCo+.143*hueSi)*r+(.715+.285*hueCo+.140*hueSi)*g+(.072-.072*hueCo-.283*hueSi)*b,(.213-.213*hueCo-.787*hueSi)*r+(.715-.715*hueCo+.715*hueSi)*g+(.072+.928*hueCo+.072*hueSi)*b};
            map([&](double v) { return (l+(v-l)*hueSat)*(1-std::abs(hueLight))+(hueLight>0?255*hueLight:0); });
        }
        else if (kind == s("whiteBalance")) {
            rgb={r*wbRGain,g*wbGGain,b*wbBGain};
        }
        else if (kind == s("colorGrading")) {
            if(cgActive){
                const double ln=l/255.;
                const double mid=std::clamp(0.5-cgBalance*0.25,0.15,0.85);
                const double bw=0.20+cgBlend*0.35;
                auto sstep=[](double e0,double e1,double x){
                    if(std::abs(e1-e0)<1e-9)return x>=e1?1.:0.;
                    const double t=std::clamp((x-e0)/(e1-e0),0.,1.);
                    return t*t*(3.-2.*t);
                };
                const double wSh=1.-sstep(mid-bw,mid+bw,ln);
                const double wHi=sstep(mid-bw,mid+bw,ln);
                const double wMid=std::max(0.,1.-std::abs(ln-mid)/std::max(0.15,bw+0.15));
                const double roll=std::clamp(ln*8.,0.,1.)*std::clamp((1.-ln)*8.,0.,1.);
                const std::array<double,3> w{wSh*(0.25+0.75*roll),wMid*roll,wHi*(0.25+0.75*roll)};
                for(int c=0;c<3;++c){
                    double delta=0.;
                    for(int z=0;z<3;++z)delta+=w[size_t(z)]*(cgTint[size_t(z)][size_t(c)]+cgLum[size_t(z)]);
                    rgb[size_t(c)]+=delta;
                }
            }
        }
        else if (kind == s("hslMixer")) {
            if(hslMixerActive){
                const double rn=r/255.,gn=g/255.,bn=b/255.;
                const double cmax=std::max({rn,gn,bn}),cmin=std::min({rn,gn,bn}),delta=cmax-cmin;
                const double lum=0.5*(cmax+cmin);
                const double sat=delta>1e-6?delta/(1.-std::abs(2.*lum-1.)):0.;
                if(sat>1e-4){
                    double hue=0.;
                    if(cmax==rn)hue=60.*std::fmod((gn-bn)/delta+6.,6.);
                    else if(cmax==gn)hue=60.*((bn-rn)/delta+2.);
                    else hue=60.*((rn-gn)/delta+4.);
                    static constexpr std::array<double,8> centers{0.,30.,60.,120.,180.,240.,275.,315.};
                    int i0=7,i1=0;
                    double t=0.;
                    for(int k=0;k<8;++k){
                        const double a=centers[size_t(k)];
                        const double bDeg=k<7?centers[size_t(k+1)]:360.;
                        if(hue>=a&&hue<=bDeg){i0=k;i1=(k+1)%8;t=(hue-a)/(bDeg-a);break;}
                    }
                    const double sw=std::min(1.,sat/0.12);
                    const double dH=((1.-t)*hslBands[size_t(i0)][0]+t*hslBands[size_t(i1)][0])*sw;
                    const double dS=((1.-t)*hslBands[size_t(i0)][1]+t*hslBands[size_t(i1)][1])*sw;
                    const double dL=((1.-t)*hslBands[size_t(i0)][2]+t*hslBands[size_t(i1)][2])*sw;
                    double nH=std::fmod(hue+dH+720.,360.);
                    double nS=std::clamp(sat+(dS/100.)*(dS>0.?(1.-sat):sat),0.,1.);
                    double nL=std::clamp(lum+(dL/200.)*(1.-std::abs(2.*lum-1.))*1.4,0.,1.);
                    const double C=(1.-std::abs(2.*nL-1.))*nS;
                    const double X=C*(1.-std::abs(std::fmod(nH/60.,2.)-1.));
                    const double m=nL-C*0.5;
                    double or1=0.,og1=0.,ob1=0.;
                    if(nH<60.){or1=C;og1=X;}
                    else if(nH<120.){or1=X;og1=C;}
                    else if(nH<180.){og1=C;ob1=X;}
                    else if(nH<240.){og1=X;ob1=C;}
                    else if(nH<300.){or1=X;ob1=C;}
                    else{or1=C;ob1=X;}
                    rgb={(or1+m)*255.,(og1+m)*255.,(ob1+m)*255.};
                }
            }
        }
        else if (kind == s("balance")) rgb={r+redParam,g+greenParam,b+blueParam};
        else if (kind == s("bw")) rgb.fill((r*bwRed+g*bwGreen+b*bwBlue)/100);
        else if (kind == s("photo")) { const std::array<double,3> colors{double(start.red()),double(start.green()),double(start.blue())}; for(int c=0;c<3;++c) rgb[c]=rgb[c]*(1-density/100)+colors[c]*density/100; }
        else if (kind == s("mixer")) rgb={r*mixRed/100,g*mixGreen/100,b*mixBlue/100};
        else if (kind == s("lookup") || kind == s("lut")) {
            if (hasLut) {
                std::array<double,3> position{},fraction{},out{}; std::array<int,3> base{};
                for(int c=0;c<3;++c){ const double span=lutHigh[c]-lutLow[c]; position[c]=std::abs(span)>1e-12?std::clamp((rgb[c]/255-lutLow[c])/span*(lutSize-1),0.,double(lutSize-1)):0.;base[c]=int(position[c]);fraction[c]=position[c]-base[c]; }
                for(int z=0;z<2;++z)for(int yy=0;yy<2;++yy)for(int xx=0;xx<2;++xx){const double weight=(xx?fraction[0]:1-fraction[0])*(yy?fraction[1]:1-fraction[1])*(z?fraction[2]:1-fraction[2]);const int at=((std::min(lutSize-1,base[2]+z)*lutSize+std::min(lutSize-1,base[1]+yy))*lutSize+std::min(lutSize-1,base[0]+xx))*3;for(int c=0;c<3;++c)out[c]+=lutData[size_t(at+c)]*255*weight;}
                for(int c=0;c<3;++c)rgb[c]=rgb[c]*(1-lutAmount)+std::clamp(out[c],0.,255.)*lutAmount;
            } else if(kind==s("lookup")) {rgb={r+(255-r)*.10*lutAmount,g+(127-g)*.06*lutAmount,b*(1-.15*lutAmount)};}
        }
        else if (kind == s("invert")) map([](double v) { return 255-v; });
        else if (kind == s("posterize")) map([&](double v) { return std::round(v/255*posterizeLevels)*255/posterizeLevels; });
        else if (kind == s("threshold")) rgb.fill(l>=thresholdLevel?255:0);
        else if (kind == s("gradientMap")) {
            double t=l/255.;
            if(gradReverse)t=1.-t;
            const std::array<double,3> a{double(start.red()),double(start.green()),double(start.blue())},bcol{double(end.red()),double(end.green()),double(end.blue())};
            if(hasMidColor){
                const std::array<double,3> m{double(midColor.red()),double(midColor.green()),double(midColor.blue())};
                if(t<=0.5){const double u=t*2.;for(int c=0;c<3;++c)rgb[c]=a[c]+(m[c]-a[c])*u;}
                else{const double u=(t-0.5)*2.;for(int c=0;c<3;++c)rgb[c]=m[c]+(bcol[c]-m[c])*u;}
            }else for(int c=0;c<3;++c)rgb[c]=a[c]+(bcol[c]-a[c])*t;
        }
        else if (kind == s("selective")) {const double weight=selectiveRange==s("reds")?std::max(0.,(r-std::max(g,b))/255):selectiveRange==s("blacks")?1-l/255:selectiveRange==s("whites")?l/255:1-(*std::max_element(rgb.begin(),rgb.end())-*std::min_element(rgb.begin(),rgb.end()))/255;rgb={r-(selCyan+selBlack)*2.55*weight,g-(selMagenta+selBlack)*2.55*weight,b-(selYellow+selBlack)*2.55*weight};}
        else throw std::runtime_error("Unknown adjustment");
        for(int c=0;c<3;++c)pixel[c]=uchar(byte(rgb[c]));
    }} return image;
}

std::pair<double,double> whiteBalanceFromNeutralSample(QColor sample){
    if(!sample.isValid())return {0.,0.};
    const double r=sample.red(),g=sample.green(),b=sample.blue();
    const double lum=0.2126*r+0.7152*g+0.0722*b;
    if(lum<4.)return {0.,0.};
    const double dr=lum/std::max(1.,r);
    const double dg=lum/std::max(1.,g);
    const double db=lum/std::max(1.,b);
    const double tint=std::clamp(std::round((1.-dg)/0.22*100.),-100.,100.);
    const double temp=std::clamp(std::round((dr-db)/0.56*100.),-100.,100.);
    return {temp,tint};
}

AutoColorAnalysis analyzeAutoColor(const QImage &image,double clipFraction){
    AutoColorAnalysis out;
    if(image.isNull()||image.width()<=0||image.height()<=0)return out;
    const QImage rgba=image.format()==QImage::Format_RGBA8888?image:image.convertToFormat(QImage::Format_RGBA8888);
    std::array<qint64,256> histL{},histR{},histG{},histB{};
    qint64 count=0;
    double sumR=0.,sumG=0.,sumB=0.;
    for(int y=0;y<rgba.height();++y){
        const uchar *row=rgba.constScanLine(y);
        for(int x=0;x<rgba.width();++x){
            const uchar *p=row+x*4;
            if(p[3]<16)continue;
            const int r=p[0],g=p[1],b=p[2];
            const int l=std::clamp(qRound(0.2126*r+0.7152*g+0.0722*b),0,255);
            ++histL[size_t(l)];++histR[size_t(r)];++histG[size_t(g)];++histB[size_t(b)];
            sumR+=r;sumG+=g;sumB+=b;++count;
        }
    }
    if(count<=0)return out;
    const qint64 clip=std::max<qint64>(0,qint64(std::floor(count*std::clamp(clipFraction,0.,0.1))));
    auto findBounds=[&](const std::array<qint64,256> &h,int &lo,int &hi){
        qint64 acc=0;lo=0;
        for(int i=0;i<256;++i){acc+=h[size_t(i)];if(acc>clip){lo=i;break;}}
        acc=0;hi=255;
        for(int i=255;i>=0;--i){acc+=h[size_t(i)];if(acc>clip){hi=i;break;}}
        if(hi<=lo){lo=0;hi=255;}
    };
    findBounds(histL,out.black,out.white);
    findBounds(histR,out.rBlack,out.rWhite);
    findBounds(histG,out.gBlack,out.gWhite);
    findBounds(histB,out.bBlack,out.bWhite);
    const QColor avg(std::clamp(qRound(sumR/count),0,255),std::clamp(qRound(sumG/count),0,255),std::clamp(qRound(sumB/count),0,255));
    const auto [temp,tint]=whiteBalanceFromNeutralSample(avg);
    out.temperature=temp;out.tint=tint;
    return out;
}
int filterHalo(const QJsonObject &filter) {
    const auto kind=filter.value(s("kind")).toString(); const auto p=filter.value(s("values")).toObject(); const double r=parameter(p,"radius");
    if(kind==s("gaussian") || kind==s("usm") || kind==s("highpass"))return r?3*std::max(1,int(std::round(std::sqrt(4*r*r+1)/2-.5))):0;
    if(kind==s("median")){const double mr=parameter(p,"radius",1);return std::isfinite(mr)?int(std::ceil(std::clamp(mr,0.,100.))):1;}
    if(kind==s("box") || kind==s("surface") || kind==s("motion"))return int(std::ceil(r));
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
        } else for(int x=0;x<length;++x){const int at=start+x*step;std::array<double,4> weighted{};double total=0;for(int k=-radius;k<=radius;++k){const int next=start+std::clamp(x+k,0,length-1)*step;double distance=0;for(int c=0;c<3;++c)distance=std::max(distance,double(std::abs(double(src[at+c])-src[next+c])));if(distance>threshold)continue;const double weight=std::exp(-k*k/(2*std::max(1.,radius*radius/4.)));total+=weight;for(int c=0;c<4;++c)weighted[c]+=src[next+c]*weight;}for(int c=0;c<4;++c)out[at+c]=float(total>0?weighted[c]/total:src[at+c]);}
    }return out;
}
static double hashNoise(int x,int y,quint32 seed){
    auto h=[](quint32 v)->double{
        v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;v^=v>>16;
        return double(v&0xffffu)/32767.5-1.;
    };
    const quint32 base=quint32(x)*374761393u+quint32(y)*668265263u+seed*2246822519u;
    // Sum of 3 independent uniform hashes -> smooth approximate Gaussian film grain in [-1, 1].
    return (h(base)+h(base^0x9e3779b9u)+h(base^0x85ebca6bu))/3.;
}
static QImage applyVignette(const QImage &data,const QJsonObject &p,QPoint origin,QSize fullSize){
    const double amount=std::clamp(parameter(p,"amount",45),-100.,100.)/100.;
    if(std::abs(amount)<1e-6)return data;
    const double midpoint=std::clamp(parameter(p,"midpoint",50),0.,100.)/100.;
    const double feather=std::clamp(parameter(p,"feather",50),1.,100.)/100.;
    const double roundness=std::clamp(parameter(p,"roundness",50),0.,100.)/100.;
    const double fw=std::max(1.,double(fullSize.width()));
    const double fh=std::max(1.,double(fullSize.height()));
    const double cx=fw*0.5,cy=fh*0.5;
    const double maxDim=std::max(fw,fh)*0.5;
    const double rxBase=fw*0.5*(1.-roundness)+maxDim*roundness;
    const double ryBase=fh*0.5*(1.-roundness)+maxDim*roundness;
    const double inner=std::max(0.,midpoint-feather*0.65);
    const double outer=std::max(inner+0.02,midpoint+feather*0.65+0.25);
    QImage out=data.copy();
    for(int y=0;renderingContinues(y,out.height());++y){
        uchar *row=out.scanLine(y);
        const double dy=(double(origin.y()+y)+0.5-cy)/std::max(1.,ryBase);
        for(int x=0;x<out.width();++x){
            uchar *px=row+x*4;
            if(!px[3])continue;
            const double dx=(double(origin.x()+x)+0.5-cx)/std::max(1.,rxBase);
            const double dist=std::hypot(dx,dy);
            const double t=std::clamp((dist-inner)/(outer-inner),0.,1.);
            const double falloff=t*t*(3.-2.*t);
            const double w=falloff*std::abs(amount);
            if(amount>0.){
                const double scale=1.-w;
                for(int c=0;c<3;++c)px[c]=uchar(byte(px[c]*scale));
            }else{
                for(int c=0;c<3;++c)px[c]=uchar(byte(px[c]+(255.-px[c])*w));
            }
        }
    }
    return out;
}
QImage filterImage(const QImage &input,const QJsonObject &filter,QPoint origin,int factor,BeautyRenderCache *beauty) {
    checkRenderCancellation();
    if(!filter.value(s("enabled")).toBool(true) || parameter(filter,"strength",1)<=0)return input;
    if(qint64(input.width())*input.height()*64>512LL*1024*1024)throw std::runtime_error("Filter workspace exceeds budget");
    const auto kind=filter.value(s("kind")).toString();const auto p=filter.value(s("values")).toObject();const auto data=input.convertToFormat(QImage::Format_RGBA8888);QImage result;
    if(kind==s("curves") || kind==s("lut"))result=adjustImage(data,kind,p);
    else if(kind==s("beauty"))result=beautyImage(data,p,origin,factor,beauty);
    else if(kind==s("noise")){
        const double amount=std::clamp(parameter(p,"amount",15),0.,100.);
        const int grain=std::max(1,int(std::round(std::clamp(parameter(p,"size",1),1.,4.))));
        const bool mono=p.value(s("monochrome")).toBool(true);
        if(amount<=0.)return data;
        result=data.copy();
        const double amp=amount*1.45;
        for(int y=0;renderingContinues(y,data.height());++y){
            uchar *row=result.scanLine(y);
            const int gy=int(std::floor(double(origin.y()+y)/grain));
            for(int x=0;x<data.width();++x){
                uchar *px=row+x*4;
                if(!px[3])continue;
                const int gx=int(std::floor(double(origin.x()+x)/grain));
                if(mono){
                    const double delta=hashNoise(gx,gy,1u)*amp;
                    for(int c=0;c<3;++c)px[c]=uchar(byte(px[c]+delta));
                }else{
                    for(int c=0;c<3;++c)px[c]=uchar(byte(px[c]+hashNoise(gx,gy,quint32(c+1))*amp));
                }
            }
        }
    }else if(kind==s("vignette")){
        result=applyVignette(data,p,origin,data.size());
    }
    else if(kind==s("usm") || kind==s("highpass")) {
        const auto smooth=filterImage(data,{{s("kind"),s("gaussian")},{s("values"),QJsonObject{{s("radius"),parameter(p,"radius")}}}});result=data.copy();
        for(int y=0;renderingContinues(y,data.height());++y)for(int x=0;x<data.width();++x){const auto *before=data.constScanLine(y)+x*4,*blurred=smooth.constScanLine(y)+x*4;auto *out=result.scanLine(y)+x*4;for(int c=0;c<3;++c){const double difference=int(before[c])-int(blurred[c]);out[c]=uchar(byte(kind==s("highpass")?128+difference:std::abs(difference)>=parameter(p,"threshold",3)?before[c]+difference*parameter(p,"amount",100)/100:before[c]));}}
    } else if(kind==s("median")) {
        const double raw=parameter(p,"radius",1);const int r=std::isfinite(raw)?int(std::clamp(raw,0.,100.)):1;if(r<=0)return data;
        result=data.copy();std::vector<int> values;values.reserve(size_t(2*r+1)*(2*r+1));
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
        if(kind==s("vignette")) {
            const auto before=evaluate(count-1,bounds);
            auto output=applyVignette(before,params,bounds.topLeft(),source.size());
            if(strength<1){
                for(int y=0;renderingContinues(y,output.height());++y)for(int x=0;x<output.width();++x){
                    auto *p=output.scanLine(y)+x*4;const auto *q=before.constScanLine(y)+x*4;
                    const double a=q[3]*(1-strength),b=p[3]*strength,total=a+b;
                    for(int c=0;c<3;++c)p[c]=uchar(byte(total?(q[c]*a+p[c]*b)/total:0));
                    p[3]=uchar(byte(total));
                }
            }
            return transparent?canvasRgba(output):output;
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
