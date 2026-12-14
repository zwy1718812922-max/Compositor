#include "selection.h"
#include "render/canvas-blur.h"
#include "render/cancellation.h"
#include <QPainter>
#include <QBuffer>
#include <QCache>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
TiledImage scaleSelectionAlpha(const QByteArray &alpha,QSize source,QSize target,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    if(source.isEmpty()||qint64(source.width())*source.height()!=alpha.size())throw std::runtime_error("Selection alpha size is invalid");TiledImage mask(target.width(),target.height(),std::move(pool));
    for(int y=0;y<target.height();y+=512)for(int x=0;x<target.width();x+=512){if(cancelled&&cancelled())throw std::runtime_error("Selection cancelled");const auto part=QRect(x,y,512,512).intersected(QRect({},target));QImage tile(part.size(),QImage::Format_RGBA8888);tile.fill(Qt::transparent);for(int yy=0;yy<part.height();++yy){auto *row=tile.scanLine(yy);const int sy=int(((qint64(y+yy)*2+1)*source.height()-1)/(qint64(target.height())*2));for(int xx=0;xx<part.width();++xx){const int sx=int(((qint64(x+xx)*2+1)*source.width()-1)/(qint64(target.width())*2));const auto value=uchar(alpha[qsizetype(sy)*source.width()+sx]);row[xx*4]=row[xx*4+1]=row[xx*4+2]=value?255:0;row[xx*4+3]=value;}}mask.replaceRegion(part.topLeft(),tile);}return mask;
}
Selection Selection::fromPath(const QPainterPath &path){Selection result;result.vector_=path;result.bounds_=path.boundingRect().toAlignedRect();return result;}
Selection::Selection(QRect rectangle){if(rectangle.width()>0&&rectangle.height()>0){bounds_=rectangle;vector_.addRect(bounds_);}}
Selection Selection::fromAlpha(TiledImage pixels,QPoint origin){
    if(pixels.isNull())return {};QRect tight;
    for(int y=0;y<pixels.height();y+=512)for(int x=0;x<pixels.width();x+=512){checkRenderCancellation();const auto part=QRect(x,y,512,512).intersected(QRect({},pixels.size()));const auto tile=pixels.region(part);for(int yy=0;yy<tile.height();++yy){const auto *row=tile.constScanLine(yy);for(int xx=0;xx<tile.width();++xx)if(row[xx*4+3]>0){int last=tile.width()-1;while(last>xx&&!row[last*4+3])--last;tight=tight.united(QRect(x+xx,y+yy,last-xx+1,1));break;}}}
    if(tight.isEmpty())return {};Selection result;result.bounds_=tight.translated(origin);result.pixels_=TiledImage(tight.width(),tight.height(),pixels.pool());
    for(int y=0;y<tight.height();y+=512)for(int x=0;x<tight.width();x+=512){checkRenderCancellation();const auto part=QRect(x,y,512,512).intersected(QRect({},tight.size()));auto image=pixels.region(part.translated(tight.topLeft()));for(int yy=0;yy<image.height();++yy){auto *row=image.scanLine(yy);for(int xx=0;xx<image.width();++xx){auto *p=row+xx*4;p[0]=p[1]=p[2]=p[3]?255:0;}}result.pixels_.replaceRegion(part.topLeft(),image);}return result;
}
QImage Selection::region(QRect documentRect)const{
    if(documentRect.isEmpty())return {};if(qint64(documentRect.width())*documentRect.height()>16LL*1024*1024)throw std::runtime_error("Selection workspace exceeds its tile budget");
    QImage image(documentRect.size(),QImage::Format_RGBA8888);image.fill(Qt::transparent);if(isEmpty())return image;
    if(!pixels_.isNull())return pixels_.region(documentRect.translated(-bounds_.topLeft()));
    QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);painter.translate(-documentRect.x(),-documentRect.y());painter.fillPath(vector_,Qt::white);return image;
}
QImage Selection::localRegion(QRect rectangle,const QTransform &localToDocument)const{
    if(rectangle.isEmpty())return {};
    if(qint64(rectangle.width())*rectangle.height()>16LL*1024*1024)throw std::runtime_error("Selection workspace exceeds its tile budget");
    if(localToDocument.m11()==1&&localToDocument.m22()==1&&localToDocument.m12()==0&&localToDocument.m21()==0&&localToDocument.dx()==std::floor(localToDocument.dx())&&localToDocument.dy()==std::floor(localToDocument.dy()))return region(rectangle.translated(int(localToDocument.dx()),int(localToDocument.dy())));
    bool valid=false;const auto inverse=localToDocument.inverted(&valid);if(!valid)throw std::runtime_error("Selection transform is not invertible");
    QImage output(rectangle.size(),QImage::Format_RGBA8888);output.fill(Qt::transparent);
    if(pixels_.isNull()){QPainter painter(&output);painter.translate(-rectangle.x(),-rectangle.y());painter.setTransform(inverse,true);painter.setRenderHint(QPainter::Antialiasing);painter.fillPath(vector_,Qt::white);return output;}
    // Sample alpha on the document's pixel-center grid, never on a cropped
    // tile's painter grid. Sixteen source pages bound the additional workspace.
    QCache<int,QImage> tiles(16);const int columns=(pixels_.width()+511)/512;int lastKey=-1;const QImage *last=nullptr;
    const auto alpha=[&](int x,int y){if(x<0||y<0||x>=pixels_.width()||y>=pixels_.height())return 0;const int tx=x/512,ty=y/512,key=ty*columns+tx;if(key!=lastKey){last=tiles.object(key);if(!last){auto *tile=new QImage(pixels_.region(QRect(tx*512,ty*512,512,512).intersected(QRect({},pixels_.size()))));tiles.insert(key,tile);last=tile;}lastKey=key;}return int(last->constScanLine(y%512)[(x%512)*4+3]);};
    for(int y=0;y<output.height();++y){auto *row=output.scanLine(y);for(int x=0;x<output.width();++x){const auto sample=localToDocument.map(QPointF(rectangle.x()+x+.5,rectangle.y()+y+.5))-QPointF(bounds_.topLeft())-QPointF(.5,.5);if(!std::isfinite(sample.x())||!std::isfinite(sample.y())||sample.x()<=-1||sample.y()<=-1||sample.x()>=pixels_.width()||sample.y()>=pixels_.height())continue;
        const int left=int(std::floor(sample.x())),top=int(std::floor(sample.y()));const double fx=sample.x()-left,fy=sample.y()-top;const double upper=alpha(left,top)*(1-fx)+alpha(left+1,top)*fx,lower=alpha(left,top+1)*(1-fx)+alpha(left+1,top+1)*fx;const int value=qRound(upper*(1-fy)+lower*fy);row[x*4]=row[x*4+1]=row[x*4+2]=value?255:0;row[x*4+3]=uchar(value);
    }}return output;
}
QPainterPath Selection::path(QRect documentRect)const{
    if(pixels_.isNull())return vector_;if(documentRect.isEmpty())documentRect=bounds_;documentRect=documentRect.intersected(bounds_);QPainterPath result;if(documentRect.isEmpty())return result;
    for(int top=documentRect.top();top<=documentRect.bottom();top+=128){checkRenderCancellation();const auto part=QRect(documentRect.left(),top,documentRect.width(),128).intersected(documentRect);const auto image=region(part);for(int y=0;y<image.height();++y){int start=-1;const auto *row=image.constScanLine(y);for(int x=0;x<=image.width();++x){const bool on=x<image.width()&&row[x*4+3]>=128;if(on&&start<0)start=x;if(!on&&start>=0){result.addRect(part.x()+start,part.y()+y,x-start,1);start=-1;}}}}return result;
}
QPainterPath Selection::outline(QRect documentRect)const{
    if(pixels_.isNull())return vector_;if(documentRect.isEmpty())documentRect=bounds_;documentRect=documentRect.intersected(bounds_);QPainterPath result;
    for(int top=documentRect.top();!documentRect.isEmpty()&&top<=documentRect.bottom();top+=128){checkRenderCancellation();const auto part=QRect(documentRect.left(),top,documentRect.width(),128).intersected(documentRect);const auto image=region(part.adjusted(-1,-1,1,1));const auto on=[&](int x,int y){return image.constScanLine(y+1)[(x+1)*4+3]>=128;};const auto line=[&](int x,int y,int dx,int dy){result.moveTo(part.x()+x,part.y()+y);result.lineTo(part.x()+x+dx,part.y()+y+dy);};for(int y=0;y<part.height();++y)for(int x=0;x<part.width();++x)if(on(x,y)){if(!on(x,y-1))line(x,y,1,0);if(!on(x,y+1))line(x,y+1,1,0);if(!on(x-1,y))line(x,y,0,1);if(!on(x+1,y))line(x+1,y,0,1);}}return result;
}
Selection Selection::combined(const Selection &other,const QString &mode,QSize documentSize,std::shared_ptr<PagePool> pool)const{
    if(!QStringList{s("replace"),s("add"),s("subtract"),s("intersect")}.contains(mode))throw std::runtime_error("Unknown selection combination");
    const QRect document({},documentSize);
    if(pixels_.isNull()&&other.pixels_.isNull()){
        Selection result;if(mode==s("replace"))result.vector_=other.vector_;else if(mode==s("add"))result.vector_=vector_.united(other.vector_);else if(mode==s("subtract"))result.vector_=vector_.subtracted(other.vector_);else result.vector_=vector_.intersected(other.vector_);QPainterPath clip;clip.addRect(document);result.vector_=result.vector_.intersected(clip);result.bounds_=result.vector_.boundingRect().toAlignedRect();return result;
    }
    auto bounds=(mode==s("replace")?other.bounds_:mode==s("subtract")?bounds_:mode==s("intersect")?bounds_.intersected(other.bounds_):bounds_.united(other.bounds_)).intersected(document);if(bounds.isEmpty())return {};
    TiledImage output(bounds.width(),bounds.height(),std::move(pool));for(int y=bounds.top();y<=bounds.bottom();y+=512)for(int x=bounds.left();x<=bounds.right();x+=512){checkRenderCancellation();const auto part=QRect(x,y,512,512).intersected(bounds);auto a=region(part),b=other.region(part);for(int yy=0;yy<part.height();++yy){auto *dst=b.scanLine(yy);const auto *src=a.constScanLine(yy);for(int xx=0;xx<part.width();++xx){const int aa=src[xx*4+3],bb=dst[xx*4+3];const int value=mode==s("add")?std::max(aa,bb):mode==s("subtract")?std::max(0,aa-bb):mode==s("intersect")?std::min(aa,bb):bb;dst[xx*4]=dst[xx*4+1]=dst[xx*4+2]=value?255:0;dst[xx*4+3]=uchar(value);}}output.replaceRegion(part.topLeft()-bounds.topLeft(),b);}return fromAlpha(std::move(output),bounds.topLeft());
}
QByteArray colorSelection(const QImage &input,const std::vector<QPointF> &seeds,int tolerance,bool contiguous,const std::function<bool()> &cancelled){
    if(input.isNull()||input.width()>16384||input.height()>16384)throw std::runtime_error("Selection source size is invalid");const qint64 count=qint64(input.width())*input.height();if(count*10+8LL*1024*1024>512LL*1024*1024)throw std::runtime_error("Color selection exceeds its working memory budget");
    const auto image=input.convertToFormat(QImage::Format_RGBA8888);QByteArray mask(count,0),seen(count,0);std::vector<quint32> queue;queue.reserve(size_t(count));tolerance=std::clamp(tolerance,0,255);const int w=image.width(),h=image.height();const auto check=[&]{if(cancelled&&cancelled())throw std::runtime_error("Selection cancelled");};
    for(const auto &seed:seeds){check();if(!std::isfinite(seed.x())||!std::isfinite(seed.y()))throw std::runtime_error("Selection seed is invalid");const int x=int(std::clamp(std::floor(seed.x()+.5),0.,double(w-1))),y=int(std::clamp(std::floor(seed.y()+.5),0.,double(h-1)));const auto *base=image.constScanLine(y)+x*4;const auto matches=[&](quint32 at){const auto *p=image.constScanLine(int(at)/w)+(int(at)%w)*4;return std::abs(int(p[3])-base[3])<=tolerance&&(base[3]==0||std::max({std::abs(int(p[0])-base[0]),std::abs(int(p[1])-base[1]),std::abs(int(p[2])-base[2])})<=tolerance);};
        if(!contiguous){for(quint32 i=0;i<quint32(count);++i){if((i&4095)==0)check();if(matches(i))mask[i]=char(255);}continue;}
        const quint32 start=quint32(y*w+x);if(mask[start])continue;seen.fill(0);queue.clear();queue.push_back(start);seen[start]=1;for(size_t head=0;head<queue.size();++head){if((head&4095)==0)check();const auto i=queue[head];if(!matches(i))continue;mask[i]=char(255);const int xx=int(i)%w;for(const qint64 next:{xx?qint64(i)-1:-1,xx<w-1?qint64(i)+1:-1,i>=quint32(w)?qint64(i)-w:-1,qint64(i)+w<count?qint64(i)+w:-1})if(next>=0&&!seen[next]){seen[next]=1;queue.push_back(quint32(next));}}}
    return mask;
}
Selection modifySelectionMask(const Selection &input,QSize documentSize,const QString &operation,int radius,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    const RenderCancellationScope scope(cancelled);
    checkRenderCancellation();
    if(!pool)pool=std::make_shared<PagePool>();
    const QRect document({},documentSize);
    if(document.isEmpty())return {};
    if(operation==s("invert"))return Selection(document).combined(input,s("subtract"),documentSize,std::move(pool));
    if(input.isEmpty())return input;
    if(operation==s("feather")){
        radius=std::clamp(radius,1,250);
        const double sigma=double(radius);
        const int halo=canvasBlurRadius(sigma);
        const auto bounds=input.bounds().adjusted(-halo,-halo,halo,halo).intersected(document);
        if(bounds.isEmpty())return {};
        TiledImage result(bounds.width(),bounds.height(),std::move(pool));
        for(int y=0;y<bounds.height();y+=256)for(int x=0;x<bounds.width();x+=256){
            checkRenderCancellation();
            const QRect tile=QRect(x,y,256,256).intersected(QRect({},bounds.size()));
            const QRect world=tile.translated(bounds.topLeft());
            auto image=canvasBlur(input.region(world.adjusted(-halo,-halo,halo,halo)),sigma).copy(halo,halo,tile.width(),tile.height()).convertToFormat(QImage::Format_RGBA8888);
            for(int yy=0;yy<image.height();++yy){auto *row=image.scanLine(yy);for(int xx=0;xx<image.width();++xx){const uchar a=row[xx*4+3];row[xx*4]=row[xx*4+1]=row[xx*4+2]=a?255:0;}}
            result.replaceRegion(tile.topLeft(),image);
        }
        return Selection::fromAlpha(std::move(result),bounds.topLeft());
    }
    if(operation==s("border")){
        radius=std::clamp(radius,1,250);
        const int outerR=(radius+1)/2,innerR=radius/2;
        const auto bounds=input.bounds().adjusted(-outerR,-outerR,outerR,outerR).intersected(document);
        if(bounds.isEmpty())return {};
        TiledImage result(bounds.width(),bounds.height(),std::move(pool));
        for(int y=0;y<bounds.height();y+=256)for(int x=0;x<bounds.width();x+=256){
            checkRenderCancellation();
            const QRect tile=QRect(x,y,256,256).intersected(QRect({},bounds.size()));
            const QImage src=input.region(tile.translated(bounds.topLeft()).adjusted(-outerR,-outerR,outerR,outerR));
            QImage output(tile.size(),QImage::Format_RGBA8888);output.fill(Qt::transparent);
            const int w=src.width(),h=src.height();
            std::vector<uchar> hMax(size_t(w)*h,0),hMin(size_t(w)*h,255);
            for(int yy=0;yy<h;++yy){
                const uchar *row=src.constScanLine(yy);
                for(int xx=outerR;xx<w-outerR;++xx){
                    uchar hi=0,lo=255;
                    for(int dx=-outerR;dx<=outerR;++dx){const uchar a=row[(xx+dx)*4+3];if(a>hi)hi=a;if(std::abs(dx)<=innerR&&a<lo)lo=a;}
                    hMax[size_t(yy)*w+xx]=hi;
                    hMin[size_t(yy)*w+xx]=innerR>0?lo:row[xx*4+3];
                }
            }
            for(int yy=0;yy<tile.height();++yy){
                uchar *dstRow=output.scanLine(yy);
                for(int xx=0;xx<tile.width();++xx){
                    uchar hi=0,lo=255;
                    const int cx=xx+outerR,cy=yy+outerR;
                    for(int dy=-outerR;dy<=outerR;++dy){
                        const size_t idx=size_t(cy+dy)*w+cx;
                        if(hMax[idx]>hi)hi=hMax[idx];
                        if(std::abs(dy)<=innerR&&hMin[idx]<lo)lo=hMin[idx];
                    }
                    const int innerVal=innerR>0?int(lo):int(src.constScanLine(cy)[cx*4+3]);
                    const int value=std::max(0,int(hi)-innerVal);
                    uchar *pixel=dstRow+xx*4;pixel[0]=pixel[1]=pixel[2]=value?255:0;pixel[3]=uchar(value);
                }
            }
            result.replaceRegion(tile.topLeft(),output);
        }
        return Selection::fromAlpha(std::move(result),bounds.topLeft());
    }
    if(!QStringList{s("expand"),s("contract"),s("smooth")}.contains(operation))throw std::runtime_error("Unknown selection operation");
    radius=std::clamp(radius,1,operation==s("smooth")?64:250);
    const auto bounds=(operation==s("contract")?input.bounds():input.bounds().adjusted(-radius,-radius,radius,radius)).intersected(document);
    if(bounds.isEmpty())return {};
    TiledImage result(bounds.width(),bounds.height(),std::move(pool));
    for(int y=0;y<bounds.height();y+=256)for(int x=0;x<bounds.width();x+=256){
        checkRenderCancellation();
        const QRect tile=QRect(x,y,256,256).intersected(QRect({},bounds.size()));
        const auto src=input.region(tile.translated(bounds.topLeft()).adjusted(-radius,-radius,radius,radius));
        QImage output(tile.size(),QImage::Format_RGBA8888);output.fill(Qt::transparent);
        const int w=src.width(),h=src.height(),n=radius*2+1;std::vector<int> horizontal(size_t(w)*h);
        for(int yy=0;yy<h;++yy){
            const uchar *row=src.constScanLine(yy);
            for(int xx=radius;xx<w-radius;++xx){
                int value=operation==s("contract")?255:0;
                for(int dx=-radius;dx<=radius;++dx){
                    const int a=row[(xx+dx)*4+3];
                    if(operation==s("expand"))value=std::max(value,a);
                    else if(operation==s("contract"))value=std::min(value,a);
                    else value+=a;
                }
                horizontal[size_t(yy)*w+xx]=(operation==s("expand")||operation==s("contract"))?value:value/n;
            }
        }
        for(int yy=0;yy<tile.height();++yy){
            uchar *dstRow=output.scanLine(yy);
            for(int xx=0;xx<tile.width();++xx){
                int value=operation==s("contract")?255:0;
                for(int dy=0;dy<n;++dy){
                    const int a=horizontal[size_t(yy+dy)*w+xx+radius];
                    if(operation==s("expand"))value=std::max(value,a);
                    else if(operation==s("contract"))value=std::min(value,a);
                    else value+=a;
                }
                if(operation!=s("expand")&&operation!=s("contract"))value/=n;
                if(operation==s("smooth"))value=value>=128?255:0;
                uchar *pixel=dstRow+xx*4;pixel[0]=pixel[1]=pixel[2]=value?255:0;pixel[3]=uchar(value);
            }
        }
        result.replaceRegion(tile.topLeft(),output);
    }
    return Selection::fromAlpha(std::move(result),bounds.topLeft());
}

