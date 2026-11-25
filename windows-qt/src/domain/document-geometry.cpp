#include "document-geometry.h"
#include "affine.h"
#include "persistence/project-store.h"
#include <QJsonArray>
#include <QLineF>
#include <QPainter>
#include <QPolygonF>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static Snapshot relocate(Snapshot snapshot,QSize size,QPoint offset){
    if(size.width()<1||size.height()<1||size.width()>16384||size.height()>16384)throw std::runtime_error("Canvas dimensions must be 1 to 16384 pixels");
    snapshot.properties[s("width")]=size.width();snapshot.properties[s("height")]=size.height();
    for(auto &layer:snapshot.layers){const bool movable=layer.type()!=s("group")||layer.properties.contains(s("artboard"));layer.properties[s("x")]=movable?layer.properties.value(s("x")).toDouble()+offset.x():0;layer.properties[s("y")]=movable?layer.properties.value(s("y")).toDouble()+offset.y():0;
        if(!layer.mask.isNull()){auto mask=layer.properties.value(s("mask")).toObject();mask[s("x")]=mask.value(s("x")).toDouble()+offset.x();mask[s("y")]=mask.value(s("y")).toDouble()+offset.y();layer.properties[s("mask")]=mask;}}
    if(snapshot.properties.contains(s("guides"))){auto guides=snapshot.properties.value(s("guides")).toArray();for(qsizetype i=0;i<guides.size();++i){auto guide=guides[i].toObject();guide[s("position")]=guide.value(s("position")).toDouble()+(guide.value(s("axis"))==s("x")?offset.x():offset.y());guides[i]=guide;}snapshot.properties[s("guides")]=guides;}
    if(snapshot.properties.contains(s("ruler"))){auto ruler=snapshot.properties.value(s("ruler")).toObject();auto origin=ruler.value(s("origin")).toObject();origin[s("x")]=origin.value(s("x")).toDouble()+offset.x();origin[s("y")]=origin.value(s("y")).toDouble()+offset.y();ruler[s("origin")]=origin;snapshot.properties[s("ruler")]=ruler;}
    validateMetadata(ProjectStore::metadata(snapshot));return snapshot;
}
Snapshot resizeCanvas(Snapshot snapshot,QSize size,QPointF anchor){
    if(size.width()<1||size.height()<1||size.width()>16384||size.height()>16384)throw std::runtime_error("Canvas dimensions must be 1 to 16384 pixels");
    if(!std::isfinite(anchor.x())||!std::isfinite(anchor.y())||anchor.x()<0||anchor.x()>1||anchor.y()<0||anchor.y()>1)throw std::runtime_error("Canvas anchor is invalid");const auto old=snapshot.size();
    // Math.round in the original editor rounds negative half values upward.
    const QPoint offset(int(std::floor((size.width()-old.width())*anchor.x()+.5)),int(std::floor((size.height()-old.height())*anchor.y()+.5)));return relocate(std::move(snapshot),size,offset);
}
Snapshot cropCanvas(Snapshot snapshot,QRect rectangle){if(std::abs(qint64(rectangle.x()))>100000||std::abs(qint64(rectangle.y()))>100000)throw std::runtime_error("Crop origin is outside the coordinate range");return relocate(std::move(snapshot),rectangle.size(),-rectangle.topLeft());}

double computeStraightenAngle(QPointF p1,QPointF p2){
    const double dx=p2.x()-p1.x(),dy=p2.y()-p1.y();
    if(dx*dx+dy*dy<1e-6)return 0.;
    const double deg=std::atan2(dy,dx)*180./3.14159265358979323846;
    double a=std::fmod(deg+360.,90.);
    if(a>45.)a-=90.;
    return -a;
}

QSize inscribedRotatedSize(QSize size,double degrees){
    if(size.width()<=0||size.height()<=0)return {1,1};
    const double phi=std::abs(degrees)*3.14159265358979323846/180.;
    const double c=std::cos(phi),sn=std::sin(phi);
    const double W=double(size.width()),H=double(size.height());
    const double t=std::min(W/(W*c+H*sn),H/(W*sn+H*c));
    return {std::max(1,int(std::floor(W*t))),std::max(1,int(std::floor(H*t)))};
}

