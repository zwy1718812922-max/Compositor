#include "brush-stroke.h"
#include "artistic-stroke.h"
#include "paint-result.h"
#include "render/canvas-blur.h"
#include <QPainter>
#include <QPainterPath>
#include <cmath>
#include <stdexcept>

namespace compositor {
std::vector<QTransform> buildSymmetryTransforms(const QString &mode,QPointF center,int segments){
    std::vector<QTransform> list;
    const auto around=[&](const QTransform &op){
        return QTransform::fromTranslate(-center.x(),-center.y())*op*QTransform::fromTranslate(center.x(),center.y());
    };
    if(mode==QStringLiteral("vertical")){
        QTransform m;m.scale(-1.,1.);list.push_back(around(m));
    }else if(mode==QStringLiteral("horizontal")){
        QTransform m;m.scale(1.,-1.);list.push_back(around(m));
    }else if(mode==QStringLiteral("dual")){
        QTransform mv,mh,mb;mv.scale(-1.,1.);mh.scale(1.,-1.);mb.scale(-1.,-1.);
        list.push_back(around(mv));list.push_back(around(mh));list.push_back(around(mb));
    }else if(mode==QStringLiteral("radial")){
        const int n=std::clamp(segments,3,12);
        for(int k=1;k<n;++k){QTransform rot;rot.rotate(360.*k/double(n));list.push_back(around(rot));}
    }
    return list;
}
BrushStroke::BrushStroke(const TiledImage &baseline,BrushSettings settings):baseline_(baseline),overlay_(baseline.width(),baseline.height(),baseline.pool()),settings_(std::move(settings)){
    bool valid=false;inverse_=settings_.localToDocument.inverted(&valid);
    if(!valid||baseline.isNull()||!std::isfinite(settings_.diameter)||settings_.diameter<1||settings_.diameter>(settings_.profile?1000:500)||!std::isfinite(settings_.opacity)||settings_.opacity<0||settings_.opacity>1||!std::isfinite(settings_.hardness)||settings_.hardness<0||settings_.hardness>1)throw std::runtime_error("Invalid brush stroke settings");
    if(settings_.profile){engine_=std::make_unique<ArtisticStroke>(baseline,settings_);return;}
    const double scale=std::hypot(settings_.localToDocument.m11(),settings_.localToDocument.m12());sigma_=std::min(250.,settings_.diameter/std::max(.01,scale)*.15*(1-settings_.hardness));canvasBlurRadius(sigma_);
    if(settings_.mask){const auto light=settings_.erase?255:qRound(settings_.color.red()*.2126+settings_.color.green()*.7152+settings_.color.blue()*.0722);settings_.color=QColor(light,light,light);}settings_.color.setAlpha(255);
}
BrushStroke::~BrushStroke()=default;
QRect BrushStroke::finish(TiledImage &target,QPointF point,double pressure,bool pen){return engine_?engine_->finish(target,point,pressure,pen):QRect();}
QRect BrushStroke::append(TiledImage &target,QPointF point,double pressure,double seconds,QPointF tilt,bool pen){
    if(engine_)return engine_->append(target,point,pressure,seconds,tilt,pen);
    if(target.size()!=baseline_.size())throw std::runtime_error("Brush target changed during a stroke");if(!std::isfinite(point.x())||!std::isfinite(point.y()))throw std::runtime_error("Invalid brush point");const auto previous=last_.value_or(point);const double radius=settings_.diameter/2;
    last_=point;if(!settings_.opacity)return {};
    std::vector<QTransform> transforms{QTransform()};
    transforms.insert(transforms.end(),settings_.symmetryTransforms.begin(),settings_.symmetryTransforms.end());
    QRect totalAffected;
    const int halo=canvasBlurRadius(sigma_);
    for(const auto &symT:transforms){
        const QPointF p0=symT.map(previous),p1=symT.map(point);
        const auto bounds=QRectF(p0,p1).normalized().adjusted(-radius,-radius,radius,radius);
        const auto changed=inverse_.mapRect(bounds).toAlignedRect().adjusted(-2,-2,2,2).intersected(QRect({},target.size()));
        if(changed.isEmpty())continue;
        for(int y=changed.top();y<=changed.bottom();y+=TiledImage::TileSize)for(int x=changed.left();x<=changed.right();x+=TiledImage::TileSize){const auto tile=QRect(x,y,TiledImage::TileSize,TiledImage::TileSize).intersected(changed);auto raw=overlay_.region(tile).convertToFormat(QImage::Format_ARGB32_Premultiplied);if(raw.isNull())throw std::runtime_error("Cannot allocate brush stroke tile");{QPainter painter(&raw);painter.setRenderHint(QPainter::Antialiasing);painter.translate(-tile.x(),-tile.y());painter.setTransform(inverse_,true);QPen pen(settings_.color,settings_.diameter,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);painter.setPen(pen);painter.drawLine(p0,p1);painter.setPen(Qt::NoPen);painter.setBrush(settings_.color);painter.drawEllipse(p1,radius,radius);}overlay_.replaceRegion(tile.topLeft(),raw);}
        auto affected=changed.adjusted(-halo,-halo,halo,halo).intersected(QRect({},target.size()));
        if(!settings_.selection.isEmpty())affected=affected.intersected(inverse_.mapRect(QRectF(settings_.selection.bounds())).toAlignedRect());
        totalAffected=totalAffected.united(affected);
    }
    if(totalAffected.isEmpty())return {};
    // Recompose each affected tile from the gesture baseline. Opacity is applied
    // once to the accumulated opaque stroke, so event frequency cannot darken it.
    for(int y=totalAffected.top();y<=totalAffected.bottom();y+=TiledImage::TileSize)for(int x=totalAffected.left();x<=totalAffected.right();x+=TiledImage::TileSize){const auto part=QRect(x,y,TiledImage::TileSize,TiledImage::TileSize).intersected(totalAffected);const auto padded=part.adjusted(-halo,-halo,halo,halo);const auto filtered=canvasBlur(overlay_.region(padded),sigma_).copy(halo,halo,part.width(),part.height());const auto original=baseline_.region(part);auto output=original.convertToFormat(QImage::Format_ARGB32_Premultiplied);{QPainter painter(&output);painter.translate(-part.x(),-part.y());if(!settings_.selection.isEmpty()&&!settings_.selection.sampled()){const auto selection=settings_.selection.path(settings_.localToDocument.mapRect(QRectF(part)).toAlignedRect().adjusted(-1,-1,1,1));painter.setClipPath(inverse_.map(selection));}painter.setOpacity(settings_.opacity);painter.setCompositionMode(settings_.erase&&!settings_.mask?QPainter::CompositionMode_DestinationOut:QPainter::CompositionMode_SourceOver);painter.drawImage(part.topLeft(),filtered);}target.replaceRegion(part.topLeft(),selectedPaintResult(original,output,settings_.selection,part,settings_.localToDocument));}return totalAffected;
}
}
