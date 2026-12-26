#include "main-window.h"
#include "production.h"
#include "studio-update.h"
#include "studio-language.h"
#include "render/text-layout.h"
#include "persistence/project-store.h"
#include <QDesktopServices>
#include <QFileSystemWatcher>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonArray>
#include <QKeySequenceEdit>
#include <QListWidget>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>
#include <QVersionNumber>
#include <QApplication>
#include <QDialogButtonBox>
#include <QFileDialog>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
struct StudioItem {const char *id;const char16_t *cn;const char *en;};
static const StudioItem catalog[]={
    {nullptr,u"工作区","Workspace"},
    {"commandPalette",u"搜索命令…","Find command…"},{"tasks",u"后台任务…","Background tasks…"},
    {"shortcuts",u"快捷键与预设…","Keyboard shortcuts…"},{"customBar",u"自定义工具栏…","Customize toolbar…"},
    {"language",u"界面语言…","Language…"},{"updates",u"版本更新与回退…","Updates and rollback…"},
    {nullptr,u"文字与样式","Typography"},
    {"flow",u"路径文字、环形或竖排…","Type on path or vertical…"},{"outline",u"文字转轮廓","Outline type"},
    {"findText",u"全局查找替换…","Find and replace…"},{"stylesLibrary",u"字符与段落样式库…","Text style library…"},
    {"fontShelf",u"字体收藏与预览…","Font collections…"},{"cjk",u"中英间距与标点避头尾","CJK spacing and punctuation"},
    {nullptr,u"智能编辑","Smart editing"},
    {"watchLinks",u"自动同步链接…","Watch linked files…"},{"filterRegion",u"选区设为滤镜蒙版（无选区时清除）","Mask filters with selection"},
    {"layerComps",u"图层复合…","Layer comps…"},
    {nullptr,u"展板与印前","Boards and print"},
    {"templates",u"标准展板…","Standard boards…"},{"arrangePages",u"排列画板…","Arrange boards…"},
    {"equalGap",u"等距分布…","Distribute layers…"},{"frame",u"设置图片占位框…","Set image frame…"},
    {"fitFrame",u"替换框内图片…","Replace frame image…"},{"master",u"统一页眉、页脚和背景…","Page furniture…"},
    {"boardPreview",u"展板缩略预览…","Board preview…"},{"checkPrint",u"一键交付预检…","Preflight…"},
    {"proofGamut",u"软打样与色域警告…","Soft proof and gamut…"},{"collect",u"收集工程和链接…","Package project…"},
    {nullptr,u"矢量工具","Vector tools"},
    {"boolean",u"形状生成与布尔运算…","Shape builder…"},{"taper",u"可变宽度描边…","Variable stroke…"},
    {"mesh",u"渐变网格…","Gradient mesh…"},{"nodes",u"编辑路径节点…","Edit path nodes…"},{"array",u"重复与径向阵列…","Repeat and radial array…"},
    {"trace",u"位图描摹…","Trace bitmap…"},{"svgIn",u"导入 SVG 为形状…","Import SVG shapes…"},
    {"svgOut",u"导出所选形状为 SVG…","Export SVG…"},{"clipShape",u"用活动形状剪切所选图片","Clip to active shape"},
    {nullptr,u"自动化与资源","Automation and assets"},
    {"recordMacro",u"开始或停止录制动作","Start or stop recording"},{"playMacro",u"回放动作…","Play action…"},
    {"plugin",u"导入 JSON 命令扩展…","Import JSON extension…"},{"batchImages",u"批量图片处理…","Batch images…"},
    {"assetLibrary",u"素材、组件与模板库…","Assets and templates…"},{"brand",u"品牌字体与色板…","Brand styles…"},
    {"renameMany",u"批量重命名…","Rename layers…"},{"csvDesign",u"从 CSV 批量生成工程…","Generate from CSV…"}
};
static int section(const QString &key){
    int group=0;
    for(auto &item:catalog){if(!item.id)++group;else if(s(item.id)==key)return group;}
    return -1;
}
void MainWindow::studioMenu(QMenu *menu){
    menu->addSeparator();
    auto *target=menu;
    for(auto &item:catalog){
        auto title=QString::fromUtf16(item.cn);
        if(!item.id){
            target=menu->addMenu(title);
            target->menuAction()->setProperty("en",s(item.en));
            continue;
        }
        const auto id=s(item.id);
        auto *a=action(id,title,id==s("commandPalette")?QKeySequence(s("Ctrl+Shift+P")):QKeySequence{},[this,id]{studioCommand(id);});
        a->setProperty("en",s(item.en));target->addAction(a);
    }
}
static QList<QAction*> commands(MainWindow *w){
    QList<QAction*> result;
    for(auto *a:w->actions())if(!a->objectName().isEmpty()&&!a->text().isEmpty())result<<a;
    return result;
}
static const QStringList allowed={s("newLayer"),s("newGroup"),s("selectAll"),s("deselect"),s("clearSelection"),
    s("fit"),s("actual"),s("flipViewHorizontal"),s("rotateViewCW"),s("rotateViewCCW"),s("resetViewOrientation"),
    s("toggleGrid"),s("snap"),s("clearStyles"),s("cjk"),s("outline"),s("filterRegion")};
