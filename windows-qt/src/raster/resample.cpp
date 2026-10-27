#include "resample.h"
#include <array>
#include <cmath>
#include <map>
#include <stdexcept>

namespace compositor {
namespace {
using Pixel=std::array<int,4>;
// Pyramid bytes are private premultiplied channels, never document assets.
struct Level {TiledImage bytes;bool premultiplied=false;};
void check(const std::function<bool()> &cancelled){if(cancelled&&cancelled())throw std::runtime_error("Image resampling cancelled");}
class Sampler {
    const Level &level_;
    struct Entry{QImage image;quint64 used;};std::map<int,Entry> cache_;
    int lastKey_=-1;Entry *last_=nullptr;quint64 clock_=0;
public:
    explicit Sampler(const Level &level):level_(level){}
    Pixel pixel(int x,int y){
        x=std::clamp(x,0,level_.bytes.width()-1);y=std::clamp(y,0,level_.bytes.height()-1);const int tx=x/512,ty=y/512,key=ty*((level_.bytes.width()+511)/512)+tx;
        if(key!=lastKey_){auto it=cache_.find(key);if(it==cache_.end()){if(cache_.size()>=16){auto oldest=cache_.begin();for(auto p=cache_.begin();p!=cache_.end();++p)if(p->second.used<oldest->second.used)oldest=p;cache_.erase(oldest);}auto image=level_.bytes.region(QRect(tx*512,ty*512,512,512).intersected(QRect({},level_.bytes.size())));if(!level_.premultiplied)image=image.convertToFormat(QImage::Format_RGBA8888_Premultiplied);it=cache_.emplace(key,Entry{std::move(image),++clock_}).first;}it->second.used=++clock_;lastKey_=key;last_=&it->second;}
        const auto *p=last_->image.constScanLine(y%512)+(x%512)*4;return {p[0],p[1],p[2],p[3]};
    }
};
Level halve(const Level &source,const std::function<bool()> &cancelled){
    const auto size=source.bytes.size();const QSize target(std::max(1,size.width()/2),std::max(1,size.height()/2));Level result{TiledImage(target.width(),target.height(),source.bytes.pool()),true};Sampler samples(source);
    const bool oddX=size.width()>1&&(size.width()&1),oddY=size.height()>1&&(size.height()&1);const int nx=size.width()==1?1:oddX?3:2,ny=size.height()==1?1:oddY?3:2;const int denominator=(oddX?4:nx)*(oddY?4:ny);
    for(int y=0;y<target.height();y+=512)for(int x=0;x<target.width();x+=512){check(cancelled);const auto part=QRect(x,y,512,512).intersected(QRect({},target));QImage tile(part.size(),QImage::Format_RGBA8888);for(int yy=0;yy<part.height();++yy){auto *row=tile.scanLine(yy);for(int xx=0;xx<part.width();++xx){Pixel sum{};for(int dy=0;dy<ny;++dy)for(int dx=0;dx<nx;++dx){const auto p=samples.pixel((x+xx)*2+dx,(y+yy)*2+dy);const int weight=(oddX&&dx==1?2:1)*(oddY&&dy==1?2:1);for(int c=0;c<4;++c)sum[size_t(c)]+=p[size_t(c)]*weight;}for(int c=0;c<4;++c)row[xx*4+c]=uchar(sum[size_t(c)]/denominator);}}result.bytes.replaceRegion(part.topLeft(),tile);}return result;
}
double mitchell(double value){const double x=std::abs(value);return x<1?((7*x-12)*x*x+16./3)/6:x<2?(((-7./3*x+12)*x-20)*x+32./3)/6:0;}
struct Coordinate{int base=0,phase=0;double fraction=0;std::array<double,4> cubic{};};
std::vector<Coordinate> coordinates(int source,int target){std::vector<Coordinate> result(static_cast<size_t>(target));const float inverse=1.f/(float(target)/float(source));for(int x=0;x<target;++x){auto &c=result[size_t(x)];const float position=(float(x)+.5f)*inverse-.5f;c.base=int(std::floor(position));c.fraction=double(position)-c.base;c.phase=std::clamp(int(c.fraction*16),0,15);for(int i=0;i<4;++i)c.cubic[size_t(i)]=mitchell(c.fraction-(i-1));}return result;}
std::array<double,4> linear(Sampler &source,const Coordinate &x,const Coordinate &y,bool quantized){std::array<double,4> result{};for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx){const auto p=source.pixel(x.base+dx,y.base+dy);const double weight=quantized?double((dx?x.phase:16-x.phase)*(dy?y.phase:16-y.phase))/256:(dx?x.fraction:1-x.fraction)*(dy?y.fraction:1-y.fraction);for(int c=0;c<4;++c)result[size_t(c)]+=p[size_t(c)]*weight;}return result;}
}
TiledImage resample(const TiledImage &source,QSize target,const QString &method,const std::function<bool()> &cancelled){
    check(cancelled);if(source.isNull()||target.width()<1||target.height()<1||target.width()>16384||target.height()>16384)throw std::runtime_error("Image resampling dimensions are invalid");const bool nearest=method==QStringLiteral("nearest"),bilinear=method==QStringLiteral("bilinear"),bicubic=method==QStringLiteral("bicubic");if(!nearest&&!bilinear&&!bicubic)throw std::runtime_error("Unknown image resampling method");if(target==source.size())return source;
    const bool cubic=bicubic&&target.width()>source.width()&&target.height()>source.height();double level=0;if(bicubic&&!cubic)level=std::max(0.,std::log2(std::sqrt(double(source.width())/target.width()*double(source.height())/target.height()))-.5);const int requested=int(std::floor(level));const double blend=level-std::floor(level);std::vector<Level> pyramid;pyramid.push_back({source,false});
    while(bicubic&&!cubic&&int(pyramid.size())<=requested+(blend>0?1:0)&&pyramid.back().bytes.size()!=QSize(1,1)){check(cancelled);pyramid.push_back(halve(pyramid.back(),cancelled));}
    // Low/nearest methods do not need generated mip levels.
    const int upper=bicubic&&!cubic?std::min(requested,int(pyramid.size())-1):0,lower=bicubic&&!cubic?std::min(upper+1,int(pyramid.size())-1):upper;Sampler a(pyramid[size_t(upper)]),b(pyramid[size_t(lower)]);const auto ax=coordinates(pyramid[size_t(upper)].bytes.width(),target.width()),ay=coordinates(pyramid[size_t(upper)].bytes.height(),target.height()),bx=coordinates(pyramid[size_t(lower)].bytes.width(),target.width()),by=coordinates(pyramid[size_t(lower)].bytes.height(),target.height());TiledImage output(target.width(),target.height(),source.pool());
    for(int y=0;y<target.height();y+=512)for(int x=0;x<target.width();x+=512){check(cancelled);const auto part=QRect(x,y,512,512).intersected(QRect({},target));QImage tile(part.size(),QImage::Format_RGBA8888_Premultiplied);for(int yy=0;yy<part.height();++yy){check(cancelled);auto *row=tile.scanLine(yy);for(int xx=0;xx<part.width();++xx){const int gx=x+xx,gy=y+yy;std::array<double,4> value{};
        if(nearest){const int sx=int(((qint64(gx)*2+1)*source.width()-1)/(qint64(target.width())*2)),sy=int(((qint64(gy)*2+1)*source.height()-1)/(qint64(target.height())*2));const auto p=a.pixel(sx,sy);for(int c=0;c<4;++c)value[size_t(c)]=p[size_t(c)];}
        else if(cubic){const auto &cx=ax[size_t(gx)],&cy=ay[size_t(gy)];for(int dy=0;dy<4;++dy)for(int dx=0;dx<4;++dx){const auto p=a.pixel(cx.base+dx-1,cy.base+dy-1);const double weight=cx.cubic[size_t(dx)]*cy.cubic[size_t(dy)];for(int c=0;c<4;++c)value[size_t(c)]+=p[size_t(c)]*weight;}}
        else{value=linear(a,ax[size_t(gx)],ay[size_t(gy)],bilinear);if(bicubic&&lower!=upper&&blend>0){const auto next=linear(b,bx[size_t(gx)],by[size_t(gy)],false);for(int c=0;c<4;++c)value[size_t(c)]=value[size_t(c)]*(1-blend)+next[size_t(c)]*blend;}}
        const auto byte=[&](double v){return std::clamp(bilinear?int(std::floor(v)):qRound(v),0,255);};const int alpha=byte(value[3]);for(int c=0;c<3;++c)row[xx*4+c]=uchar(std::min(alpha,byte(value[size_t(c)])));row[xx*4+3]=uchar(alpha);
    }}output.replaceRegion(part.topLeft(),tile);}return output;
}
}
