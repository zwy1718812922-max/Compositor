#include "document-geometry.h"
#include "affine.h"
#include "persistence/project-store.h"
#include <QJsonArray>
#include <QBuffer>
#include <QCache>
#include <QLineF>
#include <QPainter>
#include <QPolygonF>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
void transformSavedSelections(Snapshot &snapshot,QSize size,const QTransform &transform){
    const auto entries=snapshot.properties.value(s("savedSelections")).toArray();
    if(entries.isEmpty())return;
    QJsonArray transformed;
    for(const auto &value:entries){
        auto item=value.toObject();
        const QRect old(item.value(s("x")).toInt(),item.value(s("y")).toInt(),item.value(s("width")).toInt(),item.value(s("height")).toInt());
        const auto mapped=transform.mapRect(QRectF(old)).toAlignedRect();
        const auto target=mapped.intersected(QRect({},size));
        if(target.isEmpty())continue;
        if(transform.type()>QTransform::TxTranslate||mapped!=target||target.size()!=old.size()){
            auto source=QImage::fromData(QByteArray::fromBase64(item.value(s("png")).toString().toLatin1()),"PNG");
            if(source.isNull()||source.size()!=old.size())throw std::runtime_error("Invalid saved selection dimensions");
            QImage mask(target.size(),QImage::Format_Grayscale8);
            if(mask.isNull())throw std::runtime_error("Cannot allocate transformed selection");
            mask.fill(0);
            QPainter painter(&mask);painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.setTransform(transform*QTransform::fromTranslate(-target.x(),-target.y()));
            painter.drawImage(old.topLeft(),source);painter.end();
            QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);
            if(!mask.save(&buffer,"PNG"))throw std::runtime_error("Cannot save transformed selection");
            item[s("png")]=QString::fromLatin1(bytes.toBase64());
        }
        item[s("x")]=target.x();item[s("y")]=target.y();
        item[s("width")]=target.width();item[s("height")]=target.height();
        transformed.append(item);
    }
    if(transformed.isEmpty())snapshot.properties.remove(s("savedSelections"));
    else snapshot.properties[s("savedSelections")]=transformed;
}
static void transformRuler(Snapshot &snapshot,const QTransform &transform){
    if(!snapshot.properties.contains(s("ruler")))return;
    auto ruler=snapshot.properties.value(s("ruler")).toObject();
    auto origin=ruler.value(s("origin")).toObject();
    const auto pos=transform.map(QPointF(origin.value(s("x")).toDouble(),origin.value(s("y")).toDouble()));
    origin[s("x")]=pos.x();origin[s("y")]=pos.y();ruler[s("origin")]=origin;snapshot.properties[s("ruler")]=ruler;
}
static Snapshot relocate(Snapshot snapshot,QSize size,QPoint offset){
    if(size.width()<1||size.height()<1||size.width()>16384||size.height()>16384)throw std::runtime_error("Canvas dimensions must be 1 to 16384 pixels");
    transformSavedSelections(snapshot,size,QTransform::fromTranslate(offset.x(),offset.y()));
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
TiledImage warpImageProjective(const TiledImage &source,QSize dstSize,const QTransform &dstToSrc,
                               std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled,int outside=-1){
    TiledImage out(dstSize.width(),dstSize.height(),pool);
    QCache<int,QImage> pages(16);
    const int cols=(source.width()+511)/512;
    int lastKey=-1;const QImage *last=nullptr;
    const auto sample=[&](int x,int y,double weight,double *acc){
        if(x<0||y<0||x>=source.width()||y>=source.height()){
            if(outside>=0){acc[3]+=255*weight;for(int c=0;c<3;++c)acc[c]+=255*outside*weight;}
            return;
        }
        const int key=(y/512)*cols+x/512;
        if(lastKey!=key){
            last=pages.object(key);
            if(!last){
                auto *img=new QImage(source.region(QRect((x/512)*512,(y/512)*512,512,512).intersected(QRect({},source.size()))));
                pages.insert(key,img);last=img;
            }
            lastKey=key;
        }
        const uchar *p=last->constScanLine(y%512)+4*(x%512);
        weight*=p[3];acc[3]+=weight;
        for(int c=0;c<3;++c)acc[c]+=p[c]*weight;
    };
    for(int y=0;y<dstSize.height();y+=512)for(int x=0;x<dstSize.width();x+=512){
        const auto rect=QRect(x,y,512,512).intersected(QRect({},dstSize));
        QImage block(rect.size(),QImage::Format_RGBA8888);
        if(block.isNull())throw std::runtime_error("Cannot allocate warp tile");
        block.fill(outside<0?QColor(Qt::transparent):QColor(outside,outside,outside));
        for(int row=0;row<rect.height();++row){
            if(cancelled&&(row&15)==0&&cancelled())throw std::runtime_error("Cancelled");
            auto *dst=block.scanLine(row);
            for(int col=0;col<rect.width();++col,dst+=4){
                const auto pt=dstToSrc.map(QPointF(x+col+.5,y+row+.5))-QPointF(.5,.5);
                if(!(pt.x()>=-1&&pt.x()<source.width()&&pt.y()>=-1&&pt.y()<source.height()))continue;
                const int u=int(std::floor(pt.x())),v=int(std::floor(pt.y()));
                const double fx=pt.x()-u,fy=pt.y()-v;
                double acc[4]{};
                sample(u,v,(1-fx)*(1-fy),acc);sample(u+1,v,fx*(1-fy),acc);
                sample(u,v+1,(1-fx)*fy,acc);sample(u+1,v+1,fx*fy,acc);
                if(acc[3]>0)for(int c=0;c<3;++c)dst[c]=uchar(std::clamp(qRound(acc[c]/acc[3]),0,255));
                dst[3]=uchar(std::clamp(qRound(acc[3]),0,255));
            }
        }
        out.replaceRegion(rect.topLeft(),block);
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
                layer.pixels=warpImageProjective(layer.pixels,newSize,invDocWarp*invLayer,pool,cancelled);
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
                layer.mask=warpImageProjective(layer.mask,newSize,invDocWarp*invMask,pool,cancelled,maskProps.value(s("defaultColor")).toInt(255));
                resetTransformProps(maskProps);
                layer.properties[s("mask")]=maskProps;
            }
        }
    }
    transformSavedSelections(snapshot,newSize,docWarp);
    transformRuler(snapshot,docWarp);
    snapshot.properties[s("width")]=newSize.width();
    snapshot.properties[s("height")]=newSize.height();
    validateMetadata(ProjectStore::metadata(snapshot));
    return snapshot;
}

