#include "studio-path.h"
#include "text-layout.h"
#include <QTextBoundaryFinder>
#include <cmath>
#include <stdexcept>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
QJsonArray encodePath(const QPainterPath &path){
    if(path.elementCount()>100000)throw std::runtime_error("Path exceeds 100000 elements");
    QJsonArray result{int(path.fillRule())};
    for(int i=0;i<path.elementCount();++i){
        auto e=path.elementAt(i);
        result.append(QJsonArray{int(e.type),e.x,e.y});
    }
    return result;
}
QPainterPath decodePath(const QJsonArray &data){
    QPainterPath path;
    if(data.size()>100001||data.size()<2)return {};
    path.setFillRule(data.first().toInt()==1?Qt::WindingFill:Qt::OddEvenFill);
    auto point=[](QJsonArray e){
        return QPointF(e.at(1).toDouble(1e9),e.at(2).toDouble(1e9));
    };
    for(int i=1;i<data.size();++i){
        auto e=data[i].toArray();
        auto a=point(e);
        if(std::abs(a.x())>1e7||std::abs(a.y())>1e7)return {};
        int op=e.at(0).toInt(-1);
        if(op==0)path.moveTo(a);
        else if(i==1)return {};
        else if(op==1)path.lineTo(a);
        else if(op==2&&i+2<data.size()){
            auto b=data[i+1].toArray(),c=data[i+2].toArray();
            if(b.at(0).toInt()!=3||c.at(0).toInt()!=3||point(b).manhattanLength()>2e7||point(c).manhattanLength()>2e7)return {};
            path.cubicTo(a,point(b),point(c));i+=2;
        }else return {};
    }
    return path;
}
QPainterPath typeOutline(const QJsonObject &p,bool *overflow,QPainter *paint,QList<QRectF> *carets,QList<InkPath> *ink){
    if(!p.contains(s("flowPath"))){
        if(overflow)*overflow=typeOverflow(p);
        QPainterPath outline;outline.setFillRule(Qt::WindingFill);
        for(const auto &part:shapedOutlines(p))outline.addPath(part.path);
        return outline;
    }
    const auto spec=p.value(s("flowPath")).toObject();
    const bool vertical=spec.value(s("vertical")).toBool();
    auto curve=decodePath(spec.value(s("curve")).toArray());
    curve.setCachingEnabled(true);
    auto text=p.value(s("text")).toString();
    const auto font=textFont(p);
    const auto scale=textFontScale(p);
    const double em=font.pixelSize()*scale;
    const auto runs=p.value(s("textRuns")).toArray();
    QPainterPath result;result.setFillRule(Qt::WindingFill);
    if(overflow)*overflow=false;
    if(carets)carets->resize(text.size()+1);
    double offset=0,column=0;
    const double length=curve.length();

    QTextBoundaryFinder it(QTextBoundaryFinder::Grapheme,text);
    for(int i=0,end;(end=int(it.toNextBoundary()))>=0;i=end){
        auto letter=text.mid(i,end-i);
        if(letter==s("\n")){column-=em*1.25;offset=0;continue;}
        auto style=p;
        for(auto v:runs){
            auto r=v.toObject();int start=r.value(s("start")).toInt();
            if(i>=start&&qint64(i)-start<r.value(s("length")).toInt())
                for(auto j=r.begin();j!=r.end();++j)style[j.key()]=j.value();
        }
        const auto f=textFont(style);
        const auto factor=textFontScale(style);
        QFontMetricsF metrics(f);
        double width=metrics.horizontalAdvance(letter)*factor;
        QTransform t;
        if(vertical){
            t.translate(column+(em-width)*.5,offset+metrics.ascent()*factor);
            offset+=std::max(em,metrics.height()*factor);
        }else{
            if(offset+width>length||length<=0){if(overflow)*overflow=true;break;}
            const auto pos=curve.percentAtLength(offset+width*.5);
            const auto pt=curve.pointAtPercent(pos);
            t.translate(pt.x(),pt.y());t.rotate(-curve.angleAtPercent(pos));t.translate(-width*.5,0);
            offset+=width;
        }
        t.scale(factor,factor);
        t*=QTransform::fromTranslate(spec.value(s("dx")).toDouble(),spec.value(s("dy")).toDouble());
        if(carets){
            auto box=QRectF(0,-metrics.ascent(),1,metrics.height());
            for(int k=i;k<end;++k)(*carets)[k]=t.mapRect(box);
            (*carets)[end]=t.mapRect(box.translated(metrics.horizontalAdvance(letter),0));
        }
        QPainterPath glyph;glyph.addText({},f,letter);glyph=t.map(glyph);
        QColor color(style.value(s("color")).toString(s("#000000")));
        if(ink&&!glyph.isEmpty()){
            if(ink->isEmpty()||ink->last().color!=color)ink->append(InkPath{{},color});
            ink->last().path.setFillRule(Qt::WindingFill);ink->last().path.addPath(glyph);
        }
        if(paint)paint->fillPath(glyph,color);
        else if(!carets)result.addPath(glyph);
        if(result.elementCount()>2000000)throw std::runtime_error("Text outline too complex");
    }
    return result;
}
}
