#include "studio-language.h"
#include "main-window.h"
#include "production.h"
#include "persistence/project-store.h"
#include "domain/artboards.h"
#include "domain/shapes.h"
#include "render/studio-path.h"
#include "render/text-layout.h"
#include "render/compositor.h"
#include <QColorDialog>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QImageReader>
#include <QBuffer>
#include <QScrollArea>
#include <QStatusBar>
#include <QPushButton>
#include <QRegularExpression>
#include <cmath>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void ensure(bool v,const char *msg){if(!v)throw std::runtime_error(msg);}
static bool confirm(QDialog &dialog,QFormLayout &layout){
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    layout.addRow(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    return dialog.exec()==QDialog::Accepted;
}
void replaceTypeText(Layer &layer,const QString &from,const QString &to){
    auto &p=layer.properties;auto text=p.value(s("text")).toString();
    if(from.isEmpty()||from==to||!text.contains(from))return;
    clearTextCache(layer);
    QJsonArray runs=p.value(s("textRuns")).toArray();
    const int delta=int(to.size()-from.size());
    for(int i=0;(i=int(text.indexOf(from,i)))>=0;i+=int(to.size())){
        if(text.size()+delta>10000)throw std::runtime_error("Replacement exceeds text limit");
        auto adjust=[&](int x){return x<=i?x:x>=i+from.size()?x+delta:int(i+to.size());};
        QJsonArray next;
        for(auto v:runs){
            auto r=v.toObject();int a=r.value(s("start")).toInt(),b=a+r.value(s("length")).toInt();
            if(adjust(b)<=adjust(a))continue;
            r[s("start")]=adjust(a);r[s("length")]=adjust(b)-adjust(a);next.append(r);
        }
        runs=next;text.replace(i,from.size(),to);
    }
    p[s("text")]=text;if(runs.isEmpty())p.remove(s("textRuns"));else p[s("textRuns")]=runs;
}
static QStringList pageIds(const Snapshot &snap){
    QStringList ids;for(auto &l:snap.layers)if(isArtboard(l))ids<<l.id();return ids;
}
static QRectF bounds(const Layer &l){return layerTransform(l.properties).mapRect(QRectF({},layerSize(l)));}
void MainWindow::studioDesign(const QString &key){
    const auto title=findChild<QAction*>(key)->text();
    bool ok=false;
    if(key==s("templates")){
        const QList<QSize> dims={{841,1189},{594,841},{420,594},{297,420}};
        QDialog dlg(this);dlg.setWindowTitle(title);QFormLayout form(&dlg);QComboBox paper,orientation;
        for(int i=0;i<4;++i)paper.addItem(s("A%1   %2 × %3 mm").arg(i).arg(dims[i].width()).arg(dims[i].height()));
        orientation.addItems({QStringLiteral("竖向"),QStringLiteral("横向")});
        QSpinBox density,count,cols,gutter;
        density.setRange(36,600);density.setValue(300);count.setRange(1,64);cols.setRange(1,64);
        gutter.setRange(0,1000);gutter.setValue(32);
        QLabel dimensions;
        form.addRow(QStringLiteral("纸张"),&paper);form.addRow(QStringLiteral("方向"),&orientation);
        form.addRow(s("DPI"),&density);form.addRow(QStringLiteral("画板数"),&count);
        form.addRow(QStringLiteral("列数"),&cols);form.addRow(QStringLiteral("间距 / px"),&gutter);
        form.addRow(&dimensions);
        auto sizeFor=[&]{auto size=dims[paper.currentIndex()]*(density.value()/25.4);if(orientation.currentIndex())size.transpose();return size;};
        auto updateDimensions=[&]{
            auto size=sizeFor();int c=std::min(count.value(),cols.value());int rows=(count.value()+c-1)/c;
            auto w=c*size.width()+(c-1)*gutter.value(),h=rows*size.height()+(rows-1)*gutter.value();
            dimensions.setText(QStringLiteral("%1 × %2 px").arg(w).arg(h)+(std::max(w,h)>16384?QStringLiteral(" · 超出上限，请降低 DPI 或调整列数"):QString{}));
        };
        for(auto *v:{&density,&count,&cols,&gutter})connect(v,&QSpinBox::valueChanged,&dlg,updateDimensions);
        for(auto *v:{&paper,&orientation})connect(v,&QComboBox::currentIndexChanged,&dlg,updateDimensions);
        updateDimensions();
        if(!confirm(dlg,form))return;
        auto size=sizeFor();
        auto state=blankDocument(size,pool_);state.layers.clear();state.properties[s("resolution")]=density.value();
        for(int i=0;i<count.value();++i){
            auto x=(i%cols.value())*(size.width()+gutter.value()),y=(i/cols.value())*(size.height()+gutter.value());
            createArtboard(state,QRect(QPoint(x,y),size),s("#ffffff"));
        }
        addDocument(state,true,{},paper.currentText());return;
    }
    if(!canvas())return;
    auto doc=canvas()->document();auto snap=doc->snapshot();auto rev=doc->revision();
    const auto id=snap.activeId();auto *active=snap.find(id);
    auto edit=[&](auto change){
        ensure(doc->revision()==rev&&!doc->inTransaction()&&canvas()&&canvas()->document()==doc&&
            doc->snapshot().activeId()==id&&doc->snapshot().selectedLayers==snap.selectedLayers,"Document changed");
        doc->edit(title,[&](Snapshot &state){change(state);validateMetadata(ProjectStore::metadata(state));});
    };
    auto changeLayer=[&](auto change){
        ensure(active&&!layerLocked(snap,*active),"Select an unlocked layer");
        edit([&](Snapshot &state){auto &l=*state.find(id);if(l.type()==s("text"))clearTextCache(l);change(l,l.properties);});
    };
    const auto pages=pageIds(snap);
    if(key==s("checkPrint")){
        const bool english=property("studioEnglish").toBool();
        auto warnings=printWarnings(snap,settings_->value(s("print/bleed"),0).toDouble(),english);
        if(settings_->value(s("print/bleed"),0).toDouble()<3)warnings<<(english?QStringLiteral("Previous export bleed is below 3 mm. Check printer requirements."):QStringLiteral("上次导出预设出血小于 3 mm，请核对印厂要求。"));
        if(snap.properties.value(s("colorMode"))!=s("CMYK"))warnings<<(english?QStringLiteral("RGB project. Soft proof with the printer profile."):QStringLiteral("RGB 工程，印前请用目标 ICC 软打样。"));
        QMessageBox box(QMessageBox::Information,title,{},QMessageBox::Ok,this);box.setTextFormat(Qt::PlainText);
        box.setText(warnings.isEmpty()?QStringLiteral("未检测到常见印前问题"):warnings.join(u'\n'));box.exec();return;
    }
    if(key==s("boardPreview")||key==s("proofGamut")){
        std::shared_ptr<ColorProfile> profile;
        if(key==s("proofGamut")){
            QFile f(QFileDialog::getOpenFileName(this,title,settings_->value(s("print/icc")).toString(),s("ICC (*.icc *.icm)")));
            if(f.fileName().isEmpty())return;
            ensure(f.open(QIODevice::ReadOnly)&&f.size()<=4194304,"Cannot read ICC");
            profile=ColorProfile::create(f.readAll());settings_->setValue(s("print/icc"),f.fileName());
        }
        auto images=std::make_shared<QList<QImage>>();
        jobs_.submit(doc->id(),title,512LL<<20,[profile,images,snap,pages](auto c)->QVariant{
            for(auto &page:(!profile&&!pages.isEmpty()?pages:QStringList{QString{}})){
                if(c->load())return false;
                auto state=page.isEmpty()?snap:artboardProject(snap,page);
                auto size=state.size();double scale=std::min(1.,(profile?700.:320.)/std::max(size.width(),size.height()));
                auto img=compositor::render(state,QRect({},size),scale,false,true);
                if(profile){
                    *images<<profile->proof(img)<<profile->gamutWarning(img);
                }else *images<<img;
                ensure(images->size()<=256,"Preview page limit exceeded");
            }return true;
        },[this,images,title,profile](const Scheduler::Result &r){
            if(r.cancelled)return;
            if(!r.error.isEmpty()){statusBar()->showMessage(r.error,10000);return;}
            QDialog d(this);d.resize(880,650);d.setWindowTitle(profile?QStringLiteral("左：软打样  右：品红标记 ICC 色域外颜色"):title);
            QVBoxLayout layout(&d);QScrollArea scroll;auto *body=new QWidget;auto *grid=new QGridLayout(body);int i=0;
            for(auto &img:*images){auto *label=new QLabel;label->setPixmap(QPixmap::fromImage(img));grid->addWidget(label,i/2,i%2);++i;}
            scroll.setWidget(body);layout.addWidget(&scroll);d.exec();
        });return;
    }
    if(key==s("collect")){studioAutomation(key);return;}
    if(key==s("findText")){
        auto from=QInputDialog::getText(this,title,QStringLiteral("查找"));if(from.isEmpty())return;
        int count=0;for(auto &l:snap.layers)if(l.type()==s("text")&&!layerLocked(snap,l))count+=int(l.properties.value(s("text")).toString().count(from));
        if(!count){statusBar()->showMessage(QStringLiteral("未找到可编辑匹配项"),5000);return;}
        auto to=QInputDialog::getText(this,title,studioLabel(this,QStringLiteral("替换 %1 处，留空删除")).arg(count),QLineEdit::Normal,{},&ok);
        if(ok){
            QJsonObject op{{s("op"),s("replaceText")},{s("from"),from},{s("to"),to}};
            edit([&](Snapshot &next){applyStudioStep(next,op);});
            auto steps=property("steps").toStringList();
            if(property("record").toBool()&&steps.size()<128){steps<<QString::fromUtf8(QJsonDocument(op).toJson(QJsonDocument::Compact));setProperty("steps",steps);}
        }
        return;
    }
    if(key==s("layerComps")){
        auto comps=snap.properties.value(key).toObject();auto names=comps.keys();
        names.prepend(QStringLiteral("＋ 保存可见性、位置、颜色和透明度"));
        auto name=QInputDialog::getItem(this,title,QStringLiteral("选择或新建"),names,0,false,&ok);if(!ok)return;
        const QStringList fields={s("blend"),s("fillOpacity"),s("skew"),s("flipX"),s("flipY"),s("styles"),s("stylesEnabled"),s("visible"),s("x"),s("y"),s("opacity"),s("color"),s("scale"),s("scaleY"),s("rotation"),s("shape"),s("fill")};
        if(name==names.first()){
            name=QInputDialog::getText(this,title,QStringLiteral("方案名称")).trimmed();if(name.isEmpty())return;
            QJsonObject styleData;
            for(auto &l:snap.layers){
                QJsonObject style;for(auto &k:fields)style[k]=l.properties.value(k);
                styleData[l.id()]=style;
            }
            comps[name]=styleData;
            ensure(QJsonDocument(comps).toJson(QJsonDocument::Compact).size()<=4000000,"Layer comps exceed limit");
            edit([&](Snapshot &state){state.properties[key]=comps;});
        }else edit([&](Snapshot &state){
            auto styleData=comps.value(name).toObject();
            for(auto &l:state.layers)if(!layerLocked(state,l)&&styleData.contains(l.id())){
                auto style=styleData.value(l.id()).toObject();
                if(l.type()==s("text")&&style.value(s("color"))!=l.properties.value(s("color")))clearTextCache(l);
                for(auto &k:fields)l.properties[k]=style.value(k);
            }
            normalizeArtboards(state);
            validateMetadata(ProjectStore::metadata(state));
        });
        return;
    }
    if(key==s("filterRegion")){
        ensure(active&&active->type()==s("raster")&&!active->pixels.isNull(),"Select a pixel layer");
        const auto selected=canvas()->selection;
        QByteArray mask;
        if(selected.sampled()&&!selected.isEmpty()){
            auto pixels=active->pixels;
            auto matrix=layerTransform(active->properties);
            QImage gray(pixels.size(),QImage::Format_Grayscale8);ensure(!gray.isNull(),"Cannot allocate filter mask");
            for(int y=0;y<pixels.height();y+=128){
                auto block=selected.localRegion(QRect(0,y,pixels.width(),std::min(128,pixels.height()-y)),matrix);
                for(int row=0;row<block.height();++row){
                    auto *target=gray.scanLine(y+row);auto *src=block.constScanLine(row);
                    for(int x=0;x<block.width();++x)target[x]=src[x*4+3];
                }
            }
            QBuffer output(&mask);output.open(QIODevice::WriteOnly);ensure(gray.save(&output,"PNG"),"Cannot encode filter mask");
        }
        changeLayer([&](Layer &l,QJsonObject &p){
            p.remove(key);p.remove(s("filterAlpha"));l.attachments.remove(s("filterAlpha"));l.attachmentStorage.remove(s("filterAlpha"));
            if(!mask.isEmpty()){p[s("filterAlpha")]=true;setLayerAttachment(l,s("filterAlpha"),mask);}
            else if(!selected.isEmpty())p[key]=encodePath(layerTransform(p).inverted().map(selected.path()));
        });return;
    }
    if(key==s("equalGap")){
        auto op=QInputDialog::getItem(this,title,QStringLiteral("保持两端固定"),{QStringLiteral("水平"),QStringLiteral("垂直")},0,false);
        if(op.isEmpty())return;
        bool horizontal=op==QStringLiteral("水平");
        auto method=horizontal?LayerAlignment::DistributeHorizontal:LayerAlignment::DistributeVertical;
        ensure(doc->revision()==rev&&alignLayers(*doc,method),"Select at least three unlocked layers");
        QList<QRectF> rects;for(auto &l:doc->snapshot().layers)if(snap.selectedLayers.contains(l.id()))rects<<bounds(l);
        std::sort(rects.begin(),rects.end(),[&](auto a,auto b){return horizontal?a.x()<b.x():a.y()<b.y();});
        if(rects.size()>1)statusBar()->showMessage(studioLabel(this,QStringLiteral("间距 %1 px")).arg(horizontal?rects[1].left()-rects[0].right():rects[1].top()-rects[0].bottom()),5000);
        return;
    }
    if(key==s("arrangePages")||key==s("master")){
        ensure(!pages.isEmpty(),"Create an artboard first");
        if(key==s("arrangePages")){
            auto cols=QInputDialog::getInt(this,title,QStringLiteral("列数"),1,1,int(pages.size()),1,&ok);if(!ok)return;
            auto gap=QInputDialog::getInt(this,title,QStringLiteral("间距 / px"),32,0,8192,1,&ok);if(!ok)return;
            edit([&](Snapshot &state){
                int x=0,y=0,row=0,i=0;
                for(auto &page:pages){
                    auto size=state.find(page)->properties.value(s("artboard")).toObject();
                    positionArtboard(state,page,{double(x),double(y)});
                    row=std::max(row,size.value(s("height")).toInt());
                    x+=gap+size.value(s("width")).toInt();
                    if(++i%cols==0){y+=row+gap;x=row=0;}
                }
            });return;
        }
        QString head,foot=s("{n}");
        for(auto &l:snap.layers){
            const auto &p=l.properties;
            if(p.value(s("masterRole"))==s("footer"))foot=p.value(s("pageTemplate")).toString();
            if(p.value(s("masterRole"))==s("header"))head=p.value(s("pageTemplate")).toString();
        }
        auto header=QInputDialog::getText(this,title,QStringLiteral("页眉，留空移除"),QLineEdit::Normal,head,&ok);if(!ok)return;
        auto footer=QInputDialog::getText(this,title,QStringLiteral("页脚，可用 {n} 表示页码"),QLineEdit::Normal,foot,&ok);if(!ok)return;
        auto bg=QColorDialog::getColor(QColor(snap.find(pages.first())->properties.value(s("artboard")).toObject().value(s("background")).toString()),this);if(!bg.isValid())return;
        edit([&](Snapshot &state){
            QSet<QString> replaced;
            for(const auto &l:state.layers)if(l.type()==s("text")&&l.properties.value(s("pageMaster")).toBool()&&pages.contains(l.properties.value(s("parentId")).toString())){
                ensure(!layerLocked(state,l),"Unlock page headers and footers first");replaced.insert(l.id());
            }
            std::erase_if(state.layers,[&](const auto &l){return replaced.contains(l.id());});
            int i=0;
            for(auto &page:pages){
                ++i;auto &board=*state.find(page);ensure(!layerLocked(state,board),"Unlock all boards");
                auto &p=board.properties;auto spec=p.value(s("artboard")).toObject();spec[s("background")]=bg.name();p[s("sharedBackground")]=true;p[s("artboard")]=spec;
                double x=p.value(s("x")).toDouble(),y=p.value(s("y")).toDouble(),height=spec.value(s("height")).toDouble(),em=std::max(1.,height/40);
                for(int j=0;j<2;++j){
                    auto text=j?footer:header;if(text.isEmpty())continue;
                    auto a=baseLayer(s("text"),j?QStringLiteral("页脚"):QStringLiteral("页眉"));
                    a[s("parentId")]=page;a[s("pageMaster")]=true;a[s("masterRole")]=j?s("footer"):s("header");a[s("pageTemplate")]=text;a[s("text")]=text.replace(s("{n}"),QString::number(i));
                    a[s("x")]=x+em;a[s("y")]=y+(j?height-2.5*em:em);a[s("fontSize")]=em;
                    a[s("bold")]=false;a[s("lineHeight")]=1.3;a[s("align")]=s("left");a[s("textMode")]=s("point");
                    a[s("font")]=s("Microsoft YaHei");a[s("color")]=bg.lightness()>128?s("#111111"):s("#ffffff");
                    state.layers.push_back(Layer{a});
                }
            }
            state.selectedLayers={pages.first()};state.properties[s("activeId")]=pages.first();canonicalizeLayers(state);
        });return;
    }
    if(key==s("frame")||key==s("fitFrame")){
        ensure(active&&active->type()==s("raster")&&!active->properties.contains(s("smartObject")),"Select an ordinary raster layer");
        if(key==s("frame")){
            auto size=canvas()->selection.bounds();
            if(size.isEmpty())size=bounds(*active).toAlignedRect();
            ensure(!size.isEmpty()&&size.width()<=16384&&size.height()<=16384&&qint64(size.width())*size.height()<=64000000,"Choose a smaller frame");
            changeLayer([&](Layer &,QJsonObject &p){p[s("frameBox")]=QJsonArray{size.x(),size.y(),size.width(),size.height()};});return;
        }
        auto box=active->properties.value(s("frameBox")).toArray();
        ensure(box.size()==4,"Create a picture frame first");
        auto file=property("frameDrop").toString();
        if(file.isEmpty()){
            if(active->attachments.contains(s("frameSource"))&&QMessageBox::question(this,title,QStringLiteral("重新调整内嵌原图？选择否可更换素材。"))==QMessageBox::Yes)file=s(":original");
            else file=QFileDialog::getOpenFileName(this,title,{},s("Images (*.png *.jpg *.webp *.tif)"));
        }
        if(file.isEmpty())return;
        auto mode=QInputDialog::getItem(this,title,QStringLiteral("填充与焦点"),{QStringLiteral("适应"),QStringLiteral("居中填充"),QStringLiteral("靠上填充"),QStringLiteral("靠下填充"),QStringLiteral("靠左填充"),QStringLiteral("靠右填充")},1,false);
        if(mode.isEmpty())return;
        if(active->properties.contains(s("filterAlpha")))throw std::runtime_error("Clear the filter mask before replacing framed content");
        QSize size(box[2].toInt(),box[3].toInt());ensure(!size.isEmpty()&&size.width()<=16384&&size.height()<=16384&&qint64(size.width())*size.height()<=64000000,"Invalid frame");
        QByteArray raw;
        if(file==s(":original"))raw=active->attachments.value(s("frameSource"));
        else{
            QFile input(file);ensure(input.open(QIODevice::ReadOnly)&&input.size()<=128LL*1024*1024,"Cannot read frame source");
            raw=input.readAll();
        }
        QBuffer buffer(&raw);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);reader.setAutoTransform(true);
        auto image=reader.read();ensure(!image.isNull(),"Cannot decode file");
        QRectF dest({},image.size().scaled(size,mode==QStringLiteral("适应")?Qt::KeepAspectRatio:Qt::KeepAspectRatioByExpanding));
        dest.moveCenter(QRectF({},size).center());
        if(mode.startsWith(QStringLiteral("靠上")))dest.moveTop(0);
        if(mode.startsWith(QStringLiteral("靠下")))dest.moveBottom(size.height());
        if(mode.startsWith(QStringLiteral("靠左")))dest.moveLeft(0);
        if(mode.startsWith(QStringLiteral("靠右")))dest.moveRight(size.width());
        QImage out(size,QImage::Format_RGBA8888);out.fill(Qt::transparent);
        QPainter painter(&out);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.drawImage(dest,image);painter.end();
        auto pixels=TiledImage::fromImage(out,pool_);
        changeLayer([&](Layer &l,QJsonObject &p){l.pixels=pixels;transformLayerProperties(l,decomposeTransform(QTransform::fromTranslate(box[0].toDouble(),box[1].toDouble())));if(file!=s(":original")){setLayerAttachment(l,s("frameSource"),raw);p[s("name")]=QFileInfo(file).baseName();}});
        return;
    }
    ensure(active&&active->type()==s("text"),"Select an editable text layer");
    auto p=active->properties;
    if(key==s("flow")){
        QStringList choices={QStringLiteral("水平"),QStringLiteral("中文竖排"),QStringLiteral("环形"),QStringLiteral("沿所选形状路径")};
        int index=choices.indexOf(QInputDialog::getItem(this,title,QStringLiteral("方向"),choices,1,false));
        if(index<0)return;
        QJsonObject spec;
        if(index==1)spec[s("vertical")]=true;
        if(index==2){
            auto radius=QInputDialog::getInt(this,title,QStringLiteral("半径 / px"),200,5,8000,1,&ok);if(!ok)return;
            QPainterPath circle;circle.arcMoveTo(0,0,radius*2,radius*2,90);circle.arcTo(0,0,radius*2,radius*2,90,-360);
            spec[s("curve")]=encodePath(circle);
        }
        if(index==3){
            for(auto &l:snap.layers)if(l.type()==s("shape")&&snap.selectedLayers.contains(l.id())){
                spec[s("curve")]=encodePath(shapePath(l.properties.value(s("shape")).toObject()));break;
            }
            ensure(!spec.isEmpty(),"Also select a shape");
        }
        changeLayer([&](Layer &,QJsonObject &props){
            if(!index){props.remove(s("flowPath"));return;}
            props[s("flowPath")]=spec;
            bool overflow=false;auto path=typeOutline(props,&overflow);auto b=path.boundingRect();
            ensure(!path.isEmpty(),"No glyph fits on the path");
            spec[s("dx")]=-b.left();spec[s("dy")]=-b.top();props[s("flowPath")]=spec;
            if(overflow)statusBar()->showMessage(QStringLiteral("文字超出路径长度"),8000);
        });
    }else if(key==s("outline")){
        changeLayer([&](Layer &l,QJsonObject &props){
            bool overflow=false;auto path=typeOutline(props,&overflow);ensure(!overflow&&!path.isEmpty(),"Fit all text on the path before outlining");
            auto b=path.boundingRect();auto shape=shapeSettings(s("rect"),b.size(),props.value(s("color")).toString(s("#000000")));
            shape[s("geometry")]=encodePath(path.translated(-b.topLeft()));
            {
                QJsonArray parts;
                QList<InkPath> groups;
                if(props.contains(s("flowPath")))typeOutline(props,nullptr,nullptr,nullptr,&groups);
                else groups=shapedOutlines(props);
                for(auto &part:groups)parts.append(QJsonObject{{s("path"),encodePath(part.path.translated(-b.topLeft()))},{s("color"),part.color.name()}});
                if(parts.size()>1)shape[s("coloredPaths")]=parts;
                else if(!parts.isEmpty())shape[s("fill")]=parts.first().toObject().value(s("color"));
            }
            auto t=layerTransform(props);t.translate(b.x(),b.y());
            props[s("type")]=s("shape");props[s("shape")]=shape;props.remove(s("flowPath"));props.remove(s("text"));props.remove(s("textRuns"));props.remove(s("textOptions"));props.remove(s("textWarp"));props.remove(s("textBlendGamma"));props.remove(s("cjkRules"));transformLayerProperties(l,decomposeTransform(t));
        });
    }else if(key==s("cjk")){
        changeLayer([&](Layer &l,QJsonObject &props){
            props[s("cjkRules")]=true;
            QRegularExpression regex(QStringLiteral("([\\p{Han}][A-Za-z0-9]|[A-Za-z0-9][\\p{Han}])"));
            while(true){
                auto match=regex.match(props.value(s("text")).toString());if(!match.hasMatch())break;
                auto v=match.captured();replaceTypeText(l,v,v.left(1)+QChar(0x2009)+v.mid(1));
            }
        });
    }else if(key==s("stylesLibrary")){
        const auto root=s("studio/styles/");settings_->beginGroup(s("studio/styles"));auto names=settings_->childKeys();settings_->endGroup();
        names.prepend(QStringLiteral("＋ 保存段落样式"));names.prepend(QStringLiteral("＋ 保存字符样式"));
        auto name=QInputDialog::getItem(this,title,QStringLiteral("创建或套用"),names,0,false);if(name.isEmpty())return;
        if(names.indexOf(name)<2){
            auto fields=names.indexOf(name)?s("paragraph lineHeight align"):s("font fontSize bold italic color fontWeight letterSpacing underline strike");
            QJsonObject styleData;for(auto &k:fields.split(u' '))styleData[k]=p.value(k);
            auto label=QInputDialog::getText(this,title,QStringLiteral("样式名称")).trimmed();
            if(!label.isEmpty()&&!label.contains(u'/'))settings_->setValue(root+label,QJsonDocument(styleData).toJson());
        }else{
            auto styleData=QJsonDocument::fromJson(settings_->value(root+name).toByteArray()).object();
            changeLayer([&](Layer &,QJsonObject &props){for(auto i=styleData.begin();i!=styleData.end();++i)props[i.key()]=i.value();});
        }
    }else if(key==s("fontShelf")){
        QDialog d(this);d.setWindowTitle(title);QFormLayout form(&d);QFontComboBox fonts;fonts.setCurrentFont(textFont(p));
        QComboBox group,favourites;group.setEditable(true);auto groups=settings_->value(s("studio/fontGroups"),QStringList{QStringLiteral("常用")}).toStringList();group.addItems(groups);
        QLabel preview(p.value(s("text")).toString().left(24));preview.setTextFormat(Qt::PlainText);preview.setFixedSize(460,100);
        auto update=[&]{QFont f=fonts.currentFont();f.setPixelSize(26);preview.setFont(f);};
        auto load=[&]{favourites.clear();favourites.addItems(settings_->value(s("studio/fonts/")+group.currentText()).toStringList());};
        connect(&fonts,&QFontComboBox::currentFontChanged,&d,update);connect(&group,&QComboBox::currentTextChanged,&d,load);
        connect(&favourites,&QComboBox::textActivated,&d,[&](auto name){fonts.setCurrentFont(QFont(name));});update();load();
        form.addRow(QStringLiteral("分类"),&group);form.addRow(QStringLiteral("收藏"),&favourites);form.addRow(QStringLiteral("添加并应用"),&fonts);form.addRow(&preview);
        if(!confirm(d,form))return;
        auto family=fonts.currentFont().family(),category=group.currentText().trimmed();groups<<category;groups.removeDuplicates();
        settings_->setValue(s("studio/fontGroups"),groups);
        auto k=s("studio/fonts/")+category;auto names=settings_->value(k).toStringList();names<<family;names.removeDuplicates();settings_->setValue(k,names);
        changeLayer([&](Layer &,QJsonObject &props){props[s("font")]=family;});
    }
}
}
