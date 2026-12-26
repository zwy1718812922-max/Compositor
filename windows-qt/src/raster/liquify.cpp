#include "liquify.h"
#include <QLineF>
#include <QDataStream>
#include <QIODevice>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace compositor {
namespace {
void sampleBilinearRgba(const QImage &src,double sx,double sy,uchar out[4]){
    const int w=src.width(),h=src.height();
    sx=std::clamp(sx,0.,double(w-1));
    sy=std::clamp(sy,0.,double(h-1));
    const int x0=int(std::floor(sx)),y0=int(std::floor(sy));
    const int x1=std::min(x0+1,w-1),y1=std::min(y0+1,h-1);
    const double fx=sx-x0,fy=sy-y0;
    const double w00=(1.-fx)*(1.-fy),w10=fx*(1.-fy),w01=(1.-fx)*fy,w11=fx*fy;
    const uchar *r0=src.constScanLine(y0),*r1=src.constScanLine(y1);
    const uchar *p00=r0+x0*4,*p10=r0+x1*4,*p01=r1+x0*4,*p11=r1+x1*4;
    const double a00=p00[3]/255.,a10=p10[3]/255.,a01=p01[3]/255.,a11=p11[3]/255.;
    const double a=a00*w00+a10*w10+a01*w01+a11*w11;
    out[3]=uchar(std::clamp(qRound(a*255.),0,255));
    if(a<=1e-6){out[0]=out[1]=out[2]=0;return;}
    for(int c=0;c<3;++c){
        const double pm=p00[c]*a00*w00+p10[c]*a10*w10+p01[c]*a01*w01+p11[c]*a11*w11;
        out[c]=uchar(std::clamp(qRound(pm/a),0,255));
    }
}
}

LiquifyField::LiquifyField(QSize fullSize,int maxGrid):fullSize_(fullSize){
    if(!fullSize_.isValid()||fullSize_.width()<1||fullSize_.height()<1)return;
    const int cap=std::clamp(maxGrid,32,512);
    const int longEdge=std::max(fullSize_.width(),fullSize_.height());
    const double scale=longEdge>cap?double(cap)/longEdge:1.;
    gridW_=std::max(2,qRound(fullSize_.width()*scale)+1);
    gridH_=std::max(2,qRound(fullSize_.height()*scale)+1);
    stepX_=double(std::max(1,fullSize_.width()-1))/double(gridW_-1);
    stepY_=double(std::max(1,fullSize_.height()-1))/double(gridH_-1);
    dx_.assign(size_t(gridW_)*gridH_,0.f);
    dy_.assign(size_t(gridW_)*gridH_,0.f);
}

QByteArray LiquifyField::serialize()const{
    QByteArray bytes;
    QDataStream out(&bytes,QIODevice::WriteOnly);
    out.setFloatingPointPrecision(QDataStream::SinglePrecision);
    out<<quint32(1)<<fullSize_<<gridW_<<gridH_;
    for(size_t i=0;i<dx_.size();++i)out<<dx_[i]<<dy_[i];
    return bytes;
}
void LiquifyField::restore(const QByteArray &bytes){
    QDataStream in(bytes);in.setFloatingPointPrecision(QDataStream::SinglePrecision);
    quint32 version;QSize size;int w,h;
    in>>version>>size>>w>>h;
    if(!isValid()||version!=1||size!=fullSize_||w!=gridW_||h!=gridH_)throw std::runtime_error("Invalid liquify grid");
    auto x=dx_,y=dy_;
    for(size_t i=0;i<x.size();++i){
        in>>x[i]>>y[i];
        if(!std::isfinite(x[i])||!std::isfinite(y[i])||std::abs(x[i])>65536||std::abs(y[i])>65536)throw std::runtime_error("Invalid liquify offset");
    }
    if(in.status()!=QDataStream::Ok||!in.atEnd())throw std::runtime_error("Invalid liquify data");
    dx_=std::move(x);dy_=std::move(y);modified_=true;
}
void LiquifyField::reset(){
    std::fill(dx_.begin(),dx_.end(),0.f);
    std::fill(dy_.begin(),dy_.end(),0.f);
    modified_=false;
}