namespace {
QImage warpImageProjective(const QImage &srcIn,QSize dstSize,const QTransform &dstToSrc,const std::function<bool()> &cancelled){
    const QImage src=srcIn.format()==QImage::Format_RGBA8888?srcIn:srcIn.convertToFormat(QImage::Format_RGBA8888);
    QImage out(dstSize,QImage::Format_RGBA8888);
    out.fill(Qt::transparent);
    const int sw=src.width(),sh=src.height();
    const int dw=dstSize.width(),dh=dstSize.height();
    if(sw<=0||sh<=0||dw<=0||dh<=0)return out;
    auto sampleAt=[&](int ix,int iy,double &r,double &g,double &b,double &a){
        if(ix<0||iy<0||ix>=sw||iy>=sh){r=g=b=a=0.;return;}
        const uchar *p=src.constScanLine(iy)+ix*4;
        a=p[3]/255.;r=p[0]*a;g=p[1]*a;b=p[2]*a;
    };
    for(int y=0;y<dh;++y){
        if(cancelled&&(y&15)==0&&cancelled())throw std::runtime_error("Cancelled");
        uchar *dstRow=out.scanLine(y);
        for(int x=0;x<dw;++x){
            const QPointF sp=dstToSrc.map(QPointF(x+0.5,y+0.5))-QPointF(0.5,0.5);
            const int x0=int(std::floor(sp.x())),y0=int(std::floor(sp.y()));
            if(x0<-1||y0<-1||x0>=sw||y0>=sh)continue;
            const double fx=sp.x()-x0,fy=sp.y()-y0;
            double r00,g00,b00,a00,r10,g10,b10,a10,r01,g01,b01,a01,r11,g11,b11,a11;
            sampleAt(x0,y0,r00,g00,b00,a00);
            sampleAt(x0+1,y0,r10,g10,b10,a10);
            sampleAt(x0,y0+1,r01,g01,b01,a01);
            sampleAt(x0+1,y0+1,r11,g11,b11,a11);
            const double w00=(1.-fx)*(1.-fy),w10=fx*(1.-fy),w01=(1.-fx)*fy,w11=fx*fy;
            const double a=w00*a00+w10*a10+w01*a01+w11*a11;
            if(a<=1e-6)continue;
            const double r=(w00*r00+w10*r10+w01*r01+w11*r11)/a;
            const double g=(w00*g00+w10*g10+w01*g01+w11*g11)/a;
            const double b=(w00*b00+w10*b10+w01*b01+w11*b11)/a;
            uchar *dp=dstRow+x*4;
            dp[0]=uchar(std::clamp(qRound(r),0,255));
            dp[1]=uchar(std::clamp(qRound(g),0,255));
            dp[2]=uchar(std::clamp(qRound(b),0,255));
            dp[3]=uchar(std::clamp(qRound(a*255.),0,255));
        }
    }
    return out;
}
void resetTransformProps(QJsonObject &props){
    props[s("x")]=0;props[s("y")]=0;props[s("scale")]=1;props[s("scaleY")]=1;
    props[s("rotation")]=0;props[s("skew")]=0;props[s("flipX")]=false;props[s("flipY")]=false;
}
}

