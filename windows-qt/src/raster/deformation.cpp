#include "deformation.h"
#include <QCache>
#include <QLineF>
#include <cmath>
#include <stdexcept>
namespace compositor {
QPointF deformationPoint(const QPolygonF &c,double u,double v,bool grid){
    if(c.size()<(grid?9:4))return {};
    if(!grid){QTransform m;QPolygonF unit;unit<<QPointF(0,0)<<QPointF(1,0)<<QPointF(1,1)<<QPointF(0,1);if(!QTransform::quadToQuad(unit,c,m))return {};return m.map(QPointF(u,v));}
    const double a[]={ (1-u)*(1-u),2*u*(1-u),u*u },b[]={ (1-v)*(1-v),2*v*(1-v),v*v };QPointF result;for(int y=0;y<3;++y)for(int x=0;x<3;++x)result+=c[y*3+x]*(a[x]*b[y]);return result;
}
DeformedPixels deformPixels(const TiledImage &source,const QTransform &sourceTransform,const QTransform &frame,QSizeF size,const QPolygonF &controls,bool grid,int previewLimit,const std::function<bool()> &cancelled){
    if(source.isNull()||size.isEmpty()||controls.size()!=(grid?9:4))throw std::runtime_error("Invalid deformation source");
    for(const auto &p:controls)if(!std::isfinite(p.x())||!std::isfinite(p.y())||std::abs(p.x())>100000||std::abs(p.y())>100000)throw std::runtime_error("Invalid deformation coordinates");
    QTransform projection,inverseProjection;QPolygonF unit;unit<<QPointF(0,0)<<QPointF(1,0)<<QPointF(1,1)<<QPointF(0,1);
    if(!grid){if(!QTransform::quadToQuad(unit,controls,projection)||!projection.isInvertible())throw std::runtime_error("Degenerate perspective");inverseProjection=projection.inverted();}
    // Reject folds rather than silently sampling the wrong side of a surface.
    double orientation=0;for(int j=0;j<=8;++j)for(int i=0;i<=8;++i){const double u=i/8.,v=j/8.,e=.0001;const auto p=deformationPoint(controls,u,v,grid),du=(deformationPoint(controls,u+e,v,grid)-p)/e,dv=(deformationPoint(controls,u,v+e,grid)-p)/e;const double determinant=du.x()*dv.y()-du.y()*dv.x();if(std::abs(determinant)<.001||orientation*determinant<0)throw std::runtime_error("The deformation folds over itself");orientation=determinant;}
    auto bounds=controls.boundingRect().toAlignedRect();if(bounds.isEmpty()||bounds.width()>32768||bounds.height()>32768||qint64(bounds.width())*bounds.height()>128LL*1024*1024)throw std::runtime_error("Deformation exceeds the image budget");
    const double scale=previewLimit>0?std::min(1.,double(previewLimit)/std::max(bounds.width(),bounds.height())):1.;const QSize output(std::max(1,int(std::ceil(bounds.width()*scale))),std::max(1,int(std::ceil(bounds.height()*scale))));
    if(output.width()>16384||output.height()>16384)throw std::runtime_error("Deformation exceeds the image budget");
    bool sourceInvertible=false,frameInvertible=false;const auto sourceInverse=sourceTransform.inverted(&sourceInvertible);const auto initial=frame.inverted(&frameInvertible);
    if(!sourceInvertible||!frameInvertible)throw std::runtime_error("Invalid deformation transform");
    auto pool=std::make_shared<PagePool>();TiledImage result(output.width(),output.height(),pool);QCache<qint64,QImage> cache(32);
    const auto pixel=[&](int x,int y){if(x<0||y<0||x>=source.width()||y>=source.height())return QRgb(0);const int tx=x/512,ty=y/512;const qint64 key=(qint64(ty)<<32)|quint32(tx);auto *image=cache.object(key);if(!image){image=new QImage(source.region(QRect(tx*512,ty*512,512,512)).convertToFormat(QImage::Format_ARGB32_Premultiplied));cache.insert(key,image);}return image->pixel(x%512,y%512);};
    for(int top=0;top<output.height();top+=128)for(int left=0;left<output.width();left+=128){if(cancelled&&cancelled())throw std::runtime_error("Deformation cancelled");const QRect tile=QRect(left,top,128,128).intersected(QRect({},output));QImage image(tile.size(),QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);
        for(int y=0;y<tile.height();++y){auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));for(int x=0;x<tile.width();++x){const QPointF world=bounds.topLeft()+QPointF((left+x+.5)/scale,(top+y+.5)/scale);QPointF uv;
            if(!grid)uv=inverseProjection.map(world);else{const auto q=initial.map(world);uv={q.x()/size.width(),q.y()/size.height()};for(int step=0;step<12;++step){const auto p=deformationPoint(controls,uv.x(),uv.y(),true),d=world-p;const double e=.0001;const auto a=(deformationPoint(controls,uv.x()+e,uv.y(),true)-p)/e,b=(deformationPoint(controls,uv.x(),uv.y()+e,true)-p)/e;const double det=a.x()*b.y()-a.y()*b.x();if(std::abs(det)<1e-9)break;const QPointF delta((d.x()*b.y()-d.y()*b.x())/det,(a.x()*d.y()-a.y()*d.x())/det);uv+=delta;if(std::abs(delta.x())+std::abs(delta.y())<1e-6)break;}if(QLineF(deformationPoint(controls,uv.x(),uv.y(),true),world).length()>1)continue;}
            if(!std::isfinite(uv.x())||!std::isfinite(uv.y())||uv.x()<0||uv.y()<0||uv.x()>1||uv.y()>1)continue;const auto q=sourceInverse.map(frame.map(QPointF(uv.x()*size.width(),uv.y()*size.height())))-QPointF(.5,.5);const int sx=int(std::floor(q.x())),sy=int(std::floor(q.y()));const double fx=q.x()-sx,fy=q.y()-sy;const QRgb p[]={pixel(sx,sy),pixel(sx+1,sy),pixel(sx,sy+1),pixel(sx+1,sy+1)};const double w[]={(1-fx)*(1-fy),fx*(1-fy),(1-fx)*fy,fx*fy};double a=0,r=0,g=0,b=0;for(int k=0;k<4;++k){a+=qAlpha(p[k])*w[k];r+=qRed(p[k])*w[k];g+=qGreen(p[k])*w[k];b+=qBlue(p[k])*w[k];}row[x]=qRgba(qRound(r),qRound(g),qRound(b),qRound(a));
        }}result.replaceRegion(tile.topLeft(),image);
    }return {std::move(result),QTransform(1/scale,0,0,1/scale,bounds.x(),bounds.y())};
}
}