void LiquifyField::stroke(LiquifyTool tool,QPointF from,QPointF to,double radius,double pressure,double density){
    if(!isValid())return;
    radius=std::clamp(radius,4.,2000.);
    pressure=std::clamp(pressure,0.02,1.);
    density=std::clamp(density,0.,1.);
    const QPointF diff=to-from;
    const double dist=std::hypot(diff.x(),diff.y());
    if(tool==LiquifyTool::Push){
        if(dist<1e-4)return;
        const double step=std::max(1.,radius*0.18);
        const int steps=std::max(1,int(std::ceil(dist/step)));
        const QPointF seg=diff/double(steps);
        for(int i=1;i<=steps;++i)applyDab(tool,from+seg*double(i),seg,radius,pressure,density);
        return;
    }
    if(dist<1e-4){
        applyDab(tool,to,{0,0},radius,pressure,density);
        return;
    }
    const double step=std::max(1.,radius*0.25);
    const int steps=std::max(1,int(std::ceil(dist/step)));
    for(int i=1;i<=steps;++i)applyDab(tool,from+diff*(double(i)/steps),{0,0},radius,pressure,density);
}

void LiquifyField::applyDab(LiquifyTool tool,QPointF center,QPointF delta,double radius,double pressure,double density){
    const int gx0=std::clamp(int(std::floor((center.x()-radius)/stepX_)),0,gridW_-1);
    const int gx1=std::clamp(int(std::ceil((center.x()+radius)/stepX_)),0,gridW_-1);
    const int gy0=std::clamp(int(std::floor((center.y()-radius)/stepY_)),0,gridH_-1);
    const int gy1=std::clamp(int(std::ceil((center.y()+radius)/stepY_)),0,gridH_-1);
    const double maxDisp=double(std::max(fullSize_.width(),fullSize_.height()));
    const double power=1.2+(1.-density)*1.4;
    for(int gy=gy0;gy<=gy1;++gy){
        const double py=gy*stepY_;
        const double ry=py-center.y();
        for(int gx=gx0;gx<=gx1;++gx){
            const double px=gx*stepX_;
            const double rx=px-center.x();
            const double d=std::hypot(rx,ry)/radius;
            if(d>=1.)continue;
            const double falloff=std::pow(1.-d*d,power);
            const size_t idx=size_t(gy)*gridW_+gx;
            if(tool==LiquifyTool::Push){
                const double w=falloff*pressure;
                dx_[idx]=float(std::clamp(double(dx_[idx])-delta.x()*w,-maxDisp,maxDisp));
                dy_[idx]=float(std::clamp(double(dy_[idx])-delta.y()*w,-maxDisp,maxDisp));
                modified_=true;
            }else if(tool==LiquifyTool::Bloat){
                const double w=falloff*pressure*0.18;
                dx_[idx]=float(std::clamp(double(dx_[idx])-rx*w,-maxDisp,maxDisp));
                dy_[idx]=float(std::clamp(double(dy_[idx])-ry*w,-maxDisp,maxDisp));
                modified_=true;
            }else if(tool==LiquifyTool::Pucker){
                const double w=falloff*pressure*0.18;
                dx_[idx]=float(std::clamp(double(dx_[idx])+rx*w,-maxDisp,maxDisp));
                dy_[idx]=float(std::clamp(double(dy_[idx])+ry*w,-maxDisp,maxDisp));
                modified_=true;
            }else if(tool==LiquifyTool::Reconstruct){
                const double keep=std::clamp(1.-falloff*pressure*0.55,0.,1.);
                dx_[idx]=float(dx_[idx]*keep);
                dy_[idx]=float(dy_[idx]*keep);
                if(std::abs(dx_[idx])<1e-3f)dx_[idx]=0.f;
                if(std::abs(dy_[idx])<1e-3f)dy_[idx]=0.f;
            }
        }
    }
}

QPointF LiquifyField::sampleOffset(double x,double y)const{
    const double gx=std::clamp(x/stepX_,0.,double(gridW_-1));
    const double gy=std::clamp(y/stepY_,0.,double(gridH_-1));
    const int x0=int(std::floor(gx)),y0=int(std::floor(gy));
    const int x1=std::min(x0+1,gridW_-1),y1=std::min(y0+1,gridH_-1);
    const double fx=gx-x0,fy=gy-y0;
    const double w00=(1.-fx)*(1.-fy),w10=fx*(1.-fy),w01=(1.-fx)*fy,w11=fx*fy;
    const size_t i00=size_t(y0)*gridW_+x0,i10=size_t(y0)*gridW_+x1;
    const size_t i01=size_t(y1)*gridW_+x0,i11=size_t(y1)*gridW_+x1;
    const double ox=dx_[i00]*w00+dx_[i10]*w10+dx_[i01]*w01+dx_[i11]*w11;
    const double oy=dy_[i00]*w00+dy_[i10]*w10+dy_[i01]*w01+dy_[i11]*w11;
    return {ox,oy};
}

