#include "quick-adjust.h"
#include "affine.h"
#include "layer-commands.h"
#include "render/canvas-blur.h"
#include "render/filters.h"
#include "raster/paint-result.h"
#include <QPainter>
#include <array>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <cstring>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
static void check(const std::function<bool()> &cancelled){if(cancelled&&cancelled())throw std::runtime_error("Image adjustment cancelled");}
QJsonObject quickAdjustmentDefaults(){return {{s("brightness"),100},{s("contrast"),100},{s("saturation"),100},{s("hue"),0},{s("grayscale"),0},{s("invert"),0},{s("blur"),0}};}
struct Parameters {
    double brightness,contrast,saturation,hue,grayscale,invert,blur;
    std::array<uchar,256> inputTable{},inversionTable{};
    explicit Parameters(const QJsonObject &settings){
        const auto defaults=quickAdjustmentDefaults();for(auto it=settings.begin();it!=settings.end();++it)if(!defaults.contains(it.key()))throw std::runtime_error("Unknown image adjustment parameter");
        const auto number=[&](const char *key,double low,double high){const auto value=settings.value(s(key)).isUndefined()?defaults.value(s(key)):settings.value(s(key));if(!value.isDouble()||!std::isfinite(value.toDouble())||value.toDouble()<low||value.toDouble()>high)throw std::runtime_error("Invalid image adjustment parameter");return value.toDouble();};
        brightness=number("brightness",0,200)/100;contrast=number("contrast",0,200)/100;saturation=number("saturation",0,200)/100;hue=number("hue",-180,180)*std::numbers::pi/180;grayscale=number("grayscale",0,100)/100;invert=number("invert",0,100)/100;blur=number("blur",0,30);
        const float gain=float(brightness),slope=float(contrast),offset=.5f-.5f*slope,low=float(invert),high=1.f-low;for(int value=0;value<256;++value){const auto bright=uchar(std::clamp(gain*value,0.f,255.f));inputTable[size_t(value)]=uchar(std::clamp(slope*bright+255*offset,0.f,255.f));inversionTable[size_t(value)]=uchar(std::clamp(255.*(double(low)+(value/255.)*double(high-low)),0.,255.));}
    }
    bool identity()const{return brightness==1&&contrast==1&&saturation==1&&hue==0&&grayscale==0&&invert==0&&blur==0;}
};
static QImage adjusted(const QImage &source,const Parameters &p,const std::function<bool()> &cancelled){
    check(cancelled);if(source.isNull())throw std::runtime_error("Image adjustment source is empty");if(p.identity())return source;
    const auto input=source.convertToFormat(QImage::Format_RGBA8888);QImage output(input.size(),QImage::Format_RGBA8888_Premultiplied);if(output.isNull())throw std::runtime_error("Image adjustment allocation failed");const double co=std::cos(p.hue),si=std::sin(p.hue);const auto clamp=[](double value){return std::clamp(value,0.,1.);};
    for(int y=0;y<input.height();++y){check(cancelled);const auto *in=input.constScanLine(y);auto *out=output.scanLine(y);for(int x=0;x<input.width();++x){const auto *pixel=in+x*4;auto *result=out+x*4;const int alpha=pixel[3];if(!alpha){result[0]=result[1]=result[2]=result[3]=0;continue;}std::array<double,3> rgb{p.inputTable[pixel[0]]/255.,p.inputTable[pixel[1]]/255.,p.inputTable[pixel[2]]/255.};
            const double luma=rgb[0]*.213+rgb[1]*.715+rgb[2]*.072;for(auto &value:rgb)value=clamp(luma+(value-luma)*p.saturation);const auto r=rgb[0],g=rgb[1],b=rgb[2];rgb={clamp((.213+.787*co-.213*si)*r+(.715-.715*co-.715*si)*g+(.072-.072*co+.928*si)*b),clamp((.213-.213*co+.143*si)*r+(.715+.285*co+.140*si)*g+(.072-.072*co-.283*si)*b),clamp((.213-.213*co-.787*si)*r+(.715-.715*co+.715*si)*g+(.072+.928*co+.072*si)*b)};
            const double gray=rgb[0]*.2126+rgb[1]*.7152+rgb[2]*.0722;for(int c=0;c<3;++c){double value=clamp(rgb[size_t(c)]*(1-p.grayscale)+gray*p.grayscale);if(p.invert!=0)value=p.inversionTable[size_t(std::clamp(qRound(value*255),0,255))]/255.;result[c]=uchar(std::clamp(qRound(value*alpha),0,alpha));}result[3]=uchar(alpha);
        }}
    check(cancelled);return canvasBlur(output,p.blur).convertToFormat(QImage::Format_RGBA8888);
}
QImage quickAdjustedImage(const QImage &source,const QJsonObject &settings,const std::function<bool()> &cancelled){return adjusted(source,Parameters(settings),cancelled);}
static qint64 floorQuotient(qint64 value,qint64 divisor){const auto quotient=value/divisor;return quotient-(value<0&&value%divisor!=0);}
static QImage selectedResult(const QImage &original,const QImage &filtered,QRect part,const QPainterPath &path,QSize sourceSize){
    // The old Canvas clip uses integer spans. Quantize vertices to a 1/64
    // pixel grid and advance intersections in 16-bit fixed point so that a
    // page boundary never changes which source pixel is selected.
    struct Edge {qint64 first,last,x,step;int winding;};std::vector<Edge> edges;
    for(const auto &polygon:path.toSubpathPolygons()){
        std::vector<QPointF> contour;for(const auto &point:polygon)contour.push_back({float(point.x()),float(point.y())});
        for(int boundary=0;boundary<4&&!contour.empty();++boundary){const bool horizontal=boundary<2,lower=boundary%2==0;const double limit=lower?0:horizontal?sourceSize.width():sourceSize.height();const auto coordinate=[&](QPointF point){return horizontal?point.x():point.y();};std::vector<QPointF> clipped;for(size_t i=0;i<contour.size();++i){const auto a=contour[i],b=contour[(i+1)%contour.size()];const auto aa=coordinate(a),bb=coordinate(b);const bool insideA=lower?aa>=limit:aa<=limit,insideB=lower?bb>=limit:bb<=limit;if(insideA)clipped.push_back(a);if(insideA!=insideB){const auto point=a+(b-a)*((limit-aa)/(bb-aa));clipped.push_back({float(point.x()),float(point.y())});}}contour=std::move(clipped);}
        for(size_t i=0;i<contour.size();++i){auto a=contour[i],b=contour[(i+1)%contour.size()];qint64 ax=qint64(float(a.x())*64),ay=qint64(float(a.y())*64),bx=qint64(float(b.x())*64),by=qint64(float(b.y())*64);int winding=1;if(ay>by){std::swap(ax,bx);std::swap(ay,by);winding=-1;}const auto first=floorQuotient(ay+32,64),last=floorQuotient(by+32,64);if(first==last)continue;const auto step=(bx-ax)*65536/(by-ay);const auto start=(ax+floorQuotient(step*(first*64+32-ay),65536))*1024;edges.push_back({first,last,start,step,winding});}
    }
    auto output=original.convertToFormat(QImage::Format_RGBA8888);const auto replacement=filtered.convertToFormat(QImage::Format_RGBA8888);std::vector<std::pair<qint64,int>> crossings;crossings.reserve(edges.size());
    for(int y=part.top();y<=part.bottom();++y){crossings.clear();for(const auto &edge:edges)if(y>=edge.first&&y<edge.last)crossings.push_back({edge.x+(y-edge.first)*edge.step,edge.winding});std::sort(crossings.begin(),crossings.end());int winding=0;qint64 start=0;for(const auto &[position,direction]:crossings){const bool wasInside=path.fillRule()==Qt::OddEvenFill?(winding&1)!=0:winding!=0;winding=path.fillRule()==Qt::OddEvenFill?winding+1:winding+direction;const bool inside=path.fillRule()==Qt::OddEvenFill?(winding&1)!=0:winding!=0;const auto x=floorQuotient(position+32768,65536);if(!wasInside&&inside)start=x;else if(wasInside&&!inside){const int left=int(std::max<qint64>(part.left(),start)),right=int(std::min<qint64>(part.right()+1,x));if(left<right)std::memcpy(output.scanLine(y-part.y())+(left-part.x())*4,replacement.constScanLine(y-part.y())+(left-part.x())*4,size_t(right-left)*4);}}}
    return output;
}
qint64 quickAdjustmentReservation(const Layer &layer,const Selection &selection,const QJsonObject &settings){
    const Parameters parameters(settings);const qint64 side=512+2LL*canvasBlurRadius(parameters.blur);qint64 selectionBytes=0;if(selection.sampled()){const auto transform=layerTransform(layer.properties);const auto bounds=selection.bounds();const double width=std::min(double(bounds.width()),std::ceil((std::abs(transform.m11())+std::abs(transform.m21()))*512)+4),height=std::min(double(bounds.height()),std::ceil((std::abs(transform.m12())+std::abs(transform.m22()))*512)+4);selectionBytes=qint64(width)*qint64(height)*256;}return 256LL*1024*1024+side*side*32+selectionBytes;
}
static TiledImage adjustedRaster(const Layer &layer,const Selection &selection,int halo,const std::function<QImage(const QImage &)> &adjust,const std::function<bool()> &cancelled){
    if(layer.pixels.isNull())throw std::runtime_error("Image adjustment requires pixel data");check(cancelled);auto output=layer.pixels;const auto transform=layerTransform(layer.properties),inverse=transform.inverted();
    for(int y=0;y<output.height();y+=512)for(int x=0;x<output.width();x+=512){check(cancelled);const auto part=QRect(x,y,512,512).intersected(QRect({},output.size()));const auto world=transform.mapRect(QRectF(part)).adjusted(-2,-2,2,2).toAlignedRect();if(!selection.isEmpty()&&!world.intersects(selection.bounds()))continue;const auto region=part.adjusted(-halo,-halo,halo,halo);const auto filtered=adjust(layer.pixels.region(region)).copy(halo,halo,part.width(),part.height());
        if(selection.isEmpty())output.replaceRegion(part.topLeft(),preserveUnchangedPixels(layer.pixels.region(part),filtered));else if(selection.sampled())output.replaceRegion(part.topLeft(),selectedPaintResult(layer.pixels.region(part),filtered,selection,part,transform));else{const auto original=layer.pixels.region(part);const auto path=inverse.map(selection.path(selection.sampled()?world:QRect()));output.replaceRegion(part.topLeft(),selectedResult(original,filtered,part,path,layer.pixels.size()));}
    }
    check(cancelled);return output;
}
TiledImage quickAdjustedRaster(const Layer &layer,const Selection &selection,const QJsonObject &settings,const std::function<bool()> &cancelled){const Parameters parameters(settings);check(cancelled);if(layer.pixels.isNull())throw std::runtime_error("Image adjustment requires pixel data");if(parameters.identity())return layer.pixels;return adjustedRaster(layer,selection,canvasBlurRadius(parameters.blur),[&](const QImage &image){return adjusted(image,parameters,cancelled);},cancelled);}
Snapshot quickAdjustedSnapshot(Snapshot snapshot,const Selection &selection,const QJsonObject &settings,const std::function<bool()> &cancelled){auto *layer=snapshot.find(snapshot.activeId());if(!layer||layer->type()!=s("raster")||layer->properties.contains(s("smartObject"))||layerLocked(snapshot,*layer)||!layerVisible(snapshot,*layer))throw std::runtime_error("Show and unlock a pixel layer before adjusting it");layer->pixels=quickAdjustedRaster(*layer,selection,settings,cancelled);return snapshot;}
Snapshot parameterAdjustedSnapshot(Snapshot snapshot,const Selection &selection,const QString &kind,const QJsonObject &settings,const std::function<bool()> &cancelled){auto *layer=snapshot.find(snapshot.activeId());if(!layer||layer->type()!=s("raster")||layer->properties.contains(s("smartObject"))||layerLocked(snapshot,*layer)||!layerVisible(snapshot,*layer))throw std::runtime_error("Show and unlock a pixel layer before adjusting it");layer->pixels=adjustedRaster(*layer,selection,0,[&](const QImage &image){return adjustImage(image,kind,settings,cancelled);},cancelled);return snapshot;}
}