QByteArray colorRangeMask(const QImage &source,const ColorRangeOptions &options,const std::function<bool()> &cancelled){
    if(source.isNull()||source.width()<=0||source.height()<=0)return {};
    const QImage rgba=source.format()==QImage::Format_RGBA8888?source:source.convertToFormat(QImage::Format_RGBA8888);
    const int w=rgba.width(),h=rgba.height();
    QByteArray out(w*h,Qt::Uninitialized);
    const QString preset=options.preset.isEmpty()?s("sampled"):options.preset;
    const int fuzzInt=std::clamp(options.fuzziness,0,200);
    const double fuzz=double(fuzzInt);
    const double soft=std::clamp(fuzz/200.,0.05,1.);
    std::vector<QColor> samples=options.samples;
    if(preset==s("sampled")&&samples.empty())samples.push_back(Qt::white);
    auto smoothstep=[](double edge0,double edge1,double x){
        if(std::abs(edge1-edge0)<1e-9)return x>=edge1?1.:0.;
        const double t=std::clamp((x-edge0)/(edge1-edge0),0.,1.);
        return t*t*(3.-2.*t);
    };
    const bool isHue=QStringList{s("reds"),s("yellows"),s("greens"),s("cyans"),s("blues"),s("magentas")}.contains(preset);
    double targetHue=0.;
    if(preset==s("yellows"))targetHue=60.;
    else if(preset==s("greens"))targetHue=120.;
    else if(preset==s("cyans"))targetHue=180.;
    else if(preset==s("blues"))targetHue=240.;
    else if(preset==s("magentas"))targetHue=300.;
    const double hueHalf=20.+(fuzz/200.)*45.;
    for(int y=0;y<h;++y){
        if(cancelled&&(y&15)==0&&cancelled())throw std::runtime_error("Cancelled");
        const uchar *row=rgba.constScanLine(y);
        uchar *dst=reinterpret_cast<uchar *>(out.data())+size_t(y)*w;
        for(int x=0;x<w;++x){
            const uchar *p=row+x*4;
            const double alpha=p[3]/255.;
            double match=0.;
            if(alpha>0.){
                const double r=p[0],g=p[1],b=p[2];
                if(preset==s("sampled")){
                    double bestDist=1e9;
                    for(const auto &sample:samples){
                        const double dr=r-sample.red(),dg=g-sample.green(),db=b-sample.blue();
                        const double dist=std::sqrt(0.30*dr*dr+0.59*dg*dg+0.11*db*db);
                        if(dist<bestDist)bestDist=dist;
                    }
                    if(fuzzInt==0)match=bestDist<=1.5?1.:0.;
                    else match=1.-smoothstep(fuzz*0.45,fuzz*1.25,bestDist);
                }else if(preset==s("highlights")){
                    const double lum=(0.2126*r+0.7152*g+0.0722*b)/255.;
                    const double thr=1.-0.45*soft;
                    match=smoothstep(thr-0.25*soft,thr+0.12*soft,lum);
                }else if(preset==s("shadows")){
                    const double lum=(0.2126*r+0.7152*g+0.0722*b)/255.;
                    const double inv=1.-lum;
                    const double thr=1.-0.45*soft;
                    match=smoothstep(thr-0.25*soft,thr+0.12*soft,inv);
                }else if(preset==s("midtones")){
                    const double lum=(0.2126*r+0.7152*g+0.0722*b)/255.;
                    const double dist=std::abs(lum-0.5);
                    const double radius=0.12+0.28*soft;
                    match=1.-smoothstep(radius*0.45,radius*1.25,dist);
                }else if(isHue){
                    const double rn=r/255.,gn=g/255.,bn=b/255.;
                    const double cmax=std::max({rn,gn,bn}),cmin=std::min({rn,gn,bn}),delta=cmax-cmin;
                    const double sat=cmax>1e-6?delta/cmax:0.;
                    double hue=0.;
                    if(delta>1e-6){
                        if(cmax==rn)hue=60.*std::fmod((gn-bn)/delta+6.,6.);
                        else if(cmax==gn)hue=60.*((bn-rn)/delta+2.);
                        else hue=60.*((rn-gn)/delta+4.);
                    }
                    const double rawDh=std::abs(hue-targetHue);
                    const double dh=std::min(rawDh,360.-rawDh);
                    const double hW=1.-smoothstep(hueHalf*0.5,hueHalf+18.,dh);
                    const double sW=smoothstep(0.08,0.32,sat);
                    const double vW=smoothstep(0.05,0.20,cmax);
                    match=hW*sW*vW;
                }
                match*=alpha;
            }
            if(options.invert)match=1.-match;
            dst[x]=uchar(std::clamp(qRound(match*255.),0,255));
        }
    }
    return out;
}