QImage LiquifyField::renderPreview(const QImage &previewSource)const{
    if(!isValid()||previewSource.isNull()||!modified_)return previewSource;
    const QImage src=previewSource.format()==QImage::Format_RGBA8888?previewSource:previewSource.convertToFormat(QImage::Format_RGBA8888);
    const int pw=src.width(),ph=src.height();
    QImage out(pw,ph,QImage::Format_RGBA8888);
    const double scaleX=double(fullSize_.width())/double(std::max(1,pw));
    const double scaleY=double(fullSize_.height())/double(std::max(1,ph));
    const double invScaleX=1./scaleX,invScaleY=1./scaleY;
    for(int y=0;y<ph;++y){
        uchar *row=out.scanLine(y);
        const double fy=(y+0.5)*scaleY;
        for(int x=0;x<pw;++x){
            const double fx=(x+0.5)*scaleX;
            const QPointF off=sampleOffset(fx,fy);
            sampleBilinearRgba(src,x+off.x()*invScaleX,y+off.y()*invScaleY,row+x*4);
        }
    }
    return out;
}

TiledImage LiquifyField::apply(const TiledImage &source,const Selection &selection,const QTransform &localToDocument,const std::function<bool()> &cancelled)const{
    if(source.isNull())throw std::runtime_error("Liquify requires a pixel layer");
    if(!isValid()||source.size()!=fullSize_)throw std::runtime_error("Liquify field does not match layer size");
    if(!modified_)return source;
    const QRect fullRect({},fullSize_);
    const bool hasSelection=!selection.isEmpty();
    // Read source image for clean arbitrary-displacement bilinear sampling (bounded by layer size).
    const QImage fullSrc=source.region(fullRect);
    TiledImage result=source;
    for(int ty=0;ty<fullSize_.height();ty+=512){
        for(int tx=0;tx<fullSize_.width();tx+=512){
            if(cancelled&&cancelled())throw std::runtime_error("Cancelled");
            const QRect tileRect=QRect(tx,ty,512,512).intersected(fullRect);
            const QImage selMask=hasSelection?selection.localRegion(tileRect,localToDocument):QImage();
            QImage out=source.region(tileRect);
            bool tileChanged=false;
            for(int yy=0;yy<tileRect.height();++yy){
                uchar *dstRow=out.scanLine(yy);
                const uchar *selRow=hasSelection?selMask.constScanLine(yy):nullptr;
                const int py=tileRect.y()+yy;
                for(int xx=0;xx<tileRect.width();++xx){
                    const int px=tileRect.x()+xx;
                    const QPointF off=sampleOffset(px+0.5,py+0.5);
                    if(std::abs(off.x())<1e-4&&std::abs(off.y())<1e-4)continue;
                    double selWeight=1.;
                    if(selRow){
                        const uchar sa=selRow[xx*4+3];
                        if(!sa)continue;
                        selWeight=sa/255.;
                    }
                    uchar warped[4];
                    sampleBilinearRgba(fullSrc,px+off.x(),py+off.y(),warped);
                    uchar *d=dstRow+xx*4;
                    if(selWeight>=0.999){
                        if(d[0]!=warped[0]||d[1]!=warped[1]||d[2]!=warped[2]||d[3]!=warped[3]){
                            d[0]=warped[0];d[1]=warped[1];d[2]=warped[2];d[3]=warped[3];
                            tileChanged=true;
                        }
                    }else{
                        const double dA=d[3]/255.,wA=warped[3]/255.;
                        const double oA=dA*(1.-selWeight)+wA*selWeight;
                        uchar o[4]{0,0,0,uchar(std::clamp(qRound(oA*255.),0,255))};
                        if(oA>1e-6){
                            for(int c=0;c<3;++c){
                                const double pm=d[c]*dA*(1.-selWeight)+warped[c]*wA*selWeight;
                                o[c]=uchar(std::clamp(qRound(pm/oA),0,255));
                            }
                        }
                        if(d[0]!=o[0]||d[1]!=o[1]||d[2]!=o[2]||d[3]!=o[3]){
                            d[0]=o[0];d[1]=o[1];d[2]=o[2];d[3]=o[3];
                            tileChanged=true;
                        }
                    }
                }
            }
            if(tileChanged)result.replaceRegion(tileRect.topLeft(),out,cancelled);
        }
    }
    return result;
}
}
