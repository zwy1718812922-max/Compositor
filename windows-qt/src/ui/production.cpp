#include "production.h"
#include "main-window.h"
#include "domain/affine.h"
#include "domain/free-transform.h"
#include "interop/smart-object.h"
#include "render/text-layout.h"
#include "persistence/project-store.h"
#include <QFileDialog>
#include <QFormLayout>
#include <QInputDialog>
#include <QComboBox>
#include <QFontComboBox>
#include <QColorDialog>
#include <QPlainTextEdit>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QDateTime>
#include <QStatusBar>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void check(bool ok,const QString &reason){if(!ok)throw std::runtime_error(reason.toUtf8().constData());}
static bool confirm(QDialog &dialog,QFormLayout &form){
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    form.addRow(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    return dialog.exec()==QDialog::Accepted;
}
QString MainWindow::studioPath(const QString &name)const{
    return QDir(QFileInfo(settings_->fileName()).absolutePath()).filePath(name);
}
void MainWindow::productionMenu(QMenu *file){
    auto *menu=file->addMenu(QStringLiteral("制作与交付"));
    const auto add=[&](const char *key,QString title){
        menu->addAction(action(s(key),title,{},[this,key]{productionCommand(s(key));}));
    };
    add("snapshots",QStringLiteral("工程历史快照…"));
    add("layoutBoard",QStringLiteral("展板自动排版…"));
    add("typeRuns",QStringLiteral("混合文字与字体管理…"));
    add("linkFiles",QStringLiteral("链接与批量替换智能对象…"));
    add("syncLinks",QStringLiteral("更新链接素材…"));
    add("smartFilters",QStringLiteral("编辑智能滤镜…"));
    add("copyFilters",QStringLiteral("同步智能滤镜到所选图层…"));
    menu->addSeparator();
    add("printPdf",QStringLiteral("印刷预检与 PDF/X-4…"));
    add("aiQueue",QStringLiteral("AI 任务队列与生成历史…"));
    studioMenu(menu);
}
void arrangeBoard(Snapshot &state,int columns,int margin,int gap,bool hero){
    std::vector<QString> ids;
    for(auto &layer:state.layers)if(state.selectedLayers.contains(layer.id())){
        check(!layerLocked(state,layer)&&!layer.properties.value(s("clipping")).toBool()&&layer.type()!=s("group")
            &&layer.type()!=s("adjustment"),QStringLiteral("请选择可移动的独立图层，不含锁定、编组、剪贴或调整层。"));
        ids.push_back(layer.id());
    }
    const int count=int(ids.size());
    check(count>=2&&columns>=1&&gap>=0&&margin>=0,QStringLiteral("请多选至少两个图层。"));
    if(hero){auto it=std::find(ids.begin(),ids.end(),state.activeId());if(it!=ids.end())std::rotate(ids.begin(),it,it+1);}
    const double width=state.size().width()-2.*margin,height=state.size().height()-2.*margin;
    const int n=count-int(hero),cols=std::min(columns,n),rows=(n+cols-1)/cols;
    const double top=hero?(height-gap)*.55+gap:0;
    const double w=(width-(cols-1)*double(gap))/cols,h=(height-top-(rows-1)*double(gap))/rows;
    check(w>=1&&h>=1,QStringLiteral("画布太小，请减小边距或间距。"));
    auto trial=state;
    for(int i=0;i<count;++i){
        const int j=i-int(hero);
        const QRectF cell=j<0?QRectF(margin,margin,width,top-gap):QRectF(margin+j%cols*(w+gap),margin+top+j/cols*(h+gap),w,h);
        trial.selectedLayers={ids[i]};trial.properties[s("activeId")]=ids[i];
        const auto frame=transformFrame(trial);
        check(frame.has_value(),QStringLiteral("所选图层不支持变换。"));
        const auto box=frame->transform.mapRect(QRectF(QPointF(),frame->size));
        check(!box.isEmpty(),QStringLiteral("图层尺寸无效。"));
        const auto transform=layerTransform(state.find(ids[i])->properties);
        const double limit=100./std::max(std::hypot(transform.m11(),transform.m12()),std::hypot(transform.m21(),transform.m22()));
        const double ratio=std::min({limit,cell.width()/box.width(),cell.height()/box.height()});
        auto *layer=state.find(ids[i]);
        const auto delta=cell.center()-box.center()*ratio;
        transformLayerProperties(*layer,decomposeTransform(layerTransform(layer->properties)*QTransform(ratio,0,0,ratio,delta.x(),delta.y())));
    }
}
void styleRange(QJsonObject &p,int start,int length,QJsonObject style){
    const auto text=p.value(s("text")).toString();
    const int end=start+length;
    check(start>=0&&length>0&&end<=text.size(),QStringLiteral("请选择文字范围。"));
    QJsonArray before,after;
    for(auto entry:p.value(s("textRuns")).toArray()){
        auto r=entry.toObject();const int a=r.value(s("start")).toInt(),b=a+r.value(s("length")).toInt();
        if(a<start){auto head=r;head[s("length")]=std::min(start,b)-a;before.append(head);}
        if(b>end){r[s("start")]=std::max(end,a);r[s("length")]=b-std::max(end,a);after.append(r);}
    }
    style[s("start")]=start;style[s("length")]=length;before.append(style);
    for(auto r:after)before.append(r);
    check(before.size()<=512,QStringLiteral("单层最多 512 个样式范围。"));
    p[s("textRuns")]=before;
}
static void typeDialog(MainWindow *window,const std::shared_ptr<Document> &doc){
    const auto snap=doc->snapshot();const auto id=snap.activeId();const auto *active=snap.find(id);
    const auto rev=doc->revision();
    QDialog d(window);d.setWindowTitle(QStringLiteral("混合文字与字体管理"));d.resize(520,430);QFormLayout form(&d);
    QSet<QString> used;
    for(const auto &l:snap.layers)if(l.type()==s("text")){
        used.insert(textFont(l.properties).family());
        for(auto e:l.properties.value(s("textRuns")).toArray())if(e.toObject().contains(s("font")))used.insert(e.toObject().value(s("font")).toString());
    }
    check(!used.isEmpty(),QStringLiteral("请先创建文字图层。"));
    QComboBox source;source.addItem(QStringLiteral("修改当前文字层的选中范围"));
    const auto fonts=QFontDatabase::families();
    for(auto name:used)source.addItem(QStringLiteral("替换全文档字体  ")+name+(fonts.contains(name)?QString():QStringLiteral("（缺失）")),name);
    QPlainTextEdit editor;editor.setReadOnly(true);
    QFontComboBox target;QSpinBox size;size.setRange(1,1000);QCheckBox bold(QStringLiteral("粗体")),italic(QStringLiteral("斜体"));
    QColor ink(Qt::black);QPushButton choose;
    if(active&&active->type()==s("text")){
        const auto p=active->properties;editor.setPlainText(p.value(s("text")).toString());editor.selectAll();
        target.setCurrentFont(textFont(p));size.setValue(qRound(p.value(s("fontSize")).toDouble(48)));
        bold.setChecked(p.value(s("bold")).toBool());italic.setChecked(p.value(s("italic")).toBool());ink=QColor(p.value(s("color")).toString());
    }else source.setCurrentIndex(1);
    choose.setText(ink.name());QObject::connect(&choose,&QPushButton::clicked,&d,[&]{auto c=QColorDialog::getColor(ink,&d);if(c.isValid()){ink=c;choose.setText(c.name());}});
    form.addRow(QStringLiteral("操作"),&source);form.addRow(QStringLiteral("拖选文字"),&editor);form.addRow(QStringLiteral("目标字体"),&target);
    form.addRow(QStringLiteral("字号 / px"),&size);form.addRow(&bold,&italic);form.addRow(QStringLiteral("颜色"),&choose);
    const auto toggle=[&]{bool range=!source.currentIndex();editor.setEnabled(range);size.setEnabled(range);bold.setEnabled(range);italic.setEnabled(range);choose.setEnabled(range);};
    QObject::connect(&source,&QComboBox::currentIndexChanged,&d,toggle);toggle();
    if(!confirm(d,form))return;
    check(rev==doc->revision(),QStringLiteral("文档已变化，请重试。"));
    const auto family=target.currentFont().family();
    doc->edit(d.windowTitle(),[&](Snapshot &state){
        if(!source.currentIndex()){
            auto *l=state.find(id);check(l&&l->type()==s("text")&&!layerLocked(state,*l),QStringLiteral("请选择未锁定文字图层。"));
            clearTextCache(*l);auto cursor=editor.textCursor();
            styleRange(l->properties,cursor.selectionStart(),cursor.selectionEnd()-cursor.selectionStart(),
                {{s("font"),family},{s("fontSize"),size.value()},{s("bold"),bold.isChecked()},{s("italic"),italic.isChecked()},{s("color"),ink.name()}});
        }else for(auto &l:state.layers)if(l.type()==s("text")&&!layerLocked(state,l)){
            auto replace=[&](QJsonObject &p){if(p.value(s("font")).toString()==source.currentData().toString()){clearTextCache(l);p[s("font")]=family;p.remove(s("psdFont"));}};
            replace(l.properties);auto runs=l.properties.value(s("textRuns")).toArray();
            for(int i=0;i<runs.size();++i){auto run=runs[i].toObject();replace(run);runs[i]=run;}
            if(!runs.isEmpty())l.properties[s("textRuns")]=runs;
        }
    });
}

void updateLinkedLayers(Snapshot &snapshot,const QStringList &ids,const QStringList &paths,
                        std::shared_ptr<PagePool> pool,const std::shared_ptr<std::atomic_bool> &cancel){
    check(ids.size()==paths.size(),QStringLiteral("链接素材数量不符。"));
    for(int i=0;i<ids.size();++i){
        if(cancel->load())return;
        auto *l=snapshot.find(ids[i]);check(l&&!l->pixels.isNull(),QStringLiteral("目标图层已移除。"));auto obj=l->properties.value(s("smartObject")).toObject();
        if(obj.isEmpty()){
            const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
            const int w=l->pixels.width(),h=l->pixels.height();
            obj={{s("id"),id},{s("version"),4},{s("quad"),QJsonArray{0,0,w,0,w,h,0,h}},
                 {s("descriptor"),QJsonObject{{s("_classID"),s("null")},{s("Idnt"),id},
                   {s("Sz  "),QJsonObject{{s("_classID"),s("Pnt ")},{s("Wdth"),w},{s("Hght"),h}}}}}};
            l->properties[s("smartObject")]=obj;
        }
        auto id=obj.value(s("id")).toString();
        for(auto &instance:snapshot.layers){
            auto data=instance.properties.value(s("smartObject")).toObject();
            if(data.value(s("id")).toString()!=id)continue;
            check(!layerLocked(snapshot,instance),QStringLiteral("存在锁定的智能对象实例，整批取消。"));
            data[s("linkedFile")]=paths[i];data[s("name")]=QFileInfo(paths[i]).fileName();
            instance.properties[s("smartObject")]=data;
        }
        QFile input(paths[i]);
        check(input.open(QIODevice::ReadOnly)&&input.size()>0&&input.size()<=(512LL<<20),QStringLiteral("链接不可用或超过 512 MiB，请重新链接。"));
        Layer src=*l;src.attachments[s("smartSource")]=input.readAll();
        replaceSmartObject(snapshot,ids[i],openSmartObject(src,pool),pool,[cancel]{return cancel->load();});
    }
}
void MainWindow::productionCommand(const QString &key){
    if(key==s("aiQueue")){aiQueue();return;}
    if(canvas())canvas()->finishText(true);
    const auto doc=canvas()?canvas()->document():std::shared_ptr<Document>();
    if(key==s("snapshots")){
        QDir dir(studioPath(s("Snapshots")));
        QStringList names=dir.entryList({s("*.ccompx")},QDir::Files|QDir::NoSymLinks,QDir::Time);
        if(doc)names.prepend(QStringLiteral("＋ 在后台创建当前工程的快照"));
        check(!names.isEmpty(),QStringLiteral("暂无历史快照。"));
        bool ok=false;
        auto choice=QInputDialog::getItem(this,QStringLiteral("历史快照"),QStringLiteral("选择历史版本将打开为未保存副本"),names,0,false,&ok);
        if(!ok)return;
        const auto target=std::make_shared<Snapshot>();
        if(choice.endsWith(s(".ccompx"))){
            auto path=dir.filePath(choice);
            jobs_.submit(s("workspace"),QStringLiteral("读取历史快照"),ProjectStore::loadReservation(path),
                [path,target,pool=pool_](const Scheduler::Cancellation &c)->QVariant{*target=ProjectStore::load(path,pool,[c]{return c->load();});return true;},
                [this,target,choice](const Scheduler::Result &r){if(r.cancelled)return;if(!r.error.isEmpty())statusBar()->showMessage(r.error,15000);else addDocument(*target,true,{},choice);});
        }else{
            check(doc&&!doc->inTransaction()&&dir.mkpath(s(".")),QStringLiteral("当前不能创建快照。"));
            auto name=QFileInfo(doc->path()).completeBaseName().left(48);
            auto path=dir.filePath(QDateTime::currentDateTime().toString(s("yyyyMMdd-HHmmss-zzz"))+s("-")+name+s("-")+QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)+s(".ccompx"));
            jobs_.submit(s("workspace"),QStringLiteral("创建历史快照"),32LL<<20,
                [path,snap=doc->snapshot()](const Scheduler::Cancellation &c)->QVariant{ProjectStore::save(path,snap,false,[c]{return c->load();});return true;},
                [this,path](const Scheduler::Result &r){if(!r.cancelled)statusBar()->showMessage(r.error.isEmpty()?QStringLiteral("已创建快照  ")+path:r.error,15000);});
        }
        return;
    }
    check(doc&&!doc->inTransaction(),QStringLiteral("请打开工程并完成当前操作。"));
    const auto snap=doc->snapshot();const auto rev=doc->revision();
    const auto *active=snap.find(snap.activeId());
    if(key==s("printPdf")){printDelivery();return;}
    if(key==s("typeRuns")){typeDialog(this,doc);return;}
    if(key==s("smartFilters")){editFilterStack();return;}
    if(key==s("copyFilters")){
        check(active&&active->type()==s("raster")&&snap.selectedLayers.size()>1,QStringLiteral("以活动像素层为源，多选目标图层。"));
        auto filters=active->properties.value(s("filters")).toArray();
        check(!filters.isEmpty(),QStringLiteral("源图层没有滤镜。"));
        if(QMessageBox::question(this,QStringLiteral("同步智能滤镜"),QStringLiteral("用活动图层的滤镜栈替换其他所选图层的滤镜？"))!=QMessageBox::Yes)return;
        check(rev==doc->revision(),QStringLiteral("文档已变化。"));
        doc->edit(QStringLiteral("批量同步智能滤镜"),[&](Snapshot &state){
            for(auto &l:state.layers)if(l.id()!=active->id()&&snap.selectedLayers.contains(l.id())){
                check(l.type()==s("raster")&&!layerLocked(state,l),QStringLiteral("目标必须为未锁定像素层。"));
                l.properties[s("filters")]=filters;
            }
            validateMetadata(ProjectStore::metadata(state));
        });return;
    }
    if(key==s("layoutBoard")){
        QDialog d(this);d.setWindowTitle(QStringLiteral("展板自动排版"));QFormLayout form(&d);
        QCheckBox hero(QStringLiteral("活动图层作上方主图，其余在下方排列"));
        QSpinBox columns,margin,gap;columns.setRange(1,64);columns.setValue(3);
        margin.setRange(0,10000);gap.setRange(0,10000);
        const auto unit=std::min(snap.size().width(),snap.size().height())/50;
        gap.setValue(unit);margin.setValue(unit);
        form.addRow(&hero);form.addRow(QStringLiteral("网格列数"),&columns);form.addRow(QStringLiteral("页边距 / px"),&margin);form.addRow(QStringLiteral("间距 / px"),&gap);
        if(!confirm(d,form))return;
        check(rev==doc->revision()&&snap.selectedLayers==doc->snapshot().selectedLayers,QStringLiteral("选择或文档已变化。"));
        QJsonObject op{{s("op"),s("arrange")},{s("columns"),columns.value()},{s("margin"),margin.value()},{s("gap"),gap.value()},{s("hero"),hero.isChecked()}};
        doc->edit(d.windowTitle(),[&](Snapshot &state){applyStudioStep(state,op);});
        auto steps=property("steps").toStringList();
        if(property("record").toBool()&&steps.size()<128){steps<<QString::fromUtf8(QJsonDocument(op).toJson(QJsonDocument::Compact));setProperty("steps",steps);}
        return;
    }
    const bool sync=key==s("syncLinks");
    QStringList ids,paths,labels;
    QSet<QString> seen;
    for(auto &layer:snap.layers){
        auto obj=layer.properties.value(s("smartObject")).toObject();
        auto sourceId=obj.value(s("id")).toString(layer.id());
        auto file=obj.value(s("linkedFile")).toString();
        if(sync?file.isEmpty():!(snap.selectedLayers.isEmpty()?layer.id()==snap.activeId():snap.selectedLayers.contains(layer.id())))continue;
        check(layer.type()==s("raster")&&!layer.pixels.isNull(),QStringLiteral("请选取像素层或智能对象。"));
        if(seen.contains(sourceId))continue;
        seen.insert(sourceId);ids<<layer.id();labels<<layer.properties.value(s("name")).toString();paths<<file;
    }
    check(!ids.isEmpty(),QStringLiteral("没有可用的链接或选中图层。"));
    if(!sync){
        auto files=QFileDialog::getOpenFileNames(this,QStringLiteral("选择一份共用素材，或按图层顺序一一替换"),{},QStringLiteral("素材 (*.psd *.psb *.png *.jpg *.jpeg *.webp *.tif *.tiff)"));
        if(files.isEmpty())return;
        check(files.size()==1||files.size()==ids.size(),QStringLiteral("文件数量与所选独立素材数不符。"));
        for(int i=0;i<ids.size();++i)paths[i]=files.at(files.size()==1?0:i);
    }
    QStringList mapping;
    for(int i=0;i<ids.size();++i){
        check(QFileInfo(paths[i]).isAbsolute(),QStringLiteral("链接路径无效，请重新链接。"));
        mapping<<labels[i]+s("  ←  ")+paths[i];
    }
    QMessageBox ask(QMessageBox::Question,QStringLiteral("确认外部素材"),QString(),QMessageBox::Yes|QMessageBox::No,this);
    ask.setTextFormat(Qt::PlainText);ask.setDefaultButton(QMessageBox::No);
    ask.setText(QStringLiteral("将读取以下文件并更新全部对应实例。工程保存时会包含链接的绝对路径。\n")+mapping.join(QLatin1Char('\n')));
    if(ask.exec()!=QMessageBox::Yes)return;
    check(doc->revision()==rev&&!doc->inTransaction(),QStringLiteral("文档已变化，请重试。"));
    auto result=std::make_shared<Snapshot>(snap);
    jobs_.submit(doc->id(),QStringLiteral("批量更新链接"),256LL<<20,[ids,paths,result,pool=pool_](const Scheduler::Cancellation &cancel)->QVariant{
        updateLinkedLayers(*result,ids,paths,pool,cancel);return !cancel->load();
    },[this,result,doc,rev](const Scheduler::Result &out){
        if(out.cancelled)return;
        if(!out.error.isEmpty()){statusBar()->showMessage(out.error,15000);return;}
        if(doc->inTransaction()||doc->revision()!=rev||closingDocuments_.contains(doc->id())){statusBar()->showMessage(QStringLiteral("文档已变化，未替换。"),9000);return;}
        doc->edit(QStringLiteral("更新链接素材"),[&](Snapshot &next){next=*result;});refresh();
    });
}
}
