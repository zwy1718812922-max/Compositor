#include "artistic-stroke.h"
#include "paint-result.h"
#include <mypaint-brush.h>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QCache>
#include <QBuffer>
#include <QImageReader>
#include <QLineF>
#include <cmath>
#include <stdexcept>
#include <exception>

namespace compositor {
struct ArtisticStroke::State {
    struct Surface {MyPaintSurface api{};State *owner=nullptr;} surface;
    MyPaintBrush *brush=nullptr;
    BrushSettings settings;
    BrushProfile profile;
    TiledImage baseline,working,pressureCoverage;
    QHash<int,QImage> pressureTiles;
    QTransform inverse;
    QHash<int,QImage> tiles;
    QHash<int,QRect> dirty;
    QCache<int,QImage> tips{16};
    QCache<quint64,QImage> stamps{64};
    std::exception_ptr failure;
    bool started=false,penInput=false;
    QImage customTip;
    double pressure=1,dabTracking=0;
    QPointF inputPoint,inputTilt;
    bool finishing=false;
    int columns=0;
    State(const TiledImage &image,const BrushSettings &value):settings(value),profile(*value.profile),baseline(image),working(image),inverse(value.localToDocument.inverted()),columns((image.width()+511)/512){
        if(!profile.tipPng.isEmpty()&&profile.tipPng.size()<=1024*1024){QBuffer buffer(&profile.tipPng);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer,"PNG");const auto size=reader.size();if(size.width()>0&&size.height()>0&&size.width()<=512&&size.height()<=512)customTip=reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);}
        if(profile.pressureOpacity)pressureCoverage=TiledImage(image.width(),image.height(),image.pool());
        surface.owner=this;mypaint_surface_init(&surface.api);
        surface.api.draw_dab=[](MyPaintSurface *s,float x,float y,float radius,float r,float g,float b,float alpha,float hardness,float eraser,float aspect,float angle,float lock,float colorize)->int{
            auto *owner=reinterpret_cast<Surface *>(s)->owner;try{
                const QColor c=QColor::fromRgbF(std::clamp(r,0.f,1.f),std::clamp(g,0.f,1.f),std::clamp(b,0.f,1.f));
                int drawn=owner->dab({x,y},radius,c,alpha,hardness,eraser,aspect,angle,lock,colorize,{});
                for(const auto &symT:owner->settings.symmetryTransforms)
                    drawn|=owner->dab({x,y},radius,c,alpha,hardness,eraser,aspect,angle,lock,colorize,symT);
                return drawn;
            }catch(...){owner->failure=std::current_exception();return 0;}
        };
        surface.api.get_color=[](MyPaintSurface *s,float x,float y,float,float *r,float *g,float *b,float *a){
            auto *owner=reinterpret_cast<Surface *>(s)->owner;try{const auto p=owner->inverse.map(QPointF(x,y)).toPoint();QColor c(Qt::transparent);if(QRect({},owner->working.size()).contains(p)){const int key=(p.y()/512)*owner->columns+p.x()/512;const auto found=owner->tiles.constFind(key);c=found==owner->tiles.cend()?owner->working.pixel(p.x(),p.y()):found->pixelColor(p.x()%512,p.y()%512);}*r=c.redF();*g=c.greenF();*b=c.blueF();*a=c.alphaF();}catch(...){owner->failure=std::current_exception();*r=*g=*b=*a=0;}
        };
        brush=mypaint_brush_new();mypaint_brush_from_defaults(brush);
        // Validate persisted mappings before they reach the C library's fixed arrays.
        const auto source=QJsonDocument::fromJson(profile.source).object().value(QStringLiteral("settings")).toObject();
        for(auto it=source.begin();it!=source.end();++it){const auto id=mypaint_brush_setting_from_cname(it.key().toUtf8().constData());if(id<0||id>=MYPAINT_BRUSH_SETTINGS_COUNT)continue;const auto info=mypaint_brush_setting_info(id);const auto object=it.value().toObject();const double base=object.value(QStringLiteral("base_value")).toDouble(info->def);if(std::isfinite(base))mypaint_brush_set_base_value(brush,id,std::clamp(float(base),info->min,info->max));const auto inputs=object.value(QStringLiteral("inputs")).toObject();for(auto input=inputs.begin();input!=inputs.end();++input){const auto inputId=mypaint_brush_input_from_cname(input.key().toUtf8().constData());const auto points=input.value().toArray();if(inputId<0||inputId>=MYPAINT_BRUSH_INPUTS_COUNT||points.size()<2||points.size()>64)continue;bool valid=true;double last=-1e9;for(const auto &entry:points){const auto p=entry.toArray();if(p.size()!=2||!p[0].isDouble()||!p[1].isDouble()||!std::isfinite(p[0].toDouble())||!std::isfinite(p[1].toDouble())||p[0].toDouble()<last||std::abs(p[0].toDouble())>1000000||std::abs(p[1].toDouble())>1000){valid=false;break;}last=p[0].toDouble();}if(!valid)continue;mypaint_brush_set_mapping_n(brush,id,inputId,int(points.size()));for(int i=0;i<points.size();++i){const auto p=points[i].toArray();mypaint_brush_set_mapping_point(brush,id,inputId,i,float(p[0].toDouble()),float(p[1].toDouble()));}}}
        const auto set=[&](MyPaintBrushSetting id,double value){mypaint_brush_set_base_value(brush,id,float(value));};
        set(MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC,std::log(settings.diameter/2));set(MYPAINT_BRUSH_SETTING_HARDNESS,settings.hardness);
        set(MYPAINT_BRUSH_SETTING_COLOR_H,std::max(0.,double(settings.color.hsvHueF())));set(MYPAINT_BRUSH_SETTING_COLOR_S,settings.color.hsvSaturationF());set(MYPAINT_BRUSH_SETTING_COLOR_V,settings.color.valueF());
        set(MYPAINT_BRUSH_SETTING_OPAQUE_MULTIPLY,1);mypaint_brush_set_mapping_n(brush,MYPAINT_BRUSH_SETTING_OPAQUE_MULTIPLY,MYPAINT_BRUSH_INPUT_PRESSURE,0);
        // Size belongs to the diameter and pressure controls. Imported speed,
        // stroke-length and random mappings must not turn a mouse line into a taper.
        for(int input=0;input<MYPAINT_BRUSH_INPUTS_COUNT;++input){
            mypaint_brush_set_mapping_n(brush,MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC,MyPaintBrushInput(input),0);
            mypaint_brush_set_mapping_n(brush,MYPAINT_BRUSH_SETTING_RADIUS_BY_RANDOM,MyPaintBrushInput(input),0);
            // Speed-dependent softness can also make a stationary tip look wider.
            if(input!=MYPAINT_BRUSH_INPUT_PRESSURE)mypaint_brush_set_mapping_n(brush,MYPAINT_BRUSH_SETTING_HARDNESS,MyPaintBrushInput(input),0);
        }
        set(MYPAINT_BRUSH_SETTING_RADIUS_BY_RANDOM,0);
        set(MYPAINT_BRUSH_SETTING_PRESSURE_GAIN_LOG,0);
        if(profile.pressureSize){mypaint_brush_set_mapping_n(brush,MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC,MYPAINT_BRUSH_INPUT_PRESSURE,64);for(int i=0;i<64;++i)mypaint_brush_set_mapping_point(brush,MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC,MYPAINT_BRUSH_INPUT_PRESSURE,i,i/63.f,float(std::log(std::max(profile.minSize,profile.mappedPressure(i/63.)))));}
        // Spacing is a fraction of the current diameter, independent of event rate.
        set(MYPAINT_BRUSH_SETTING_DABS_PER_ACTUAL_RADIUS,1/(2*profile.spacing));
        set(MYPAINT_BRUSH_SETTING_DABS_PER_BASIC_RADIUS,0);
        set(MYPAINT_BRUSH_SETTING_DABS_PER_SECOND,profile.spray?profile.sprayRate:0);
        set(MYPAINT_BRUSH_SETTING_ELLIPTICAL_DAB_RATIO,std::max(1.,double(mypaint_brush_get_base_value(brush,MYPAINT_BRUSH_SETTING_ELLIPTICAL_DAB_RATIO)))/profile.roundness);
        set(MYPAINT_BRUSH_SETTING_ELLIPTICAL_DAB_ANGLE,mypaint_brush_get_base_value(brush,MYPAINT_BRUSH_SETTING_ELLIPTICAL_DAB_ANGLE)+profile.angle);
        set(MYPAINT_BRUSH_SETTING_OFFSET_BY_RANDOM,mypaint_brush_get_base_value(brush,MYPAINT_BRUSH_SETTING_OFFSET_BY_RANDOM)+profile.scatter);
        set(MYPAINT_BRUSH_SETTING_SLOW_TRACKING,profile.smoothing*2);
        dabTracking=mypaint_brush_get_base_value(brush,MYPAINT_BRUSH_SETTING_SLOW_TRACKING_PER_DAB)*profile.smoothing;
        if(settings.mask){set(MYPAINT_BRUSH_SETTING_SMUDGE,0);set(MYPAINT_BRUSH_SETTING_CHANGE_COLOR_H,0);}
    }
    ~State(){if(brush)mypaint_brush_unref(brush);}
    QRect tileRect(int key)const{return QRect((key%columns)*512,(key/columns)*512,512,512).intersected(QRect({},working.size()));}
    QImage &tile(int key){if(!tiles.contains(key))tiles.insert(key,working.region(tileRect(key)).convertToFormat(QImage::Format_ARGB32_Premultiplied));return tiles[key];}
    int dab(QPointF point,double radius,QColor color,double alpha,double hardness,double eraser,double aspect,double angle,double lock,double,const QTransform &symTransform={}){
        if(failure||!std::isfinite(radius)||radius<=0||!std::isfinite(point.x())||!std::isfinite(point.y()))return 0;
        // The engine interpolates raw pressure for each dab, including sparse input.
        const double rawPressure=double(mypaint_brush_get_state(brush,MYPAINT_BRUSH_STATE_PRESSURE));if(penInput&&rawPressure<=0)return 0;
        const double dabPressure=profile.mappedPressure(rawPressure);
        alpha=std::clamp(alpha*profile.flow*(profile.pressureFlow?dabPressure:1),0.,1.);if(alpha<=0||settings.opacity<=0)return 0;
        radius=std::clamp(radius,.2,1000.);aspect=std::clamp(aspect,1.,10.);hardness=std::clamp(hardness,0.,1.);
        QTransform tipToDocument;tipToDocument.translate(point.x(),point.y());tipToDocument.rotate(angle);tipToDocument.scale(radius,radius/aspect);const auto transform=tipToDocument*symTransform*inverse;
        auto affected=transform.mapRect(QRectF(-1,-1,2,2)).toAlignedRect().adjusted(-1,-1,1,1).intersected(QRect({},working.size()));if(!settings.selection.isEmpty())affected=affected.intersected(inverse.mapRect(QRectF(settings.selection.bounds())).toAlignedRect());if(affected.isEmpty())return 0;
        const int tipKey=customTip.isNull()?qRound(hardness*100):-1;auto *mask=customTip.isNull()?tips.object(tipKey):&customTip;if(!mask){auto generated=new QImage(128,128,QImage::Format_ARGB32_Premultiplied);for(int y=0;y<128;++y){auto *line=reinterpret_cast<QRgb *>(generated->scanLine(y));for(int x=0;x<128;++x){const double d=std::hypot((x+ .5-64)/63.,(y+.5-64)/63.);double coverage=d>=1?0:d<=hardness?1:std::pow((1-d)/std::max(.001,1-hardness),2);const quint32 n=(quint32(x)*374761393u+quint32(y)*668265263u)^0x9e3779b9u;const double noise=((n^(n>>13))*1274126177u&65535)/65535.;coverage*=1-profile.grain+profile.grain*std::pow(noise,2);const int a=qRound(coverage*255);line[x]=qRgba(a,a,a,a);}}tips.insert(tipKey,generated);mask=generated;}
        if(settings.mask){const int gray=settings.erase?255:qRound(settings.color.red()*.2126+settings.color.green()*.7152+settings.color.blue()*.0722);color=QColor(gray,gray,gray);}
        const quint64 stampKey=(quint64(tipKey)<<32)|color.rgba();auto *stamp=stamps.object(stampKey);if(!stamp){auto tinted=new QImage(*mask);{QPainter tint(tinted);tint.setCompositionMode(QPainter::CompositionMode_SourceIn);tint.fillRect(tinted->rect(),color);}stamps.insert(stampKey,tinted);stamp=tinted;}
        for(int ty=affected.top()/512;ty<=affected.bottom()/512;++ty)for(int tx=affected.left()/512;tx<=affected.right()/512;++tx){const int key=ty*columns+tx;auto &image=tile(key);const auto rect=tileRect(key);QPainter painter(&image);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.translate(-rect.x(),-rect.y());if(!settings.selection.isEmpty()&&!settings.selection.sampled())painter.setClipPath(inverse.map(settings.selection.path(settings.localToDocument.mapRect(QRectF(rect)).toAlignedRect())));painter.setOpacity(alpha);painter.setCompositionMode(settings.erase&&!settings.mask?QPainter::CompositionMode_DestinationOut:lock>.5&&!settings.mask?QPainter::CompositionMode_SourceAtop:QPainter::CompositionMode_SourceOver);painter.setTransform(transform,true);painter.drawImage(QRectF(-1,-1,2,2),*stamp);painter.end();
            if(profile.pressureOpacity){
                if(!pressureTiles.contains(key))pressureTiles.insert(key,pressureCoverage.region(rect).convertToFormat(QImage::Format_ARGB32_Premultiplied));auto &cap=pressureTiles[key];const auto patch=affected.intersected(rect);QImage footprint(patch.size(),QImage::Format_ARGB32_Premultiplied);footprint.fill(Qt::transparent);{QPainter coverage(&footprint);coverage.setRenderHint(QPainter::SmoothPixmapTransform);coverage.translate(-patch.x(),-patch.y());coverage.setTransform(transform,true);coverage.setOpacity(dabPressure);coverage.drawImage(QRectF(-1,-1,2,2),*mask);}const auto region=patch.translated(-rect.topLeft());for(int y=region.top();y<=region.bottom();++y){auto *to=reinterpret_cast<QRgb *>(cap.scanLine(y));const auto *from=reinterpret_cast<const QRgb *>(footprint.constScanLine(y-region.top()));for(int x=region.left();x<=region.right();++x){const int a=std::max(qAlpha(to[x]),qAlpha(from[x-region.left()]));to[x]=qRgba(a,a,a,a);}}}
            dirty[key]=dirty.value(key).united(affected.intersected(rect));}
        Q_UNUSED(eraser);return 1;
    }
    QRect flush(TiledImage &target){
        QRect bounds;for(auto it=dirty.cbegin();it!=dirty.cend();++it){const auto rect=it.value();const auto full=tileRect(it.key());const auto painted=tiles[it.key()].copy(rect.translated(-full.topLeft()));working.replaceRegion(rect.topLeft(),painted);const auto original=baseline.region(rect);QImage result=painted;const auto cap=profile.pressureOpacity?pressureTiles[it.key()].copy(rect.translated(-full.topLeft())):QImage();if(profile.pressureOpacity)pressureCoverage.replaceRegion(rect.topLeft(),cap);if(settings.opacity<1||profile.pressureOpacity){const auto before=original.convertToFormat(QImage::Format_ARGB32_Premultiplied);for(int y=0;y<rect.height();++y){auto *out=reinterpret_cast<QRgb *>(result.scanLine(y));const auto *old=reinterpret_cast<const QRgb *>(before.constScanLine(y));const auto *coverage=cap.isNull()?nullptr:reinterpret_cast<const QRgb *>(cap.constScanLine(y));for(int x=0;x<rect.width();++x){const int alpha=qRound(settings.opacity*65535*(coverage?qAlpha(coverage[x])/255.:1.));const auto mix=[&](int a,int b){return (a*(65535-alpha)+b*alpha+32767)/65535;};out[x]=qRgba(mix(qRed(old[x]),qRed(out[x])),mix(qGreen(old[x]),qGreen(out[x])),mix(qBlue(old[x]),qBlue(out[x])),mix(qAlpha(old[x]),qAlpha(out[x])));}}}target.replaceRegion(rect.topLeft(),selectedPaintResult(original,result,settings.selection,rect,settings.localToDocument));bounds=bounds.united(rect);}
        // Keep a bounded working set across high-frequency input packets.
        if(tiles.size()>16)tiles.clear();if(pressureTiles.size()>16)pressureTiles.clear();dirty.clear();return bounds;
    }
};
ArtisticStroke::ArtisticStroke(const TiledImage &image,const BrushSettings &settings):state_(std::make_unique<State>(image,settings)){}
ArtisticStroke::~ArtisticStroke()=default;
QRect ArtisticStroke::finish(TiledImage &target,QPointF point,double pressure,bool pen){
    if(state_->profile.smoothing<=0&&state_->dabTracking<=0)return {};
    state_->finishing=true;
    mypaint_brush_set_base_value(state_->brush,MYPAINT_BRUSH_SETTING_SLOW_TRACKING,0);
    mypaint_brush_set_base_value(state_->brush,MYPAINT_BRUSH_SETTING_SLOW_TRACKING_PER_DAB,0);
    return append(target,point,pressure,.016,state_->inputTilt,pen);
}
QRect ArtisticStroke::append(TiledImage &target,QPointF point,double pressure,double seconds,QPointF tilt,bool pen){
    auto &s=*state_;if(target.size()!=s.baseline.size()||!std::isfinite(point.x())||!std::isfinite(point.y())||!std::isfinite(pressure)||!std::isfinite(seconds))throw std::runtime_error("Invalid brush sample");
    s.penInput=pen;s.pressure=pen?std::clamp(pressure,0.,1.):1;
    const bool first=!s.started;const double dt=std::clamp(seconds,.0001,.1);
    // Keep stabilization at low speed, then shorten its delay for fast strokes.
    const double speed=first?0:QLineF(s.inputPoint,point).length()/dt;const double follow=1+speed/600.;
    mypaint_brush_set_base_value(s.brush,MYPAINT_BRUSH_SETTING_SLOW_TRACKING,float(s.finishing?0:s.profile.smoothing*2/follow));
    mypaint_brush_set_base_value(s.brush,MYPAINT_BRUSH_SETTING_SLOW_TRACKING_PER_DAB,float(s.finishing?0:s.dabTracking/follow));
    s.inputPoint=point;s.inputTilt=tilt;
    const float spray=mypaint_brush_get_base_value(s.brush,MYPAINT_BRUSH_SETTING_DABS_PER_SECOND);
    if(first){mypaint_brush_reset(s.brush);mypaint_brush_stroke_to(s.brush,&s.surface.api,float(point.x()),float(point.y()),float(s.pressure),float(std::clamp(tilt.x(),-1.,1.)),float(std::clamp(tilt.y(),-1.,1.)),1);s.started=true;
        // Emit one initial native dab without moving the document coordinate.
        mypaint_brush_set_base_value(s.brush,MYPAINT_BRUSH_SETTING_DABS_PER_SECOND,float(1.0001/dt));}

    mypaint_brush_stroke_to(s.brush,&s.surface.api,float(point.x()),float(point.y()),float(pen?s.pressure:1),float(std::clamp(tilt.x(),-1.,1.)),float(std::clamp(tilt.y(),-1.,1.)),dt);if(first)mypaint_brush_set_base_value(s.brush,MYPAINT_BRUSH_SETTING_DABS_PER_SECOND,spray);if(s.failure)std::rethrow_exception(s.failure);return s.flush(target);
}
}