namespace {
QImage toMaskGray(const QImage &input){
    if(input.isNull())return {};
    if(input.format()==QImage::Format_Grayscale8)return input.copy();
    if(input.format()==QImage::Format_Alpha8){
        QImage out(input.size(),QImage::Format_Grayscale8);
        for(int y=0;y<input.height();++y)std::memcpy(out.scanLine(y),input.constScanLine(y),size_t(input.width()));
        return out;
    }
    const QImage rgba=input.format()==QImage::Format_RGBA8888?input:input.convertToFormat(QImage::Format_RGBA8888);
    QImage out(rgba.size(),QImage::Format_Grayscale8);
    for(int y=0;y<rgba.height();++y){
        const uchar *src=rgba.constScanLine(y);
        uchar *dst=out.scanLine(y);
        for(int x=0;x<rgba.width();++x)dst[x]=src[x*4+3];
    }
    return out;
}
void boxBlurGray(std::vector<float> &buf,std::vector<float> &tmp,int w,int h,int radius,const std::function<bool()> &cancelled){
    if(radius<=0||w<=0||h<=0)return;
    const double inv=1./double(radius*2+1);
    for(int y=0;y<h;++y){
        if(cancelled&&(y&31)==0&&cancelled())throw std::runtime_error("Cancelled");
        const float *row=buf.data()+size_t(y)*w;
        float *out=tmp.data()+size_t(y)*w;
        double sum=0.;
        for(int k=-radius;k<=radius;++k)sum+=row[std::clamp(k,0,w-1)];
        for(int x=0;x<w;++x){
            out[x]=float(sum*inv);
            const int rm=std::clamp(x-radius,0,w-1);
            const int ad=std::clamp(x+radius+1,0,w-1);
            sum+=row[ad]-row[rm];
        }
    }
    for(int x=0;x<w;++x){
        if(cancelled&&(x&63)==0&&cancelled())throw std::runtime_error("Cancelled");
        double sum=0.;
        for(int k=-radius;k<=radius;++k)sum+=tmp[size_t(std::clamp(k,0,h-1))*w+x];
        for(int y=0;y<h;++y){
            buf[size_t(y)*w+x]=float(sum*inv);
            const int rm=std::clamp(y-radius,0,h-1);
            const int ad=std::clamp(y+radius+1,0,h-1);
            sum+=tmp[size_t(ad)*w+x]-tmp[size_t(rm)*w+x];
        }
    }
}
void morphGray(std::vector<float> &buf,std::vector<float> &tmp,int w,int h,int radius,bool dilate,const std::function<bool()> &cancelled){
    if(radius<=0||w<=0||h<=0)return;
    for(int y=0;y<h;++y){
        if(cancelled&&(y&31)==0&&cancelled())throw std::runtime_error("Cancelled");
        const float *row=buf.data()+size_t(y)*w;
        float *out=tmp.data()+size_t(y)*w;
        for(int x=0;x<w;++x){
            float best=dilate?0.f:255.f;
            const int x0=std::max(0,x-radius),x1=std::min(w-1,x+radius);
            for(int xx=x0;xx<=x1;++xx)best=dilate?std::max(best,row[xx]):std::min(best,row[xx]);
            out[x]=best;
        }
    }
    for(int y=0;y<h;++y){
        if(cancelled&&(y&31)==0&&cancelled())throw std::runtime_error("Cancelled");
        const int y0=std::max(0,y-radius),y1=std::min(h-1,y+radius);
        float *out=buf.data()+size_t(y)*w;
        for(int x=0;x<w;++x){
            float best=dilate?0.f:255.f;
            for(int yy=y0;yy<=y1;++yy){
                const float v=tmp[size_t(yy)*w+x];
                best=dilate?std::max(best,v):std::min(best,v);
            }
            out[x]=best;
        }
    }
}
}

