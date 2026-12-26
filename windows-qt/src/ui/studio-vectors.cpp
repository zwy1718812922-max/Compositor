#include "main-window.h"
#include "persistence/project-store.h"
#include "domain/shapes.h"
#include "render/compositor.h"
#include "render/studio-path.h"
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QMouseEvent>
#include <QLabel>
#include <QInputDialog>
#include <QFileDialog>
#include <QPaintEngine>
#include <QSaveFile>
#include <QSvgGenerator>
#include <QSvgRenderer>
#include <QXmlStreamReader>
#include <QRegularExpression>
#include <cmath>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void check(bool ok,const char *reason){if(!ok)throw std::runtime_error(reason);}
struct Figure {QPainterPath path;QColor fill;QJsonObject paint;};
static QJsonObject gradientPaint(const QBrush &brush,const QPainterPath &path,const QTransform &world,double opacity){
    const auto *g=brush.gradient();
    if(!g||g->spread()!=QGradient::PadSpread)return {};
    QTransform matrix;
    const auto bounds=path.boundingRect();
    auto box=world.map(path).boundingRect();
    if(box.isEmpty())return {};
    if(g->coordinateMode()==QGradient::ObjectBoundingMode||g->coordinateMode()==QGradient::ObjectMode){
        matrix.translate(bounds.x(),bounds.y());matrix.scale(bounds.width(),bounds.height());
    }else if(g->coordinateMode()!=QGradient::LogicalMode)return {};
    matrix=brush.transform()*matrix*world;
    QPointF a,b;
    if(g->type()==QGradient::LinearGradient){
        const auto *linear=static_cast<const QLinearGradient*>(g);
        a=matrix.map(linear->start());b=matrix.map(linear->finalStop());
        const auto delta=linear->finalStop()-linear->start();
        const auto axis=matrix.map(linear->start()+QPointF(-delta.y(),delta.x()))-a;
        if(QPointF::dotProduct(axis,axis)<1e-12)return {};
        b-=axis*(QPointF::dotProduct(b-a,axis)/QPointF::dotProduct(axis,axis));
    }else if(g->type()==QGradient::RadialGradient){
        const auto *radial=static_cast<const QRadialGradient*>(g);
        if(radial->focalPoint()!=radial->center()||radial->focalRadius()!=0)return {};
        a=matrix.map(radial->center());b=matrix.map(radial->center()+QPointF(radial->radius(),0));
        const auto v=matrix.map(radial->center()+QPointF(0,radial->radius()))-a;
        if(std::abs(QPointF::dotProduct(v,v)-QPointF::dotProduct(b-a,b-a))>1e-4||
            std::abs(QPointF::dotProduct(v,b-a))>1e-4)return {};
    }else return {};
    if(QLineF(a,b).length()<.001)return {};
    auto point=[&](QPointF p){return QJsonObject{{s("x"),(p.x()-box.x())/box.width()},{s("y"),(p.y()-box.y())/box.height()}};};
    QJsonArray stops;
    for(auto [position,color]:g->stops())stops.append(QJsonObject{{s("position"),position},{s("color"),color.name()},{s("opacity"),color.alphaF()}});
    if(stops.size()<2||stops.size()>32)return {};
    QJsonObject data{{s("type"),g->type()==QGradient::LinearGradient?s("linear"):s("radial")},
        {s("start"),point(a)},{s("end"),point(b)},{s("stops"),stops}};
    return {{s("kind"),s("gradient")},{s("gradient"),data},{s("opacity"),opacity},{s("color"),g->stops().front().second.name()}};
}
// Let Qt resolve SVG groups, units, transforms and Bézier commands. Reject
// paints that cannot be represented as editable solid-color paths.
class Capture final:public QPaintEngine {
public:
    Capture():QPaintEngine(AllFeatures){}
    bool begin(QPaintDevice *)override{return true;}
    bool end()override{return true;}
    Type type()const override{return User;}
    void updateState(const QPaintEngineState &st)override{
        if(st.state()&DirtyTransform)t=st.transform();
        brush=st.brush();
        pen=st.pen();
        opacity=st.opacity();
    }
    void drawPixmap(const QRectF &,const QPixmap &,const QRectF &)override{unsupported=true;}
    void drawPath(const QPainterPath &path)override{
        if(unsupported||path.isEmpty())return;
        if(painter()){brush=painter()->brush();pen=painter()->pen();opacity=painter()->opacity();}
        if(figures.size()>400||path.elementCount()>100000){unsupported=true;return;}
        auto shade=[&](QColor c){c.setAlphaF(c.alphaF()*opacity);return c;};
        if(brush.style()==Qt::SolidPattern)figures.append({t.map(path),shade(brush.color())});
        else if(brush.gradient()){
            auto paint=gradientPaint(brush,path,t,opacity);
            if(paint.isEmpty()){unsupported=true;return;}
            figures.append({t.map(path),QColor(paint.value(s("color")).toString()),paint});
        }else if(brush.style()!=Qt::NoBrush)unsupported=true;
        if(pen.style()!=Qt::NoPen&&pen.brush().style()!=Qt::NoBrush&&pen.color().alpha()!=0){
            if(pen.style()!=Qt::SolidLine||pen.brush().style()!=Qt::SolidPattern){unsupported=true;return;}
            QPainterPathStroker stroke(pen);figures.append({t.map(stroke.createStroke(path)),shade(pen.color())});
        }
    }
    void drawRects(const QRectF *rs,int n)override{for(int i=0;i<n;++i){QPainterPath path;path.addRect(rs[i]);drawPath(path);}}
    void drawEllipse(const QRectF &r)override{QPainterPath path;path.addEllipse(r);drawPath(path);}
    void drawPolygon(const QPointF *pts,int n,PolygonDrawMode mode)override{
        if(n<2)return;
        QPainterPath path;path.moveTo(*pts);for(int i=1;i<n;++i)path.lineTo(pts[i]);
        if(mode!=PolylineMode)path.closeSubpath();drawPath(path);
    }
    QList<Figure> figures;bool unsupported=false;
private:
    QTransform t;QBrush brush;QPen pen;double opacity=1;
};
struct PathDevice:QPaintDevice {
    mutable Capture engine;QSize size;
    QPaintEngine *paintEngine()const override{return &engine;}
    int metric(PaintDeviceMetric m)const override{
        switch(m){
        case PdmWidth:return size.width();case PdmHeight:return size.height();
        case PdmDpiX:case PdmDpiY:case PdmPhysicalDpiX:case PdmPhysicalDpiY:return 96;
        case PdmDevicePixelRatio:return 1;
        case PdmDevicePixelRatioScaled:return int(devicePixelRatioFScale());
        case PdmDepth:return 32;
        default:return QPaintDevice::metric(m);
        }
    }
};
static QList<Figure> readSvg(QByteArray xml){
    QXmlStreamReader reader(xml);
    while(!reader.atEnd()){
        auto token=reader.readNext();
        if(token==QXmlStreamReader::StartElement){
            auto name=reader.name();
            check(name==u"svg"||name==u"g"||name==u"path"||name==u"rect"||name==u"ellipse"||
                name==u"line"||name==u"circle"||name==u"polygon"||name==u"polyline"||name==u"defs"||
                name==u"linearGradient"||name==u"radialGradient"||name==u"stop"||
                name==u"title"||name==u"desc","SVG contains unsupported elements");
            for(auto a:reader.attributes()){
                const auto value=a.value().toString().trimmed();
                check(a.name()!=u"href"&&!a.name().startsWith(u"on"),"Unsupported SVG reference");
                if(value.contains(s("url("),Qt::CaseInsensitive)){
                    static const QRegularExpression local(s("^url[(]#[a-zA-Z_][a-zA-Z0-9_.-]*[)]$"));
                    check(a.name()==u"fill"&&local.match(value).hasMatch(),"Only local gradient fills are supported");
                }
            }
        }else if(token==QXmlStreamReader::DTD){
            check(reader.entityDeclarations().isEmpty(),"SVG entities are unsupported");
        }
    }
    check(!reader.hasError(),"Invalid SVG");
    QSvgRenderer source;source.setOptions(QtSvg::Tiny12FeaturesOnly|QtSvg::DisableAnimations);
    check(source.load(xml),"Cannot parse SVG");PathDevice device;device.size=source.defaultSize();
    check(!device.size.isEmpty()&&device.size.width()<=16384&&device.size.height()<=16384,"SVG dimensions invalid");
    QPainter p(&device);source.render(&p,QRectF({},device.size));p.end();
    check(!device.engine.unsupported,"Convert SVG to solid paths first");
    check(!device.engine.figures.isEmpty(),"SVG did not produce paths");
    return device.engine.figures;
}
static Layer makeShape(Figure fig,const QString &name,const QString &parent){
    auto box=fig.path.boundingRect();check(!box.isEmpty()&&box.width()<=16384&&box.height()<=16384,"Empty or oversized path");
    auto shape=shapeSettings(s("rect"),box.size(),fig.fill.name());
    shape[s("geometry")]=encodePath(fig.path.translated(-box.topLeft()));
    if(!fig.paint.isEmpty())shape[s("paint")]=fig.paint;
    auto p=baseLayer(s("shape"),name);p[s("shape")]=shape;p[s("x")]=box.left();p[s("y")]=box.top();p[s("opacity")]=fig.fill.alphaF();
    if(!parent.isEmpty())p[s("parentId")]=parent;
    return Layer{p};
}
void importSvgShapes(Snapshot &state,const QByteArray &xml,const QString &parent){
    state.selectedLayers.clear();
    for(auto &fig:readSvg(xml)){
        auto shape=makeShape(fig,s("SVG"),parent);state.selectedLayers.insert(shape.id());state.properties[s("activeId")]=shape.id();
        state.layers.push_back(std::move(shape));
    }
    canonicalizeLayers(state);
}
QList<QPainterPath> shapeRegions(const QList<QPainterPath> &paths){
    check(paths.size()>=2&&paths.size()<=32,"Select 2 to 32 shapes");
    QList<QPainterPath> regions;
    int total=0;
    for(const auto &path:paths){
        check(path.elementCount()<=4096,"Simplify paths before splitting");
        QList<QPainterPath> next;total=0;
        auto append=[&](const QPainterPath &part){
            if(part.isEmpty()||part.boundingRect().isEmpty())return;
            total+=part.elementCount();
            check(total<=20000&&next.size()<256,"Too many intersections");
            next.append(part);
        };
        auto remaining=path;
        for(const auto &part:regions){
            if(!part.boundingRect().intersects(path.boundingRect())){append(part);continue;}
            append(part.subtracted(path));append(part.intersected(path));
            remaining=remaining.subtracted(part);
            check(remaining.elementCount()<=20000,"Too many intersections");
        }
        append(remaining);regions=std::move(next);
    }
    return regions;
}
class RegionPicker final:public QWidget{
    QList<QPainterPath> regions;
    QSet<int> chosen;
    QRectF area;
    QTransform placement()const{
        auto scale=std::min((width()-30.)/area.width(),(height()-30.)/area.height());
        QTransform t;t.translate(width()*.5,height()*.5);t.scale(scale,scale);
        t.translate(-area.center().x(),-area.center().y());return t;
    }
public:
    explicit RegionPicker(QList<QPainterPath> parts):regions(std::move(parts)){
        setMinimumSize(460,340);setCursor(Qt::PointingHandCursor);
        for(const auto &part:regions)area|=part.boundingRect();
        check(!area.isEmpty(),"No selectable regions");
    }
    void mousePressEvent(QMouseEvent *event)override{
        if(event->button()!=Qt::LeftButton)return;
        auto pt=placement().inverted().map(event->position());
        for(int i=0;i<regions.size();++i)if(regions[i].contains(pt)){
            if(!chosen.remove(i))chosen.insert(i);
            update();return;
        }
    }
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setTransform(placement());
        p.setPen(QPen(palette().text(),0));
        for(int i=0;i<regions.size();++i){
            p.setBrush(chosen.contains(i)?palette().highlight():palette().base());p.drawPath(regions[i]);
        }
    }
    QPainterPath result()const{
        QPainterPath path;
        for(int i=0;i<regions.size();++i)if(chosen.contains(i))path=path.united(regions[i]);
        return path;
    }
};
class MeshEditor final:public QWidget{
public:
    QJsonArray colors,xs,ys;
    int n=0,drag=-1;
    explicit MeshEditor(const QJsonObject &shape,QColor initial){
        setMinimumSize(430,360);colors=shape.value(s("meshColors")).toArray();
        n=qRound(std::sqrt(double(colors.size())));
        if(n<2){n=3;for(int k=0;k<9;++k)colors.append(initial.name());}
        xs=shape.value(s("meshX")).toArray();ys=shape.value(s("meshY")).toArray();
        if(xs.size()!=n||ys.size()!=n)resetKnots();
    }
    void resetKnots(){
        xs={};ys={};for(int i=0;i<n;++i){xs.append(double(i)/(n-1));ys.append(double(i)/(n-1));}
    }
    void resizeGrid(int count){
        if(n==count)return;
        QJsonArray next;
        for(int y=0;y<count;++y)for(int x=0;x<count;++x)
            next.append(colors[qRound(double(y)*(n-1)/(count-1))*n+qRound(double(x)*(n-1)/(count-1))]);
        colors=next;n=count;resetKnots();update();
    }
    QPointF at(int index)const{return {18+(width()-36)*xs[index%n].toDouble(),18+(height()-36)*ys[index/n].toDouble()};}
    int hit(QPointF point)const{
        for(int i=0;i<n*n;++i)if(QLineF(point,at(i)).length()<=13)return i;
        return -1;
    }
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(palette().text(),1));
        for(int i=0;i<n*n;++i){
            if(i%n)p.drawLine(at(i-1),at(i));
            if(i>=n)p.drawLine(at(i-n),at(i));
        }
        for(int i=0;i<n*n;++i){p.setBrush(QColor(colors[i].toString()));p.drawEllipse(at(i),10,10);}
    }
    void mousePressEvent(QMouseEvent *e)override{drag=hit(e->position());}
    void mouseReleaseEvent(QMouseEvent *)override{drag=-1;}
    void mouseMoveEvent(QMouseEvent *e)override{
        if(drag<0)return;
        auto change=[&](QJsonArray &list,int i,double v){
            if(i&&i<n-1)list[i]=std::clamp(v,list[i-1].toDouble()+.012,list[i+1].toDouble()-.012);
        };
        change(xs,drag%n,(e->position().x()-18)/(width()-36));change(ys,drag/n,(e->position().y()-18)/(height()-36));update();
    }
    void mouseDoubleClickEvent(QMouseEvent *e)override{
        int i=hit(e->position());if(i<0)return;drag=-1;
        auto color=QColorDialog::getColor(QColor(colors[i].toString()),this);
        if(color.isValid()){colors[i]=color.name();update();}
    }
};
void MainWindow::studioVectors(const QString &key){
    if(!canvas())return;
    auto doc=canvas()->document();auto snap=doc->snapshot();auto rev=doc->revision();
    auto *l=snap.find(snap.activeId());check(l&&!layerLocked(snap,*l),"Select an unlocked layer");
    const auto parent=l->properties.value(s("parentId")).toString();
    auto shape=l->properties.value(s("shape")).toObject();
    auto title=findChild<QAction*>(key)->text();bool ok=false;
    auto edit=[&](auto fn){
        check(canvas()&&canvas()->document()==doc&&doc->revision()==rev&&doc->snapshot().activeId()==l->id()&&
            snap.selectedLayers==doc->snapshot().selectedLayers&&!doc->inTransaction(),"Document changed");doc->edit(title,[&](Snapshot &state){fn(state);validateMetadata(ProjectStore::metadata(state));});
    };
    auto add=[&](QPainterPath path,QColor color){
        auto item=makeShape({path,color},title,parent);
        edit([&](Snapshot &state){
            state.properties[s("activeId")]=item.id();state.selectedLayers={item.id()};
            state.layers.push_back(item);canonicalizeLayers(state);
        });
    };
    if(key==s("svgIn")){
        QFile file(QFileDialog::getOpenFileName(this,title,{},s("SVG (*.svg)")));if(file.fileName().isEmpty())return;
        check(file.open(QIODevice::ReadOnly)&&file.size()<=4000000,"Invalid SVG file");auto xml=file.readAll();
        edit([&](Snapshot &state){importSvgShapes(state,xml,parent);});return;
    }
    if(key==s("trace")){
        check(!l->pixels.isNull()&&qint64(l->pixels.width())*l->pixels.height()<=16000000,"Select a bitmap up to 16 MP");
        int threshold=QInputDialog::getInt(this,title,QStringLiteral("黑白阈值"),128,1,255,1,&ok);if(!ok)return;
        QPainterPath result;result.setFillRule(Qt::WindingFill);
        for(int y=0;y<l->pixels.height();++y){
            auto row=l->pixels.region(QRect(0,y,l->pixels.width(),1));int start=-1;
            for(int x=0;x<=row.width();++x){
                bool dark=x<row.width()&&qAlpha(row.pixel(x,0))>127&&qGray(row.pixel(x,0))<threshold;
                if(dark&&start<0)start=x;
                if(!dark&&start>=0){result.addRect(start,y,x-start,1);start=-1;}
            }
            check(result.elementCount()<100000,"Trace too complex, reduce resolution");
        }
        add(layerTransform(l->properties).map(result.simplified()),Qt::black);return;
    }
    check(l->type()==s("shape"),"Select a shape");
    auto world=[](const Layer &a){return layerTransform(a.properties).map(shapePath(a.properties.value(s("shape")).toObject()));};
    auto path=world(*l);QColor color(shape.value(s("fill")).toString());if(!color.isValid())color=Qt::black;
    if(key==s("svgOut")){
        auto name=QFileDialog::getSaveFileName(this,title,s("Shapes.svg"),s("SVG (*.svg)"));if(name.isEmpty())return;
        QSaveFile file(name);check(file.open(QIODevice::WriteOnly),"Cannot save SVG");
        QSvgGenerator svg;svg.setOutputDevice(&file);svg.setSize(snap.size());svg.setViewBox(QRect({},snap.size()));
        QPainter p(&svg);
        for(auto &a:snap.layers)if(a.type()==s("shape")&&(snap.selectedLayers.contains(a.id())||a.id()==l->id())){
            auto props=a.properties.value(s("shape")).toObject();
            check(!props.contains(s("meshColors")),"SVG export requires solid fills");
            auto fill=QColor(props.value(s("fill")).toString()),stroke=QColor(props.value(s("stroke")).toString());
            p.save();p.setTransform(layerTransform(a.properties));p.setOpacity(a.properties.value(s("opacity")).toDouble(1));
            if(props.contains(s("coloredPaths"))){
                for(const auto &v:props.value(s("coloredPaths")).toArray()){
                    auto part=v.toObject();p.fillPath(decodePath(part.value(s("path")).toArray()),QColor(part.value(s("color")).toString()));
                }
            }else if(props.contains(s("paint"))){
                const auto paint=props.value(s("paint")).toObject();
                const auto kind=paint.value(s("kind"));
                p.save();p.setOpacity(p.opacity()*paint.value(s("opacity")).toDouble(1));
                if(kind==s("solid"))p.fillPath(shapePath(props),QColor(paint.value(s("color")).toString()));
                else if(kind==s("gradient")){
                    const auto g=paint.value(s("gradient")).toObject();
                    const auto size=layerSize(a);
                    auto pos=[&](const char *key){
                        auto v=g.value(s(key)).toObject();
                        return QPointF(v.value(s("x")).toDouble()*size.width(),v.value(s("y")).toDouble()*size.height());
                    };
                    const auto start=pos("start"),end=pos("end");
                    QGradient gradient;
                    if(g.value(s("type"))==s("linear"))gradient=QLinearGradient(start,end);
                    else if(g.value(s("type"))==s("radial"))gradient=QRadialGradient(start,QLineF(start,end).length());
                    else throw std::runtime_error("Unsupported SVG gradient type");
                    for(auto value:g.value(s("stops")).toArray()){
                        auto stop=value.toObject();QColor c(stop.value(s("color")).toString());
                        if(g.value(s("useOpacity")).toBool(true))c.setAlphaF(stop.value(s("opacity")).toDouble(1));
                        const auto x=stop.value(s("position")).toDouble();
                        gradient.setColorAt(g.value(s("reverse")).toBool()?1-x:x,c);
                    }
                    p.fillPath(shapePath(props),QBrush(gradient));
                }else check(kind==s("none"),"Unsupported SVG pattern");
                p.restore();
            }else if(fill.isValid())p.fillPath(shapePath(props),fill);
            if(stroke.isValid())p.strokePath(shapePath(props),QPen(stroke,props.value(s("strokeWidth")).toDouble(1)));
            p.restore();
        }
        check(p.end()&&file.commit(),"Cannot commit SVG");return;
    }
    if(key==s("clipShape")){
        edit([&](Snapshot &state){
            bool base=false,found=false;
            for(auto &item:state.layers)if(item.properties.value(s("parentId")).toString()==parent){
                if(item.id()==l->id()){base=true;item.properties[s("clipping")]=false;continue;}
                if(!state.selectedLayers.contains(item.id())){base=false;continue;}
                check(base&&item.type()==s("raster")&&!layerLocked(state,item),"Select contiguous images above the active shape");
                item.properties[s("clipping")]=true;found=true;
            }
            check(found,"Select images above the active shape");
        });return;
    }
    if(key==s("boolean")){
        QStringList ops={QStringLiteral("合并"),QStringLiteral("交集"),QStringLiteral("减去其他形状"),QStringLiteral("异或"),QStringLiteral("复合路径")};
        ops.append(QStringLiteral("点选区域生成"));
        int op=ops.indexOf(QInputDialog::getItem(this,title,QStringLiteral("保留原图层，在上方生成新形状"),ops,0,false));if(op<0)return;
        if(op==5){
            QList<QPainterPath> paths{path};
            for(auto &a:snap.layers)if(a.id()!=l->id()&&snap.selectedLayers.contains(a.id())&&a.type()==s("shape"))paths<<world(a);
            QDialog dialog(this);dialog.setWindowTitle(title);QVBoxLayout layout(&dialog);
            QLabel hint(QStringLiteral("单击选择或取消区域，确认后合并为新形状。"));
            RegionPicker picker(shapeRegions(paths));QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
            layout.addWidget(&hint);layout.addWidget(&picker);layout.addWidget(&buttons);
            connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
            connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
            if(dialog.exec()){const auto result=picker.result();if(!result.isEmpty())add(result,color);}
            return;
        }
        bool other=false;
        for(auto &a:snap.layers)if(a.id()!=l->id()&&snap.selectedLayers.contains(a.id())&&a.type()==s("shape")){
            auto b=world(a);other=true;
            if(op==0)path=path.united(b);else if(op==1)path=path.intersected(b);
            else if(op==2)path=path.subtracted(b);else if(op==3)path=path.united(b).subtracted(path.intersected(b));
            else{path.setFillRule(Qt::OddEvenFill);path.addPath(b);}
            check(path.elementCount()<=100000,"Result too complex");
        }
        check(other,"Select multiple shapes");add(path,color);
    }else if(key==s("mesh")){
        QDialog d(this);d.setWindowTitle(title);QVBoxLayout form(&d);
        QLabel caption(QStringLiteral("每边节点数 · 双击节点改色，拖动调整行列"));form.addWidget(&caption);
        MeshEditor editor(shape,color);QSpinBox count;count.setRange(2,8);count.setValue(editor.n);
        form.addWidget(&count);form.addWidget(&editor);
        connect(&count,&QSpinBox::valueChanged,&editor,&MeshEditor::resizeGrid);
        QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);form.addWidget(&buttons);
        connect(&buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);connect(&buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
        if(!d.exec())return;
        shape.remove(s("coloredPaths"));shape[s("meshColors")]=editor.colors;shape[s("meshX")]=editor.xs;shape[s("meshY")]=editor.ys;
        edit([&](Snapshot &state){state.find(l->id())->properties[s("shape")]=shape;});
    }else if(key==s("nodes")){
        check(!shape.contains(s("coloredPaths")),"Select a single-color path");
        auto entries=encodePath(shapePath(shape));check(entries.size()<=5001,"Too many nodes for numeric editing");
        QDialog d(this);d.setWindowTitle(title);d.resize(530,520);QVBoxLayout layout(&d);
        QTableWidget table(int(entries.size()-1),3);table.setHorizontalHeaderLabels({QStringLiteral("节点"),s("X"),s("Y")});
        layout.addWidget(&table);
        QStringList types={QStringLiteral("起点"),QStringLiteral("直线"),QStringLiteral("控制柄"),QStringLiteral("控制柄或终点")};
        for(int i=1;i<entries.size();++i){
            auto e=entries[i].toArray();auto *kind=new QTableWidgetItem(types[e[0].toInt()]);kind->setFlags(Qt::ItemIsEnabled);
            table.setItem(i-1,0,kind);
            for(int k=1;k<=2;++k)table.setItem(i-1,k,new QTableWidgetItem(QString::number(e[k].toDouble(),'g',15)));
        }
        QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout.addWidget(&buttons);
        connect(&buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);connect(&buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
        if(!d.exec())return;
        for(int i=1;i<entries.size();++i){
            auto e=entries[i].toArray();
            for(int k=1;k<=2;++k){
                double v=table.item(i-1,k)->text().toDouble(&ok);
                check(ok&&std::isfinite(v)&&std::abs(v)<=16384,"Invalid path coordinate");e[k]=v;
            }
            entries[i]=e;
        }
        auto result=decodePath(entries);auto bounds=result.boundingRect();
        check(!bounds.isEmpty()&&bounds.width()<=16384&&bounds.height()<=16384,"Invalid path bounds");
        auto t=layerTransform(l->properties);t.translate(bounds.x(),bounds.y());
        shape[s("width")]=bounds.width();shape[s("height")]=bounds.height();
        shape[s("geometry")]=encodePath(result.translated(-bounds.topLeft()));
        edit([&](Snapshot &state){auto *item=state.find(l->id());item->properties[s("shape")]=shape;transformLayerProperties(*item,decomposeTransform(t));});
    }else if(key==s("taper")){
        double a=QInputDialog::getDouble(this,title,QStringLiteral("起点宽度"),2,0,2048,1,&ok);if(!ok)return;
        double b=QInputDialog::getDouble(this,title,QStringLiteral("终点宽度"),12,0,2048,1,&ok);if(!ok)return;
        const auto handles=QInputDialog::getText(this,title,QStringLiteral("内部宽度控制点，格式为百分比=宽度，逗号分隔"),QLineEdit::Normal,s("50=")+QString::number((a+b)/2),&ok);
        if(!ok)return;
        QMap<double,double> widths{{0.,a},{1.,b}};
        for(auto pair:handles.split(u',',Qt::SkipEmptyParts)){
            const auto fields=pair.split(u'=');check(fields.size()==2,"Invalid width stop");
            auto t=fields[0].toDouble(&ok);check(ok&&t>0&&t<100,"Invalid width position");
            auto value=fields[1].toDouble(&ok);check(ok&&value>=0&&value<=2048,"Invalid width");widths[t/100.]=value;
        }
        path.setCachingEnabled(true);double length=path.length();check(length>0,"Empty path");
        int n=std::clamp(int(std::min(8192.,length)),16,8192);QPolygonF left,right;
        for(int i=0;i<=n;++i){
            double t=double(i)/n,u=path.percentAtLength(t*length);
            auto upper=widths.upperBound(t);if(upper==widths.end())--upper;
            auto lower=std::prev(upper);double width=std::lerp(lower.value(),upper.value(),(t-lower.key())/(upper.key()-lower.key()));
            auto pt=path.pointAtPercent(u);auto normal=QLineF::fromPolar(width*.5,path.angleAtPercent(u)+90).p2();
            left<<pt+normal;right<<pt-normal;
        }
        std::reverse(right.begin(),right.end());left+=right;QPainterPath outline;outline.addPolygon(left);outline.closeSubpath();add(outline,color);
    }else if(key==s("array")){
        int count=QInputDialog::getInt(this,title,QStringLiteral("总数"),6,2,256,1,&ok);if(!ok)return;
        auto radius=QInputDialog::getInt(this,title,QStringLiteral("半径，0 表示水平重复"),0,0,8192,1,&ok);if(!ok)return;
        auto gap=radius?0:QInputDialog::getInt(this,title,QStringLiteral("间距"),10,0,8192,1,&ok);if(!ok)return;
        auto pivot=path.boundingRect().center()+QPointF(0,radius);
        edit([&](Snapshot &state){
            for(int i=1;i<count;++i){
                QTransform t;
                if(radius){t.translate(pivot.x(),pivot.y());t.rotate(360.*i/count);t.translate(-pivot.x(),-pivot.y());}
                else t.translate(i*(path.boundingRect().width()+gap),0);
                auto copy=*l;copy.properties[s("id")]=QUuid::createUuid().toString(QUuid::WithoutBraces);
                transformLayerProperties(copy,decomposeTransform(layerTransform(l->properties)*t));state.layers.push_back(copy);state.selectedLayers.insert(copy.id());
            }
            canonicalizeLayers(state);
        });
    }
}
}
