#include "cancellation.h"
#include "fills.h"
#include "generated/dot-coverage.h"
#include <QBuffer>
#include <QImageReader>
#include <QJsonArray>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static QPointF point(const QJsonValue &value){const auto p=value.toObject();return {p.value(s("x")).toDouble(),p.value(s("y")).toDouble()};}
static int byte(double value){return std::clamp(qRound(value),0,255);}
static QRgb patternSample(const QImage &image,double x,double y,bool repeat){
    const float px=float(x),py=float(y);const int ix=int(std::floor(px)),iy=int(std::floor(py)),fx=std::clamp(int((px-ix)*16),0,15),fy=std::clamp(int((py-iy)*16),0,15);std::array<int,4> sum{};
    for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx){const auto index=[&](int value,int extent){return repeat?(value%extent+extent)%extent:std::clamp(value,0,extent-1);};const auto color=image.pixel(index(ix+dx,image.width()),index(iy+dy,image.height()));const int weight=(dx?fx:16-fx)*(dy?fy:16-fy);sum[0]+=qRed(color)*weight;sum[1]+=qGreen(color)*weight;sum[2]+=qBlue(color)*weight;sum[3]+=qAlpha(color)*weight;}
    return qRgba(sum[0]/256,sum[1]/256,sum[2]/256,sum[3]/256);
}
static void paintFillContent(QPainter &painter,const QPainterPath &path,const QJsonObject &fill,QSizeF size,bool normalized,const QTransform *samplingMatrix=nullptr,QPoint samplingOrigin={}){
    const auto kind=fill.value(s("kind")).toString(s("solid"));if(kind==s("none"))return;
    painter.save();painter.setOpacity(painter.opacity()*fill.value(normalized?s("opacity"):s("alpha")).toDouble(1));
    if(kind==s("solid")){painter.fillPath(path,QColor(fill.value(s("color")).toString(s("#ffffff"))));painter.restore();return;}
    if(kind==s("pattern")){
        QImage tile(32,32,QImage::Format_ARGB32_Premultiplied);tile.fill(QColor(fill.value(s("color2")).toString(s("#ffffff"))));QPainter pattern(&tile);pattern.setPen(Qt::NoPen);pattern.setBrush(QColor(fill.value(s("color")).toString(s("#000000"))));pattern.setRenderHint(QPainter::Antialiasing);
        const auto type=fill.value(s("pattern")).toString(s("checker"));
        if(type==s("dots")){const auto color=pattern.brush().color();QImage dot(12,12,QImage::Format_ARGB32_Premultiplied);for(int y=0;y<12;++y)for(int x=0;x<12;++x){const int alpha=DotCoverage[size_t(y)*12+x];dot.setPixel(x,y,qRgba((color.red()*alpha+127)/255,(color.green()*alpha+127)/255,(color.blue()*alpha+127)/255,alpha));}pattern.drawImage(10,10,dot);}else if(type==s("stripes"))pattern.fillRect(QRect(0,0,16,32),pattern.brush());else if(type!=s("image")){pattern.fillRect(QRect(0,0,16,16),pattern.brush());pattern.fillRect(QRect(16,16,16,16),pattern.brush());}pattern.end();
        if(type==s("image")){const auto data=fill.value(s("data")).toString();if(data.size()>16*1024*1024)throw std::runtime_error("Invalid pattern image");auto raw=QByteArray::fromBase64(data.mid(data.indexOf(QLatin1Char(','))+1).toLatin1());QBuffer buffer(&raw);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer,"PNG");const auto imgSize=reader.size();if(!imgSize.isValid()||imgSize.width()>512||imgSize.height()>512)throw std::runtime_error("Invalid pattern image");const auto image=reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);if(image.isNull()||image.width()>512||image.height()>512)throw std::runtime_error("Invalid pattern image");if(normalized)tile=image;else{QImage resized(32,32,QImage::Format_ARGB32_Premultiplied);for(int y=0;y<32;++y)for(int x=0;x<32;++x)resized.setPixel(x,y,patternSample(image,(x+.5)*image.width()/32-.5,(y+.5)*image.height()/32-.5,false));QPainter scaled(&tile);scaled.drawImage(0,0,resized);}}
        const auto matrix=painter.worldTransform(),inverse=matrix.inverted();const auto bounds=matrix.mapRect(path.boundingRect()).toAlignedRect().intersected(QRect(0,0,painter.device()->width(),painter.device()->height()));if(bounds.isEmpty()){painter.restore();return;}const double rawScale=fill.value(s("scale")).toDouble(100)/100,scale=std::isfinite(rawScale)&&rawScale>0?std::max(.01,rawScale):1.;const QPointF offset(normalized?fill.value(s("offsetX")).toDouble():0,normalized?fill.value(s("offsetY")).toDouble():0);QImage image(bounds.size(),QImage::Format_ARGB32_Premultiplied);if(image.isNull())throw std::runtime_error("Cannot allocate pattern fill");
        for(int y=0;renderingContinues(y,bounds.height());++y)for(int x=0;x<bounds.width();++x){const auto local=(inverse.map(QPointF(bounds.x()+x+.5,bounds.y()+y+.5))-offset)/scale;image.setPixel(x,y,patternSample(tile,local.x()-.5,local.y()-.5,true));}
        painter.setClipPath(path,Qt::IntersectClip);painter.resetTransform();painter.drawImage(bounds.topLeft(),image);painter.restore();return;
    }
    auto gradient=fill.value(s("gradient")).toObject();QPointF start,end;
    if(gradient.isEmpty()){
        const double angle=fill.value(s("angle")).toDouble()*std::numbers::pi/180;const QPointF delta(std::cos(angle)*size.width()/2,std::sin(angle)*size.height()/2),center(size.width()/2,size.height()/2);start=center-delta;end=center+delta;
        gradient[s("type")]=s("linear");
        gradient[s("stops")]=QJsonArray{QJsonObject{{s("position"),0},{s("color"),fill.value(s("color"))},{s("opacity"),1}},QJsonObject{{s("position"),1},{s("color"),fill.value(s("color2"))},{s("opacity"),1}}};
    }else{start=point(gradient.value(s("start")));end=point(gradient.value(s("end")));if(normalized){start={start.x()*size.width(),start.y()*size.height()};end={end.x()*size.width(),end.y()*size.height()};}}
    const auto stops=gradient.value(s("stops")).toArray();if(stops.size()<2||stops.size()>32)throw std::runtime_error("Gradient requires 2-32 stops");
    const auto type=gradient.value(s("type")).toString(s("linear"));const bool reversed=gradient.value(s("reverse")).toBool(),useOpacity=gradient.value(s("useOpacity")).toBool(true);
    if((type==s("linear")||type==s("radial"))&&!samplingMatrix){
        QGradientStops colors;for(const auto &value:stops){const auto stop=value.toObject();QColor color(stop.value(s("color")).toString());color.setAlphaF(useOpacity?stop.value(s("opacity")).toDouble(1):1);colors.append({reversed?1-stop.value(s("position")).toDouble():stop.value(s("position")).toDouble(),color});}if(reversed)std::reverse(colors.begin(),colors.end());
        if(type==s("linear")){QLinearGradient g(start,end);g.setStops(colors);g.setInterpolationMode(QGradient::ComponentInterpolation);painter.fillPath(path,QBrush(g));}else{QRadialGradient g(start,QLineF(start,end).length());g.setStops(colors);g.setInterpolationMode(QGradient::ComponentInterpolation);painter.fillPath(path,QBrush(g));}
        painter.restore();return;
    }
    const auto matrix=painter.worldTransform(),sample=samplingMatrix?*samplingMatrix:matrix;const QTransform canvasMatrix(float(sample.m11()),float(sample.m12()),float(sample.m21()),float(sample.m22()),float(sample.dx()),float(sample.dy()));const auto inverse=canvasMatrix.inverted();const auto bounds=matrix.mapRect(path.boundingRect()).toAlignedRect().intersected(QRect(0,0,painter.device()->width(),painter.device()->height()));
    if(bounds.isEmpty()){painter.restore();return;}QImage image(bounds.size(),QImage::Format_RGBA8888);if(image.isNull())throw std::runtime_error("Cannot allocate gradient fill");const auto delta=end-start;const double length2=QPointF::dotProduct(delta,delta);if(length2<1e-12)throw std::runtime_error("Gradient length is zero");
    struct Stop{double position,alpha;QColor color;};std::vector<Stop> colors;
    for(const auto &value:stops){const auto stop=value.toObject();colors.push_back({reversed?1-stop.value(s("position")).toDouble():stop.value(s("position")).toDouble(),useOpacity?stop.value(s("opacity")).toDouble(1):1,QColor(stop.value(s("color")).toString())});}if(reversed)std::reverse(colors.begin(),colors.end());
    std::stable_sort(colors.begin(),colors.end(),[](const Stop &a,const Stop &b){return a.position<b.position;});
    std::array<QColor,4096> lookup;for(int i=0;i<4096;++i){const double t=i/4095.;auto upper=std::upper_bound(colors.begin(),colors.end(),t,[](double p,const Stop &stop){return p<stop.position;});const auto &a=upper==colors.begin()?colors.front():*(upper-1),&b=upper==colors.end()?colors.back():*upper;const double amount=&a==&b||b.position<=a.position?0:std::clamp((t-a.position)/(b.position-a.position),0.,1.),alpha=a.alpha+(b.alpha-a.alpha)*amount;auto channel=[&](int first,int last){return byte(type==s("linear")||type==s("radial")?first+(last-first)*amount:alpha?(first*a.alpha*(1-amount)+last*b.alpha*amount)/alpha:first+(last-first)*amount);};lookup[size_t(i)]=QColor(channel(a.color.red(),b.color.red()),channel(a.color.green(),b.color.green()),channel(a.color.blue(),b.color.blue()),byte(alpha*255));}
    for(int y=0;renderingContinues(y,bounds.height());++y)for(int x=0;x<bounds.width();++x){const auto p=inverse.map(QPointF(bounds.x()+x+.5+samplingOrigin.x(),bounds.y()+y+.5+samplingOrigin.y()))-start;const double u=QPointF::dotProduct(p,delta)/length2,v=(-p.x()*delta.y()+p.y()*delta.x())/length2;double t;if(type==s("linear"))t=u;else if(type==s("radial"))t=std::hypot(p.x(),p.y())/std::sqrt(length2);else if(type==s("angle")){t=std::fmod(std::atan2(v,u)/(2*std::numbers::pi)+1,1);}else if(type==s("reflected"))t=std::abs(u);else if(type==s("diamond"))t=std::abs(u)+std::abs(v);else throw std::runtime_error("Unknown gradient type");image.setPixelColor(x,y,lookup[size_t(qRound(std::clamp(t,0.,1.)*4095))]);}
    painter.setClipPath(path,Qt::IntersectClip);painter.resetTransform();painter.drawImage(bounds.topLeft(),image);painter.restore();
}
void paintFill(QPainter &painter,const QPainterPath &path,const QJsonObject &fill,QSizeF size,bool normalized){
    const auto matrix=painter.worldTransform();QPainterPath rectangle;rectangle.addRect(path.boundingRect());
    if(fill.value(s("kind"))!=s("gradient")||!painter.testRenderHint(QPainter::Antialiasing)||(matrix.m12()==0&&matrix.m21()==0&&matrix.m11()==1&&matrix.m22()==1&&matrix.dx()==std::floor(matrix.dx())&&matrix.dy()==std::floor(matrix.dy()))||path!=rectangle){paintFillContent(painter,path,fill,size,normalized);return;}
    // The old GPU Canvas rectangle uses distance-to-edge coverage. Preserve its
    // one-pixel ramp independently of Qt's area-based path antialiasing.
    const auto bounds=matrix.mapRect(path.boundingRect()).adjusted(-1,-1,1,1).toAlignedRect().intersected(QRect(0,0,painter.device()->width(),painter.device()->height()));if(bounds.isEmpty())return;
    QImage image(bounds.size(),QImage::Format_ARGB32_Premultiplied);if(image.isNull())throw std::runtime_error("Cannot allocate fill antialiasing buffer");image.fill(Qt::transparent);
    {QPainter colors(&image);colors.setRenderHints(painter.renderHints());colors.translate(-bounds.x(),-bounds.y());colors.setWorldTransform(matrix,true);QPainterPath extent;extent.addRect(matrix.inverted().mapRect(QRectF(bounds)).adjusted(-2,-2,2,2));paintFillContent(colors,extent,fill,size,normalized,&matrix,bounds.topLeft());}
    const auto local=path.boundingRect();const std::array<QPointF,4> corners{matrix.map(local.topLeft()),matrix.map(local.topRight()),matrix.map(local.bottomRight()),matrix.map(local.bottomLeft())};const double winding=matrix.determinant()<0?-1:1;
    struct Edge{double a,b,c;};std::array<Edge,4> edges;for(size_t i=0;i<4;++i){const auto from=corners[i],delta=corners[(i+1)%4]-from;const double length=std::hypot(delta.x(),delta.y());if(length<1e-12)return;edges[i]={-delta.y()/length*winding,delta.x()/length*winding,(delta.y()*from.x()-delta.x()*from.y())/length*winding+.5};}
    const auto deviceBounds=matrix.mapRect(local);const auto center=(corners[0]+corners[2])/2;std::array<double,2> inner{},outer{};double peak=1;bool narrow=false;
    for(size_t axis=0;axis<2;++axis){const auto &edge=edges[axis];const double half=edge.a*center.x()+edge.b*center.y()+edge.c-.5,extent=2*half;const double adjacent=QLineF(corners[(axis+1)%4],corners[(axis+2)%4]).length();inner[axis]=std::max(0.,half-.5);outer[axis]=half+.5*std::max(1.,2-adjacent);peak*=std::clamp(extent,0.,1.);narrow|=extent<1;}
    for(int y=0;renderingContinues(y,image.height());++y){auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));for(int x=0;x<image.width();++x){double coverage=1;const double px=bounds.x()+x+.5,py=bounds.y()+y+.5;if(narrow){for(size_t axis=0;axis<2;++axis){const auto &edge=edges[axis];const double distance=std::abs(edge.a*(px-center.x())+edge.b*(py-center.y()));coverage=std::min(coverage,1-std::max(0.,distance-inner[axis])/(outer[axis]-inner[axis]));}coverage*=peak;const auto clamp=[](double value){return std::clamp(value,0.,1.);};const double horizontal=clamp(px-deviceBounds.left()+.5)+clamp(deviceBounds.right()-px+.5)-1,vertical=clamp(py-deviceBounds.top()+.5)+clamp(deviceBounds.bottom()-py+.5)-1;coverage=std::min(coverage,std::max(0.,horizontal)*std::max(0.,vertical));}else for(const auto &edge:edges)coverage=std::min(coverage,edge.a*px+edge.b*py+edge.c);coverage=std::max(0.,coverage);const auto pixel=row[x];row[x]=qRgba(qRound(qRed(pixel)*coverage),qRound(qGreen(pixel)*coverage),qRound(qBlue(pixel)*coverage),qRound(qAlpha(pixel)*coverage));}}
    painter.save();painter.resetTransform();painter.drawImage(bounds.topLeft(),image);painter.restore();
}

}
