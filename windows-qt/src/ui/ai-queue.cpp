#include "main-window.h"
#include "domain/ai-commands.h"
#include "domain/cloud-ai-commands.h"
#include "render/beauty.h"
#include "platform/cloud-ai.h"
#include <QComboBox>
#include <QDateTime>
#include <QFile>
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
};
QImage localResult(const Request &task,const std::function<bool()> &stop){
    auto image=task.source.region(QRect({},task.source.size())).convertToFormat(QImage::Format_RGBA8888);
    const auto encoded=aiImageData(task.source,stop);
    if(task.mode==2){
        const auto value=runAi(task.local,{{s("task"),s("infer")},{s("model"),s("u2netp")},{s("image"),encoded}},stop);
        const auto bytes=QByteArray::fromBase64(value.value(s("mask")).toString().section(QLatin1Char(','),-1).toLatin1());
        const auto mask=QImage::fromData(bytes,"PNG");
        if(mask.isNull()||mask.size()!=image.size())throw std::runtime_error("Invalid subject mask");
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
    QImage image;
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
        auto result=generateCloudAi(config,key,request,stop);
        key.fill(0);
        auto decoded=decodeCloudAiImage(result,std::make_shared<PagePool>(),stop);
        image=decoded.region(QRect({},decoded.size()));
    }else image=localResult(task,stop);
    if(stop())return {};
    const auto base=dir.filePath(QDateTime::currentDateTime().toString(s("yyyyMMdd-HHmmss-zzz"))+s("-")+QUuid::createUuid().toString(QUuid::WithoutBraces));
    QSaveFile png(base+s(".png")),meta(base+s(".json"));
    const auto info=QJsonDocument(QJsonObject{{s("mode"),task.mode},{s("provider"),task.provider},{s("prompt"),task.prompt},
        {s("model"),task.mode<2?s("gpt-image-2.6-sunburst"):task.mode==2?s("u2netp"):s("beauty")}}).toJson();
    if(!meta.open(QIODevice::WriteOnly)||meta.write(info)!=info.size()||!png.open(QIODevice::WriteOnly)
        ||!image.save(&png,"PNG")||stop()||!png.commit())throw std::runtime_error("Cannot save result");
    if(!meta.commit()){QFile::remove(base+s(".png"));throw std::runtime_error("Cannot save history");}
    return base;
}
class QueueDialog final:public QDialog{
    MainWindow *host;
    QString profile,root;
    Scheduler worker;
    QListWidget tasks,history;
    QComboBox mode;
    QPlainTextEdit prompt;
    QLabel status;
    QHash<QListWidgetItem*,quint64> active;
    void reload(){
        history.clear();
        const QDir dir(root);
        for(const auto &file:dir.entryInfoList({s("*.json")},QDir::Files|QDir::NoSymLinks,QDir::Time)){
            QFile f(file.filePath());if(f.size()>65536||!f.open(QIODevice::ReadOnly))continue;
            const auto meta=QJsonDocument::fromJson(f.readAll()).object();
            const auto base=dir.filePath(file.completeBaseName());
            if(!QFileInfo::exists(base+s(".png")))continue;
            const auto text=meta.value(s("prompt")).toString();
            auto *item=new QListWidgetItem(file.lastModified().toString(s("MM-dd hh:mm  "))+meta.value(s("provider")).toString()+s("  ")+text.left(45),&history);
            item->setData(Qt::UserRole,base);item->setData(Qt::UserRole+1,text);item->setData(Qt::UserRole+2,meta.value(s("mode")).toInt());
        }
    }
    void enqueue(){
        status.clear();
        const int index=mode.currentIndex();
        Request task{index,index<2?prompt.toPlainText().trimmed():QString(),root,mode.currentText(),profile,{},{}};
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
        if(index<2){
            if(QMessageBox::question(this,QStringLiteral("确认提交"),index?QStringLiteral("发送提示词和活动图层原始像素至 OpenAI，可能产生费用。继续？"):QStringLiteral("发送提示词至 OpenAI 生成图片，可能产生费用。继续？"),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        }else{
            auto path=qEnvironmentVariable("COMPOSITOR_AI_ROOT");
            if(path.isEmpty())path=QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath(s("CompositorZH/AI"));
            task.local={path,QDir(QCoreApplication::applicationDirPath()).filePath(s("ai")),QFileInfo(profile).absolutePath()+s("/ai-cache")};
        }
        auto *row=new QListWidgetItem(QStringLiteral("等待  ")+task.provider,&tasks);
        auto running=std::make_shared<std::atomic_bool>(false);
        auto *timer=new QTimer(this);
        connect(timer,&QTimer::timeout,this,[running,row,timer]{if(running->load()){row->setText(QStringLiteral("执行中  ")+row->text().mid(4));timer->stop();}});
        try{
            active[row]=worker.submit(s("ai"),task.provider,256LL<<20,[task,running](const Scheduler::Cancellation &c)->QVariant{
                running->store(true);return execute(task,c);
            },[this,row,timer,title=task.provider](const Scheduler::Result &r){
                timer->stop();timer->deleteLater();active.remove(row);
                row->setText(title+(r.cancelled?QStringLiteral("  已取消"):r.error.isEmpty()?QStringLiteral("  已完成"):QStringLiteral("  失败  ")+r.error));
                reload();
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
        layout->addWidget(&mode);layout->addWidget(&prompt);
        prompt.setPlaceholderText(QStringLiteral("输入提示词。OpenAI 使用 gpt-image-2.6-sunburst · Auto · Max · PNG"));
        layout->addWidget(new QLabel(QStringLiteral("任务串行执行。关闭面板后继续，退出程序将取消未完成任务。")));
        auto bar=new QHBoxLayout;layout->addLayout(bar);
        auto add=[this](QHBoxLayout *row,QString title,auto fn){auto *button=new QPushButton(title);row->addWidget(button);connect(button,&QPushButton::clicked,this,fn);};
        add(bar,QStringLiteral("加入队列"),[this]{try{enqueue();}catch(const std::exception &e){status.setText(QString::fromUtf8(e.what()));}});
        add(bar,QStringLiteral("取消所选任务"),[this]{if(auto id=active.value(tasks.currentItem()))worker.cancel(id);});
        connect(&mode,&QComboBox::currentIndexChanged,this,[this](int index){prompt.setEnabled(index<2);});
        layout->addWidget(&tasks);status.setTextFormat(Qt::PlainText);status.setWordWrap(true);layout->addWidget(&status);
        layout->addWidget(new QLabel(QStringLiteral("本地历史 · 保存结果 PNG 和提示词，不保存密钥。")));
        layout->addWidget(&history);auto *buttons=new QHBoxLayout;layout->addLayout(buttons);
        add(buttons,QStringLiteral("打开结果"),[this]{if(auto *row=history.currentItem())host->openPath(row->data(Qt::UserRole).toString()+s(".png"));});
        add(buttons,QStringLiteral("复用提示词"),[this]{if(auto *row=history.currentItem()){mode.setCurrentIndex(row->data(Qt::UserRole+2).toInt());prompt.setPlainText(row->data(Qt::UserRole+1).toString());}});
        add(buttons,QStringLiteral("删除记录及图片"),[this]{
            if(auto *row=history.currentItem()){
                auto base=row->data(Qt::UserRole).toString();
                if(QMessageBox::question(this,QStringLiteral("删除"),QStringLiteral("永久删除这条历史和对应 PNG？"))==QMessageBox::Yes){
                    if(!QFile::remove(base+s(".png"))||!QFile::remove(base+s(".json")))status.setText(QStringLiteral("未能完整删除文件。"));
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