QImage refineMaskAlpha(const QImage &maskInput,const RefineEdgeOptions &options,const std::function<bool()> &cancelled){
    const QImage gray=toMaskGray(maskInput);
    if(gray.isNull())return {};
    const int w=gray.width(),h=gray.height();
    std::vector<float> buf(size_t(w)*h),tmp(size_t(w)*h);
    for(int y=0;y<h;++y){
        const uchar *src=gray.constScanLine(y);
        float *dst=buf.data()+size_t(y)*w;
        for(int x=0;x<w;++x)dst[x]=float(src[x]);
    }
    const int smoothR=std::clamp(options.smooth,0,32);
    if(smoothR>0){
        boxBlurGray(buf,tmp,w,h,smoothR,cancelled);
        boxBlurGray(buf,tmp,w,h,std::max(1,smoothR/2),cancelled);
        for(float &v:buf)v=std::clamp((v-127.5f)*2.2f+127.5f,0.f,255.f);
    }
    const int shiftPct=std::clamp(options.shiftEdge,-100,100);
    if(shiftPct!=0){
        const int shiftR=std::clamp(qRound(std::abs(shiftPct)*0.16),1,16);
        morphGray(buf,tmp,w,h,shiftR,shiftPct>0,cancelled);
    }
    const int featherR=std::clamp(qRound(options.feather),0,64);
    if(featherR>0){
        const int r1=std::max(1,featherR);
        const int r2=std::max(1,qRound(featherR*0.7));
        boxBlurGray(buf,tmp,w,h,r1,cancelled);
        boxBlurGray(buf,tmp,w,h,r2,cancelled);
        boxBlurGray(buf,tmp,w,h,r2,cancelled);
    }
    const int contrastPct=std::clamp(options.contrast,0,100);
    if(contrastPct>0){
        const float k=1.f+(contrastPct/100.f)*9.f;
        for(float &v:buf)v=std::clamp((v-127.5f)*k+127.5f,0.f,255.f);
    }
    QImage out(w,h,QImage::Format_Grayscale8);
    for(int y=0;y<h;++y){
        const float *src=buf.data()+size_t(y)*w;
        uchar *dst=out.scanLine(y);
        for(int x=0;x<w;++x)dst[x]=uchar(std::clamp(qRound(src[x]),0,255));
    }
    return out;
}

