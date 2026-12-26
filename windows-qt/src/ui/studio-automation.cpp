#include "main-window.h"
#include "production.h"
#include "persistence/project-store.h"
#include "render/text-layout.h"
#include <QInputDialog>
#include <QFileDialog>
#include <QFontDialog>
#include <QColorDialog>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStatusBar>
#include <QMessageBox>
#include <QTemporaryDir>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void check(bool ok,const char *reason){if(!ok)throw std::runtime_error(reason);}
QList<QStringList> designRows(QString text){
    if(text.startsWith(QChar(0xfeff)))text.remove(0,1);
    QList<QStringList> table;QStringList row;QString cell;bool quoted=false,closed=false;
    text+=u'\n';
    for(int i=0;i<text.size();++i){
        auto c=text[i];
        if(quoted){
            if(c!=u'"'){cell+=c;continue;}
            if(text[i+1]==u'"'){cell+=c;++i;continue;}
            quoted=false;closed=true;continue;
        }
        if(c==u'"'&&cell.isEmpty()&&!closed){quoted=true;continue;}
        if(c==u'\r'||c==u'\n'||c==u','){
            row<<cell;cell.clear();closed=false;
            check(row.size()<=256,"Too many columns");
            if(c==u',')continue;
            if(row.size()>1||!row.first().isEmpty()){
                check(table.isEmpty()||table.first().size()==row.size(),"CSV column count mismatch");
                table<<row;check(table.size()<=1001,"Maximum 1000 designs");
            }
            row.clear();continue;
        }
        check(!closed&&c!=u'"',"Invalid CSV quoting");cell+=c;
    }
    check(!quoted&&table.size()>=2,"Expected headers and design rows");
    auto names=table.first();check(!names.contains(QString{})&&!names.removeDuplicates(),"Invalid CSV headings");
    return table;
}
static void mergeRecord(Snapshot &snap,const QStringList &fields,const QStringList &record){
    bool changed=false;
    for(auto &l:snap.layers)if(l.type()==s("text")&&!layerLocked(snap,l)){
        auto text=l.properties.value(s("text")).toString();
        QStringList markers;
        for(int i=0;i<fields.size();++i){
            auto token=s("{{")+fields[i]+s("}}");
            markers<<QUuid::createUuid().toString();
            if(text.contains(token)){replaceTypeText(l,token,markers.last());changed=true;}
        }
        for(int i=0;i<markers.size();++i)replaceTypeText(l,markers[i],record[i]);
    }
    check(changed,"No editable {{column}} fields found");
}
void MainWindow::studioAutomation(const QString &key){
    auto *cmd=findChild<QAction*>(key);auto title=cmd->text();
    auto doc=canvas()?canvas()->document():std::shared_ptr<Document>{};
    auto snap=doc?doc->snapshot():Snapshot{};
    auto rev=doc?doc->revision():0;
    auto complete=[this](const Scheduler::Result &r){
        if(r.cancelled)return;
        if(!r.error.isEmpty()){QMessageBox::warning(this,QStringLiteral("处理失败"),r.error);return;}
        statusBar()->showMessage(QStringLiteral("已保存至 ")+r.value.toString(),18000);
    };
    bool ok=false;
    if(key==s("assetLibrary")){
        auto root=studioPath(s("Assets"));QDir dir(root);check(dir.mkpath(s(".")),"Cannot create library");
        auto names=dir.entryList({s("*.ccompx"),s("*.png"),s("*.jpg"),s("*.webp")},QDir::Files|QDir::NoSymLinks,QDir::Time);
        names.prepend(QStringLiteral("＋ 导入图片素材"));
        if(doc)names.prepend(QStringLiteral("＋ 保存当前工程模板或选中组件"));
        auto name=QInputDialog::getItem(this,title,QStringLiteral("打开模板副本或置入图片"),names,0,false);
        if(name.isEmpty())return;
        if(name==QStringLiteral("＋ 导入图片素材")){
            auto files=QFileDialog::getOpenFileNames(this,title,{},s("Images (*.png *.jpg *.webp)"));
            for(auto &file:files)check(QFile::copy(file,dir.filePath(QFileInfo(file).fileName())),"Cannot copy or duplicate name");
        }else if(name==QStringLiteral("＋ 保存当前工程模板或选中组件")){
            auto label=QInputDialog::getText(this,title,QStringLiteral("模板名，前缀 @ 表示只保存所选独立图层")).trimmed();
            if(label.isEmpty())return;
            check(!label.contains(u'/')&&!label.contains(u'\\')&&!label.contains(u':'),"Invalid name");
            if(label.startsWith(u'@')){
                std::erase_if(snap.layers,[&](auto &l){return l.id()!=snap.activeId()&&!snap.selectedLayers.contains(l.id());});
                for(auto &l:snap.layers){check(l.type()!=s("group"),"Choose non-group components");l.properties.remove(s("parentId"));l.properties[s("clipping")]=false;}
            }
            auto path=dir.filePath(label+s(".ccompx"));check(!QFileInfo::exists(path),"Name already exists");
            jobs_.submit(s("workspace"),title,256LL<<20,[snap,path](auto c)->QVariant{ProjectStore::save(path,snap,false,[c]{return c->load();});return path;},complete);
        }else if(name.endsWith(s(".ccompx"),Qt::CaseInsensitive)){
            auto result=std::make_shared<Snapshot>();
            jobs_.submit(s("workspace"),title,256LL<<20,[result,path=dir.filePath(name),pool=pool_](auto c)->QVariant{
                *result=ProjectStore::load(path,pool,[c]{return c->load();});return true;
            },[this,result,name,doc,rev](const Scheduler::Result &r){
                if(r.cancelled)return;
                if(!r.error.isEmpty()){statusBar()->showMessage(r.error,10000);return;}
                if(name.startsWith(u'@')&&doc&&canvas()&&doc==canvas()->document()&&rev==doc->revision()&&!doc->inTransaction()){
                    doc->edit(QStringLiteral("置入组件"),[&](Snapshot &state){
                        state.selectedLayers.clear();
                        for(auto l:result->layers){
                            l.properties[s("id")]=QUuid::createUuid().toString(QUuid::WithoutBraces);
                            state.selectedLayers.insert(l.id());state.properties[s("activeId")]=l.id();state.layers.push_back(std::move(l));
                        }canonicalizeLayers(state);
                    });refresh();
                }else addDocument(*result,true,{},name);
            });
        }else if(doc)importImagePaths({dir.filePath(name)});else openPath(dir.filePath(name));
        return;
    }
    if(!doc)return;
    if(key==s("renameMany")||key==s("brand")){
        QString prefix,face,color;int gap=-1;
        QStringList palette;
        if(key==s("brand")){
            auto names=settings_->value(s("studio/brands")).toStringList();names.prepend(QStringLiteral("＋ 创建品牌"));
            auto label=QInputDialog::getItem(this,title,QStringLiteral("统一选中文字和形状，未多选时用于整份工程"),names,0,false);
            if(label.isEmpty())return;
            if(label==names.front()){
                label=QInputDialog::getText(this,title,QStringLiteral("品牌名")).trimmed();if(label.isEmpty())return;
                auto f=QFontDialog::getFont(&ok,this);if(!ok)return;
                auto c=QColorDialog::getColor(Qt::black,this);if(!c.isValid())return;
                auto extra=QInputDialog::getText(this,title,QStringLiteral("辅助品牌色，可输入多个 #RRGGBB，用逗号分隔"),QLineEdit::Normal,{},&ok);if(!ok)return;
                for(auto token:extra.split(u',',Qt::SkipEmptyParts)){
                    QColor swatch(token.trimmed());check(swatch.isValid()&&palette.size()<31,"Invalid brand colors");
                    palette<<swatch.name();
                }
                gap=QInputDialog::getInt(this,title,QStringLiteral("字间距 / px"),0,0,100,1,&ok);if(!ok)return;
                names.removeFirst();names<<label;names.removeDuplicates();settings_->setValue(s("studio/brands"),names);
                settings_->setValue(s("studio/brand/")+label,QStringList{f.family(),c.name(),QString::number(gap)}+palette);
            }
            auto spec=settings_->value(s("studio/brand/")+label).toStringList();check(spec.size()>=3,"Invalid brand");
            face=spec[0];color=spec[1];gap=spec[2].toInt();
            palette=spec.mid(3);palette.prepend(color);palette.removeDuplicates();
            if(palette.size()>1){
                color=QInputDialog::getItem(this,title,QStringLiteral("套用颜色，其他品牌色将加入色板"),palette,0,false);
                if(color.isEmpty())return;
            }
            for(auto item:palette)addUserSwatch(QColor(item));
        }else{
            prefix=QInputDialog::getText(this,title,QStringLiteral("支持 {n} 序号和 {name} 原名"),QLineEdit::Normal,s("{n}-{name}"));if(prefix.isEmpty())return;
        }
        check(doc->revision()==rev&&!doc->inTransaction()&&doc->snapshot().selectedLayers==snap.selectedLayers,"Selection changed");
        QJsonObject op{{s("op"),key},{s("pattern"),prefix},{s("font"),face},{s("color"),color},{s("gap"),gap}};
        if(doc->edit(title,[&](Snapshot &state){applyStudioStep(state,op);})&&property("record").toBool()){
            auto steps=property("steps").toStringList();
            if(steps.size()<128){steps<<QString::fromUtf8(QJsonDocument(op).toJson(QJsonDocument::Compact));setProperty("steps",steps);}
        }
        return;
    }
    QStringList files;QList<QStringList> table;int edge=0;
    if(key==s("collect")){
        for(auto &l:snap.layers){
            auto file=l.properties.value(s("smartObject")).toObject().value(s("linkedFile")).toString();
            if(!file.isEmpty())files<<file;
        }
        files.removeDuplicates();
        if(!files.isEmpty()){
            QMessageBox box(QMessageBox::Question,title,{},QMessageBox::Yes|QMessageBox::No,this);box.setTextFormat(Qt::PlainText);
            box.setText(QStringLiteral("确认复制以下外部文件，将工程中的链接改为相对路径？\n")+files.join(u'\n'));
            box.setDefaultButton(QMessageBox::No);if(box.exec()!=QMessageBox::Yes)return;
        }
    }else if(key==s("csvDesign")){
        QFile file(QFileDialog::getOpenFileName(this,QStringLiteral("UTF-8 CSV，文字图层中用 {{列名}}"),{},s("CSV (*.csv)")));
        if(file.fileName().isEmpty())return;
        check(file.open(QIODevice::ReadOnly)&&file.size()<=4*1024*1024,"Invalid CSV");
        table=designRows(QString::fromUtf8(file.readAll()));
    }else{
        files=QFileDialog::getOpenFileNames(this,title,{},s("Images (*.jpg *.jpeg *.png *.webp *.bmp *.tif)"));if(files.isEmpty())return;
        edge=QInputDialog::getInt(this,title,QStringLiteral("PNG 最长边，不放大 / px"),2048,1,16384,1,&ok);if(!ok)return;
    }
    auto folder=QFileDialog::getExistingDirectory(this,title);if(folder.isEmpty())return;
    auto progress=std::make_shared<std::atomic_int>(0);
    auto task=jobs_.submit(s("workspace"),title,512LL<<20,[folder,snap,files,table,edge,key,progress](auto c)mutable->QVariant{
        auto cancelled=[c]{return c->load();};
        QTemporaryDir staging(QDir(folder).filePath(s("Prism-XXXXXX")));check(staging.isValid(),"Cannot create output folder");
        QDir dir(staging.path());
        if(key==s("collect")){
            check(dir.mkdir(s("Links")),"Cannot create links directory");
            for(auto &path:files){
                if(cancelled())return {};
                check(QFileInfo(path).isAbsolute()&&QFileInfo(path).isFile(),"Invalid or missing linked file");
                auto dest=s("Links/")+QString::number(files.indexOf(path)+1)+s("-")+QFileInfo(path).fileName();
                check(QFile::copy(path,dir.filePath(dest)),"Cannot copy link");
                progress->store(int(90*(files.indexOf(path)+1)/files.size()));
                for(auto &l:snap.layers){
                    auto obj=l.properties.value(s("smartObject")).toObject();
                    if(obj.value(s("linkedFile"))==path){obj[s("linkedFile")]=dest;l.properties[s("smartObject")]=obj;}
                }
            }
            ProjectStore::save(dir.filePath(s("Design.ccompx")),snap,false,cancelled);
        }else if(!table.isEmpty()){
            for(int i=1;i<table.size();++i){
                if(cancelled())return {};
                auto state=snap;mergeRecord(state,table.first(),table[i]);
                ProjectStore::save(dir.filePath(QString::number(i)+s(".ccompx")),state,false,cancelled);
                progress->store(int(100*i/(table.size()-1)));
            }
        }else{
            int i=0;for(auto &path:files){
                if(cancelled())return {};
                QImageReader input(path);input.setAutoTransform(true);auto img=input.read();check(!img.isNull(),"Cannot read image");
                if(std::max(img.width(),img.height())>edge)img=img.scaled(edge,edge,Qt::KeepAspectRatio,Qt::SmoothTransformation);
                auto dest=QString::number(++i)+s("-")+QFileInfo(path).completeBaseName()+s(".png");
                check(img.save(dir.filePath(dest),"PNG"),"Cannot write PNG");
                progress->store(int(100*i/files.size()));
            }
        }
        if(cancelled())return {};
        staging.setAutoRemove(false);return dir.path();
    },complete);
    jobs_.track(task,key,progress);
}
}
