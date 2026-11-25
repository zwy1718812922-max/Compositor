#include "canvas-view.h"
#include "color-picker.h"
#include "main-window.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolBar>
#include <QFrame>
#include <QHBoxLayout>
#include <QTimer>
#include <optional>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
struct CanvasView::ColorSampling {
    struct Request {QPointF point;bool apply=false,finish=false;quint64 serial=0;};
    quint64 serial=0,job=0;bool dragging=false,background=false,applied=false;
    QColor foreground,backgroundColor;std::optional<Request> queued;
    std::function<void(QColor)> completion;
};
bool CanvasView::colorSampleDragging()const{return colorSampling_&&colorSampling_->dragging;}
bool CanvasView::colorPicking()const{return colorSampling_&&bool(colorSampling_->completion);}
void CanvasView::cancelColorSample(bool restore){
    if(!colorSampling_)return;auto state=colorSampling_;++state->serial;state->queued.reset();if(state->job&&scheduler)scheduler->cancel(state->job);
    const bool applied=state->applied;state->dragging=false;state->applied=false;auto completion=std::move(state->completion);
    if(restore&&applied)setToolColors(state->foreground,state->backgroundColor,false);
    if(restore){unsetCursor();completeToolShortcut();}if(completion)completion({});
}
void CanvasView::beginColorPick(std::function<void(QColor)> completion){
    cancelColorSample();if(!colorSampling_)colorSampling_=std::make_shared<ColorSampling>();colorSampling_->completion=std::move(completion);setCursor(Qt::CrossCursor);setFocus();
}
void CanvasView::startColorSample(QPointF point,bool background){
    if(!colorSampling_)colorSampling_=std::make_shared<ColorSampling>();auto &state=*colorSampling_;
    if(state.dragging)cancelColorSample();state.foreground=color;state.backgroundColor=backgroundColor;state.dragging=true;state.background=background;state.applied=false;requestColorSample(point,true);
}
void CanvasView::requestColorSample(QPointF point,bool apply,bool finish){
    if(!colorSampling_)colorSampling_=std::make_shared<ColorSampling>();auto &state=*colorSampling_;state.queued=ColorSampling::Request{point,apply,finish,++state.serial};
    if(state.job&&scheduler)scheduler->cancel(state.job);pumpColorSample();
}
void CanvasView::pumpColorSample(){
    const auto state=colorSampling_;if(!state||state->job||!state->queued)return;const auto request=*state->queued;state->queued.reset();
    const auto document=document_;const auto snapshot=document->snapshot();const auto visual=document->visualRevision();const auto active=snapshot.activeId();const bool mask=maskTarget;const auto scope=sampleScope;const int size=sampleSize;const QPointer<CanvasView> owner=this;auto sampled=std::make_shared<ColorSample>();
    const auto complete=[owner,state,request,document,visual,active,mask,sampled](const Scheduler::Result &result){
        state->job=0;if(!owner)return;
        const bool valid=request.serial==state->serial&&document==owner->document_&&visual==document->visualRevision()&&active==document->snapshot().activeId()&&mask==owner->maskTarget;
        if(valid&&!result.cancelled&&result.error.isEmpty()){
            owner->lastColorSample=*sampled;
            if(request.apply&&sampled->color.isValid()&&!state->completion){QColor color(sampled->color.name());if(mask){const int gray=qRound(color.red()*.2126+color.green()*.7152+color.blue()*.0722);color=QColor(gray,gray,gray);}state->applied=true;owner->setToolColors(state->background?owner->color:color,state->background?color:owner->backgroundColor,false);}
            if(owner->sampleChanged)owner->sampleChanged();
        }else if(valid&&!result.error.isEmpty()&&owner->error)owner->error(result.error);
        if(request.finish&&request.serial==state->serial){
            if(!valid||result.cancelled||!result.error.isEmpty()){owner->cancelColorSample();return;}
            if(!sampled->color.isValid()&&state->applied&&!state->completion)owner->setToolColors(state->foreground,state->backgroundColor,false);state->dragging=false;state->applied=false;auto completion=std::move(state->completion);owner->unsetCursor();
            if(completion)completion(sampled->color.isValid()?QColor(sampled->color.name()):QColor());
            else if(sampled->color.isValid())owner->setToolColors(owner->color,owner->backgroundColor);
            owner->completeToolShortcut();
        }
        if(owner)QTimer::singleShot(0,owner,[owner]{if(owner)owner->pumpColorSample();});
    };
    if(!scheduler){Scheduler::Result result;try{*sampled=sampleDocumentColor(snapshot,request.point,size,scope,mask);}catch(const std::exception &e){result.error=QString::fromUtf8(e.what());}complete(result);return;}
    try{state->job=scheduler->submit(document->id(),QStringLiteral("画布取色"),512LL*1024*1024,[snapshot,request,size,scope,mask,sampled](const Scheduler::Cancellation &cancel){*sampled=sampleDocumentColor(snapshot,request.point,size,scope,mask,[cancel]{return cancel->load();});return QVariant();},complete);}
    catch(const std::exception &e){Scheduler::Result result;result.error=QString::fromUtf8(e.what());complete(result);}
}
void MainWindow::setupColorSampling(){
    auto *bar=addToolBar(QStringLiteral("吸管选项"));bar->setObjectName(s("eyedropper-options"));
    auto *size=new QComboBox(bar);size->setObjectName(s("eyedropper-size"));for(const int value:{1,3,5,11,31,51})size->addItem(value==1?QStringLiteral("单个像素"):QStringLiteral("%1 × %1 平均").arg(value),value);bar->addWidget(size);
    auto *scope=new QComboBox(bar);scope->setObjectName(s("eyedropper-scope"));scope->addItem(QStringLiteral("合并可见图层"),s("visible"));scope->addItem(QStringLiteral("当前图层"),s("current"));scope->addItem(QStringLiteral("当前及下方图层"),s("below"));bar->addWidget(scope);
    auto *feedback=new QCheckBox(QStringLiteral("取样反馈"),bar);feedback->setObjectName(s("eyedropper-feedback"));bar->addWidget(feedback);
    auto *feedbackPanel=new QFrame(bar,Qt::ToolTip);feedbackPanel->setObjectName(s("eyedropper-feedback-panel"));feedbackPanel->setAttribute(Qt::WA_ShowWithoutActivating);feedbackPanel->setFocusPolicy(Qt::NoFocus);auto *feedbackLayout=new QHBoxLayout(feedbackPanel);feedbackLayout->setContentsMargins(6,6,6,6);feedbackPanel->hide();
    auto *magnifier=new QLabel(feedbackPanel);magnifier->setObjectName(s("eyedropper-magnifier"));magnifier->setFixedSize(99,99);feedbackLayout->addWidget(magnifier);
    auto *info=new QLabel(feedbackPanel);info->setObjectName(s("eyedropper-info"));info->setMinimumWidth(150);feedbackLayout->addWidget(info);
    auto *screen=new QPushButton(QStringLiteral("从屏幕取色"),bar);screen->setObjectName(s("eyedropper-screen"));bar->addWidget(screen);connect(screen,&QPushButton::clicked,this,[this]{const QPointer<CanvasView> view=canvas();if(!view)return;const bool background=QApplication::keyboardModifiers().testFlag(Qt::AltModifier);const auto color=chooseNativeColor(background?view->backgroundColor:view->color,this,QStringLiteral("屏幕取色"),background?s("background"):s("foreground"),{},true);if(view&&color.isValid()){QColor chosen=color;if(view->maskTarget){const int gray=qRound(color.red()*.2126+color.green()*.7152+color.blue()*.0722);chosen=QColor(gray,gray,gray);}view->setToolColors(background?view->color:chosen,background?chosen:view->backgroundColor);}});
    auto *copy=new QPushButton(QStringLiteral("复制 HEX"),bar);copy->setObjectName(s("eyedropper-copy"));bar->addWidget(copy);
    connect(copy,&QPushButton::clicked,this,[this]{if(canvas()&&canvas()->lastColorSample.color.isValid())QApplication::clipboard()->setText(canvas()->lastColorSample.color.name());});
    auto *clearSamplers=new QPushButton(QStringLiteral("清除取样点"),bar);clearSamplers->setObjectName(s("eyedropper-clear-samplers"));clearSamplers->setToolTip(QStringLiteral("Shift+点击画布可固定最多 4 个颜色取样点，Alt+Shift+点击可删除单个点"));bar->addWidget(clearSamplers);
    connect(clearSamplers,&QPushButton::clicked,this,[this]{if(canvas())canvas()->clearColorSamplers();});
    connect(size,&QComboBox::currentIndexChanged,this,[this,size]{if(canvas()){canvas()->cancelColorSample();canvas()->sampleSize=size->currentData().toInt();settings_->setValue(s("eyedropper/size"),canvas()->sampleSize);}});
    connect(scope,&QComboBox::currentIndexChanged,this,[this,scope]{if(canvas()){canvas()->cancelColorSample();canvas()->sampleScope=scope->currentData().toString();settings_->setValue(s("eyedropper/scope"),canvas()->sampleScope);}});
    connect(feedback,&QCheckBox::toggled,this,[this](bool value){if(canvas()){canvas()->sampleFeedback=value;settings_->setValue(s("eyedropper/feedback"),value);refreshColorSampling();}});bar->hide();
}
void MainWindow::refreshColorSampling(){
    auto *bar=findChild<QToolBar *>(s("eyedropper-options"));if(!bar)return;auto *view=canvas();bar->setVisible(view&&view->tool==s("eyedropper"));if(!view)return;
    auto *size=bar->findChild<QComboBox *>(s("eyedropper-size")),*scope=bar->findChild<QComboBox *>(s("eyedropper-scope"));auto *feedback=bar->findChild<QCheckBox *>();const QSignalBlocker a(size),b(scope),c(feedback);size->setCurrentIndex(size->findData(view->sampleSize));scope->setCurrentIndex(scope->findData(view->sampleScope));feedback->setChecked(view->sampleFeedback);
    const auto &sample=view->lastColorSample;auto *info=bar->findChild<QLabel *>(s("eyedropper-info"));info->setText(sample.color.isValid()?QStringLiteral("%1  RGB %2, %3, %4\nα %5  X %6  Y %7\n取样 %8 × %9").arg(sample.color.name()).arg(sample.color.red()).arg(sample.color.green()).arg(sample.color.blue()).arg(sample.color.alpha()).arg(sample.point.x()).arg(sample.point.y()).arg(sample.rectangle.width()).arg(sample.rectangle.height()):sample.reason);
    auto *magnifier=bar->findChild<QLabel *>(s("eyedropper-magnifier"));magnifier->setVisible(view->sampleFeedback);info->setVisible(view->sampleFeedback);bar->findChild<QPushButton *>(s("eyedropper-copy"))->setEnabled(sample.color.isValid());if(auto *clr=bar->findChild<QPushButton *>(s("eyedropper-clear-samplers")))clr->setEnabled(!view->colorSamplers.isEmpty());
    if(view->sampleFeedback&&!sample.pixels.isNull()){
        QImage image(99,99,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);QPainter p(&image);for(int y=0;y<99;y+=9)for(int x=0;x<99;x+=9)p.fillRect(QRect(x,y,9,9),((x+y)/9)%2?QColor(200,200,200):Qt::white);
        const QPoint center=sample.point-sample.region.topLeft();p.drawImage(QRect(0,0,99,99),sample.pixels,QRect(center-QPoint(5,5),QSize(11,11)));p.setPen(Qt::black);p.drawRect(QRect(44,44,10,10));p.setPen(Qt::white);p.drawRect(QRect(45,45,8,8));p.end();magnifier->setPixmap(QPixmap::fromImage(image));
    }else magnifier->clear();
    if(auto *panel=bar->findChild<QFrame *>(s("eyedropper-feedback-panel"))){const bool visible=view->sampleFeedback&&view->tool==s("eyedropper")&&!sample.pixels.isNull()&&view->isVisible()&&isActiveWindow();if(visible){panel->adjustSize();const auto local=(QPointF(sample.point)-view->documentPoint({}))*view->zoom();panel->move(view->mapToGlobal(local.toPoint()+QPoint(20,20)));panel->show();}else panel->hide();}
}
}