Selection refineSelectionMask(const Selection &input,QSize documentSize,const RefineEdgeOptions &options,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    if(input.isEmpty()||documentSize.isEmpty())return {};
    const int smooth=std::clamp(options.smooth,0,32);
    const int pad=smooth+(smooth?std::max(1,smooth/2):0)+std::clamp(qRound(std::abs(options.shiftEdge)*0.16),0,16)+std::clamp(qRound(options.feather),0,64)*3+4;
    const QRect work=input.bounds().adjusted(-pad,-pad,pad,pad).intersected(QRect({},documentSize));
    if(work.isEmpty())return {};
    TiledImage tiles(work.width(),work.height(),pool);
    bool any=false;
    for(int y=work.y();y<=work.bottom();y+=512)for(int x=work.x();x<=work.right();x+=512){
        if(cancelled&&cancelled())throw std::runtime_error("Cancelled");
        const auto tile=QRect(x,y,512,512).intersected(work);
        const auto expanded=tile.adjusted(-pad,-pad,pad,pad).intersected(work);
        const QImage refined=refineMaskAlpha(input.region(expanded),options,cancelled);
        const auto offset=tile.topLeft()-expanded.topLeft();
        QImage rgba(tile.size(),QImage::Format_RGBA8888);
        if(refined.isNull()||rgba.isNull())throw std::runtime_error("Cannot allocate edge tile");
        for(int row=0;row<tile.height();++row){
            const auto *src=refined.constScanLine(row+offset.y())+offset.x();
            auto *dst=rgba.scanLine(row);
            for(int col=0;col<tile.width();++col){
                const uchar a=src[col];any|=a!=0;
                dst[0]=dst[1]=dst[2]=a?255:0;dst[3]=a;dst+=4;
            }
        }
        tiles.replaceRegion(tile.topLeft()-work.topLeft(),rgba);
    }
    if(!any)return {};
    return Selection::fromAlpha(std::move(tiles),work.topLeft());
}

