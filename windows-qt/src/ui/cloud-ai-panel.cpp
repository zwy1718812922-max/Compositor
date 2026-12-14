#include "cloud-ai-panel.h"
#include "domain/cloud-ai-commands.h"
#include "domain/layer-commands.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QSpinBox>
#include <QTimer>
#include <QSignalBlocker>
#include <QtConcurrent>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <optional>
#include <QVBoxLayout>
#include <stdexcept>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
namespace {
struct PreparedCloudAi {CloudAiEdit edit;CloudAiRequest request;};
struct NetworkCloudAiOutcome {QByteArray bytes;QString error;std::optional<CloudAiServiceFailure> serviceFailure;bool cancelled=false;};
}
struct CloudAiPanel::Task {QPointer<CanvasView> view;Snapshot source;quint64 revision=0;QString sourceId;QStringList extraReferenceIds;Selection selection;bool local=false,outpaint=false,expandCanvas=true;CloudAiOutpaintMargins outpaintMargins;CloudAiEdit edit;CloudAiRequest request;TiledImage result;std::shared_ptr<std::atomic_bool> cancelled=std::make_shared<std::atomic_bool>(false);};
CloudAiPanel::CloudAiPanel(QSettings *settings,Scheduler *scheduler,std::shared_ptr<PagePool> pool,QWidget *parent,std::shared_ptr<CloudAiBackend> backend):QWidget(parent),settings_(settings),scheduler_(scheduler),pool_(std::move(pool)),backend_(std::move(backend)){
    networkPool_.setMaxThreadCount(1);
    setObjectName(s("cloud-ai-panel"));auto *layout=new QVBoxLayout(this);layout->setContentsMargins(10,8,10,10);layout->setSpacing(7);auto *settingsButton=new QPushButton(QStringLiteral("⚙ API 设置…"),this);settingsButton->setObjectName(s("cloud-ai-settings"));layout->addWidget(settingsButton);connect(settingsButton,&QPushButton::clicked,this,[this]{if(configure)configure();});
    auto label=[&](const QString &text){auto *item=new QLabel(text,this);item->setWordWrap(true);item->setTextFormat(Qt::PlainText);layout->addWidget(item);return item;};
    label(QStringLiteral("服务商"));provider_=new QComboBox(this);provider_->setObjectName(s("cloud-ai-provider"));provider_->addItem(QStringLiteral("火山方舟"),s("ark"));provider_->addItem(QStringLiteral("腾讯混元"),s("hunyuan"));provider_->addItem(s("OpenAI"),s("openai"));provider_->setCurrentIndex(std::max(0,provider_->findData(settings_->value(s("cloudAi/provider"),s("ark")))));layout->addWidget(provider_);label(QStringLiteral("模型"));model_=new QComboBox(this);model_->setObjectName(s("cloud-ai-model"));model_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);model_->setMinimumContentsLength(12);layout->addWidget(model_);
    label(QStringLiteral("处理方式"));mode_=new QComboBox(this);mode_->setObjectName(s("cloud-ai-mode"));mode_->addItems({QStringLiteral("文字生成"),QStringLiteral("当前图层改图"),QStringLiteral("局部修图"),QStringLiteral("智能扩图")});layout->addWidget(mode_);scope_=label({});scope_->setObjectName(s("cloud-ai-scope"));
    paintRegion_=new QPushButton(QStringLiteral("涂抹重绘区域（画笔红区）"),this);paintRegion_->setObjectName(s("cloud-ai-paint-region"));paintRegion_->setCheckable(true);paintRegion_->hide();layout->addWidget(paintRegion_);
    connect(paintRegion_,&QPushButton::clicked,this,[this](bool checked){if(!view_){paintRegion_->setChecked(false);return;}view_->setAiRegionPaintMode(checked);if(checked)view_->setFocus();refreshTarget(view_);});
    refBox_=new QWidget(this);refBox_->setObjectName(s("cloud-ai-ref-box"));auto *refLayout=new QVBoxLayout(refBox_);refLayout->setContentsMargins(0,2,0,2);refLayout->setSpacing(3);
    auto *refTitle=new QLabel(QStringLiteral("额外参考图层 / 垫图（最多 2 个，可选）"),refBox_);refTitle->setWordWrap(true);refLayout->addWidget(refTitle);
    refLayers_=new QListWidget(refBox_);refLayers_->setObjectName(s("cloud-ai-ref-layers"));refLayers_->setSelectionMode(QAbstractItemView::NoSelection);refLayers_->setMaximumHeight(68);refLayout->addWidget(refLayers_);
    refHint_=new QLabel(refBox_);refHint_->setObjectName(s("cloud-ai-ref-hint"));refHint_->setWordWrap(true);refHint_->setTextFormat(Qt::PlainText);refLayout->addWidget(refHint_);
    connect(refLayers_,&QListWidget::itemChanged,this,[this](QListWidgetItem *item){
        if(!item)return;
        const QString id=item->data(Qt::UserRole).toString();
        if(item->checkState()==Qt::Checked){
            if(!checkedRefIds_.contains(id)){
                if(checkedRefIds_.size()>=2){const QSignalBlocker b(refLayers_);item->setCheckState(Qt::Unchecked);if(refHint_){refHint_->setVisible(true);refHint_->setText(QStringLiteral("最多同时勾选 2 个参考图层。"));}return;}
                checkedRefIds_.append(id);
            }
        }else checkedRefIds_.removeAll(id);
        refreshTarget(view_);
    });
    refBox_->hide();layout->addWidget(refBox_);
    outpaintBox_=new QWidget(this);outpaintBox_->setObjectName(s("cloud-ai-outpaint-box"));auto *outpaintLayout=new QVBoxLayout(outpaintBox_);outpaintLayout->setContentsMargins(0,2,0,2);outpaintLayout->setSpacing(4);
    auto *grid=new QGridLayout();grid->setContentsMargins(0,0,0,0);grid->setHorizontalSpacing(6);grid->setVerticalSpacing(4);
    auto makeMargin=[&](const QString &title,const char *name,const char *key){auto *spin=new QSpinBox(outpaintBox_);spin->setObjectName(s(name));spin->setRange(0,2048);spin->setSingleStep(16);spin->setSuffix(QStringLiteral(" px"));spin->setValue(std::clamp(settings_->value(s("cloudAi/outpaint/")+s(key),128).toInt(),0,2048));connect(spin,qOverload<int>(&QSpinBox::valueChanged),this,[this,key](int v){settings_->setValue(s("cloudAi/outpaint/")+s(key),v);refreshTarget(view_);});return std::pair<QLabel *,QSpinBox *>{new QLabel(title,outpaintBox_),spin};};
    auto [leftLbl,leftSpin]=makeMargin(QStringLiteral("左"),"cloud-ai-outpaint-left","left");outpaintLeft_=leftSpin;
    auto [rightLbl,rightSpin]=makeMargin(QStringLiteral("右"),"cloud-ai-outpaint-right","right");outpaintRight_=rightSpin;
    auto [topLbl,topSpin]=makeMargin(QStringLiteral("上"),"cloud-ai-outpaint-top","top");outpaintTop_=topSpin;
    auto [bottomLbl,bottomSpin]=makeMargin(QStringLiteral("下"),"cloud-ai-outpaint-bottom","bottom");outpaintBottom_=bottomSpin;
    grid->addWidget(leftLbl,0,0);grid->addWidget(leftSpin,0,1);grid->addWidget(rightLbl,0,2);grid->addWidget(rightSpin,0,3);
    grid->addWidget(topLbl,1,0);grid->addWidget(topSpin,1,1);grid->addWidget(bottomLbl,1,2);grid->addWidget(bottomSpin,1,3);
    outpaintLayout->addLayout(grid);
    outpaintExpandCanvas_=new QCheckBox(QStringLiteral("同步扩展画布尺寸（单步可撤销）"),outpaintBox_);outpaintExpandCanvas_->setObjectName(s("cloud-ai-outpaint-expand-canvas"));outpaintExpandCanvas_->setChecked(settings_->value(s("cloudAi/outpaint/expandCanvas"),true).toBool());
    connect(outpaintExpandCanvas_,&QCheckBox::toggled,this,[this](bool checked){settings_->setValue(s("cloudAi/outpaint/expandCanvas"),checked);refreshTarget(view_);});
    outpaintLayout->addWidget(outpaintExpandCanvas_);outpaintBox_->hide();layout->addWidget(outpaintBox_);
    label(QStringLiteral("处理要求"));
    promptHistory_=new QComboBox(this);promptHistory_->setObjectName(s("cloud-ai-prompt-history"));promptHistory_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);promptHistory_->setMinimumContentsLength(12);layout->addWidget(promptHistory_);
    connect(promptHistory_,&QComboBox::activated,this,[this](int index){if(index<=0)return;const auto text=promptHistory_->itemData(index).toString();if(!text.isEmpty()){prompt_->setPlainText(text);prompt_->setFocus();}const QSignalBlocker block(promptHistory_);promptHistory_->setCurrentIndex(0);});
    prompt_=new QPlainTextEdit(this);prompt_->setObjectName(s("cloud-ai-prompt"));prompt_->setPlaceholderText(QStringLiteral("描述想生成的内容，或当前素材需要怎样修改…"));prompt_->setMinimumHeight(110);prompt_->setMaximumHeight(240);layout->addWidget(prompt_);
    reloadPromptHistory();
    qualityLabel_=label(QStringLiteral("质量档位"));quality_=new QComboBox(this);quality_->setObjectName(s("cloud-ai-quality"));layout->addWidget(quality_);
    complexityLabel_=label(QStringLiteral("复杂度（规划程度）"));complexity_=new QComboBox(this);complexity_->setObjectName(s("cloud-ai-complexity"));complexity_->addItem(QStringLiteral("低 · 简单局部修改"),s("low"));complexity_->addItem(QStringLiteral("中 · 常规处理"),s("medium"));complexity_->addItem(QStringLiteral("高 · 复杂构图、密集文字"),s("high"));layout->addWidget(complexity_);optionHint_=label({});optionHint_->setObjectName(s("cloud-ai-option-hint"));
    backgroundLabel_=label(QStringLiteral("输出背景"));background_=new QComboBox(this);background_->setObjectName(s("cloud-ai-background"));background_->addItem(QStringLiteral("自动"),s("auto"));background_->addItem(QStringLiteral("透明背景 · PNG"),s("transparent"));background_->addItem(QStringLiteral("不透明背景"),s("opaque"));layout->addWidget(background_);backgroundHint_=label({});backgroundHint_->setObjectName(s("cloud-ai-background-hint"));
    label(QStringLiteral("生成比例"));aspect_=new QComboBox(this);aspect_->setObjectName(s("cloud-ai-aspect"));aspect_->addItem(QStringLiteral("自动 · 跟随素材 / 选区 / 画布"),QSize());for(auto ratio:{QSize(1,1),QSize(3,2),QSize(2,3),QSize(16,9),QSize(9,16)})aspect_->addItem(QStringLiteral("%1:%2").arg(ratio.width()).arg(ratio.height()),ratio);layout->addWidget(aspect_);
    label(QStringLiteral("生成分辨率 · 每次 1 张"));size_=new QComboBox(this);size_->setObjectName(s("cloud-ai-size"));layout->addWidget(size_);sizeHint_=label({});sizeHint_->setObjectName(s("cloud-ai-size-hint"));
    generate_=new QPushButton(QStringLiteral("生成到新图层"),this);generate_->setObjectName(s("cloud-ai-generate"));layout->addWidget(generate_);cancel_=new QPushButton(QStringLiteral("取消任务"),this);cancel_->setObjectName(s("cloud-ai-cancel"));layout->addWidget(cancel_);cancel_->hide();status_=label(QStringLiteral("完成后直接新增图层，可撤销。"));status_->setObjectName(s("cloud-ai-status"));recover_=new QPushButton(QStringLiteral("将已生成结果作为新工程打开"),this);layout->addWidget(recover_);recover_->hide();discard_=new QPushButton(QStringLiteral("丢弃已生成结果"),this);discard_->setObjectName(s("cloud-ai-discard"));layout->addWidget(discard_);discard_->hide();layout->addStretch();
    connect(model_,&QComboBox::currentIndexChanged,this,[this]{auto config=selectedConfig();saveCloudAiConfig(*settings_,config);updateModelOptions();});
    for(auto *control:{quality_,complexity_,background_,aspect_,size_})connect(control,&QComboBox::currentIndexChanged,this,[this]{saveOptions();refreshTarget(view_);});
    connect(provider_,&QComboBox::currentIndexChanged,this,[this]{settings_->setValue(s("cloudAi/provider"),provider_->currentData());reloadConfig();});connect(mode_,&QComboBox::currentIndexChanged,this,[this]{refreshTarget(view_);});connect(generate_,&QPushButton::clicked,this,[this]{start();});connect(cancel_,&QPushButton::clicked,this,[this]{if(task_)task_->cancelled->store(true);status_->setText(QStringLiteral("正在取消；服务端可能仍处理并计费。"));cancel_->setEnabled(false);if(job_)scheduler_->cancel(job_);else if(!networkWatcher_){task_.reset();setBusy(false);}});connect(recover_,&QPushButton::clicked,this,[this]{if(task_&&!task_->result.isNull()&&openResult){try{openResult(task_->result);}catch(const std::exception &e){status_->setText(QString::fromUtf8(e.what()));return;}task_.reset();recover_->hide();discard_->hide();status_->setText(QStringLiteral("结果已作为新工程打开。"));refreshTarget(view_);}});connect(discard_,&QPushButton::clicked,this,[this]{task_.reset();recover_->hide();discard_->hide();status_->setText(QStringLiteral("已丢弃未应用的生成结果。"));refreshTarget(view_);});reloadConfig();
}
CloudAiPanel::~CloudAiPanel(){shutdown();networkPool_.waitForDone();}
void CloudAiPanel::shutdown(){if(stopping_)return;stopping_=true;exitPaintRegion(view_);if(task_)task_->cancelled->store(true);if(job_)scheduler_->cancel(job_);configure={};changed={};openResult={};}
void CloudAiPanel::exitPaintRegion(CanvasView *view){
    if(view&&view->aiRegionPaintMode())view->setAiRegionPaintMode(false);
    if(paintRegion_){const QSignalBlocker b(paintRegion_);paintRegion_->setChecked(false);paintRegion_->setText(QStringLiteral("涂抹重绘区域（画笔红区）"));}
}
QStringList CloudAiPanel::selectedReferenceLayerIds()const{
    if(!view_||!cloudAiSupportsMultiReference(selectedConfig())||(mode_->currentIndex()!=0&&mode_->currentIndex()!=1))return {};
    const auto &snap=view_->document()->snapshot();
    const QString excluded=mode_->currentIndex()==1?snap.activeId():QString();
    QStringList ids;
    for(const auto &id:checkedRefIds_){
        if(id==excluded)continue;
        const auto *layer=snap.find(id);
        if(layer&&layer->type()==s("raster")&&!layer->pixels.isNull()&&layerVisible(snap,*layer))ids.append(id);
        if(ids.size()>=2)break;
    }
    return ids;
}
void CloudAiPanel::refreshReferenceLayers(){
    if(!refBox_||!refLayers_||!refHint_)return;
    const int modeIdx=mode_->currentIndex();
    const bool allowMode=view_&&(modeIdx==0||modeIdx==1);
    const auto config=selectedConfig();
    const bool supported=cloudAiSupportsMultiReference(config);
    if(!allowMode){refBox_->hide();return;}
    const auto &snap=view_->document()->snapshot();
    const QString excluded=modeIdx==1?snap.activeId():QString();
    std::vector<const Layer *> candidates;
    for(auto it=snap.layers.rbegin();it!=snap.layers.rend();++it){
        if(it->id()==excluded)continue;
        if(it->type()==s("raster")&&!it->pixels.isNull()&&layerVisible(snap,*it))candidates.push_back(&*it);
    }
    QStringList validChecked;
    for(const auto &id:checkedRefIds_){
        if(std::any_of(candidates.begin(),candidates.end(),[&](const Layer *l){return l->id()==id;}))validChecked.append(id);
    }
    while(validChecked.size()>2)validChecked.removeLast();
    checkedRefIds_=validChecked;
    if(candidates.empty()){refBox_->hide();return;}
    refBox_->show();
    const QSignalBlocker b(refLayers_);
    refLayers_->clear();
    for(const Layer *layer:candidates){
        auto *item=new QListWidgetItem(layer->properties.value(s("name")).toString(),refLayers_);
        item->setData(Qt::UserRole,layer->id());
        const bool checked=supported&&checkedRefIds_.contains(layer->id());
        Qt::ItemFlags flags=Qt::ItemIsUserCheckable;
        if(supported&&!busy_&&(checked||checkedRefIds_.size()<2))flags|=Qt::ItemIsEnabled;
        item->setFlags(flags);
        item->setCheckState(checked?Qt::Checked:Qt::Unchecked);
    }
    refLayers_->setEnabled(supported&&!busy_);
    if(!supported){
        refHint_->setVisible(true);
        refHint_->setText(QStringLiteral("当前服务商（腾讯混元）暂不支持多参考图融合，切换至火山方舟或 OpenAI 后可用。"));
    }else if(!checkedRefIds_.isEmpty()){
        refHint_->setVisible(true);
        refHint_->setText(QStringLiteral("已选 %1/2 个参考图层，仅发送所选图层在画布内的内容，应用蒙版和不透明度。").arg(checkedRefIds_.size()));
    }else{
        refHint_->setVisible(false);
        refHint_->clear();
    }
}
CloudAiConfig CloudAiPanel::selectedConfig()const{auto config=loadCloudAiConfig(*settings_,provider_->currentData().toString());if(model_->currentIndex()>=0)config.model=model_->currentData().toString();return config;}
void CloudAiPanel::reloadConfig(){
    const auto config=loadCloudAiConfig(*settings_,provider_->currentData().toString());const QSignalBlocker block(model_);model_->clear();
    if(config.provider==s("openai")){
        for(const auto &entry:std::vector<std::pair<QString,QString>>{{s("gpt-image-2"),s("Image 2")},{s("gpt-image-2.5-sunburst"),QStringLiteral("Image 2.5 · Sunburst 精细")},{s("gpt-image-2.5-flare"),QStringLiteral("Image 2.5 · Flare 快速")},{s("gpt-image-2.6-sunburst"),QStringLiteral("Image 2.6 · Sunburst 精细")},{s("gpt-image-2.6-flare"),QStringLiteral("Image 2.6 · Flare 快速")}})model_->addItem(entry.second,entry.first);
    }else if(config.provider==s("hunyuan")){model_->addItem(s("Hunyuan Image 3.5"),s("hy-image-v3.5-preview"));model_->addItem(s("Hunyuan Image 3"),s("hy-image-v3"));}
    if(model_->findData(config.model)<0)model_->addItem(config.model,config.model);model_->setCurrentIndex(model_->findData(config.model));updateModelOptions();
}
void CloudAiPanel::updateModelOptions(){
    const auto config=selectedConfig();const auto prefix=s("cloudAi/options/")+config.provider+s("/")+config.model+s("/");const QSignalBlocker q(quality_),c(complexity_),a(aspect_),z(size_),b(background_);quality_->clear();
    const QMap<QString,QString> labels{{s("low"),QStringLiteral("低 · 更快、更省额度")},{s("medium"),QStringLiteral("中 · 均衡")},{s("high"),QStringLiteral("高 · 优先细节")},{s("xhigh"),QStringLiteral("超高 · 更多细节")},{s("max"),QStringLiteral("最高 · 更高耗时与费用")},{s("auto"),QStringLiteral("自动 · 由模型决定")}};
    for(const auto &value:cloudAiQualities(config))quality_->addItem(labels.value(value,value),value);
    quality_->setCurrentIndex(std::max(0,quality_->findData(settings_->value(prefix+s("quality"),s("high")))));quality_->setVisible(quality_->count()>0);qualityLabel_->setVisible(quality_->count()>0);
    complexity_->setVisible(cloudAiSupportsComplexity(config));complexityLabel_->setVisible(cloudAiSupportsComplexity(config));complexity_->setCurrentIndex(std::max(0,complexity_->findData(settings_->value(prefix+s("complexity"),s("medium")))));
    background_->setVisible(cloudAiSupportsBackground(config));backgroundLabel_->setVisible(cloudAiSupportsBackground(config));background_->setCurrentIndex(std::max(0,background_->findData(settings_->value(prefix+s("background"),s("auto")))));
    optionHint_->setVisible(config.provider==s("openai"));optionHint_->setText(cloudAiSupportsComplexity(config)?QStringLiteral("质量控制细节；复杂度控制规划。更高复杂度可能更慢，不一定更适合局部修图。"):QStringLiteral("质量越高通常耗时、费用越高。模型可用性以账号权限为准。"));model_->setToolTip(config.model);
    size_->clear();size_->addItem(QStringLiteral("自动 · 匹配原像素"),0);const bool arkLarge=config.provider==s("ark")&&!config.model.contains(s("-pro-"))&&!config.model.contains(s("-flash-"))&&!config.model.contains(s("-4-0"));for(int edge:{1024,1536,2048,2560}){if(arkLarge&&edge<2048)continue;size_->addItem(QStringLiteral("长边约 %1 像素").arg(edge),edge);}if(config.provider==s("openai"))size_->addItem(QStringLiteral("长边约 3840 像素（高分辨率）"),3840);
    size_->setCurrentIndex(std::max(0,size_->findData(settings_->value(prefix+s("longEdge"),0))));aspect_->setCurrentIndex(std::max(0,aspect_->findData(settings_->value(prefix+s("aspect"),QSize()))));refreshTarget(view_);
}
void CloudAiPanel::saveOptions(){const auto config=selectedConfig();const auto prefix=s("cloudAi/options/")+config.provider+s("/")+config.model+s("/");if(quality_->count())settings_->setValue(prefix+s("quality"),quality_->currentData());if(cloudAiSupportsComplexity(config))settings_->setValue(prefix+s("complexity"),complexity_->currentData());if(cloudAiSupportsBackground(config))settings_->setValue(prefix+s("background"),background_->currentData());settings_->setValue(prefix+s("longEdge"),size_->currentData());settings_->setValue(prefix+s("aspect"),aspect_->currentData());}
CloudAiOutpaintMargins CloudAiPanel::outpaintMargins()const{return {outpaintLeft_?outpaintLeft_->value():0,outpaintTop_?outpaintTop_->value():0,outpaintRight_?outpaintRight_->value():0,outpaintBottom_?outpaintBottom_->value():0};}
QSize CloudAiPanel::selectedSize()const{
    QSize reference(1024,1024);if(view_){const auto doc=view_->document();reference=doc->snapshot().size();if(mode_->currentIndex()!=0){const auto *layer=doc->snapshot().find(doc->snapshot().activeId());if(layer){if(mode_->currentIndex()==3)reference=cloudAiOutpaintSize(*layer,outpaintMargins());else reference=cloudAiEditRect(*layer,mode_->currentIndex()==2?&doc->sessionSelection:nullptr).size();}}}
    const auto ratio=aspect_->currentData().toSize();const int edge=size_->currentData().toInt();return cloudAiOutputSize(selectedConfig(),ratio.isValid()?ratio:reference,ratio.isValid()&&!edge?std::max(reference.width(),reference.height()):edge);
}
void CloudAiPanel::refreshTarget(CanvasView *view){
    if(view_&&view_!=view){exitPaintRegion(view_);checkedRefIds_.clear();}
    view_=view;QString text;const bool local=mode_->currentIndex()==2,outpaint=mode_->currentIndex()==3;const auto config=selectedConfig();
    if(!local&&view_&&view_->aiRegionPaintMode())exitPaintRegion(view_);
    if(paintRegion_){
        const QSignalBlocker b(paintRegion_);
        paintRegion_->setVisible(local&&view_!=nullptr);
        paintRegion_->setEnabled(view_!=nullptr&&!busy_);
        const bool painting=view_&&view_->aiRegionPaintMode();
        paintRegion_->setChecked(painting);
        paintRegion_->setText(painting?QStringLiteral("完成涂抹（拖动标红 / Alt 擦除）"):QStringLiteral("涂抹重绘区域（画笔红区）"));
    }
    refreshReferenceLayers();
    const auto extraRefIds=selectedReferenceLayerIds();
    QStringList extraRefNames;
    if(view_)for(const auto &id:extraRefIds)if(const auto *refLayer=view_->document()->snapshot().find(id))extraRefNames.append(refLayer->properties.value(s("name")).toString());
    const bool transparent=cloudAiSupportsBackground(config)&&background_->currentData().toString()==s("transparent");const bool arkPng=config.provider==s("ark")&&(config.model==s("doubao-seedream-5-0-260128")||config.model==s("doubao-seedream-5-0-lite-260128"));backgroundHint_->setVisible(transparent||arkPng);if(arkPng)backgroundHint_->setText(QStringLiteral("Seedream 5.0 Lite 输出 PNG；官方未开放透明背景参数。透明底请切换 OpenAI。"));
    if(outpaintBox_)outpaintBox_->setVisible(outpaint);
    if(transparent){QString hint=QStringLiteral("PNG 保留真实透明与半透明边缘。");if(config.model==s("gpt-image-2")||config.model.startsWith(s("gpt-image-2-")))hint+=QStringLiteral("此模型的透明背景属于预览功能。");if(local)hint+=QStringLiteral("局部修图仅改变选区内，选区外保持原图。");if(backgroundHint_->text()!=hint)backgroundHint_->setText(hint);}
    bool outpaintValid=true;
    if(!view)text=QStringLiteral("请先打开或新建工程。");
    else if(mode_->currentIndex()==0){
        const auto *layer=view->document()->snapshot().find(view->document()->snapshot().activeId());
        if(extraRefNames.isEmpty())text=QStringLiteral("仅发送文字，不上传工程图像。结果放在“")+(layer?layer->properties.value(s("name")).toString():QString())+QStringLiteral("”图层正上方。");
        else text=QStringLiteral("上传 %1 个参考图层（%2）用于融合生成。结果放在“%3”图层正上方。").arg(extraRefNames.size()).arg(extraRefNames.join(QStringLiteral("、"))).arg(layer?layer->properties.value(s("name")).toString():QString());
    }
    else{const auto *layer=view->document()->snapshot().find(view->document()->snapshot().activeId());
        if(!layer)text=QStringLiteral("请选择素材图层。");
        else if(local&&view->document()->sessionSelection.isEmpty())text=QStringLiteral("请点击“涂抹重绘区域”直接画笔涂红，或用选框/套索圈出修改区域。");
        else if(outpaint){
            const auto m=outpaintMargins();
            try{
                const auto expanded=cloudAiOutpaintSize(*layer,m);
                text=QStringLiteral("上传当前素材并向外扩图：%1（原 %2×%3 → 扩图 %4×%5 px，左%6/上%7/右%8/下%9）。\n原图区域 100% 逐像素保留，仅补全外扩区域。").arg(layer->properties.value(s("name")).toString()).arg(layer->pixels.width()).arg(layer->pixels.height()).arg(expanded.width()).arg(expanded.height()).arg(m.left).arg(m.top).arg(m.right).arg(m.bottom);
                if(outpaintExpandCanvas_&&outpaintExpandCanvas_->isChecked())text+=QStringLiteral("将同步扩展画布尺寸。");
            }catch(const std::exception &e){outpaintValid=false;text=QString::fromUtf8(e.what());}
        }
        else{
            const QString refSuffix=extraRefNames.isEmpty()?QString():QStringLiteral(" + %1 个参考图层（%2）").arg(extraRefNames.size()).arg(extraRefNames.join(QStringLiteral("、")));
            text=(local?QStringLiteral("上传选区及邻近参考、范围示意："):QStringLiteral("上传当前素材："))+layer->properties.value(s("name")).toString()+refSuffix+(local?QStringLiteral("\n选区外像素不变，沿用选区羽化。原图层尺寸和位置保持。"):QStringLiteral("\n原图层尺寸和位置保持。仅适配接口补边，不压缩原素材。"));
        }
    }
    if(scope_->text()!=text)scope_->setText(text);bool validSize=true;try{const auto output=selectedSize();QString hint=QStringLiteral("实际提交 %1 × %2 像素").arg(output.width()).arg(output.height());
        if(mode_->currentIndex()!=0){hint+=outpaint?QStringLiteral("；原图区域保持不变并向外延展。"):QStringLiteral("；画布内尺寸、位置保持不变。");if(view){const auto *layer=view->document()->snapshot().find(view->document()->snapshot().activeId());if(layer){const auto reference=outpaint?cloudAiOutpaintSize(*layer,outpaintMargins()):cloudAiEditRect(*layer,local?&view->document()->sessionSelection:nullptr).size();const double error=std::abs(std::log((double(output.width())/output.height())/(double(reference.width())/reference.height())));if(error>.001)hint+=QStringLiteral(" 接口比例有限，将做少量补边；超宽图可能需要更多补边。");}}}
        if(selectedConfig().provider==s("openai")&&qint64(output.width())*output.height()>2560LL*1440)hint+=QStringLiteral(" 高分辨率可能更慢，费用更高。");if(sizeHint_->text()!=hint)sizeHint_->setText(hint);
    }catch(const std::exception &e){validSize=false;sizeHint_->setText(outpaint?QString::fromUtf8(e.what()):QStringLiteral("选择有效素材和选区后自动匹配生成尺寸。"));}
    generate_->setEnabled(view&&validSize&&outpaintValid&&!busy_&&(!task_||task_->result.isNull())&&(!local||!view->document()->sessionSelection.isEmpty()));
}
void CloudAiPanel::setBusy(bool busy){busy_=busy;provider_->setEnabled(!busy);model_->setEnabled(!busy);quality_->setEnabled(!busy);complexity_->setEnabled(!busy);background_->setEnabled(!busy);aspect_->setEnabled(!busy);mode_->setEnabled(!busy);size_->setEnabled(!busy);prompt_->setEnabled(!busy);if(promptHistory_)promptHistory_->setEnabled(!busy&&promptHistory_->count()>1);if(outpaintBox_)outpaintBox_->setEnabled(!busy);if(paintRegion_)paintRegion_->setEnabled(!busy&&view_!=nullptr);if(refLayers_)refLayers_->setEnabled(!busy&&cloudAiSupportsMultiReference(selectedConfig()));cancel_->setVisible(busy);cancel_->setEnabled(busy);refreshTarget(view_);}
void CloudAiPanel::reloadPromptHistory(){
    if(!promptHistory_)return;
    const QSignalBlocker block(promptHistory_);promptHistory_->clear();
    const auto saved=settings_->value(s("cloudAi/promptHistory")).toStringList();
    QStringList cleaned;
    for(const auto &entry:saved){const auto trimmed=entry.trimmed();if(!trimmed.isEmpty()&&trimmed.size()<=8000&&!cleaned.contains(trimmed))cleaned.append(trimmed);if(cleaned.size()>=10)break;}
    promptHistory_->addItem(cleaned.isEmpty()?QStringLiteral("暂无最近提示词"):QStringLiteral("最近提示词（%1）…").arg(cleaned.size()),QString());
    for(const auto &entry:cleaned){const auto summary=entry.simplified();promptHistory_->addItem(summary.size()>48?summary.left(47)+QStringLiteral("…"):summary,entry);}
    promptHistory_->setCurrentIndex(0);
    promptHistory_->setEnabled(!busy_&&cleaned.size()>0);
}
void CloudAiPanel::recordPromptHistory(const QString &prompt){
    const auto trimmed=prompt.trimmed();if(trimmed.isEmpty()||trimmed.size()>8000)return;
    auto entries=settings_->value(s("cloudAi/promptHistory")).toStringList();
    QStringList updated{trimmed};
    for(const auto &entry:entries){const auto t=entry.trimmed();if(!t.isEmpty()&&t.size()<=8000&&!updated.contains(t))updated.append(t);if(updated.size()>=10)break;}
    settings_->setValue(s("cloudAi/promptHistory"),updated);
    reloadPromptHistory();
}
void CloudAiPanel::start(){if(busy_||!view_||stopping_)return;
    exitPaintRegion(view_);
    std::shared_ptr<QByteArray> sharedKey;
    try{
    const auto doc=view_->document();if(doc->inTransaction()||view_->textEditor())throw std::runtime_error(QStringLiteral("请先完成当前画布操作。").toUtf8().constData());const auto config=selectedConfig();validateCloudAiConfig(config);sharedKey=std::make_shared<QByteArray>(backend_->credential(cloudAiCredentialTarget(settings_->fileName(),config)));if(sharedKey->isEmpty())throw std::runtime_error(QStringLiteral("请先在“首选项 → AI 服务”配置 API Key。").toUtf8().constData());const auto prompt=prompt_->toPlainText().trimmed();const auto size=selectedSize();const auto quality=quality_->currentData().toString(),complexity=cloudAiSupportsComplexity(config)?complexity_->currentData().toString():QString();const auto background=cloudAiSupportsBackground(config)?background_->currentData().toString():QString();cloudAiPayload(config,{prompt,size,{},{},{},quality,complexity,background});
    auto task=std::make_shared<Task>();task->view=view_;task->source=doc->snapshot();task->revision=doc->visualRevision();
    const Layer *sourceLayer=nullptr;
    if(mode_->currentIndex()!=0){task->sourceId=task->source.activeId();sourceLayer=task->source.find(task->sourceId);if(!sourceLayer||sourceLayer->type()!=s("raster")||layerLocked(task->source,*sourceLayer)||!layerVisible(task->source,*sourceLayer))throw std::runtime_error(QStringLiteral("请选择可见、未锁定的普通图像图层。智能对象请先栅格化副本。").toUtf8().constData());if(task->source.selectedLayers.size()>1)throw std::runtime_error(QStringLiteral("改图时请只选择一个图像图层。").toUtf8().constData());}
    task->local=mode_->currentIndex()==2;if(task->local){task->selection=doc->sessionSelection;if(task->selection.isEmpty())throw std::runtime_error(QStringLiteral("请先圈选要修改的区域。").toUtf8().constData());}
    task->outpaint=mode_->currentIndex()==3;if(task->outpaint){task->outpaintMargins=outpaintMargins();task->expandCanvas=outpaintExpandCanvas_&&outpaintExpandCanvas_->isChecked();cloudAiOutpaintSize(*sourceLayer,task->outpaintMargins);}
    task->extraReferenceIds=selectedReferenceLayerIds();
    recordPromptHistory(prompt);
    task_=task;recover_->hide();discard_->hide();setBusy(true);status_->setText(QStringLiteral("正在准备参考图像…"));const QPointer<CloudAiPanel> guard(this);
    // Stage 1: prepare/encode on Scheduler with bounded memory; release before network wait.
    const QSize prepSize=sourceLayer?(task->outpaint?cloudAiOutpaintSize(*sourceLayer,task->outpaintMargins):sourceLayer->pixels.size()):QSize();
    const qint64 prepBudget=sourceLayer?std::clamp(qint64(prepSize.width())*prepSize.height()*12,16LL*1024*1024,192LL*1024*1024):16LL*1024*1024;
    job_=scheduler_->submit(s("cloud-ai"),QStringLiteral("AI 图像准备"),prepBudget,[task,prompt,size,quality,complexity,background](const Scheduler::Cancellation &cancel)->QVariant{
        const auto cancelled=[cancel,token=task->cancelled]{return cancel->load()||token->load();};
        const auto *source=task->sourceId.isEmpty()?nullptr:task->source.find(task->sourceId);
        PreparedCloudAi prepared;
        if(source&&task->outpaint){prepared.edit=prepareCloudAiOutpaint(prompt,size,*source,task->outpaintMargins,cancelled);prepared.request=prepared.edit.request;}
        else if(source){prepared.edit=prepareCloudAiEdit(prompt,size,*source,task->local?&task->selection:nullptr,cancelled);prepared.request=prepared.edit.request;}
        else prepared.request=prepareCloudAiRequest(prompt,size,nullptr,cancelled);
        attachCloudAiExtraReferences(prepared.request,task->source,task->extraReferenceIds,cancelled);
        prepared.request.quality=quality;prepared.request.complexity=complexity;prepared.request.background=background;
        return QVariant::fromValue(prepared);
    },[guard,task,config,sharedKey](const Scheduler::Result &result){
        auto wipeIfDone=qScopeGuard([sharedKey]{sharedKey->fill('\0');});
        if(!guard||guard->stopping_)return;
        guard->job_=0;
        if(result.cancelled||task->cancelled->load()){guard->task_.reset();guard->setBusy(false);guard->status_->setText(QStringLiteral("已取消，未发送请求，未添加图层。"));return;}
        if(!result.error.isEmpty()){guard->task_.reset();guard->setBusy(false);guard->status_->setText(result.error);return;}
        const auto prepared=result.value.value<PreparedCloudAi>();
        task->edit=prepared.edit;task->request=prepared.request;
        wipeIfDone.dismiss();
        guard->startNetwork(task,config,sharedKey);
    });
}catch(const std::exception &e){if(sharedKey)sharedKey->fill('\0');task_.reset();setBusy(false);status_->setText(QString::fromUtf8(e.what()));}}
void CloudAiPanel::startNetwork(const std::shared_ptr<Task> &task,const CloudAiConfig &config,std::shared_ptr<QByteArray> sharedKey){
    // Stage 2: network I/O runs off Scheduler (0 bytes reserved), never blocking canvas work.
    if(stopping_||task->cancelled->load()||task_!=task){if(sharedKey)sharedKey->fill('\0');return;}
    status_->setText(QStringLiteral("正在请求服务商生成…（不占用画布后台内存，可继续编辑或切换工程）"));
    auto *watcher=new QFutureWatcher<NetworkCloudAiOutcome>(this);
    networkWatcher_=watcher;
    const QPointer<CloudAiPanel> guard(this);
    const auto backend=backend_;const auto request=task->request;const auto cancelToken=task->cancelled;
    connect(watcher,&QFutureWatcher<NetworkCloudAiOutcome>::finished,this,[guard,watcher,task]{
        const auto outcome=watcher->result();
        watcher->deleteLater();
        if(!guard)return;
        if(guard->networkWatcher_==watcher)guard->networkWatcher_=nullptr;
        if(guard->stopping_||guard->task_!=task)return;
        if(task->cancelled->load()||outcome.cancelled){guard->task_.reset();guard->setBusy(false);guard->status_->setText(QStringLiteral("已取消，未添加图层。服务端计费以服务商记录为准。"));return;}
        if(outcome.serviceFailure){const auto &failure=*outcome.serviceFailure;guard->task_.reset();guard->setBusy(false);guard->status_->setText(failure.summary+(failure.detail.isEmpty()?QString():QStringLiteral("\n服务商说明：")+failure.detail));return;}
        if(!outcome.error.isEmpty()){guard->task_.reset();guard->setBusy(false);guard->status_->setText(outcome.error);return;}
        guard->startDecode(task,outcome.bytes);
    });
    watcher->setFuture(QtConcurrent::run(&networkPool_,[config,sharedKey,request,backend,cancelToken]() -> NetworkCloudAiOutcome{
        const auto wipe=qScopeGuard([sharedKey]{if(sharedKey)sharedKey->fill('\0');});
        NetworkCloudAiOutcome outcome;
        const auto cancelled=[cancelToken]{return cancelToken->load();};
        if(cancelled()){outcome.cancelled=true;return outcome;}
        try{outcome.bytes=backend->generate(config,*sharedKey,request,cancelled);}
        catch(const CloudAiServiceError &error){outcome.serviceFailure=error.failure;}
        catch(const std::exception &error){outcome.error=QString::fromUtf8(error.what());}
        catch(...){outcome.error=QStringLiteral("网络请求发生未知错误，未自动重试。");}
        outcome.cancelled=cancelled();
        return outcome;
    }));
}
void CloudAiPanel::startDecode(const std::shared_ptr<Task> &task,QByteArray bytes){
    // Stage 3: decode and tile back on Scheduler with bounded decode budget.
    if(stopping_||task->cancelled->load()||task_!=task)return;
    status_->setText(QStringLiteral("正在解码结果并生成图层…"));
    const QPointer<CloudAiPanel> guard(this);
    const auto pool=pool_;
    const qint64 decodeBudget=std::clamp(qint64(task->request.size.width())*task->request.size.height()*12,64LL*1024*1024,256LL*1024*1024);
    try{
        job_=scheduler_->submit(s("cloud-ai"),QStringLiteral("AI 图像解码"),decodeBudget,[task,bytes=std::move(bytes),pool](const Scheduler::Cancellation &cancel)->QVariant{
            const auto cancelled=[cancel,token=task->cancelled]{return cancel->load()||token->load();};
            auto pixels=decodeCloudAiImage(bytes,pool,cancelled);
            const auto *source=task->sourceId.isEmpty()?nullptr:task->source.find(task->sourceId);
            if(source&&task->outpaint)pixels=completeCloudAiOutpaint(*source,task->edit,pixels,cancelled);
            else if(source)pixels=completeCloudAiEdit(*source,task->edit,pixels,cancelled);
            return QVariant::fromValue(pixels);
        },[guard,task](const Scheduler::Result &result){
            if(!guard||guard->stopping_)return;
            guard->job_=0;
            if(result.cancelled||task->cancelled->load()){guard->task_.reset();guard->setBusy(false);guard->status_->setText(QStringLiteral("已取消，未添加图层。服务端计费以服务商记录为准。"));return;}
            if(!result.error.isEmpty()){guard->task_.reset();guard->setBusy(false);guard->status_->setText(result.error);return;}
            task->result=result.value.value<TiledImage>();
            guard->finish(task);
        });
    }catch(const std::exception &e){task_.reset();setBusy(false);status_->setText(QString::fromUtf8(e.what()));}
}
void CloudAiPanel::finish(const std::shared_ptr<Task> &task){if(stopping_||task->cancelled->load()||task_!=task)return;if(task->view&&(task->view->document()->inTransaction()||task->view->textEditor())){status_->setText(QStringLiteral("已生成，等待当前画布操作结束后添加图层…"));QTimer::singleShot(100,this,[this,task]{finish(task);});return;}try{
    if(!task->view)throw std::runtime_error(QStringLiteral("原工程已关闭。生成结果已保留，可点击下方按钮作为新工程打开。").toUtf8().constData());const bool stale=!task->sourceId.isEmpty()&&task->view->document()->visualRevision()!=task->revision;
    if(task->outpaint)insertCloudAiOutpaintLayer(*task->view->document(),task->source,task->revision,task->sourceId,task->result,task->outpaintMargins,task->expandCanvas);
    else insertCloudAiLayer(*task->view->document(),task->source,task->revision,task->sourceId,task->result);
    task->view->update();task_.reset();setBusy(false);status_->setText(stale?QStringLiteral("源工程已变化：结果已添加为隐藏图层，标记为“基于先前版本”。"):QStringLiteral("已添加 AI 新图层，可撤销。"));if(changed)changed();
}catch(const std::exception &e){setBusy(false);recover_->show();discard_->show();status_->setText(QString::fromUtf8(e.what()));}}
}