Snapshot straightenAndCropCanvas(Snapshot snapshot,double degrees,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    if(!std::isfinite(degrees))throw std::runtime_error("Invalid straighten angle");
    if(std::abs(degrees)<1e-3)return snapshot;
    const QSize oldSize=snapshot.size();
    const QSize newSize=inscribedRotatedSize(oldSize,degrees);
    const QPointF oldCenter(oldSize.width()*0.5,oldSize.height()*0.5);
    const QPointF newCenter(newSize.width()*0.5,newSize.height()*0.5);
    QTransform docWarp;
    docWarp.translate(newCenter.x(),newCenter.y());
    docWarp.rotate(degrees);
    docWarp.translate(-oldCenter.x(),-oldCenter.y());
    bool invOk=false;
    const QTransform invDocWarp=docWarp.inverted(&invOk);
    if(!invOk)throw std::runtime_error("Cannot invert straighten transform");

    for(auto &layer:snapshot.layers){
        if(cancelled&&cancelled())throw std::runtime_error("Cancelled");
        if(layer.type()==s("raster")&&!layer.pixels.isNull()&&!layer.properties.contains(s("smartObject"))){
            bool layerInvOk=false;
            const QTransform invLayer=layerTransform(layer.properties).inverted(&layerInvOk);
            if(layerInvOk){
                const QImage srcImg=layer.pixels.region(QRect({},layer.pixels.size()));
                const QImage warped=warpImageProjective(srcImg,newSize,invDocWarp*invLayer,cancelled);
                layer.pixels=TiledImage::fromImage(warped,pool);
                resetTransformProps(layer.properties);
            }
        }else if(layer.type()!=s("group")||layer.properties.contains(s("artboard"))){
            const QPointF p=docWarp.map(QPointF(layer.properties.value(s("x")).toDouble(),layer.properties.value(s("y")).toDouble()));
            layer.properties[s("x")]=p.x();
            layer.properties[s("y")]=p.y();
            if(layer.type()!=s("group"))layer.properties[s("rotation")]=layer.properties.value(s("rotation")).toDouble()+degrees;
        }
        if(!layer.mask.isNull()){
            auto maskProps=layer.properties.value(s("mask")).toObject();
            bool maskInvOk=false;
            const QTransform invMask=layerTransform(maskProps).inverted(&maskInvOk);
            if(maskInvOk){
                const QImage srcMask=layer.mask.region(QRect({},layer.mask.size()));
                const QImage warpedMask=warpImageProjective(srcMask,newSize,invDocWarp*invMask,cancelled);
                layer.mask=TiledImage::fromImage(warpedMask,pool);
                resetTransformProps(maskProps);
                layer.properties[s("mask")]=maskProps;
            }
        }
    }
    snapshot.properties[s("width")]=newSize.width();
    snapshot.properties[s("height")]=newSize.height();
    validateMetadata(ProjectStore::metadata(snapshot));
    return snapshot;
}

Snapshot perspectiveCropCanvas(Snapshot snapshot,const std::array<QPointF,4> &quad,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    const double topLen=QLineF(quad[0],quad[1]).length();
    const double bottomLen=QLineF(quad[3],quad[2]).length();
    const double leftLen=QLineF(quad[0],quad[3]).length();
    const double rightLen=QLineF(quad[1],quad[2]).length();
    const int dstW=std::clamp(qRound(0.5*(topLen+bottomLen)),1,16384);
    const int dstH=std::clamp(qRound(0.5*(leftLen+rightLen)),1,16384);
    const QPolygonF dstPoly{QPointF(0,0),QPointF(dstW,0),QPointF(dstW,dstH),QPointF(0,dstH)};
    const QPolygonF srcPoly{quad[0],quad[1],quad[2],quad[3]};
    QTransform dstToSrc;
    if(!QTransform::quadToQuad(dstPoly,srcPoly,dstToSrc))throw std::runtime_error("Invalid perspective crop quad");
    const QSize newSize(dstW,dstH);

    for(auto &layer:snapshot.layers){
        if(cancelled&&cancelled())throw std::runtime_error("Cancelled");
        if(layer.type()==s("raster")&&!layer.pixels.isNull()&&!layer.properties.contains(s("smartObject"))){
            bool layerInvOk=false;
            const QTransform invLayer=layerTransform(layer.properties).inverted(&layerInvOk);
            if(layerInvOk){
                const QImage srcImg=layer.pixels.region(QRect({},layer.pixels.size()));
                const QImage warped=warpImageProjective(srcImg,newSize,dstToSrc*invLayer,cancelled);
                layer.pixels=TiledImage::fromImage(warped,pool);
                resetTransformProps(layer.properties);
            }
        }
        if(!layer.mask.isNull()){
            auto maskProps=layer.properties.value(s("mask")).toObject();
            bool maskInvOk=false;
            const QTransform invMask=layerTransform(maskProps).inverted(&maskInvOk);
            if(maskInvOk){
                const QImage srcMask=layer.mask.region(QRect({},layer.mask.size()));
                const QImage warpedMask=warpImageProjective(srcMask,newSize,dstToSrc*invMask,cancelled);
                layer.mask=TiledImage::fromImage(warpedMask,pool);
                resetTransformProps(maskProps);
                layer.properties[s("mask")]=maskProps;
            }
        }
    }
    snapshot.properties[s("width")]=dstW;
    snapshot.properties[s("height")]=dstH;
    validateMetadata(ProjectStore::metadata(snapshot));
    return snapshot;
}
}