QImage decontaminateEdgePixels(const QImage &source,const QImage &maskInput,int amount,const std::function<bool()> &cancelled){
    if(source.isNull())return {};
    const int amt=std::clamp(amount,0,100);
    QImage out=source.format()==QImage::Format_RGBA8888?source.copy():source.convertToFormat(QImage::Format_RGBA8888);
    if(amt<=0)return out;
    const QImage gray=toMaskGray(maskInput);
    if(gray.size()!=out.size())return out;
    const int w=out.width(),h=out.height();
    const QImage srcCopy=out.copy();
    const double amtNorm=amt/100.;
    constexpr int radius=6;
    for(int y=0;y<h;++y){
        if(cancelled&&(y&15)==0&&cancelled())throw std::runtime_error("Cancelled");
        const uchar *mRow=gray.constScanLine(y);
        const uchar *sRow=srcCopy.constScanLine(y);
        uchar *dRow=out.scanLine(y);
        for(int x=0;x<w;++x){
            const uchar ma=mRow[x];
            if(ma==0||ma>=250)continue;
            const uchar *sp=sRow+x*4;
            if(sp[3]==0)continue;
            double sumR=0.,sumG=0.,sumB=0.,sumW=0.;
            const int y0=std::max(0,y-radius),y1=std::min(h-1,y+radius);
            const int x0=std::max(0,x-radius),x1=std::min(w-1,x+radius);
            for(int yy=y0;yy<=y1;++yy){
                const uchar *nm=gray.constScanLine(yy);
                const uchar *ns=srcCopy.constScanLine(yy);
                const int dy=yy-y;
                for(int xx=x0;xx<=x1;++xx){
                    if(nm[xx]<240)continue;
                    const uchar *np=ns+xx*4;
                    if(np[3]<240)continue;
                    const int dx=xx-x;
                    const int d2=dx*dx+dy*dy;
                    if(d2==0||d2>radius*radius)continue;
                    const double wgt=1./double(d2);
                    sumR+=np[0]*wgt;sumG+=np[1]*wgt;sumB+=np[2]*wgt;sumW+=wgt;
                }
            }
            if(sumW<=0.)continue;
            const double avgR=sumR/sumW,avgG=sumG/sumW,avgB=sumB/sumW;
            const double blend=std::clamp(amtNorm*(1.-ma/255.)*1.25,0.,amtNorm);
            uchar *dp=dRow+x*4;
            dp[0]=uchar(std::clamp(qRound(sp[0]*(1.-blend)+avgR*blend),0,255));
            dp[1]=uchar(std::clamp(qRound(sp[1]*(1.-blend)+avgG*blend),0,255));
            dp[2]=uchar(std::clamp(qRound(sp[2]*(1.-blend)+avgB*blend),0,255));
        }
    }
    return out;
}

