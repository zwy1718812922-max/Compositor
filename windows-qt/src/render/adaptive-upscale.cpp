#include "adaptive-upscale.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace compositor {
namespace {
// Learn four subpixel luminance residuals from downsampled patches of this image.
// Classify edges by orientation to keep horizontal and vertical detail separate.
using Patch=std::array<double,8>;
using Model=std::array<std::array<double,12>,8>;
int luminance(const uchar *p){return (54*p[0]+183*p[1]+19*p[2]+128)>>8;}
int describe(const QImage &image,int x,int y,Patch &features){
    auto center=image.constScanLine(y)+4*x;
    if(center[3]<245)return -1;
    int n=0,luma=luminance(center);
    for(int dy=-1;dy<=1;++dy){
        const auto *p=image.constScanLine(y+dy)+4*(x-1);
        for(int dx=-1;dx<=1;++dx,p+=4){
            if(!dx&&!dy)continue;
            if(p[3]<245)return -1;
            features[n++]=luminance(p)-luma;
        }
    }
    auto gx=features[4]-features[3],gy=features[6]-features[1];
    if(std::abs(gx)+std::abs(gy)<10)return 0;
    if(std::abs(gx)>2*std::abs(gy))return 1;
    if(std::abs(gy)>2*std::abs(gx))return 2;
    return gx*gy>0?3:4;
}
void solve(Model &m){
    for(int i=0;i<8;++i)m[i][i]+=256.;
    for(int i=0;i<8;++i){
        const double pivot=m[i][i];
        for(int k=i;k<12;++k)m[i][k]/=pivot;
        for(int j=0;j<8;++j)if(i!=j){
            const double factor=m[j][i];
            for(int k=i;k<12;++k)m[j][k]-=factor*m[i][k];
        }
    }
}
}
QImage adaptiveUpscale(const QImage &source,int strength,const std::function<bool()> &stop){
    if(source.isNull()||source.width()>8192||source.height()>8192||
       qint64(source.width())*source.height()>8000000)throw std::runtime_error("2x output exceeds 32 MP");
    const auto src=source.convertToFormat(QImage::Format_RGBA8888);
    const auto resize=[](const QImage &image,QSize size){
        auto value=image.scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGBA8888);
        if(value.isNull())throw std::runtime_error("Cannot allocate upscaling buffer");
        return value;
    };
    if(src.isNull())throw std::runtime_error("Cannot read upscaling source");
    if(strength<=0||std::min(src.width(),src.height())<6)return resize(src,src.size()*2);
    std::array<Model,5> models{};
    Patch patch{};
    {
        const QSize small(src.width()/2,src.height()/2);
        const auto low=resize(small*2==src.size()?src:src.copy(QRect({},small*2)),small);
        const auto baseline=resize(low,small*2);
        const int stride=std::max(1,int(std::sqrt(small.width()*small.height()/100000.)));
        for(int y=1;y+1<low.height();y+=stride){
            if(stop&&stop())return {};
            for(int x=1;x+1<low.width();x+=stride){
                int id=describe(low,x,y,patch);if(id<0)continue;
                auto &m=models[id];
                for(int i=0;i<8;++i)for(int j=0;j<8;++j)m[i][j]+=patch[i]*patch[j];
                for(int k=0;k<4;++k){
                    const auto offset=(2*x+k%2)*4;
                    int diff=luminance(src.constScanLine(2*y+k/2)+offset)-luminance(baseline.constScanLine(2*y+k/2)+offset);
                    for(int i=0;i<8;++i)m[i][8+k]+=patch[i]*diff;
                }
            }
        }
    }
    for(auto &m:models)solve(m);
    auto out=resize(src,src.size()*2);
    for(int y=1;y+1<src.height();++y){
        if(stop&&stop())return {};
        auto *top=out.scanLine(2*y),*bottom=out.scanLine(2*y+1);
        for(int x=1;x+1<src.width();++x){
            int id=describe(src,x,y,patch);if(id<0)continue;
            const auto &m=models[id];
            for(int k=0;k<4;++k){
                double delta=0;
                for(int i=0;i<8;++i)delta+=patch[i]*m[i][8+k];
                auto *p=(k<2?top:bottom)+(2*x+k%2)*4;
                const int d=qRound(std::clamp(delta,-32.,32.)*std::clamp(strength,0,100)/100.);
                for(int c=0;c<3;++c)p[c]=uchar(std::clamp(int(p[c])+d,0,255));
            }
        }
    }
    return out;
}
}
