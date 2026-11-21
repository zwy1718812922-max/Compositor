#include "smart-warp.h"
#include "psd-binary.h"
#include "render/cancellation.h"
#include <QCache>
#include <QLineF>
#include <QPolygonF>
#include <QTransform>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace compositor {
namespace {
using namespace psd;
QJsonArray values(const QJsonObject &envelope,const char *key,const char *axis){
    const auto field=envelope.value(s(key));const auto items=field.isArray()?field.toArray():field.toObject().value(s("items")).toArray();
    for(const auto &entry:items)if(entry.toObject().value(s("type"))==s(axis))return entry.toObject().value(s("values")).toArray();return {};
}
std::vector<double> cuts(const QJsonArray &input,double start,double extent){
    std::vector<double> out{0};for(const auto &entry:input){const auto t=(entry.toDouble()-start)/extent;require(std::isfinite(t),"Invalid quilt slice");if(t>1e-8&&t<1-1e-8)out.push_back(t);}out.push_back(1);std::sort(out.begin(),out.end());out.erase(std::unique(out.begin(),out.end(),[](double a,double b){return std::abs(a-b)<1e-8;}),out.end());return out;
}
struct Surface {
    QTransform placement;QRectF bounds;std::vector<QPointF> controls;
    std::vector<double> xs{0,1},ys{0,1};int columns=0,rows=0,uOrder=4,vOrder=4;
    bool cylinder=false;double cylinderTop=0,cylinderBottom=0;
    QPointF project(QPointF p)const{
        if(placement.type()==QTransform::TxProject){const double w=placement.m13()*p.x()+placement.m23()*p.y()+placement.m33();require(std::isfinite(w)&&std::abs(w)>1e-9,"Projective smart object warp is singular");}
        const auto out=placement.map(p);require(std::isfinite(out.x())&&std::isfinite(out.y()),"Projective smart object warp is singular");return out;
    }
    QPointF at(double u,double v)const{
        if(cylinder){const double theta=(u-.5)*std::numbers::pi,x=.5+.5*std::sin(theta),amplitude=cylinderTop*(1-v)+cylinderBottom*v,minTop=std::max(0.,cylinderTop)/2,maxBottom=std::max(0.,cylinderBottom)/2;const double span=bounds.height()+minTop+maxBottom;const double y=(v*bounds.height()+amplitude*(std::cos(theta)-.5)+minTop)/span;return project(QPointF(bounds.x()+x*bounds.width(),bounds.y()+y*bounds.height()));}
        if(controls.empty())return project(QPointF(bounds.x()+u*bounds.width(),bounds.y()+v*bounds.height()));
        const int col=std::clamp(int(std::upper_bound(xs.begin(),xs.end(),u)-xs.begin())-1,0,int(xs.size())-2),row=std::clamp(int(std::upper_bound(ys.begin(),ys.end(),v)-ys.begin())-1,0,int(ys.size())-2);
        const double a=(u-xs[col])/(xs[col+1]-xs[col]),b=(v-ys[row])/(ys[row+1]-ys[row]);
        const auto basis=[](int order,double t){std::array<double,4> w{};w[0]=1;for(int n=1;n<order;++n){w[n]=t*w[n-1];for(int k=n-1;k>0;--k)w[k]=w[k]*(1-t)+w[k-1]*t;w[0]*=1-t;}return w;};
        const auto bx=basis(uOrder,a),by=basis(vOrder,b);QPointF point;
        for(int y=0;y<vOrder;++y)for(int x=0;x<uOrder;++x){const auto index=size_t(row*(vOrder-1)+y)*size_t(columns)+size_t(col*(uOrder-1)+x);require(index<controls.size(),"Invalid warp control index");point+=controls[index]*bx[x]*by[y];}return project(point);
    }
};
Surface surface(const QJsonObject &object){
    Surface out;const auto desc=object.value(s("descriptor")).toObject();const auto warp=desc.value(s("quiltWarp")).isObject()?desc.value(s("quiltWarp")).toObject():desc.value(s("warp")).toObject();
    const auto r=warp.value(s("bounds")).toObject(),size=desc.value(s("Sz  ")).toObject();const double left=numeric(r.value(s("Left"))),top=numeric(r.value(s("Top "))),width=numeric(r.value(s("Rght")),numeric(size.value(s("Wdth"))))-left,height=numeric(r.value(s("Btom")),numeric(size.value(s("Hght"))))-top;
    require(width>0&&height>0&&std::isfinite(width)&&std::isfinite(height),"Invalid smart object warp bounds");out.bounds={left,top,width,height};
    QPolygonF from{QPointF(left,top),QPointF(left+width,top),QPointF(left+width,top+height),QPointF(left,top+height)},to;const auto q=object.value(s("quad")).toArray();require(q.size()==8,"Invalid smart object placement");for(int i=0;i<8;i+=2)to<<QPointF(q[i].toDouble(),q[i+1].toDouble());require(QTransform::quadToQuad(from,to,out.placement),"Singular smart object placement");
    const auto envelope=warp.value(s("customEnvelopeWarp")).toObject();const auto xx=values(envelope,"meshPoints","Hrzn"),yy=values(envelope,"meshPoints","Vrtc");const auto style=enumValue(warp.value(s("warpStyle")));
    if(xx.isEmpty()&&yy.isEmpty()&&style==s("warpCylinder")){const auto parameters=warp.value(s("warpValues")).toArray();require(parameters.size()>=6,"Invalid cylinder warp parameters");out.cylinder=true;out.cylinderTop=parameters[4].toDouble()*width/2;out.cylinderBottom=parameters[5].toDouble()*width/2;require(std::abs(out.cylinderTop)<=width&&std::abs(out.cylinderBottom)<=width,"Invalid cylinder warp amplitude");return out;}
    if(xx.isEmpty()&&yy.isEmpty()){require(style.isEmpty()||style==s("warpNone"),"This preset has no editable envelope mesh; its original preview and source are retained");return out;}
    require(xx.size()==yy.size()&&xx.size()<=65536,"Invalid warp mesh dimensions");out.uOrder=int(numeric(warp.value(s("uOrder")),4));out.vOrder=int(numeric(warp.value(s("vOrder")),4));require(out.uOrder>=2&&out.uOrder<=4&&out.vOrder>=2&&out.vOrder<=4,"Unsupported warp surface order");
    out.xs=cuts(values(envelope,"quiltSliceX","quiltSliceX"),left,width);out.ys=cuts(values(envelope,"quiltSliceY","quiltSliceY"),top,height);
    out.columns=int(out.xs.size()-1)*(out.uOrder-1)+1;out.rows=int(out.ys.size()-1)*(out.vOrder-1)+1;
    require(out.columns>0&&out.rows>0&&out.columns<=65536&&out.rows<=65536&&qint64(out.columns)*out.rows==xx.size(),"Quilt slices and control lattice do not match");
    // Mesh points already include the warp's perspective controls. The non-affine
    // placement is applied afterwards; applying perspective twice distorts it.
    for(int i=0;i<xx.size();++i){require(xx[i].isDouble()&&yy[i].isDouble()&&std::abs(xx[i].toDouble())<1e7&&std::abs(yy[i].toDouble())<1e7,"Invalid warp control point");out.controls.emplace_back(xx[i].toDouble(),yy[i].toDouble());}return out;
}
struct Vertex {QPointF p,uv;};
struct Triangle {std::array<Vertex,3> v;QRect bounds;};
double cross(QPointF a,QPointF b){return a.x()*b.y()-a.y()*b.x();}
}
TiledImage renderSmartWarp(const TiledImage &source,const QJsonObject &object,QSize cacheSize,std::shared_ptr<PagePool> pool){
    using namespace psd;require(!source.isNull()&&!cacheSize.isEmpty(),"Empty smart object warp");const auto map=surface(object);std::vector<Triangle> triangles;
    const auto point=[&](double u,double v){const auto p=map.at(u,v);require(std::isfinite(p.x())&&std::isfinite(p.y()),"Projective smart object warp is singular");return p;};
    const auto vertex=[&](double u,double v){return Vertex{point(u,v),{u*source.width(),v*source.height()}};};
    const auto emitTriangle=[&](Vertex a,Vertex b,Vertex c){const double area=cross(b.p-a.p,c.p-a.p);if(!std::isfinite(area)||std::abs(area)<1e-9)return;QPolygonF polygon;polygon<<a.p<<b.p<<c.p;const auto clipped=polygon.boundingRect().intersected(QRectF({},cacheSize));const auto box=clipped.isEmpty()?QRect():clipped.toAlignedRect().intersected(QRect({},cacheSize));require(triangles.size()<2000000,"Warp mesh exceeds geometry budget");if(!box.isEmpty())triangles.push_back({{a,b,c},box});};
    size_t subdivisions=0;const auto split=[&](auto &&self,double u0,double v0,double u1,double v1,int depth)->void{
        checkRenderCancellation();require(++subdivisions<=4000000,"Warp subdivision budget exceeded");const auto a=vertex(u0,v0),b=vertex(u1,v0),c=vertex(u1,v1),d=vertex(u0,v1);const double um=(u0+u1)/2,vm=(v0+v1)/2;
        double error=QLineF(point(um,vm),(a.p+b.p+c.p+d.p)/4).length();
        error=std::max({error,QLineF(point(um,v0),(a.p+b.p)/2).length(),QLineF(point(um,v1),(c.p+d.p)/2).length(),QLineF(point(u0,vm),(a.p+d.p)/2).length(),QLineF(point(u1,vm),(b.p+c.p)/2).length()});
        if(depth<9&&(error>.15||std::max(QLineF(a.p,c.p).length(),QLineF(b.p,d.p).length())>64)){self(self,u0,v0,um,vm,depth+1);self(self,um,v0,u1,vm,depth+1);self(self,u0,vm,um,v1,depth+1);self(self,um,vm,u1,v1,depth+1);return;}
        emitTriangle(a,b,c);emitTriangle(a,c,d);
    };
    for(size_t y=1;y<map.ys.size();++y)for(size_t x=1;x<map.xs.size();++x)split(split,map.xs[x-1],map.ys[y-1],map.xs[x],map.ys[y],0);
    require(triangles.size()<=2000000,"Warp mesh exceeds geometry budget");
    // A bounded source tile cache avoids materializing large source images.
    QCache<qint64,QImage> tiles(128);const auto pixel=[&](int x,int y){x=std::clamp(x,0,source.width()-1);y=std::clamp(y,0,source.height()-1);const int tx=x/128,ty=y/128;const qint64 key=qint64(ty)*((source.width()+127)/128)+tx;auto *image=tiles.object(key);if(!image){image=new QImage(source.region(QRect(tx*128,ty*128,128,128).intersected(QRect({},source.size()))).convertToFormat(QImage::Format_ARGB32_Premultiplied));tiles.insert(key,image);}return image->pixel(x%128,y%128);};
    const auto sample=[&](QPointF uv){const double px=uv.x()-.5,py=uv.y()-.5;const int x=int(std::floor(px)),y=int(std::floor(py));const double fx=px-x,fy=py-y;const QRgb a=pixel(x,y),b=pixel(x+1,y),c=pixel(x,y+1),d=pixel(x+1,y+1);const auto channel=[&](int shift){const double top=((a>>shift)&255)*(1-fx)+((b>>shift)&255)*fx,bottom=((c>>shift)&255)*(1-fx)+((d>>shift)&255)*fx;return std::clamp(qRound(top*(1-fy)+bottom*fy),0,255);};return qRgba(channel(16),channel(8),channel(0),channel(24));};
    const int tileColumns=(cacheSize.width()+127)/128,tileRows=(cacheSize.height()+127)/128;std::vector<std::vector<size_t>> buckets(size_t(tileColumns)*tileRows);
    for(size_t i=0;i<triangles.size();++i){checkRenderCancellation();const auto &box=triangles[i].bounds;for(int y=box.top()/128;y<=box.bottom()/128;++y)for(int x=box.left()/128;x<=box.right()/128;++x)buckets[size_t(y)*tileColumns+x].push_back(i);}
    const int samples=map.controls.empty()&&!map.cylinder?1:4;
    TiledImage output(cacheSize.width(),cacheSize.height(),pool);
    for(int y=0;y<cacheSize.height();y+=128)for(int x=0;x<cacheSize.width();x+=128){checkRenderCancellation();const QRect tile=QRect(x,y,128,128).intersected(QRect({},cacheSize));QImage image(tile.size(),QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);std::vector<QRgb> fragments(size_t(tile.width())*tile.height()*samples,0);
        for(const auto index:buckets[size_t(y/128)*tileColumns+x/128]){const auto &triangle=triangles[index];const auto box=triangle.bounds.intersected(tile);if(box.isEmpty())continue;const auto &a=triangle.v[0],&b=triangle.v[1],&c=triangle.v[2];const double area=cross(b.p-a.p,c.p-a.p);
            for(int py=box.top();py<=box.bottom();++py)for(int px=box.left();px<=box.right();++px)for(int sub=0;sub<samples;++sub){const QPointF point(px+(samples==1?.5:.25+.5*(sub%2)),py+(samples==1?.5:.25+.5*(sub/2)));const double wb=cross(point-a.p,c.p-a.p)/area,wc=cross(b.p-a.p,point-a.p)/area,wa=1-wb-wc;if(wa>=-1e-7&&wb>=-1e-7&&wc>=-1e-7)fragments[(size_t(py-y)*tile.width()+px-x)*samples+sub]=sample(a.uv*wa+b.uv*wb+c.uv*wc);}
        }for(int py=0;py<tile.height();++py){auto *row=reinterpret_cast<QRgb *>(image.scanLine(py));for(int px=0;px<tile.width();++px){int red=0,green=0,blue=0,alpha=0;for(int sub=0;sub<samples;++sub){const auto pixel=fragments[(size_t(py)*tile.width()+px)*samples+sub];red+=qRed(pixel);green+=qGreen(pixel);blue+=qBlue(pixel);alpha+=qAlpha(pixel);}row[px]=qRgba((red+samples/2)/samples,(green+samples/2)/samples,(blue+samples/2)/samples,(alpha+samples/2)/samples);}}output.replaceRegion(tile.topLeft(),image);
    }return output;
}
}