QJsonObject encodeSavedSelection(const QString &name,const Selection &selection){
    const QString trimmed=name.trimmed().left(120);
    if(trimmed.isEmpty()||selection.isEmpty())throw std::runtime_error("Cannot save an empty or unnamed selection");
    const QRect b=selection.bounds();
    if(b.width()>16384||b.height()>16384)throw std::runtime_error("选区超出文档尺寸限制。");
    QImage gray(b.size(),QImage::Format_Grayscale8);
    if(gray.isNull())throw std::runtime_error("Cannot allocate saved selection mask");
    for(int y=0;y<b.height();y+=512)for(int x=0;x<b.width();x+=512){
        const auto tile=QRect(x,y,512,512).intersected(QRect({},b.size()));
        const auto part=toMaskGray(selection.region(tile.translated(b.topLeft())));
        for(int row=0;row<tile.height();++row)std::memcpy(gray.scanLine(y+row)+x,part.constScanLine(row),tile.width());
    }
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    if(!gray.save(&buf,"PNG"))throw std::runtime_error("Failed to encode saved selection PNG");
    return QJsonObject{{s("name"),trimmed},{s("x"),b.x()},{s("y"),b.y()},{s("width"),b.width()},{s("height"),b.height()},{s("png"),QString::fromLatin1(png.toBase64())}};
}