static bool integralCrop(const std::array<QPointF,4> &q){
    return q[0].x()==q[3].x()&&q[0].y()==q[1].y()&&q[1].x()==q[2].x()&&q[2].y()==q[3].y()&&
        q[0].x()<q[2].x()&&q[0].y()<q[2].y()&&q[0]==QPointF(q[0].toPoint())&&q[2]==QPointF(q[2].toPoint());
}
bool perspectiveNeedsMerge(const Snapshot &snapshot,const std::array<QPointF,4> &quad){
    if(integralCrop(quad))return false;
    return std::any_of(snapshot.layers.begin(),snapshot.layers.end(),[](const Layer &layer){
        return (layer.type()!=s("raster")&&layer.type()!=s("adjustment")&&layer.type()!=s("group"))||
            layer.properties.contains(s("smartObject"))||layer.properties.contains(s("artboard"));
    });
}
Snapshot perspectiveCropCanvas(Snapshot snapshot,const std::array<QPointF,4> &quad,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    if(integralCrop(quad)){
        const auto span=quad[2]-quad[0];
        return cropCanvas(std::move(snapshot),QRect(quad[0].toPoint(),QSize(qRound(span.x()),qRound(span.y()))));
    }
    if(perspectiveNeedsMerge(snapshot,quad))throw std::runtime_error("透视形变需要先确认合并可见内容。");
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
                layer.pixels=warpImageProjective(layer.pixels,newSize,dstToSrc*invLayer,pool,cancelled);
                resetTransformProps(layer.properties);
            }
        }
        if(!layer.mask.isNull()){
            auto maskProps=layer.properties.value(s("mask")).toObject();
            bool maskInvOk=false;
            const QTransform invMask=layerTransform(maskProps).inverted(&maskInvOk);
            if(maskInvOk){
                layer.mask=warpImageProjective(layer.mask,newSize,dstToSrc*invMask,pool,cancelled,maskProps.value(s("defaultColor")).toInt(255));
                resetTransformProps(maskProps);
                layer.properties[s("mask")]=maskProps;
            }
        }
    }
    const auto forward=dstToSrc.inverted();
    transformSavedSelections(snapshot,newSize,forward);
    transformRuler(snapshot,forward);
    // Non-axis-aligned guides cannot be represented. Anchor them at their midpoint.
    if(snapshot.properties.contains(s("guides"))){
        auto guides=snapshot.properties.value(s("guides")).toArray();
        for(int i=0;i<guides.size();++i){
            auto guide=guides.at(i).toObject();const bool vertical=guide.value(s("axis"))==s("x");
            const auto pos=guide.value(s("position")).toDouble();
            const auto pt=forward.map(vertical?QPointF(pos,snapshot.size().height()/2.):QPointF(snapshot.size().width()/2.,pos));
            guide[s("position")]=vertical?pt.x():pt.y();guides[i]=guide;
        }
        snapshot.properties[s("guides")]=guides;
    }
    snapshot.properties[s("width")]=dstW;
    snapshot.properties[s("height")]=dstH;
    validateMetadata(ProjectStore::metadata(snapshot));
    return snapshot;
}
}