static void translateActions(MainWindow *w,bool english){
    installStudioLanguage(w,english);
    auto list=commands(w);
    for(auto *m:w->findChildren<QMenu*>())if(m->menuAction()->property("en").isValid())list<<m->menuAction();
    for(auto *a:list){
        if(!a->property("zh").isValid())a->setProperty("zh",a->text());
        auto name=a->objectName();
        name.replace(QRegularExpression(s("([a-z])([A-Z])")),s("\\1 \\2"));
        if(!name.isEmpty())name[0]=name.front().toUpper();
        a->setText(english?a->property("en").toString().isEmpty()?name:a->property("en").toString():a->property("zh").toString());
    }
}
void MainWindow::studioSetup(){
    auto *bar=addToolBar(QStringLiteral("常用命令"));bar->setObjectName(s("studioBar"));bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    auto barNames=settings_->value(s("studio/bar")).toStringList();
    for(auto *a:commands(this)){
        const auto id=a->objectName();
        a->setProperty("factory",QVariant::fromValue(a->shortcuts()));
        auto k=s("studio/keys/")+id;
        if(settings_->contains(k))a->setShortcut(QKeySequence::fromString(settings_->value(k).toString()));
        if(barNames.contains(id))bar->addAction(a);
        if(allowed.contains(id))connect(a,&QAction::triggered,this,[this,id]{
            if(!property("record").toBool())return;
            auto steps=property("steps").toStringList();
            if(steps.size()<128){steps<<id;setProperty("steps",steps);}
        });
    }
    bar->setVisible(!homeVisible_&&!bar->actions().isEmpty());
    if(homeVisible_&&!bar->actions().isEmpty())homeHiddenChrome_.append(bar);
    if(settings_->value(s("studio/english")).toBool())translateActions(this,true);
    if(settings_->value(s("studio/updates")).toBool())QTimer::singleShot(3500,this,[this]{studioCommand(s("autoCheck"));});
}
static void validateStudioStep(const QJsonObject &op){
    const auto key=op.value(s("op")).toString();
    if(key==s("renameMany")&&!op.value(s("pattern")).toString().isEmpty()&&op.value(s("pattern")).toString().size()<=200)return;
    if(key==s("brand")&&QColor(op.value(s("color")).toString()).isValid()&&op.value(s("font")).toString().size()<=200&&
       !op.value(s("font")).toString().isEmpty()&&op.value(s("gap")).toInt(-1)>=0&&op.value(s("gap")).toInt()<=100)return;
    if(key==s("replaceText")&&!op.value(s("from")).toString().isEmpty()&&op.value(s("to")).isString())return;
    if(key==s("opacity")&&op.value(s("value")).toDouble(-1)>=0&&op.value(s("value")).toDouble()<=1)return;
    if(key==s("arrange")&&op.value(s("columns")).toInt()>0&&op.value(s("columns")).toInt()<=64&&
       op.value(s("margin")).toInt()>=0&&op.value(s("margin")).toInt()<=10000&&op.value(s("gap")).toInt()>=0&&op.value(s("gap")).toInt()<=10000)return;
    throw std::runtime_error("Unsupported action or invalid parameters");
}
void applyStudioStep(Snapshot &state,const QJsonObject &op){
    validateStudioStep(op);
    auto key=op.value(s("op")).toString();
    if(key==s("arrange")){
        arrangeBoard(state,op.value(s("columns")).toInt(),op.value(s("margin")).toInt(),op.value(s("gap")).toInt(),op.value(s("hero")).toBool());return;
    }
    int number=0;
    for(auto &l:state.layers){
        if(layerLocked(state,l))continue;
        if(key==s("replaceText")){
            if(l.type()==s("text"))replaceTypeText(l,op.value(s("from")).toString(),op.value(s("to")).toString());
            continue;
        }
        if(state.selectedLayers.size()>1&&!state.selectedLayers.contains(l.id()))continue;
        auto &p=l.properties;
        if(key==s("opacity")){
            if(l.id()==state.activeId()||state.selectedLayers.contains(l.id()))p[s("opacity")]=op.value(s("value"));
        }else if(key==s("renameMany")){
            auto pattern=op.value(s("pattern")).toString();
            p[s("name")]=pattern.replace(s("{n}"),QString::number(++number).rightJustified(3,u'0')).replace(s("{name}"),p.value(s("name")).toString()).left(200);
        }else if(key==s("brand")){
            auto color=QColor(op.value(s("color")).toString()).name();
            if(l.type()==s("text")){
                clearTextCache(l);p[s("font")]=op.value(s("font"));p[s("color")]=color;p[s("letterSpacing")]=op.value(s("gap"));
                auto runs=p.value(s("textRuns")).toArray();
                for(int i=0;i<runs.size();++i){auto r=runs[i].toObject();r[s("font")]=p.value(s("font"));r[s("color")]=color;runs[i]=r;}
                if(!runs.isEmpty())p[s("textRuns")]=runs;
            }else if(l.type()==s("shape")){
                auto shape=p.value(s("shape")).toObject();shape[s("fill")]=color;
                for(auto k:{"paint","meshColors","coloredPaths","meshX","meshY"})shape.remove(s(k));
                p[s("shape")]=shape;
            }
        }
    }
    validateMetadata(ProjectStore::metadata(state));
}
void MainWindow::studioCommand(const QString &key){
    const auto list=commands(this);
    auto *bar=findChild<QToolBar*>(s("studioBar"));
    if(key==s("language")){
        auto choice=QInputDialog::getItem(this,QStringLiteral("界面语言 / Language"),QStringLiteral("简体中文 / English"),{QStringLiteral("简体中文"),s("English")},0,false);
        if(choice.isEmpty())return;
        bool en=choice==s("English");translateActions(this,en);settings_->setValue(s("studio/english"),en);return;
    }
    if(key==s("updates")||key==s("autoCheck")){
        bool automatic=key==s("autoCheck"),rollback=false;
        if(!automatic){
            QStringList options={QStringLiteral("立即检查"),QStringLiteral("启动时自动下载并校验更新"),QStringLiteral("关闭自动更新"),QStringLiteral("下载并回退到历史版本")};
            int choice=options.indexOf(QInputDialog::getItem(this,QStringLiteral("版本管理"),QApplication::applicationVersion(),options,0,false));
            if(choice<0)return;
            if(choice==1||choice==2)settings_->setValue(s("studio/updates"),choice==1);
            if(choice==2)return;
            automatic=choice==1;rollback=choice==3;
        }
        checkStudioRelease(this,rollback,automatic,studioPath(s("Updates")));return;
    }
    if(key==s("tasks")){
        QDialog d(this);d.setWindowTitle(QStringLiteral("后台任务"));d.resize(480,320);
        QVBoxLayout layout(&d);QListWidget items;QPushButton stop(QStringLiteral("取消选中任务"));
        QPushButton retry(QStringLiteral("重新配置并重试失败或取消的任务"));
        layout.addWidget(&items);layout.addWidget(&stop);layout.addWidget(&retry);
        QString retryKey;
        connect(&retry,&QPushButton::clicked,&d,[&]{
            auto *row=items.currentItem();if(!row)return;
            const auto owner=row->data(Qt::UserRole+2).toString();
            if(!owner.isEmpty()&&owner!=s("workspace")&&(!canvas()||canvas()->document()->id()!=owner)){
                QMessageBox::information(&d,d.windowTitle(),QStringLiteral("请先切换回原工程。"));return;
            }
            retryKey=row->data(Qt::UserRole+1).toString();
            if(retryKey.isEmpty())return;
            jobs_.dismiss(row->data(Qt::UserRole).toULongLong());d.accept();
        });
        auto update=[&]{
            auto id=items.currentItem()?items.currentItem()->data(Qt::UserRole).toULongLong():0;
            items.clear();
            for(auto &t:jobs_.tasks()){
                auto label=!t.retryCommand.isEmpty()?(t.cancelled?studioLabel(this,QStringLiteral("已取消")):studioLabel(this,QStringLiteral("失败"))):
                    t.cancelled?studioLabel(this,QStringLiteral("取消中")):t.running?studioLabel(this,QStringLiteral("运行中")):studioLabel(this,QStringLiteral("排队中"));
                if(t.running&&t.progress>=0)label+=s(" %1%").arg(t.progress);
                auto *row=new QListWidgetItem(label+s("   ")+t.label,&items);
                row->setData(Qt::UserRole+1,t.retryCommand);row->setData(Qt::UserRole+2,t.owner);
                row->setData(Qt::UserRole,t.id);if(t.id==id)items.setCurrentItem(row);
            }
            stop.setEnabled(items.count()>0);
            if(!items.count())items.addItem(studioLabel(this,QStringLiteral("暂无后台任务")));
        };
        QTimer timer;connect(&timer,&QTimer::timeout,&d,update);
        connect(&stop,&QPushButton::clicked,&d,[&]{if(auto *row=items.currentItem())jobs_.cancel(row->data(Qt::UserRole).toULongLong());update();});
        update();timer.start(450);d.exec();timer.stop();
        if(!retryKey.isEmpty())if(auto *a=findChild<QAction*>(retryKey))a->trigger();
        return;
    }
    if(key==s("shortcuts")||key==s("commandPalette")||key==s("customBar")){
        QDialog d(this);d.resize(480,490);d.setWindowTitle(findChild<QAction*>(key)->text());
        QVBoxLayout layout(&d);QLineEdit search;QListWidget items;QKeySequenceEdit edit;
        search.setPlaceholderText(QStringLiteral("输入命令名称或快捷键"));layout.addWidget(&search);layout.addWidget(&items);
        for(auto *a:list){
            auto *item=new QListWidgetItem(a->text()+s("   ")+a->shortcut().toString()+s("    ")+a->objectName(),&items);
            if(key==s("customBar"))item->setCheckState(bar->actions().contains(a)?Qt::Checked:Qt::Unchecked);
        }
        connect(&search,&QLineEdit::textChanged,&d,[&](const QString &v){
            int first=-1;for(int i=0;i<items.count();++i){
                auto *row=items.item(i);row->setHidden(!row->text().contains(v,Qt::CaseInsensitive));if(!row->isHidden()&&first<0)first=i;
            }items.setCurrentRow(first);
        });
        QPushButton reset(QStringLiteral("恢复默认快捷键（Photoshop 风格）"));
        if(key==s("shortcuts")){
            layout.addWidget(&edit);layout.addWidget(&reset);
            connect(&reset,&QPushButton::clicked,&d,[&]{
                settings_->remove(s("studio/keys"));for(auto *a:list)a->setShortcuts(a->property("factory").value<QList<QKeySequence>>());d.reject();
            });
            connect(&items,&QListWidget::currentRowChanged,&d,[&](int i){if(i>=0)edit.setKeySequence(list[i]->shortcut());});
        }
        QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout.addWidget(&buttons);
        connect(&buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);connect(&buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
        connect(&items,&QListWidget::itemDoubleClicked,&d,&QDialog::accept);
        items.setCurrentRow(0);search.setFocus();if(!d.exec())return;
        if(key==s("customBar")){
            QStringList names;bar->clear();
            for(int i=0;i<items.count();++i)if(items.item(i)->checkState()==Qt::Checked){bar->addAction(list[i]);names<<list[i]->objectName();}
            bar->setVisible(!names.isEmpty());settings_->setValue(s("studio/bar"),names);return;
        }
        if(items.currentRow()<0)return;
        auto *a=list[items.currentRow()];
        if(key==s("commandPalette")){if(a->objectName()!=key)a->trigger();return;}
        auto seq=edit.keySequence();
        for(auto *other:list)if(other!=a&&!seq.isEmpty()&&other->shortcuts().contains(seq)){
            QMessageBox::warning(this,d.windowTitle(),QStringLiteral("快捷键已分配给 ")+other->text());return;
        }
        a->setShortcut(seq);settings_->setValue(s("studio/keys/")+a->objectName(),seq.toString());return;
    }
    if(canvas())canvas()->finishText(true);
    if(key==s("recordMacro")||key==s("plugin")||key==s("playMacro")){
        QStringList steps;
        if(key==s("recordMacro")){
            bool start=!property("record").toBool();setProperty("record",start);
            if(start){setProperty("steps",QStringList{});statusBar()->showMessage(studioLabel(this,QStringLiteral("正在录制可回放命令，再次选择录制结束。")));return;}
            statusBar()->clearMessage();steps=property("steps").toStringList();
        }else if(key==s("plugin")){
            QFile input(QFileDialog::getOpenFileName(this,QStringLiteral("命令扩展"),{},s("JSON (*.json)")));
            if(input.fileName().isEmpty())return;
            if(!input.open(QIODevice::ReadOnly)||input.size()>65536)throw std::runtime_error("Cannot load extension");
            for(auto v:QJsonDocument::fromJson(input.readAll()).object().value(s("commands")).toArray())
                steps<<(v.isObject()?QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact)):v.toString());
        }else{
            settings_->beginGroup(s("studio/macros"));auto names=settings_->childKeys();settings_->endGroup();
            if(names.isEmpty())throw std::runtime_error("Record an action first");
            auto name=QInputDialog::getItem(this,QStringLiteral("回放动作"),QStringLiteral("动作"),names,0,false);
            if(name.isEmpty())return;
            steps=settings_->value(s("studio/macros/")+name).toStringList();
        }
        if(steps.isEmpty()||steps.size()>128)throw std::runtime_error("Expected 1–128 supported commands");
        for(auto &id:steps){
            if(id.startsWith(u'{')){validateStudioStep(QJsonDocument::fromJson(id.toUtf8()).object());continue;}
            if(!allowed.contains(id)||!findChild<QAction*>(id))throw std::runtime_error("Unsupported command");
        }
        if(key==s("playMacro")){
            if(QMessageBox::question(this,QStringLiteral("执行以下命令？"),steps.join(s(" → ")))!=QMessageBox::Yes)return;
            if(!canvas()||property("record").toBool())throw std::runtime_error("Stop recording and open a document first");
            auto doc=canvas()->document();
            for(auto &id:steps){
                if(!canvas()||canvas()->document()!=doc||doc->inTransaction())throw std::runtime_error("Action interrupted");
                if(id.startsWith(u'{')){
                    auto spec=QJsonDocument::fromJson(id.toUtf8()).object();
                    doc->edit(spec.value(s("op")).toString(),[&](Snapshot &state){applyStudioStep(state,spec);});
                }else findChild<QAction*>(id)->trigger();
            }
        }else{
            auto name=QInputDialog::getText(this,QStringLiteral("保存动作"),steps.join(s(" → "))).trimmed();
            if(!name.isEmpty()&&!name.contains(u'/')&&!name.contains(u'\\'))settings_->setValue(s("studio/macros/")+name,steps);
        }return;
    }
    if(key==s("watchLinks")&&canvas()){
        auto *view=canvas();
        if(auto *watch=view->findChild<QFileSystemWatcher*>(s("linkWatch"))){
            delete watch;statusBar()->showMessage(studioLabel(this,QStringLiteral("已停用链接同步")),3000);return;
        }
        const auto doc=view->document();
        QPointer<CanvasView> guardView=view;
        QStringList trusted;
        for(auto &l:doc->snapshot().layers){
            auto path=l.properties.value(s("smartObject")).toObject().value(s("linkedFile")).toString();
            if(!path.isEmpty()&&QFileInfo(path).isAbsolute())trusted<<path;
        }
        trusted.removeDuplicates();if(trusted.isEmpty())throw std::runtime_error("No linked files");
        QMessageBox box(QMessageBox::Question,QStringLiteral("仅本次打开期间有效，再次点击停止"),{},QMessageBox::Yes|QMessageBox::No,this);
        box.setTextFormat(Qt::PlainText);box.setDefaultButton(QMessageBox::No);
        box.setText(QStringLiteral("允许以下文件变化时自动读取并替换图层？\n")+trusted.join(u'\n'));
        if(box.exec()!=QMessageBox::Yes)return;
        if(!guardView||guardView!=canvas()||doc!=guardView->document())return;
        auto *watch=new QFileSystemWatcher(view);watch->setObjectName(s("linkWatch"));
        auto *timer=new QTimer(watch);timer->setSingleShot(true);
        auto changed=std::make_shared<QSet<QString>>();
        connect(watch,&QFileSystemWatcher::fileChanged,watch,[timer,changed](const QString &p){changed->insert(p);timer->start(500);});
        // Editors commonly replace a file atomically, which invalidates a
        // file watch. Track parent events but only reopen approved paths.
        auto stamps=std::make_shared<QHash<QString,QPair<qint64,qint64>>>();
        auto stamp=[](const QString &file){QFileInfo f(file);return qMakePair(f.size(),f.lastModified().toMSecsSinceEpoch());};
        QStringList dirs;
        for(const auto &path:trusted){(*stamps)[path]=stamp(path);dirs<<QFileInfo(path).absolutePath();}
        dirs.removeDuplicates();watch->addPaths(dirs);
        connect(watch,&QFileSystemWatcher::directoryChanged,watch,[watch,changed,timer,stamps,trusted,stamp](const QString &){
            for(auto &file:trusted){
                auto next=stamp(file);
                if(next==stamps->value(file)&&watch->files().contains(file))continue;
                (*stamps)[file]=next;
                if(QFileInfo(file).isFile()){changed->insert(file);timer->start(500);}
            }
        });
        connect(timer,&QTimer::timeout,watch,[this,watch,timer,changed,doc,stamps,stamp]{
            if(doc->inTransaction()||watch->property("busy").toBool()){timer->start(500);return;}
            auto state=std::make_shared<Snapshot>(doc->snapshot());
            auto rev=doc->revision();QStringList ids,paths;QSet<QString> instances;
            for(auto &l:state->layers){
                auto path=l.properties.value(s("smartObject")).toObject().value(s("linkedFile")).toString();
                if(!changed->contains(path)||!QFileInfo::exists(path))continue;
                if(!watch->files().contains(path))watch->addPath(path);
                (*stamps)[path]=stamp(path);
                auto instance=l.properties.value(s("smartObject")).toObject().value(s("id")).toString(l.id());
                if(instances.contains(instance))continue;
                instances.insert(instance);
                ids<<l.id();paths<<path;
            }
            changed->clear();if(ids.isEmpty())return;
            watch->setProperty("busy",true);
            try{jobs_.submit(doc->id(),QStringLiteral("同步外部素材"),256LL<<20,[state,ids,paths,pool=pool_](const Scheduler::Cancellation &c)->QVariant{
                updateLinkedLayers(*state,ids,paths,pool,c);return true;
            },[this,guard=QPointer<QFileSystemWatcher>(watch),state,doc,changed,timer,paths,rev](const Scheduler::Result &r){
                if(!guard)return;
                guard->setProperty("busy",false);
                if(r.cancelled||!r.error.isEmpty()){statusBar()->showMessage(r.error,8000);return;}
                if(rev!=doc->revision()||doc->inTransaction()){for(auto &p:paths)changed->insert(p);timer->start(700);return;}
                doc->edit(QStringLiteral("链接自动同步"),[&](Snapshot &next){next.layers=state->layers;});refresh();
            });}catch(const std::exception &e){
                watch->setProperty("busy",false);statusBar()->showMessage(QString::fromUtf8(e.what()),10000);
            }
        });
        if(!watch->addPaths(trusted).isEmpty())statusBar()->showMessage(QStringLiteral("部分路径无法监控，请检查链接"),8000);
        else statusBar()->showMessage(studioLabel(this,QStringLiteral("已开启链接自动同步")),3000);
        return;
    }
    if(section(key)==6)studioAutomation(key);
    else if(section(key)==5)studioVectors(key);
    else studioDesign(key);
}
}
