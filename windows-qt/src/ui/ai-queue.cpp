#include "studio-language.h"
#include "main-window.h"
#include "persistence/project-store.h"
#include "domain/ai-commands.h"
#include "domain/cloud-ai-commands.h"
#include "render/beauty.h"
#include "render/adaptive-upscale.h"
#include <optional>
#include <cmath>
#include "platform/cloud-ai.h"
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QInputDialog>
#include <QCheckBox>
#include <QFileDialog>
#include "render/canvas-blur.h"
#include "domain/affine.h"
#include <QImageReader>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QDialog>
#include <QListWidget>
#include <QPushButton>
#include <QMessageBox>
#include <QVBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QCoreApplication>

namespace compositor {
namespace {
QString s(const char *v){return QString::fromLatin1(v);}
struct Request {
    int mode;
    QString prompt,dir,provider,profile;
    TiledImage source;
    AiConfiguration local;
    QImage reference;int amount=70;
    std::shared_ptr<TiledImage> result;
};
static QImage localCreative(const Request &task,const QImage &source,const QImage &matte,const std::function<bool()> &stop){
    if(task.mode==4)return adaptiveUpscale(source,task.amount,stop);
    auto base=source.convertToFormat(QImage::Format_RGBA8888);
    QImage other;
    if(task.mode==8)other=task.reference.convertToFormat(QImage::Format_RGBA8888);
    else if(!task.reference.isNull()){
        auto size=source.size();
        auto crop=size.scaled(task.reference.size(),Qt::KeepAspectRatio).expandedTo(QSize(1,1));
        auto origin=QPoint((task.reference.width()-crop.width())/2,(task.reference.height()-crop.height())/2);
        other=task.reference.copy(QRect(origin,crop)).scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGBA8888);
        if(other.isNull())throw std::runtime_error("Cannot prepare local reference");
    }
    QImage shadow;
    if(task.mode==6)shadow=canvasBlur(matte,std::clamp(source.height()*.015,1.,42.)).convertToFormat(QImage::Format_Grayscale8);
    const auto mask=matte.convertToFormat(QImage::Format_Grayscale8);
    if(base.isNull()||mask.isNull()||(task.mode==6&&shadow.isNull())||
        ((task.mode==5||task.mode>=7)&&other.isNull()))throw std::runtime_error("Cannot prepare local composite");
    auto factor=task.amount/100.;
    // Fit the artwork to the changing silhouette width, preserving the object's shading.
    QList<QPair<int,int>> outline;
    int top=source.height(),bottom=-1;
    if(task.mode==8){
        for(int y=0;y<source.height();++y){
            const auto *row=mask.constScanLine(y);
            int left=0,right=source.width()-1;
            while(left<=right&&row[left]<64)++left;
            while(right>=left&&row[right]<64)--right;
            outline.append(qMakePair(left,right));
            if(left<=right){top=std::min(y,top);bottom=y;}
        }
        if(bottom<top)throw std::runtime_error("No visible surface for mockup");
    }
    for(int y=0;y<source.height();++y){
        if(stop())return {};
        auto *row=base.scanLine(y);auto *alpha=mask.constScanLine(y);
        if(task.mode==8&&(y<top||y>bottom||outline[y].first>outline[y].second))continue;
        const int v=task.mode==8?qRound((y-top)*double(other.height()-1)/std::max(1,bottom-top)):y;
        const auto *sample=other.isNull()?nullptr:other.constScanLine(v);
        for(int x=0;x<source.width();++x){
            auto *pixel=row+x*4;double weight=alpha[x]/255.;
            const auto light=(pixel[0]*.213+pixel[1]*.715+pixel[2]*.072)/255.;
            if(task.mode==5){
                weight*=pixel[3]/255.;
                const auto back=(1-weight)*sample[x*4+3]/255.,opacity=weight+back;
                for(int k=0;k<3;++k)pixel[k]=opacity>0?uchar(qRound((pixel[k]*weight+sample[x*4+k]*back)/opacity)):0;
                pixel[3]=uchar(qRound(255*opacity));
            }else if(task.mode==6){
                int sx=x-source.width()/60,sy=y-source.height()/40;
                const double cast=sx>=0&&sy>=0?shadow.constScanLine(sy)[sx]/255.:0;
                const double balance=1+factor*(.28-light*.42-.13*y/source.height());
                for(int k=0;k<3;++k)pixel[k]=uchar(std::clamp(qRound(pixel[k]*(weight*balance+(1-weight)*(1-factor*cast*.72))),0,255));
                pixel[3]=uchar(std::max(int(pixel[3]),qRound(160*cast*factor)));
            }else{
                int u=x;
                if(task.mode==8){
                    const auto [left,right]=outline[y];
                    if(x<left||x>right)continue;
                    const auto t=std::clamp(2.*(x-left)/std::max(1,right-left)-1.,-1.,1.);
                    u=qRound((.5+.5*std::asin(t)/std::asin(1.))*(other.width()-1));
                }
                double mix=weight*factor*(sample[u*4+3]/255.);
                for(int k=0;k<3;++k){
                    auto ink=sample[u*4+k]*(task.mode==7?.25+light*1.2:.45+.82*light);
                    pixel[k]=uchar(std::clamp(qRound(pixel[k]*(1-mix)+ink*mix),0,255));
                }
            }
        }
    }
    return base;
}
QImage localResult(const Request &task,const std::function<bool()> &stop){
    auto image=task.source.region(QRect({},task.source.size())).convertToFormat(QImage::Format_RGBA8888);
    if(task.mode==4)return localCreative(task,image,{},stop);
    const auto encoded=aiImageData(task.source,stop);
    if(task.mode==2||task.mode>=5){
        const auto value=runAi(task.local,{{s("task"),s("infer")},{s("model"),s("u2netp")},{s("image"),encoded}},stop);
        const auto bytes=QByteArray::fromBase64(value.value(s("mask")).toString().section(QLatin1Char(','),-1).toLatin1());
        const auto mask=QImage::fromData(bytes,"PNG");
        if(mask.isNull()||mask.size()!=image.size())throw std::runtime_error("Invalid subject mask");
        if(task.mode>=5)return localCreative(task,image,mask,stop);
        for(int y=0;y<image.height();++y){
            if(stop())return {};
            auto *row=image.scanLine(y);
            for(int x=0;x<image.width();++x)row[x*4+3]=uchar((row[x*4+3]*qRed(mask.pixel(x,y))+127)/255);
        }
        return image;
    }
    const auto result=runAi(task.local,{{s("task"),s("beautyAnalyze")},{s("image"),encoded}},stop);
    const auto faces=result.value(s("faces")).toArray();
    if(faces.isEmpty())throw std::runtime_error("No face detected");
    const auto face=faces.first().toObject();
    auto inference=runAi(task.local,{{s("task"),s("beautyInfer")},{s("image"),encoded},
        {s("box"),face.value(s("box"))},{s("landmarks"),face.value(s("landmarks"))}},stop);
    if(inference.value(s("blend")).toString().isEmpty()||inference.value(s("repair")).toString().isEmpty())
        throw std::runtime_error("Incomplete beauty result");
    inference[s("enabled")]=true;inference[s("scope")]=s("auto");
    inference[s("rect")]=QJsonObject{{s("x"),0},{s("y"),0},{s("width"),image.width()},{s("height"),image.height()}};
    inference[s("settings")]=QJsonObject{{s("smooth"),45},{s("blemish"),30}};
    return beautyImage(image,{{s("faces"),QJsonArray{inference}}});
}
QString execute(const Request &task,const Scheduler::Cancellation &c){
    const auto stop=[c]{return c->load();};
    QDir dir(task.dir);
    if(!dir.mkpath(s(".")))throw std::runtime_error("Cannot create history directory");
    QImage image;QJsonObject usage;
    if(task.mode<2){
        auto config=defaultCloudAiConfig(s("openai"));config.model=s("gpt-image-2.6-sunburst");
        auto key=readCloudAiCredential(cloudAiCredentialTarget(task.profile,config));
        if(key.isEmpty())key=qgetenv("OPENAI_API_KEY");
        if(key.isEmpty())throw std::runtime_error("OpenAI API Key is missing");
        CloudAiRequest request;
        request.prompt=task.prompt;request.size=QSize(1024,1024);request.automaticSize=true;
        request.quality=s("max");request.background=s("auto");
        if(task.mode==1){
            request.png=QByteArray::fromBase64(aiImageData(task.source,stop).section(QLatin1Char(','),-1).toLatin1());
            if(request.png.isEmpty())throw std::runtime_error("Empty reference");
            request.inputSize=task.source.size();
        }
        auto result=generateCloudAi(config,key,request,stop,false,&usage);
        key.fill(0);
        auto decoded=decodeCloudAiImage(result,std::make_shared<PagePool>(),stop);
        image=decoded.region(QRect({},decoded.size()));
    }else image=localResult(task,stop);
    if(stop())return {};
    QString category=task.mode==2?QStringLiteral("抠图"):task.mode==3?QStringLiteral("美颜"):task.mode?QStringLiteral("编辑"):QStringLiteral("生成");
    for(auto label:{QStringLiteral("放大"),QStringLiteral("背景"),QStringLiteral("光影"),QStringLiteral("材质"),QStringLiteral("样机")})
        if(task.prompt.contains(label)){category=label;break;}
    if(task.mode>=4)category=task.provider;
    const auto base=dir.filePath(s("AI-")+category+s("-")+QDateTime::currentDateTime().toString(s("yyyyMMdd-HHmmss-zzz"))+s("-")+QUuid::createUuid().toString(QUuid::WithoutBraces));
    QSaveFile png(base+s(".png")),meta(base+s(".json"));
    const auto info=QJsonDocument(QJsonObject{{s("category"),category},{s("usage"),usage},{s("mode"),task.mode},{s("provider"),task.provider},{s("prompt"),task.prompt},
        {s("amount"),task.amount},{s("model"),task.mode<2?s("gpt-image-2.6-sunburst"):task.mode==3?s("beauty"):task.mode==4?s("local-patch-regression"):s("u2netp")}}).toJson();
    if(!meta.open(QIODevice::WriteOnly)||meta.write(info)!=info.size()||!png.open(QIODevice::WriteOnly)
        ||!image.save(&png,"PNG")||stop()||!png.commit())throw std::runtime_error("Cannot save result");
    if(!meta.commit()){QFile::remove(base+s(".png"));throw std::runtime_error("Cannot save history");}
    if(task.result&&!stop()){
        try{
            auto pool=task.source.pool();if(!pool)pool=std::make_shared<PagePool>();
            *task.result=TiledImage::fromImage(image,pool,stop);
        }catch(const std::exception &){/* Keep the successful history entry. */}
    }
    return base;
}
class QueueDialog final:public QDialog{
    MainWindow *host;
    QString profile,root;
    Scheduler worker;
    QListWidget tasks,history;
    QComboBox mode;
    QPlainTextEdit prompt;
    QLabel status,usageLabel;QCheckBox place;QSpinBox amount;
    QHash<QListWidgetItem*,quint64> active;
    void reload(){
        history.clear();qint64 tokens=0;int reported=0,cloud=0;
        const QDir dir(root);
        for(const auto &file:dir.entryInfoList({s("*.json")},QDir::Files|QDir::NoSymLinks,QDir::Time)){
            QFile f(file.filePath());if(f.size()>65536||!f.open(QIODevice::ReadOnly))continue;
            const auto meta=QJsonDocument::fromJson(f.readAll()).object();
            const auto base=dir.filePath(file.completeBaseName());
            if(!QFileInfo::exists(base+s(".png")))continue;
            if(meta.value(s("mode")).toInt()<2){
                ++cloud;auto usage=meta.value(s("usage")).toObject();
                auto value=usage.value(s("total_tokens")).toInteger(-1);
                if(value<0&&usage.contains(s("input_tokens"))&&usage.contains(s("output_tokens")))
                    value=usage.value(s("input_tokens")).toInt()+qint64(usage.value(s("output_tokens")).toInt());
                if(value>=0&&value<=2000000000){tokens+=value;++reported;}
            }
            const auto text=meta.value(s("prompt")).toString();
            auto *item=new QListWidgetItem(file.lastModified().toString(s("MM-dd hh:mm  "))+meta.value(s("category")).toString()+s(" ")+meta.value(s("provider")).toString()+s("  ")+text.left(45),&history);
            item->setData(Qt::UserRole+3,meta.value(s("amount")).toInt(70));
            item->setData(Qt::UserRole,base);item->setData(Qt::UserRole+1,text);item->setData(Qt::UserRole+2,meta.value(s("mode")).toInt());
        }
        usageLabel.setText(studioLabel(host,QStringLiteral("云端结果 %1 项 · 已知用量 %2 tokens · %3 项未返回用量")).arg(cloud).arg(tokens).arg(cloud-reported));
    }
    void enqueue(){
        status.clear();
        const int index=mode.currentIndex();
        Request task{index,index<2?prompt.toPlainText().trimmed():QString(),root,mode.currentText(),profile,{},{}};
        auto target=host->canvas()?host->canvas()->document():std::shared_ptr<Document>{};
        const auto anchor=target?target->snapshot().activeId():QString{};
        auto *anchorLayer=target?target->snapshot().find(anchor):nullptr;
        const auto original=anchorLayer?std::optional<Layer>(*anchorLayer):std::nullopt;
        if(place.isChecked()&&original)task.result=std::make_shared<TiledImage>();
        auto revision=target?target->visualRevision():0;
        task.amount=amount.value();
        if(index<2&&(task.prompt.isEmpty()||task.prompt.size()>8000))throw std::runtime_error("Enter a prompt (1-8000 characters)");
        if(index){
            if(!host->canvas())throw std::runtime_error("Open a pixel layer first");
            auto doc=host->canvas()->document();
            const auto *layer=doc->snapshot().find(doc->snapshot().activeId());
            if(doc->inTransaction()||!layer||layer->type()!=s("raster")||layer->pixels.isNull())throw std::runtime_error("Choose a committed pixel layer");
            task.source=layer->pixels;
            if(qint64(task.source.width())*task.source.height()>(index==3?4LL:16LL)*1024*1024)
                throw std::runtime_error("Source exceeds queue limit (4 MP beauty, 16 MP other)");
        }
        if(index==5||index==7||index==8){
            auto file=QFileDialog::getOpenFileName(this,QStringLiteral("选择本地背景、材质或贴图"),{},s("Image (*.png *.jpg *.jpeg *.webp *.tif)"));
            if(file.isEmpty())return;
            QImageReader reader(file);reader.setAutoTransform(true);task.reference=reader.read();
            if(task.reference.isNull()||qint64(task.reference.width())*task.reference.height()>16000000)
                throw std::runtime_error("Invalid reference or over 16 MP");
        }
        if(index<2){
            int done=0;
            for(int n=0;n<history.count();++n)if(history.item(n)->data(Qt::UserRole+2).toInt()<2)++done;
            QMessageBox confirm(QMessageBox::Question,QStringLiteral("确认提交"),{},QMessageBox::Yes|QMessageBox::No,this);
            confirm.setDefaultButton(QMessageBox::No);confirm.setTextFormat(Qt::PlainText);
            confirm.setText(studioLabel(host,QStringLiteral("本地保留 %1 条云端成功记录，另有 %2 项队列任务。每次请求可能产生费用，实际账单以服务商为准。")).arg(done).arg(active.size())+s("\n")+
                (index?studioLabel(host,QStringLiteral("发送以下提示和完整活动层原始像素（不含蒙版，隐藏区域也会发送）到 OpenAI？")):studioLabel(host,QStringLiteral("发送以下提示至 OpenAI？")))+s("\n")+task.prompt);
            if(index)confirm.setIconPixmap(QPixmap::fromImage(task.source.region(QRect({},task.source.size())).scaled(380,320,Qt::KeepAspectRatio,Qt::SmoothTransformation)));
            if(confirm.exec()!=QMessageBox::Yes)return;
        }else{
            auto path=qEnvironmentVariable("COMPOSITOR_AI_ROOT");
            if(path.isEmpty())path=QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath(s("CompositorZH/AI"));
            task.local={path,QDir(QCoreApplication::applicationDirPath()).filePath(s("ai")),QFileInfo(profile).absolutePath()+s("/ai-cache")};
        }
        auto *row=new QListWidgetItem(studioLabel(host,QStringLiteral("等待  "))+studioLabel(host,task.provider),&tasks);
        auto running=std::make_shared<std::atomic_bool>(false);
        auto *timer=new QTimer(this);
        connect(timer,&QTimer::timeout,this,[this,running,row,timer,title=task.provider]{if(running->load()){row->setText(studioLabel(host,QStringLiteral("执行中  "))+studioLabel(host,title));timer->stop();}});
        try{
            active[row]=worker.submit(s("ai"),task.provider,256LL<<20,[task,running](const Scheduler::Cancellation &c)->QVariant{
                running->store(true);return execute(task,c);
            },[this,row,timer,title=task.provider,target=std::weak_ptr<Document>(target),anchor,revision,original,ready=task.result,index](const Scheduler::Result &r){
                timer->stop();timer->deleteLater();active.remove(row);
                row->setText(studioLabel(host,title)+(r.cancelled?studioLabel(host,QStringLiteral("  已取消")):r.error.isEmpty()?studioLabel(host,QStringLiteral("  已完成")):studioLabel(host,QStringLiteral("  失败  "))+r.error));
                reload();
                auto doc=target.lock();
                if(!ready||!original||!doc||r.cancelled||!r.error.isEmpty()||!host->canvas()||host->canvas()->document()!=doc)return;
                if(doc->visualRevision()!=revision||doc->inTransaction()||!doc->snapshot().find(anchor)){
                    status.setText(studioLabel(host,QStringLiteral("工程已修改，结果保留在历史中，可手动置入。")));return;
                }
                try{
                    if(ready->isNull())throw std::runtime_error("Result saved to history. Place it manually.");
                    const auto pixels=*ready;
                    auto name=QFileInfo(r.value.toString()).fileName().section(u'-',1,1);
                    const auto *parent=doc->snapshot().find(original->properties.value(s("parentId")).toString());
                    if(parent&&layerLocked(doc->snapshot(),*parent))throw std::runtime_error("Parent locked, result kept in history");
                    doc->edit(title,[&](Snapshot &state){
                        auto pos=std::find_if(state.layers.begin(),state.layers.end(),[&](auto &l){return l.id()==anchor;});
                        Layer result{baseLayer(s("raster"),s("AI · ")+name),pixels,{}};
                        auto &p=result.properties;
                        p[s("parentId")]=original->properties.value(s("parentId"));
                        if(index){
                            auto t=layerTransform(original->properties);
                            t.scale(double(original->pixels.width())/pixels.width(),double(original->pixels.height())/pixels.height());
                            const auto transform=decomposeTransform(t);
                            for(auto it=transform.begin();it!=transform.end();++it)p[it.key()]=it.value();
                        }
                        state.properties[s("activeId")]=result.id();state.selectedLayers={result.id()};
                        state.layers.insert(std::next(pos),result);canonicalizeLayers(state);
                        validateMetadata(ProjectStore::metadata(state));
                    });
                    host->refresh();
                }catch(const std::exception &e){status.setText(QString::fromUtf8(e.what()));}
            });
            timer->start(200);tasks.setCurrentItem(row);
        }catch(...){delete timer;delete row;throw;}
    }
public:
    QueueDialog(MainWindow *parent,QString path,QString folder):QDialog(parent),host(parent),profile(path),root(folder),worker(nullptr,1){
        setObjectName(s("studio-ai-queue"));setWindowTitle(QStringLiteral("AI 任务队列与生成历史"));resize(560,640);
        auto *layout=new QVBoxLayout(this);
        mode.setObjectName(s("queue-mode"));history.setObjectName(s("queue-history"));tasks.setObjectName(s("queue-tasks"));
        mode.addItems({QStringLiteral("OpenAI 生图"),QStringLiteral("OpenAI 编辑活动层"),QStringLiteral("本地抠图"),QStringLiteral("本地美颜 · 首张人脸")});
        mode.addItems({QStringLiteral("本地 2× 自学习超分辨率"),QStringLiteral("本地 AI 背景替换"),QStringLiteral("本地 AI 光影与投影"),QStringLiteral("本地 AI 材质替换"),QStringLiteral("本地 AI 样机贴图")});
        layout->addWidget(&mode);layout->addWidget(&prompt);
        amount.setRange(0,100);amount.setValue(70);amount.setPrefix(studioLabel(this,QStringLiteral("本地效果强度 ")));amount.setSuffix(s("%"));amount.hide();
        layout->addWidget(&amount);place.setText(QStringLiteral("原工程未变时自动置入独立图层"));place.setChecked(true);layout->addWidget(&place);
        prompt.setPlaceholderText(QStringLiteral("输入提示词。OpenAI 使用 gpt-image-2.6-sunburst · Auto · Max · PNG"));
        layout->addWidget(new QLabel(QStringLiteral("任务串行执行。关闭面板后继续，退出程序将取消未完成任务。")));
        auto bar=new QHBoxLayout;layout->addLayout(bar);
        auto add=[this](QHBoxLayout *row,QString title,auto fn){auto *button=new QPushButton(title);row->addWidget(button);connect(button,&QPushButton::clicked,this,fn);};
        add(bar,QStringLiteral("加入队列"),[this]{try{enqueue();}catch(const std::exception &e){status.setText(QString::fromUtf8(e.what()));}});
        add(bar,QStringLiteral("取消所选任务"),[this]{if(auto id=active.value(tasks.currentItem()))worker.cancel(id);});
        connect(&mode,&QComboBox::currentIndexChanged,this,[this](int index){prompt.setEnabled(index<2);amount.setVisible(index==4||index>=6);});
        layout->addWidget(&tasks);status.setTextFormat(Qt::PlainText);status.setWordWrap(true);layout->addWidget(&status);
        layout->addWidget(new QLabel(QStringLiteral("本地历史 · 保存结果 PNG 和提示词，不保存密钥。")));
        layout->addWidget(&usageLabel);
        history.setSelectionMode(QAbstractItemView::ExtendedSelection);
        auto *extras=new QHBoxLayout;layout->addLayout(extras);
        add(extras,QStringLiteral("编辑预设"),[this]{
            auto purpose=QInputDialog::getItem(this,QStringLiteral("选择编辑目标"),QStringLiteral("作为提示词起点，可修改后再加入队列"),{
                QStringLiteral("高清放大，保留构图、边缘和原始文字，恢复细节。"),QStringLiteral("背景替换，保留前景主体及精细毛发边缘。"),
                QStringLiteral("统一光影，保持物体结构和布局，添加自然接触阴影。"),QStringLiteral("材质替换，保留形状、透视和构图。"),
                QStringLiteral("样机贴图，将图案按透视贴合表面，保留高光阴影。")},0,false);
            if(!purpose.isEmpty()){mode.setCurrentIndex(1);prompt.setPlainText(purpose+prompt.toPlainText());}
        });
        add(extras,QStringLiteral("对比所选"),[this]{
            auto rows=history.selectedItems();if(rows.size()<2||rows.size()>4){status.setText(studioLabel(host,QStringLiteral("请选择 2～4 个结果")));return;}
            QDialog d(this);QGridLayout grid(&d);int i=0;
            for(auto *row:rows){
                QImageReader reader(row->data(Qt::UserRole).toString()+s(".png"));
                reader.setScaledSize(reader.size().scaled(460,340,Qt::KeepAspectRatio));auto *label=new QLabel;
                label->setPixmap(QPixmap::fromImage(reader.read()));label->setToolTip(row->text());grid.addWidget(label,i/2,i%2);++i;
            }
            d.exec();
        });
        add(extras,QStringLiteral("置入独立图层"),[this]{
            if(!host->canvas()){status.setText(studioLabel(host,QStringLiteral("请先打开目标工程")));return;}
            QStringList paths;for(auto *row:history.selectedItems())paths<<row->data(Qt::UserRole).toString()+s(".png");
            if(!paths.isEmpty())host->importImagePaths(paths);
        });
        layout->addWidget(&history);auto *buttons=new QHBoxLayout;layout->addLayout(buttons);
        add(buttons,QStringLiteral("打开结果"),[this]{if(auto *row=history.currentItem())host->openPath(row->data(Qt::UserRole).toString()+s(".png"));});
        add(buttons,QStringLiteral("复用提示词"),[this]{if(auto *row=history.currentItem()){mode.setCurrentIndex(row->data(Qt::UserRole+2).toInt());amount.setValue(row->data(Qt::UserRole+3).toInt());prompt.setPlainText(row->data(Qt::UserRole+1).toString());}});
        add(buttons,QStringLiteral("删除记录及图片"),[this]{
            if(auto *row=history.currentItem()){
                auto base=row->data(Qt::UserRole).toString();
                if(QMessageBox::question(this,QStringLiteral("删除"),QStringLiteral("永久删除这条历史和对应 PNG？"))==QMessageBox::Yes){
                    if(!QFile::remove(base+s(".png"))||!QFile::remove(base+s(".json")))status.setText(studioLabel(host,QStringLiteral("未能完整删除文件。")));
                    reload();
                }
            }
        });
        reload();
    }
};
}
void MainWindow::aiQueue(){
    auto *dialog=findChild<QDialog *>(s("studio-ai-queue"));
    if(!dialog)dialog=new QueueDialog(this,settings_->fileName(),studioPath(s("AIHistory")));
    dialog->showNormal();dialog->raise();dialog->activateWindow();
}
}
