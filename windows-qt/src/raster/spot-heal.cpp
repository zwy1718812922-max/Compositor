#include "spot-heal.h"
#include "render/cancellation.h"
#include <QPainter>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace compositor {
namespace {
constexpr int cellSize=8, radius=7;
quint64 key(int x,int y){return (quint64(quint32(x))<<32)|quint32(y);}
QRgb pixel(const QImage &image,int x,int y){return reinterpret_cast<const QRgb *>(image.constScanLine(y))[x];}
std::array<float,3> rgb(QRgb p){return {float(qRed(p)),float(qGreen(p)),float(qBlue(p))};}
}
void SpotHealStroke::add(QPointF from,QPointF to,double previousSize,double size,double hardness,QRect canvas){
    if(!std::isfinite(from.x())||!std::isfinite(from.y())||!std::isfinite(to.x())||!std::isfinite(to.y())||!std::isfinite(previousSize)||!std::isfinite(size)||!std::isfinite(hardness)||size<=0||previousSize<=0)throw std::runtime_error("Invalid spot heal stroke input");
    diameter_=std::max({diameter_,size,previousSize});
    const double extent=std::max(size,previousSize)*.5+2;
    auto area=QRectF(from,to).normalized().adjusted(-extent,-extent,extent,extent).toAlignedRect().intersected(canvas);
    if(area.isEmpty())return;
    auto enlarged=bounds_.isEmpty()?area:bounds_.united(area);
    enlarged=QRect(QPoint((enlarged.left()/64)*64,(enlarged.top()/64)*64),QPoint(((enlarged.right()/64)+1)*64-1,((enlarged.bottom()/64)+1)*64-1)).intersected(canvas);
    if(qint64(enlarged.width())*enlarged.height()>32LL*1024*1024)throw std::runtime_error("Spot heal stroke area exceeds workspace budget");
    if(enlarged!=bounds_){
        QImage mask(enlarged.size(),QImage::Format_Grayscale8);
        QImage result(enlarged.size(),QImage::Format_ARGB32);
        if(mask.isNull()||result.isNull())throw std::runtime_error("Cannot allocate spot heal stroke workspace");
        mask.fill(0);result.fill(Qt::transparent);
        if(!bounds_.isEmpty()){
            const auto offset=bounds_.topLeft()-enlarged.topLeft();
            for(int y=0;y<coverage_.height();++y)std::copy_n(coverage_.constScanLine(y),coverage_.width(),mask.scanLine(y+offset.y())+offset.x());
            QPainter painter(&result);painter.setCompositionMode(QPainter::CompositionMode_Source);painter.drawImage(offset,repaired_);
        }
        coverage_=std::move(mask);repaired_=std::move(result);bounds_=enlarged;
    }
    const double distance=std::hypot(to.x()-from.x(),to.y()-from.y());
    const int steps=std::clamp(int(std::ceil(distance/std::max(1.,std::min(size,previousSize)*.15))),1,16384);
    QRect changed;
    for(int step=0;step<=steps;++step){
        checkRenderCancellation();
        const double t=double(step)/steps,r=std::max(.5,(previousSize+(size-previousSize)*t)*.5);
        const auto center=from+(to-from)*t;
        const auto dab=QRectF(center-QPointF(r+1,r+1),QSizeF(2*r+2,2*r+2)).toAlignedRect().intersected(bounds_);
        // Keep the interior opaque. Softness is limited to the edge, so the
        // blemish does not survive under a mostly transparent replacement.
        const double feather=std::max(1.,r*(1.-std::clamp(hardness,0.,1.))*.25);
        for(int y=dab.top();y<=dab.bottom();++y){auto *row=coverage_.scanLine(y-bounds_.y());for(int x=dab.left();x<=dab.right();++x){
            const double d=std::hypot(x+.5-center.x(),y+.5-center.y());
            const int a=std::clamp(qRound((r-d)/feather*255),0,255);
            if(a>row[x-bounds_.x()]){row[x-bounds_.x()]=uchar(a);changed|=QRect(x,y,1,1);}
        }}
    }
    if(!changed.isEmpty())dirty_|=changed;
}
SpotHealStroke::Result SpotHealStroke::render(const std::function<QImage(QRect)> &sample,QRect canvas){
    Result result;if(dirty_.isEmpty())return result;
    const int padding=std::clamp(qRound(diameter_*2),32,1024);
    const auto sourceRect=bounds_.adjusted(-padding,-padding,padding,padding).intersected(canvas);
    if(qint64(sourceRect.width())*sourceRect.height()>32LL*1024*1024)throw std::runtime_error("Spot heal sample region exceeds workspace budget");
    const auto source=sample(sourceRect).convertToFormat(QImage::Format_ARGB32);
    if(source.isNull())return result;
    const int w=source.width(),h=source.height();
    const int context=std::clamp(qRound(diameter_*.75),radius,32),sampleStep=std::max(2,context/4);
    const auto *sourceData=reinterpret_cast<const QRgb *>(source.constBits());const int sourceStride=source.bytesPerLine()/4;
    const auto *maskData=coverage_.constBits();const int maskStride=coverage_.bytesPerLine();
    auto coverage=[&](int x,int y)->int{return bounds_.contains(x,y)?maskData[size_t(y-bounds_.y())*maskStride+x-bounds_.x()]:0;};
    auto original=[&](int x,int y){return sourceData[size_t(y-sourceRect.y())*sourceStride+x-sourceRect.x()];};
    // Summed exclusion mask makes donor validation constant time. Transparent
    // pixels and every covered part of the stroke are unavailable as donors.
    std::vector<int> integral(size_t(w+1)*(h+1));
    for(int y=0;y<h;++y){checkRenderCancellation();int sum=0;for(int x=0;x<w;++x){sum+=(coverage(x+sourceRect.x(),y+sourceRect.y())>0||qAlpha(pixel(source,x,y))<16);integral[size_t(y+1)*(w+1)+x+1]=integral[size_t(y)*(w+1)+x+1]+sum;}}
    auto valid=[&](QPoint p,int reach=radius){
        const int x=p.x()-sourceRect.x(),y=p.y()-sourceRect.y();
        if(x<reach||y<reach||x+reach>=w||y+reach>=h)return false;
        const int x0=x-reach,y0=y-reach,x1=x+reach+1,y1=y+reach+1;
        return integral[size_t(y1)*(w+1)+x1]-integral[size_t(y0)*(w+1)+x1]-integral[size_t(y1)*(w+1)+x0]+integral[size_t(y0)*(w+1)+x0]==0;
    };
    struct Cell {QPoint center;int known;};std::vector<Cell> cells;
    QRect changed=dirty_;
    for(int y=bounds_.top()/cellSize*cellSize;y<=bounds_.bottom();y+=cellSize){checkRenderCancellation();for(int x=bounds_.left()/cellSize*cellSize;x<=bounds_.right();x+=cellSize){
        const QRect tile(x,y,cellSize,cellSize);bool masked=false;
        for(int yy=std::max(y,bounds_.top());!masked&&yy<=std::min(tile.bottom(),bounds_.bottom());++yy)for(int xx=std::max(x,bounds_.left());xx<=std::min(tile.right(),bounds_.right());++xx)if(coverage(xx,yy)){masked=true;break;}
        if(!masked)continue;
        auto it=matches_.find(key(x/cellSize,y/cellSize));
        const QPoint c(x+cellSize/2,y+cellSize/2);
        if(it!=matches_.end()&&it->valid&&valid(c+it->offset)){
            // Growing coverage does not invalidate a clean correspondence.
            // Reuse it for newly covered pixels; never repeatedly search an
            // overlapping brush disk just because its bounding box changed.
            const auto clipped=tile.intersected(bounds_);
            for(int yy=clipped.top();yy<=clipped.bottom();++yy){auto *row=reinterpret_cast<QRgb *>(repaired_.scanLine(yy-bounds_.y()));for(int xx=clipped.left();xx<=clipped.right();++xx)if(coverage(xx,yy)&&!qAlpha(row[xx-bounds_.x()]))row[xx-bounds_.x()]=original(xx+it->offset.x(),yy+it->offset.y());}
            continue;
        }
        int known=0;
        for(int yy=-context;yy<=context;yy+=sampleStep)for(int xx=-context;xx<=context;xx+=sampleStep)if(sourceRect.contains(c+QPoint(xx,yy))&&!coverage(c.x()+xx,c.y()+yy))++known;
        cells.push_back({c,known});changed|=tile;
    }}
    // Boundary patches first; interior patches inherit good neighboring offsets.
    std::stable_sort(cells.begin(),cells.end(),[](const Cell &a,const Cell &b){return a.known>b.known;});
    for(const auto &cell:cells){
        checkRenderCancellation();const QPoint c=cell.center;const int cx=(c.x()-cellSize/2)/cellSize,cy=(c.y()-cellSize/2)/cellSize;
        struct Sample {QPoint delta;std::array<float,3> color;float weight;};std::vector<Sample> samples;double totalSampleWeight=0;
        for(int dy=-context;dy<=context;dy+=sampleStep)for(int dx=-context;dx<=context;dx+=sampleStep){const QPoint p=c+QPoint(dx,dy);if(!sourceRect.contains(p))continue;
            QRgb value=original(p.x(),p.y());float weight=1;
            if(coverage(p.x(),p.y())){value=pixel(repaired_,p.x()-bounds_.x(),p.y()-bounds_.y());weight=.35f;if(!qAlpha(value))continue;}
            if(qAlpha(value)<16)continue;samples.push_back({{dx,dy},rgb(value),weight});totalSampleWeight+=weight;
        }
        double best=std::numeric_limits<double>::infinity();QPoint donor;bool found=false;
        std::vector<QPoint> neighborOffsets;
        for(const QPoint n:{QPoint(-1,0),QPoint(0,-1),QPoint(1,0),QPoint(0,1)}){const auto match=matches_.value(key(cx+n.x(),cy+n.y()));if(match.valid&&valid(c+match.offset))neighborOffsets.push_back(match.offset);}
        auto tryDonor=[&](QPoint p,int reach=0){
            if(!valid(p,reach?reach:context))return;
            double score=0,weight=0;std::array<double,3> difference{},squares{};
            for(const auto &entry:samples){const auto q=p+entry.delta;if(!sourceRect.contains(q)||coverage(q.x(),q.y()))continue;const auto raw=original(q.x(),q.y());if(qAlpha(raw)<16)continue;const auto color=rgb(raw);for(int k=0;k<3;++k){const double d=color[k]-entry.color[k];difference[k]+=d*entry.weight;squares[k]+=d*d*entry.weight;}weight+=entry.weight;}
            if(!samples.empty()&&weight<totalSampleWeight*.25)return;
            if(weight>0)for(int k=0;k<3;++k)score+=(squares[k]-.85*difference[k]*difference[k]/weight)/weight;
            // Prefer a coherent nearby texture when color/structure scores tie.
            const auto delta=p-c;score+=.00002*(double(delta.x())*delta.x()+double(delta.y())*delta.y());
            if(!neighborOffsets.empty()){double coherence=std::numeric_limits<double>::infinity();for(const auto &offset:neighborOffsets){const auto d=delta-offset;coherence=std::min(coherence,double(d.x())*d.x()+double(d.y())*d.y());}score+=std::min(40.,coherence*.025);}
            if(score<best){best=score;donor=p;found=true;}
        };
        const int search=std::max(padding,std::min(1024,std::max(bounds_.width(),bounds_.height())));
        // Search multiple radii, then refine around the strongest correspondence.
        // This is an original block matcher, not copied GPL implementation code.
        auto searchCandidates=[&](int reach){
            const auto previous=matches_.value(key(cx,cy));if(previous.valid)tryDonor(c+previous.offset,reach);
            for(const QPoint n:{QPoint(-1,0),QPoint(0,-1),QPoint(1,0),QPoint(0,1)}){const auto match=matches_.value(key(cx+n.x(),cy+n.y()));if(match.valid)tryDonor(c+match.offset,reach);}
            for(int ring=cellSize;ring<=search;ring=std::max(ring+1,ring*2))for(int direction=0;direction<16;++direction){const double angle=direction*6.283185307179586/16;tryDonor(c+QPoint(qRound(std::cos(angle)*ring),qRound(std::sin(angle)*ring)),reach);}
            quint32 random=quint32(cx*73856093u)^quint32(cy*19349663u)^0xa341316cu;if(!random)random=0x9e3779b9u;
            auto next=[&](){random^=random<<13;random^=random>>17;random^=random<<5;return random;};
            for(int i=0;i<48;++i)tryDonor(c+QPoint(int(next()%quint32(search*2+1))-search,int(next()%quint32(search*2+1))-search),reach);
            if(found)for(int step=std::max(1,search/4);step>=1;step/=2){const auto seed=donor;for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)tryDonor(seed+QPoint(dx*step,dy*step),reach);}
        };
        searchCandidates(context);
        if(!found&&context>radius)searchCandidates(radius);
        auto &match=matches_[key(cx,cy)];match.valid=found;
        const auto tile=QRect(c-QPoint(cellSize/2,cellSize/2),QSize(cellSize,cellSize)).intersected(bounds_);
        if(!found){for(int y=tile.top();y<=tile.bottom();++y){auto *row=reinterpret_cast<QRgb *>(repaired_.scanLine(y-bounds_.y()));for(int x=tile.left();x<=tile.right();++x)if(coverage(x,y))row[x-bounds_.x()]=0;}continue;}
        match.offset=donor-c;match.donor=QRect(donor-QPoint(context,context),QSize(2*context+1,2*context+1));++result.matched;
        for(int y=tile.top();y<=tile.bottom();++y){auto *row=reinterpret_cast<QRgb *>(repaired_.scanLine(y-bounds_.y()));for(int x=tile.left();x<=tile.right();++x)if(coverage(x,y))row[x-bounds_.x()]=original(x+match.offset.x(),y+match.offset.y());}
    }
    // Solve only the changed region plus a small collar. Source gradients, not
    // discontinuities between copied blocks, drive the reconstruction.
    changed=changed.adjusted(-16,-16,16,16).intersected(bounds_);
    const int rw=changed.width(),rh=changed.height();
    std::vector<std::array<float,3>> values(size_t(rw)*rh),rhs(values.size());std::vector<uchar> active(values.size());
    constexpr float screen=.04f;
    for(int y=0;y<rh;++y){checkRenderCancellation();for(int x=0;x<rw;++x){const QPoint p=changed.topLeft()+QPoint(x,y);const auto i=size_t(y)*rw+x;
        const auto match=matches_.value(key(p.x()/cellSize,p.y()/cellSize));const auto old=pixel(repaired_,p.x()-bounds_.x(),p.y()-bounds_.y());
        active[i]=coverage(p.x(),p.y())&&match.valid&&qAlpha(old)>0;
        values[i]=rgb(active[i]?old:original(p.x(),p.y()));
        if(!active[i])continue;
        const auto center=rgb(original(p.x()+match.offset.x(),p.y()+match.offset.y()));
        for(int k=0;k<3;++k)rhs[i][k]=screen*center[k];
        for(const QPoint d:{QPoint(-1,0),QPoint(1,0),QPoint(0,-1),QPoint(0,1)}){
            const auto neighbor=rgb(original(p.x()+match.offset.x()+d.x(),p.y()+match.offset.y()+d.y()));
            const auto q=p+d;const auto adjacent=matches_.value(key(q.x()/cellSize,q.y()/cellSize));
            const bool paired=coverage(q.x(),q.y())&&adjacent.valid&&sourceRect.contains(p+adjacent.offset);
            const auto otherCenter=paired?rgb(original(p.x()+adjacent.offset.x(),p.y()+adjacent.offset.y())):center;
            const auto otherNeighbor=paired?rgb(original(q.x()+adjacent.offset.x(),q.y()+adjacent.offset.y())):neighbor;
            for(int k=0;k<3;++k)rhs[i][k]+=(center[k]-neighbor[k]+otherCenter[k]-otherNeighbor[k])*.5f;
        }
    }}
    for(int iteration=0;iteration<100;++iteration){checkRenderCancellation();float maximum=0;
        for(int parity=0;parity<2;++parity)for(int y=0;y<rh;++y)for(int x=(y+parity)&1;x<rw;x+=2){const auto i=size_t(y)*rw+x;if(!active[i])continue;auto sum=rhs[i];const QPoint p=changed.topLeft()+QPoint(x,y);
            for(const QPoint d:{QPoint(-1,0),QPoint(1,0),QPoint(0,-1),QPoint(0,1)}){const int xx=x+d.x(),yy=y+d.y();std::array<float,3> neighbor;
                if(xx>=0&&xx<rw&&yy>=0&&yy<rh)neighbor=values[size_t(yy)*rw+xx];
                else{auto q=p+d;q.setX(std::clamp(q.x(),sourceRect.left(),sourceRect.right()));q.setY(std::clamp(q.y(),sourceRect.top(),sourceRect.bottom()));const auto restored=bounds_.contains(q)&&coverage(q.x(),q.y())?pixel(repaired_,q.x()-bounds_.x(),q.y()-bounds_.y()):QRgb(0);neighbor=rgb(qAlpha(restored)?restored:original(q.x(),q.y()));}
                for(int k=0;k<3;++k)sum[k]+=neighbor[k];
            }
            for(int k=0;k<3;++k){const float delta=(sum[k]/(4+screen)-values[i][k])*1.65f;values[i][k]+=delta;maximum=std::max(maximum,std::abs(delta));}
        }
        if(maximum<.08f)break;
    }
    result.bounds=changed;result.pixels=QImage(changed.size(),QImage::Format_ARGB32_Premultiplied);if(result.pixels.isNull())throw std::runtime_error("Cannot allocate spot heal output");result.pixels.fill(Qt::transparent);
    for(int y=0;y<rh;++y){auto *row=reinterpret_cast<QRgb *>(result.pixels.scanLine(y));auto *restored=reinterpret_cast<QRgb *>(repaired_.scanLine(y+changed.y()-bounds_.y()));for(int x=0;x<rw;++x){const auto i=size_t(y)*rw+x;if(!active[i])continue;const QPoint p=changed.topLeft()+QPoint(x,y);const auto color=qRgba(std::clamp(qRound(values[i][0]),0,255),std::clamp(qRound(values[i][1]),0,255),std::clamp(qRound(values[i][2]),0,255),255);restored[p.x()-bounds_.x()]=color;const int a=coverage(p.x(),p.y())*qAlpha(original(p.x(),p.y()))/255;row[x]=qPremultiply((color&0x00ffffffu)|(quint32(a)<<24));}}
    dirty_={};return result;
}
}