Selection decodeSavedSelection(const QJsonObject &entry,std::shared_ptr<PagePool> pool){
    const QByteArray png=QByteArray::fromBase64(entry.value(s("png")).toString().toLatin1());
    QImage gray;
    if(!gray.loadFromData(png,"PNG")||gray.isNull())throw std::runtime_error("Failed to decode saved selection PNG");
    if(gray.size()!=QSize(entry.value(s("width")).toInt(),entry.value(s("height")).toInt()))throw std::runtime_error("Saved selection dimensions changed");
    if(gray.format()!=QImage::Format_Grayscale8)gray=toMaskGray(gray);
    TiledImage rgba(gray.width(),gray.height(),std::move(pool));
    for(int y=0;y<gray.height();y+=512)for(int x=0;x<gray.width();x+=512){
        const QRect part=QRect(x,y,512,512).intersected(gray.rect());
        QImage tile(part.size(),QImage::Format_RGBA8888);
        if(tile.isNull())throw std::runtime_error("Cannot allocate selection tile");
        for(int row=0;row<tile.height();++row){
            const auto *src=gray.constScanLine(y+row)+x;auto *dst=tile.scanLine(row);
            for(int col=0;col<tile.width();++col,dst+=4){
                dst[0]=dst[1]=dst[2]=src[col]?255:0;dst[3]=src[col];
            }
        }
        rgba.replaceRegion(part.topLeft(),tile);
    }
    return Selection::fromAlpha(std::move(rgba),QPoint(entry.value(s("x")).toInt(),entry.value(s("y")).toInt()));
}
}
