#include "spot-heal.h"
#include "render/cancellation.h"
#include <QPainter>
#include <QThread>
#include <algorithm>
#include <array>
#include <atomic>
#include <barrier>
#include <cmath>
#include <limits>
#include <thread>
#include <vector>

namespace compositor {
namespace {
constexpr int cellSize=8, radius=7;
quint64 key(int x,int y){return (quint64(quint32(x))<<32)|quint32(y);}
QRgb pixel(const QImage &image,int x,int y){return reinterpret_cast<const QRgb *>(image.constScanLine(y))[x];}
std::array<float,3> rgb(QRgb p){return {float(qRed(p)),float(qGreen(p)),float(qBlue(p))};}
int workerCountFor(size_t workItems,size_t minPerThread){
    if(workItems<minPerThread*2)return 1;
    const int hw=std::clamp(QThread::idealThreadCount(),1,8);
    return std::min<int>(hw,int(workItems/minPerThread));
}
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
    int changedLeft=std::numeric_limits<int>::max(),changedTop=std::numeric_limits<int>::max();
    int changedRight=std::numeric_limits<int>::min(),changedBottom=std::numeric_limits<int>::min();
    for(int step=0;step<=steps;++step){
        checkRenderCancellation();
        const double t=double(step)/steps,r=std::max(.5,(previousSize+(size-previousSize)*t)*.5);
        const auto center=from+(to-from)*t;
        const auto dab=QRectF(center-QPointF(r+1,r+1),QSizeF(2*r+2,2*r+2)).toAlignedRect().intersected(bounds_);
        // Keep the interior opaque. Softness is limited to the edge, so the
        // blemish does not survive under a mostly transparent replacement.
        const double feather=std::max(1.,r*(1.-std::clamp(hardness,0.,1.))*.25);
        const double invFeather255=255./feather;
        const double rSq=r*r;
        const double innerR=std::max(0.,r-feather),innerSq=innerR*innerR;
        const int bx=bounds_.x(),by=bounds_.y();
        for(int y=dab.top();y<=dab.bottom();++y){
            auto *row=coverage_.scanLine(y-by);
            const double dy=y+.5-center.y(),dySq=dy*dy;
            if(dySq>=rSq)continue;
            const double dxMax=std::sqrt(rSq-dySq);
            const int xStart=std::max(dab.left(),int(std::floor(center.x()-dxMax-.5)));
            const int xEnd=std::min(dab.right(),int(std::ceil(center.x()+dxMax-.5)));
            for(int x=xStart;x<=xEnd;++x){
                const double dx=x+.5-center.x(),dSq=dx*dx+dySq;
                if(dSq>=rSq)continue;
                const int a=dSq<=innerSq?255:std::clamp(qRound((r-std::sqrt(dSq))*invFeather255),0,255);
                uchar &cell=row[x-bx];
                if(a>cell){
                    cell=uchar(a);
                    if(x<changedLeft)changedLeft=x;
                    if(x>changedRight)changedRight=x;
                    if(y<changedTop)changedTop=y;
                    if(y>changedBottom)changedBottom=y;
                }
            }
        }
    }
    if(changedLeft<=changedRight&&changedTop<=changedBottom)dirty_|=QRect(QPoint(changedLeft,changedTop),QPoint(changedRight,changedBottom));
}
SpotHealStroke::Result SpotHealStroke::render(const std::function<QImage(QRect)> &sample,QRect canvas){
    Result result;if(dirty_.isEmpty())return result;
    const int padding=std::clamp(qRound(diameter_*2),32,1024);
    const auto sourceRect=bounds_.adjusted(-padding,-padding,padding,padding).intersected(canvas);
    if(qint64(sourceRect.width())*sourceRect.height()>32LL*1024*1024)throw std::runtime_error("Spot heal sample region exceeds workspace budget");
    const auto source=sample(sourceRect).convertToFormat(QImage::Format_ARGB32);
    if(source.isNull())return result;
    const int w=source.width(),h=source.height();
    const int sx=sourceRect.x(),sy=sourceRect.y(),bx=bounds_.x(),by=bounds_.y();
    const int bw=bounds_.width(),bh=bounds_.height();
    const int context=std::clamp(qRound(diameter_*.75),radius,32),sampleStep=std::max(2,context/4);
    const auto *sourceData=reinterpret_cast<const QRgb *>(source.constBits());const int sourceStride=source.bytesPerLine()/4;
    const auto *maskData=coverage_.constBits();const int maskStride=coverage_.bytesPerLine();
    auto *repairedData=reinterpret_cast<QRgb *>(repaired_.bits());const int repairedStride=repaired_.bytesPerLine()/4;
    auto coverage=[&](int x,int y)->int{return (unsigned(x-bx)<unsigned(bw)&&unsigned(y-by)<unsigned(bh))?maskData[size_t(y-by)*maskStride+(x-bx)]:0;};
    auto original=[&](int x,int y){return sourceData[size_t(y-sy)*sourceStride+(x-sx)];};
    // Summed exclusion mask makes donor validation constant time. Transparent
    // pixels and every covered part of the stroke are unavailable as donors.
    std::vector<int> integral(size_t(w+1)*(h+1));
    const int intStride=w+1;
    for(int y=0;y<h;++y){
        if((y&31)==0)checkRenderCancellation();
        const int wy=y+sy;
        const bool yInBounds=unsigned(wy-by)<unsigned(bh);
        const uchar *maskRow=yInBounds?maskData+size_t(wy-by)*maskStride:nullptr;
        const QRgb *srcRow=sourceData+size_t(y)*sourceStride;
        const int *prevInt=integral.data()+size_t(y)*intStride;
        int *curInt=integral.data()+size_t(y+1)*intStride;
        int sum=0;
        for(int x=0;x<w;++x){
            const int wx=x+sx;
            const bool cov=yInBounds&&unsigned(wx-bx)<unsigned(bw)&&maskRow[wx-bx]>0;
            sum+=(cov||qAlpha(srcRow[x])<16);
            curInt[x+1]=prevInt[x+1]+sum;
        }
    }
    auto valid=[&](QPoint p,int reach=radius){
        const int x=p.x()-sx,y=p.y()-sy;
        if(x<reach||y<reach||x+reach>=w||y+reach>=h)return false;
        const int x0=x-reach,y0=y-reach,x1=x+reach+1,y1=y+reach+1;
        return integral[size_t(y1)*intStride+x1]-integral[size_t(y0)*intStride+x1]-integral[size_t(y1)*intStride+x0]+integral[size_t(y0)*intStride+x0]==0;
    };
    // Optional 2x downsampled source for fast coarse-to-fine pruning on large brushes.
    const bool useCoarse=diameter_>=128&&w>=32&&h>=32;
    const int hw=useCoarse?w/2:0,hh=useCoarse?h/2:0;
    std::vector<QRgb> halfSource;
    if(useCoarse){
        halfSource.resize(size_t(hw)*hh);
        for(int y=0;y<hh;++y){
            if((y&63)==0)checkRenderCancellation();
            const QRgb *r0=sourceData+size_t(y*2)*sourceStride;
            const QRgb *r1=sourceData+size_t(y*2+1)*sourceStride;
            QRgb *dst=halfSource.data()+size_t(y)*hw;
            for(int x=0;x<hw;++x){
                const QRgb a=r0[x*2],b=r0[x*2+1],c=r1[x*2],d=r1[x*2+1];
                const int r=(qRed(a)+qRed(b)+qRed(c)+qRed(d)+2)>>2;
                const int g=(qGreen(a)+qGreen(b)+qGreen(c)+qGreen(d)+2)>>2;
                const int bl=(qBlue(a)+qBlue(b)+qBlue(c)+qBlue(d)+2)>>2;
                const int al=(qAlpha(a)+qAlpha(b)+qAlpha(c)+qAlpha(d)+2)>>2;
                dst[x]=qRgba(r,g,bl,al);
            }
        }
    }
    // Flat 2D cell grid eliminates millions of QHash lookups during matching and RHS assembly.
    const int minCx=bounds_.left()/cellSize-1,maxCx=bounds_.right()/cellSize+1;
    const int minCy=bounds_.top()/cellSize-1,maxCy=bounds_.bottom()/cellSize+1;
    const int gridW=maxCx-minCx+1,gridH=maxCy-minCy+1;
    std::vector<Match> cellGrid(size_t(gridW)*gridH);
    auto gridAt=[&](int cx,int cy)->Match *{
        if(cx<minCx||cx>maxCx||cy<minCy||cy>maxCy)return nullptr;
        return &cellGrid[size_t(cy-minCy)*gridW+(cx-minCx)];
    };
    for(int cy=minCy;cy<=maxCy;++cy)for(int cx=minCx;cx<=maxCx;++cx){
        const auto it=matches_.constFind(key(cx,cy));
        if(it!=matches_.constEnd())cellGrid[size_t(cy-minCy)*gridW+(cx-minCx)]=*it;
    }
    // For large brushes (>=192px), group 2x2 cells (16x16) for matching while populating
    // every underlying 8x8 sub-cell so incremental strokes still reuse matches seamlessly.
    const int matchStep=diameter_>=192?cellSize*2:cellSize;
    struct Cell {QPoint center;QRect tile;int known;};std::vector<Cell> cells;
    QRect changed=dirty_;
    for(int y=(bounds_.top()/matchStep)*matchStep;y<=bounds_.bottom();y+=matchStep){
        checkRenderCancellation();
        for(int x=(bounds_.left()/matchStep)*matchStep;x<=bounds_.right();x+=matchStep){
            const QRect tile(x,y,matchStep,matchStep);
            const auto clipped=tile.intersected(bounds_);
            bool masked=false;
            for(int yy=clipped.top();!masked&&yy<=clipped.bottom();++yy){
                const uchar *mr=maskData+size_t(yy-by)*maskStride;
                for(int xx=clipped.left();xx<=clipped.right();++xx)if(mr[xx-bx]){masked=true;break;}
            }
            if(!masked)continue;
            bool allReusable=true;
            for(int sy0=y;allReusable&&sy0<y+matchStep;sy0+=cellSize)for(int sx0=x;sx0<x+matchStep;sx0+=cellSize){
                const QRect sub=QRect(sx0,sy0,cellSize,cellSize).intersected(bounds_);
                if(sub.isEmpty())continue;
                bool subMasked=false;
                for(int yy=sub.top();!subMasked&&yy<=sub.bottom();++yy){
                    const uchar *mr=maskData+size_t(yy-by)*maskStride;
                    for(int xx=sub.left();xx<=sub.right();++xx)if(mr[xx-bx]){subMasked=true;break;}
                }
                if(!subMasked)continue;
                const auto *m=gridAt(sx0/cellSize,sy0/cellSize);
                const QPoint subC(sx0+cellSize/2,sy0+cellSize/2);
                if(!m||!m->valid||!valid(subC+m->offset)){allReusable=false;break;}
            }
            if(allReusable){
                // Growing coverage does not invalidate a clean correspondence.
                // Reuse it for newly covered pixels; never repeatedly search an
                // overlapping brush disk just because its bounding box changed.
                for(int sy0=y;sy0<y+matchStep;sy0+=cellSize)for(int sx0=x;sx0<x+matchStep;sx0+=cellSize){
                    const auto *m=gridAt(sx0/cellSize,sy0/cellSize);if(!m||!m->valid)continue;
                    const QRect sub=QRect(sx0,sy0,cellSize,cellSize).intersected(bounds_);
                    for(int yy=sub.top();yy<=sub.bottom();++yy){
                        auto *row=repairedData+size_t(yy-by)*repairedStride;
                        const uchar *mr=maskData+size_t(yy-by)*maskStride;
                        for(int xx=sub.left();xx<=sub.right();++xx)if(mr[xx-bx]&&!qAlpha(row[xx-bx]))row[xx-bx]=original(xx+m->offset.x(),yy+m->offset.y());
                    }
                }
                continue;
            }
            const QPoint c(x+matchStep/2,y+matchStep/2);
            int known=0;
            for(int yy=-context;yy<=context;yy+=sampleStep)for(int xx=-context;xx<=context;xx+=sampleStep)if(sourceRect.contains(c+QPoint(xx,yy))&&!coverage(c.x()+xx,c.y()+yy))++known;
            cells.push_back({c,tile,known});changed|=tile;
        }
    }
    // Boundary patches first; interior patches inherit good neighboring offsets.
    std::stable_sort(cells.begin(),cells.end(),[](const Cell &a,const Cell &b){return a.known>b.known;});
    struct Sample {int dx,dy;ptrdiff_t srcOffset;float r,g,b,weight;};
    struct CoarseSample {int dx2,dy2;float r,g,b,weight;};
    std::vector<Sample> samples;samples.reserve(100);
    std::vector<CoarseSample> coarseSamples;coarseSamples.reserve(36);
    std::vector<QPoint> neighborOffsets;neighborOffsets.reserve(4);
    const int subStep=matchStep/cellSize;
    const int search=std::max(padding,std::min(1024,std::max(bw,bh)));
    // Precompute ring offsets once instead of calling std::cos/std::sin per cell.
    std::vector<QPoint> ringOffsets;ringOffsets.reserve(160);
    for(int ring=matchStep;ring<=search;ring=std::max(ring+1,ring*2))
        for(int direction=0;direction<16;++direction){
            const double angle=direction*6.283185307179586/16;
            ringOffsets.emplace_back(qRound(std::cos(angle)*ring),qRound(std::sin(angle)*ring));
        }
    for(const auto &cell:cells){
        checkRenderCancellation();
        const QPoint c=cell.center;
        const int cx=cell.tile.x()/cellSize,cy=cell.tile.y()/cellSize;
        samples.clear();coarseSamples.clear();
        double totalSampleWeight=0,coarseTotalWeight=0;
        for(int dy=-context;dy<=context;dy+=sampleStep)for(int dx=-context;dx<=context;dx+=sampleStep){
            const QPoint p=c+QPoint(dx,dy);if(!sourceRect.contains(p))continue;
            QRgb value=original(p.x(),p.y());float weight=1;
            if(coverage(p.x(),p.y())){value=repairedData[size_t(p.y()-by)*repairedStride+(p.x()-bx)];weight=.35f;if(!qAlpha(value))continue;}
            if(qAlpha(value)<16)continue;
            const float r=float(qRed(value)),g=float(qGreen(value)),b=float(qBlue(value));
            samples.push_back({dx,dy,ptrdiff_t(dy)*sourceStride+dx,r,g,b,weight});
            totalSampleWeight+=weight;
            if(useCoarse&&((dx/sampleStep)&1)==0&&((dy/sampleStep)&1)==0){
                coarseSamples.push_back({dx/2,dy/2,r,g,b,weight});
                coarseTotalWeight+=weight;
            }
        }
        double best=std::numeric_limits<double>::infinity();QPoint donor;bool found=false;
        neighborOffsets.clear();
        for(const QPoint n:{QPoint(-subStep,0),QPoint(0,-subStep),QPoint(subStep,0),QPoint(0,subStep)}){
            if(const auto *m=gridAt(cx+n.x(),cy+n.y());m&&m->valid&&valid(c+m->offset))neighborOffsets.push_back(m->offset);
        }
        const double invTotalW=totalSampleWeight>0?1./totalSampleWeight:0.;
        auto tryDonor=[&](QPoint p,int reach){
            if(!valid(p,reach))return;
            double score=0;
            if(reach>=context){
                // valid(p, context) guarantees every sample in [-context,+context] is in sourceRect, uncovered, and opaque.
                const QRgb *base=sourceData+size_t(p.y()-sy)*sourceStride+(p.x()-sx);
                double d0=0,d1=0,d2=0,s0=0,s1=0,s2=0;
                for(const auto &entry:samples){
                    const QRgb raw=base[entry.srcOffset];
                    const double e0=double(qRed(raw))-entry.r,e1=double(qGreen(raw))-entry.g,e2=double(qBlue(raw))-entry.b;
                    const double w0=entry.weight;
                    d0+=e0*w0;d1+=e1*w0;d2+=e2*w0;
                    s0+=e0*e0*w0;s1+=e1*e1*w0;s2+=e2*e2*w0;
                }
                if(totalSampleWeight>0)score=((s0-.85*d0*d0*invTotalW)+(s1-.85*d1*d1*invTotalW)+(s2-.85*d2*d2*invTotalW))*invTotalW;
            }else{
                double weight=0,d0=0,d1=0,d2=0,s0=0,s1=0,s2=0;
                for(const auto &entry:samples){
                    const QPoint q(p.x()+entry.dx,p.y()+entry.dy);
                    if(!sourceRect.contains(q)||coverage(q.x(),q.y()))continue;
                    const QRgb raw=original(q.x(),q.y());if(qAlpha(raw)<16)continue;
                    const double e0=double(qRed(raw))-entry.r,e1=double(qGreen(raw))-entry.g,e2=double(qBlue(raw))-entry.b;
                    const double w0=entry.weight;
                    d0+=e0*w0;d1+=e1*w0;d2+=e2*w0;
                    s0+=e0*e0*w0;s1+=e1*e1*w0;s2+=e2*e2*w0;
                    weight+=w0;
                }
                if(!samples.empty()&&weight<totalSampleWeight*.25)return;
                if(weight>0){const double invW=1./weight;score=((s0-.85*d0*d0*invW)+(s1-.85*d1*d1*invW)+(s2-.85*d2*d2*invW))*invW;}
            }
            // Prefer a coherent nearby texture when color/structure scores tie.
            const double dx=p.x()-c.x(),dy=p.y()-c.y();
            score+=.00002*(dx*dx+dy*dy);
            if(!neighborOffsets.empty()){
                double coherence=std::numeric_limits<double>::infinity();
                for(const auto &offset:neighborOffsets){const double ox=dx-offset.x(),oy=dy-offset.y();coherence=std::min(coherence,ox*ox+oy*oy);}
                score+=std::min(40.,coherence*.025);
            }
            if(score<best){best=score;donor=p;found=true;}
        };
        const double invCoarseW=coarseTotalWeight>0?1./coarseTotalWeight:0.;
        auto tryCoarse=[&](QPoint p,int reach,double &bestCoarse,QPoint &bestPoint,bool &hasCoarse){
            if(!valid(p,reach))return;
            const int px2=(p.x()-sx)>>1,py2=(p.y()-sy)>>1;
            const int r2=(context>>1)+1;
            if(px2<r2||py2<r2||px2+r2>=hw||py2+r2>=hh){tryDonor(p,reach);return;}
            double score=0;
            if(coarseTotalWeight>0){
                double d0=0,d1=0,d2=0,s0=0,s1=0,s2=0;
                for(const auto &entry:coarseSamples){
                    const QRgb raw=halfSource[size_t(py2+entry.dy2)*hw+(px2+entry.dx2)];
                    const double e0=double(qRed(raw))-entry.r,e1=double(qGreen(raw))-entry.g,e2=double(qBlue(raw))-entry.b;
                    const double w0=entry.weight;
                    d0+=e0*w0;d1+=e1*w0;d2+=e2*w0;
                    s0+=e0*e0*w0;s1+=e1*e1*w0;s2+=e2*e2*w0;
                }
                score=((s0-.85*d0*d0*invCoarseW)+(s1-.85*d1*d1*invCoarseW)+(s2-.85*d2*d2*invCoarseW))*invCoarseW;
            }
            const double dx=p.x()-c.x(),dy=p.y()-c.y();
            score+=.00002*(dx*dx+dy*dy);
            if(!neighborOffsets.empty()){
                double coherence=std::numeric_limits<double>::infinity();
                for(const auto &offset:neighborOffsets){const double ox=dx-offset.x(),oy=dy-offset.y();coherence=std::min(coherence,ox*ox+oy*oy);}
                score+=std::min(40.,coherence*.025);
            }
            if(score<bestCoarse){bestCoarse=score;bestPoint=p;hasCoarse=true;}
        };
        // Search multiple radii, then refine around the strongest correspondence.
        // This is an original block matcher, not copied GPL implementation code.
        auto searchCandidates=[&](int reach){
            if(const auto *prev=gridAt(cx,cy);prev&&prev->valid)tryDonor(c+prev->offset,reach);
            for(const QPoint n:{QPoint(-subStep,0),QPoint(0,-subStep),QPoint(subStep,0),QPoint(0,subStep)}){
                if(const auto *m=gridAt(cx+n.x(),cy+n.y());m&&m->valid)tryDonor(c+m->offset,reach);
            }
            quint32 random=quint32(cx*73856093u)^quint32(cy*19349663u)^0xa341316cu;if(!random)random=0x9e3779b9u;
            auto next=[&](){random^=random<<13;random^=random>>17;random^=random<<5;return random;};
            if(useCoarse&&reach>=context&&!coarseSamples.empty()){
                // 2x downsampled coarse scan across rings + random probes, followed by full-res refinement.
                double bestCoarse=std::numeric_limits<double>::infinity();QPoint coarseWinner;bool hasCoarse=false;
                for(const QPoint &off:ringOffsets)tryCoarse(c+off,reach,bestCoarse,coarseWinner,hasCoarse);
                for(int i=0;i<32;++i)tryCoarse(c+QPoint(int(next()%quint32(search*2+1))-search,int(next()%quint32(search*2+1))-search),reach,bestCoarse,coarseWinner,hasCoarse);
                if(hasCoarse){
                    for(int step=std::max(4,search/4);step>=4;step/=2){const auto seed=coarseWinner;for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(dx||dy)tryCoarse(seed+QPoint(dx*step,dy*step),reach,bestCoarse,coarseWinner,hasCoarse);}
                    tryDonor(coarseWinner,reach);
                }
                if(found)for(int step=4;step>=1;step/=2){const auto seed=donor;for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(dx||dy)tryDonor(seed+QPoint(dx*step,dy*step),reach);}
            }else{
                for(const QPoint &off:ringOffsets)tryDonor(c+off,reach);
                for(int i=0;i<48;++i)tryDonor(c+QPoint(int(next()%quint32(search*2+1))-search,int(next()%quint32(search*2+1))-search),reach);
                if(found)for(int step=std::max(1,search/4);step>=1;step/=2){const auto seed=donor;for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(dx||dy)tryDonor(seed+QPoint(dx*step,dy*step),reach);}
            }
        };
        searchCandidates(context);
        const int fallbackReach=std::max(radius,matchStep/2+2);
        if(!found&&context>fallbackReach)searchCandidates(fallbackReach);
        const Match matched=found?Match{donor-c,QRect(donor-QPoint(context,context),QSize(2*context+1,2*context+1)),true}:Match{{},{},false};
        for(int dy=0;dy<subStep;++dy)for(int dx=0;dx<subStep;++dx){
            matches_[key(cx+dx,cy+dy)]=matched;
            if(auto *slot=gridAt(cx+dx,cy+dy))*slot=matched;
        }
        const auto clipped=cell.tile.intersected(bounds_);
        if(!found){
            for(int y=clipped.top();y<=clipped.bottom();++y){auto *row=repairedData+size_t(y-by)*repairedStride;const uchar *mr=maskData+size_t(y-by)*maskStride;for(int x=clipped.left();x<=clipped.right();++x)if(mr[x-bx])row[x-bx]=0;}
            continue;
        }
        ++result.matched;
        for(int y=clipped.top();y<=clipped.bottom();++y){auto *row=repairedData+size_t(y-by)*repairedStride;const uchar *mr=maskData+size_t(y-by)*maskStride;for(int x=clipped.left();x<=clipped.right();++x)if(mr[x-bx])row[x-bx]=original(x+matched.offset.x(),y+matched.offset.y());}
    }
    // Solve only the changed region plus a small collar. Source gradients, not
    // discontinuities between copied blocks, drive the reconstruction.
    changed=changed.adjusted(-16,-16,16,16).intersected(bounds_);
    const int rw=changed.width(),rh=changed.height(),chx=changed.x(),chy=changed.y();
    const int pw=rw+2,ph=rh+2;
    std::vector<float> valR(size_t(pw)*ph),valG(size_t(pw)*ph),valB(size_t(pw)*ph);
    std::vector<float> rhsR(size_t(rw)*rh),rhsG(size_t(rw)*rh),rhsB(size_t(rw)*rh);
    std::vector<uchar> active(size_t(rw)*rh);
    std::vector<int> rowMinX(rh,rw),rowMaxX(rh,-1);
    constexpr float screen=.04f;
    const auto *cancelFn=renderCancellation;
    auto boundaryColor=[&](int wx,int wy){
        wx=std::clamp(wx,sourceRect.left(),sourceRect.right());
        wy=std::clamp(wy,sourceRect.top(),sourceRect.bottom());
        const QRgb restored=(unsigned(wx-bx)<unsigned(bw)&&unsigned(wy-by)<unsigned(bh)&&maskData[size_t(wy-by)*maskStride+(wx-bx)])?repairedData[size_t(wy-by)*repairedStride+(wx-bx)]:QRgb(0);
        return qAlpha(restored)?restored:original(wx,wy);
    };
    // Initialize 1px padded boundary once so the SOR inner loop has zero boundary branches.
    for(int x=0;x<pw;++x){
        const int wx=chx+x-1;
        const QRgb topC=boundaryColor(wx,chy-1),botC=boundaryColor(wx,chy+rh);
        valR[x]=float(qRed(topC));valG[x]=float(qGreen(topC));valB[x]=float(qBlue(topC));
        const size_t bi=size_t(rh+1)*pw+x;
        valR[bi]=float(qRed(botC));valG[bi]=float(qGreen(botC));valB[bi]=float(qBlue(botC));
    }
    for(int y=0;y<rh;++y){
        const int wy=chy+y;
        const QRgb leftC=boundaryColor(chx-1,wy),rightC=boundaryColor(chx+rw,wy);
        const size_t li=size_t(y+1)*pw,ri=li+rw+1;
        valR[li]=float(qRed(leftC));valG[li]=float(qGreen(leftC));valB[li]=float(qBlue(leftC));
        valR[ri]=float(qRed(rightC));valG[ri]=float(qGreen(rightC));valB[ri]=float(qBlue(rightC));
    }
    const auto buildRhsRows=[&](int y0,int y1){
        static constexpr std::array<std::pair<int,int>,4> dirs{{{-1,0},{1,0},{0,-1},{0,1}}};
        for(int y=y0;y<y1;++y){
            if((y&15)==0&&cancelFn&&(*cancelFn)())return;
            const int wy=chy+y;
            const int cy=wy/cellSize;
            const uchar *maskRow=maskData+size_t(wy-by)*maskStride;
            const QRgb *repRow=repairedData+size_t(wy-by)*repairedStride;
            const size_t pRow=size_t(y+1)*pw+1;
            const size_t aRow=size_t(y)*rw;
            int minX=rw,maxX=-1;
            for(int x=0;x<rw;++x){
                const int wx=chx+x;
                const auto *match=gridAt(wx/cellSize,cy);
                const QRgb old=repRow[wx-bx];
                const bool isAct=maskRow[wx-bx]&&match&&match->valid&&qAlpha(old)>0;
                active[aRow+x]=uchar(isAct);
                const QRgb initPx=isAct?old:original(wx,wy);
                valR[pRow+x]=float(qRed(initPx));valG[pRow+x]=float(qGreen(initPx));valB[pRow+x]=float(qBlue(initPx));
                if(!isAct)continue;
                if(x<minX)minX=x;
                maxX=x;
                const QRgb cPx=original(wx+match->offset.x(),wy+match->offset.y());
                const float cR=float(qRed(cPx)),cG=float(qGreen(cPx)),cB=float(qBlue(cPx));
                float rR=screen*cR,rG=screen*cG,rB=screen*cB;
                for(const auto &[dx,dy]:dirs){
                    const int nx=std::clamp(wx+match->offset.x()+dx,sourceRect.left(),sourceRect.right());
                    const int ny=std::clamp(wy+match->offset.y()+dy,sourceRect.top(),sourceRect.bottom());
                    const QRgb nPx=original(nx,ny);
                    const float nR=float(qRed(nPx)),nG=float(qGreen(nPx)),nB=float(qBlue(nPx));
                    const int qx=wx+dx,qy=wy+dy;
                    const auto *adj=gridAt(qx/cellSize,qy/cellSize);
                    const bool paired=coverage(qx,qy)&&adj&&adj->valid&&sourceRect.contains(QPoint(wx+adj->offset.x(),wy+adj->offset.y()))&&sourceRect.contains(QPoint(qx+adj->offset.x(),qy+adj->offset.y()));
                    if(paired){
                        const QRgb ocPx=original(wx+adj->offset.x(),wy+adj->offset.y());
                        const QRgb onPx=original(qx+adj->offset.x(),qy+adj->offset.y());
                        rR+=(cR-nR+float(qRed(ocPx))-float(qRed(onPx)))*.5f;
                        rG+=(cG-nG+float(qGreen(ocPx))-float(qGreen(onPx)))*.5f;
                        rB+=(cB-nB+float(qBlue(ocPx))-float(qBlue(onPx)))*.5f;
                    }else{
                        rR+=(cR-nR);rG+=(cG-nG);rB+=(cB-nB);
                    }
                }
                rhsR[aRow+x]=rR;rhsG[aRow+x]=rG;rhsB[aRow+x]=rB;
            }
            rowMinX[y]=minX;rowMaxX[y]=maxX;
        }
    };
    const int rhsThreads=workerCountFor(size_t(rw)*rh,32768);
    if(rhsThreads<=1)buildRhsRows(0,rh);
    else{
        std::vector<std::thread> workers;workers.reserve(rhsThreads);
        for(int t=0;t<rhsThreads;++t){
            const int y0=t*rh/rhsThreads,y1=(t+1)*rh/rhsThreads;
            workers.emplace_back(buildRhsRows,y0,y1);
        }
        for(auto &t:workers)t.join();
    }
    checkRenderCancellation();
    // Collect only rows with active pixels for tight, deterministic Red-Black SOR.
    int activeTop=rh,activeBottom=-1;size_t activeSpanPixels=0;
    for(int y=0;y<rh;++y)if(rowMinX[y]<=rowMaxX[y]){activeTop=std::min(activeTop,y);activeBottom=std::max(activeBottom,y);activeSpanPixels+=size_t(rowMaxX[y]-rowMinX[y]+1);}
    const int sorRows=activeBottom>=activeTop?activeBottom-activeTop+1:0;
    const int sorThreads=workerCountFor(activeSpanPixels,24576);
    constexpr float invDenom=1.f/(4.f+screen),omega=1.65f;
    auto sorSlice=[&](int parity,int y0,int y1)->float{
        float localMax=0;
        for(int y=y0;y<y1;++y){
            const int minX=rowMinX[y],maxX=rowMaxX[y];
            if(minX>maxX)continue;
            const size_t pRow=size_t(y+1)*pw+1;
            const size_t pUp=pRow-pw,pDown=pRow+pw;
            const size_t aRow=size_t(y)*rw;
            const uchar *actRow=active.data()+aRow;
            int x=minX;
            if(((x+y)&1)!=parity)++x;
            for(;x<=maxX;x+=2){
                if(!actRow[x])continue;
                const size_t pi=pRow+x,ai=aRow+x;
                const float sR=rhsR[ai]+valR[pi-1]+valR[pi+1]+valR[pUp+x]+valR[pDown+x];
                const float sG=rhsG[ai]+valG[pi-1]+valG[pi+1]+valG[pUp+x]+valG[pDown+x];
                const float sB=rhsB[ai]+valB[pi-1]+valB[pi+1]+valB[pUp+x]+valB[pDown+x];
                const float dR=(sR*invDenom-valR[pi])*omega;
                const float dG=(sG*invDenom-valG[pi])*omega;
                const float dB=(sB*invDenom-valB[pi])*omega;
                valR[pi]+=dR;valG[pi]+=dG;valB[pi]+=dB;
                const float m=std::max({std::abs(dR),std::abs(dG),std::abs(dB)});
                if(m>localMax)localMax=m;
            }
        }
        return localMax;
    };
    if(sorRows>0){
        if(sorThreads<=1){
            for(int iteration=0;iteration<100;++iteration){
                checkRenderCancellation();
                float maximum=sorSlice(0,activeTop,activeBottom+1);
                maximum=std::max(maximum,sorSlice(1,activeTop,activeBottom+1));
                if(maximum<.08f)break;
            }
        }else{
            std::vector<float> threadMax(size_t(sorThreads),0.f);
            std::atomic_bool stopSor{false};
            std::barrier sync(sorThreads);
            auto runWorker=[&](int t){
                const int y0=activeTop+t*sorRows/sorThreads,y1=activeTop+(t+1)*sorRows/sorThreads;
                for(int iteration=0;iteration<100;++iteration){
                    const float m0=sorSlice(0,y0,y1);
                    sync.arrive_and_wait();
                    const float m1=sorSlice(1,y0,y1);
                    threadMax[size_t(t)]=std::max(m0,m1);
                    sync.arrive_and_wait();
                    if(t==0){
                        float maximum=0;for(float m:threadMax)if(m>maximum)maximum=m;
                        if(maximum<.08f||(cancelFn&&(*cancelFn)()))stopSor.store(true,std::memory_order_relaxed);
                    }
                    sync.arrive_and_wait();
                    if(stopSor.load(std::memory_order_relaxed))break;
                }
            };
            std::vector<std::thread> workers;workers.reserve(size_t(sorThreads-1));
            for(int t=1;t<sorThreads;++t)workers.emplace_back(runWorker,t);
            runWorker(0);
            for(auto &t:workers)t.join();
            checkRenderCancellation();
        }
    }
    result.bounds=changed;result.pixels=QImage(changed.size(),QImage::Format_ARGB32_Premultiplied);if(result.pixels.isNull())throw std::runtime_error("Cannot allocate spot heal output");result.pixels.fill(Qt::transparent);
    for(int y=0;y<rh;++y){
        auto *row=reinterpret_cast<QRgb *>(result.pixels.scanLine(y));
        auto *restored=repairedData+size_t(y+chy-by)*repairedStride;
        const uchar *actRow=active.data()+size_t(y)*rw;
        const size_t pRow=size_t(y+1)*pw+1;
        const int wy=chy+y;
        const uchar *maskRow=maskData+size_t(wy-by)*maskStride;
        const QRgb *srcRow=sourceData+size_t(wy-sy)*sourceStride;
        for(int x=0;x<rw;++x){
            if(!actRow[x])continue;
            const int wx=chx+x;
            const auto color=qRgba(std::clamp(qRound(valR[pRow+x]),0,255),std::clamp(qRound(valG[pRow+x]),0,255),std::clamp(qRound(valB[pRow+x]),0,255),255);
            restored[wx-bx]=color;
            const int a=fillTransparent_?int(maskRow[wx-bx]):int(maskRow[wx-bx])*qAlpha(srcRow[wx-sx])/255;
            row[x]=qPremultiply((color&0x00ffffffu)|(quint32(a)<<24));
        }
    }
    dirty_={};return result;
}

void SpotHealStroke::setMask(const QImage &alphaMask,QPoint origin,QRect canvas){
    matches_.clear();
    bounds_={};dirty_={};coverage_={};repaired_={};diameter_=16;fillTransparent_=true;
    if(alphaMask.isNull()||canvas.isEmpty())return;
    const QRect srcRect(origin,alphaMask.size());
    const QRect clipped=srcRect.intersected(canvas);
    if(clipped.isEmpty())return;
    int minX=clipped.right()+1,minY=clipped.bottom()+1,maxX=clipped.left()-1,maxY=clipped.top()-1;
    const bool isGray=alphaMask.format()==QImage::Format_Grayscale8||alphaMask.format()==QImage::Format_Alpha8;
    const QImage rgba=isGray?QImage():(alphaMask.format()==QImage::Format_RGBA8888?alphaMask:alphaMask.convertToFormat(QImage::Format_RGBA8888));
    for(int wy=clipped.top();wy<=clipped.bottom();++wy){
        const int sy=wy-origin.y();
        const uchar *row=isGray?alphaMask.constScanLine(sy):rgba.constScanLine(sy);
        for(int wx=clipped.left();wx<=clipped.right();++wx){
            const int sx=wx-origin.x();
            const uchar a=isGray?row[sx]:row[sx*4+3];
            if(a>0){
                if(wx<minX)minX=wx;
                if(wx>maxX)maxX=wx;
                if(wy<minY)minY=wy;
                if(wy>maxY)maxY=wy;
            }
        }
    }
    if(minX>maxX||minY>maxY)return;
    const QRect tight(QPoint(minX,minY),QPoint(maxX,maxY));
    const QRect aligned=QRect(QPoint((tight.left()/64)*64,(tight.top()/64)*64),QPoint(((tight.right()/64)+1)*64-1,((tight.bottom()/64)+1)*64-1)).intersected(canvas);
    if(qint64(aligned.width())*aligned.height()>32LL*1024*1024)throw std::runtime_error("Content-aware fill area exceeds workspace budget");
    coverage_=QImage(aligned.size(),QImage::Format_Grayscale8);
    repaired_=QImage(aligned.size(),QImage::Format_ARGB32);
    if(coverage_.isNull()||repaired_.isNull())throw std::runtime_error("Cannot allocate content-aware fill workspace");
    coverage_.fill(0);repaired_.fill(Qt::transparent);
    for(int wy=tight.top();wy<=tight.bottom();++wy){
        const int sy=wy-origin.y();
        const uchar *srcRow=isGray?alphaMask.constScanLine(sy):rgba.constScanLine(sy);
        uchar *dstRow=coverage_.scanLine(wy-aligned.top());
        for(int wx=tight.left();wx<=tight.right();++wx){
            const int sx=wx-origin.x();
            dstRow[wx-aligned.left()]=isGray?srcRow[sx]:srcRow[sx*4+3];
        }
    }
    bounds_=aligned;
    dirty_=tight;
    diameter_=std::clamp(double(std::max(tight.width(),tight.height())),16.,256.);
}

TiledImage contentAwareFill(const TiledImage &source,const Selection &selection,const QTransform &localToDocument,const std::function<bool()> &cancelled){
    if(source.isNull()||selection.isEmpty())return source;
    const QRect canvas({},source.size());
    bool invOk=false;
    const QTransform docToLocal=localToDocument.inverted(&invOk);
    if(!invOk)return source;
    const QRect localBounds=docToLocal.mapRect(QRectF(selection.bounds())).toAlignedRect().intersected(canvas);
    if(localBounds.isEmpty())return source;
    const QImage localMask=selection.localRegion(localBounds,localToDocument);
    if(localMask.isNull())return source;
    RenderCancellationScope guard(cancelled);
    SpotHealStroke stroke;
    stroke.setMask(localMask,localBounds.topLeft(),canvas);
    const auto res=stroke.render([&source](QRect r){return source.region(r);},canvas);
    if(res.bounds.isEmpty()||res.pixels.isNull())return source;
    QImage dst=source.region(res.bounds).convertToFormat(QImage::Format_RGBA8888);
    const QImage src=res.pixels.convertToFormat(QImage::Format_RGBA8888);
    for(int y=0;y<dst.height();++y){
        uchar *dRow=dst.scanLine(y);
        const uchar *sRow=src.constScanLine(y);
        for(int x=0;x<dst.width();++x){
            const uchar *sp=sRow+x*4;
            const uchar sa=sp[3];
            if(sa==0)continue;
            uchar *dp=dRow+x*4;
            if(sa==255){
                dp[0]=sp[0];dp[1]=sp[1];dp[2]=sp[2];dp[3]=255;
            }else{
                const double a=sa/255.,da=dp[3]/255.;
                const double outA=a+da*(1.-a);
                if(outA>1e-6){
                    dp[0]=uchar(std::clamp(qRound((sp[0]*a+dp[0]*da*(1.-a))/outA),0,255));
                    dp[1]=uchar(std::clamp(qRound((sp[1]*a+dp[1]*da*(1.-a))/outA),0,255));
                    dp[2]=uchar(std::clamp(qRound((sp[2]*a+dp[2]*da*(1.-a))/outA),0,255));
                    dp[3]=uchar(std::clamp(qRound(outA*255.),0,255));
                }
            }
        }
    }
    TiledImage out=source;
    out.replaceRegion(res.bounds.topLeft(),dst);
    return out;
}
}
