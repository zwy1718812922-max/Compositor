#include "editor-number.h"
#include "dialog-layout.h"
#include "quick-adjust-dialog.h"
#include "filter-dialog.h"
#include "domain/quick-adjust.h"
#include "domain/layer-commands.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QJsonArray>
#include <QMap>
#include <QPointer>
#include <QPushButton>
#include <QScopeGuard>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>
#include <utility>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
struct AdjustmentPreview {
    std::shared_ptr<Document> document;
    Snapshot original;
    Selection selection;
    QPointer<Scheduler> scheduler;
    QPointer<QDialog> dialog;
    QPointer<QLabel> status;
    QPointer<QPushButton> apply;
    QJsonObject settings=quickAdjustmentDefaults(),defaults=quickAdjustmentDefaults();
    QString kind;
    std::function<bool()> contextValid;
    struct Control {QPointer<QDoubleSpinBox> spin;QPointer<QSlider> slider;double factor;};
    QMap<QString,Control> controls;
    std::function<void()> notify;
    quint64 transaction=0,revision=0,visual=0,generation=0,job=0;
    bool ready=false,closed=false;
    bool owns()const{return document->inTransaction()&&document->transactionSerial()==transaction;}
    bool valid()const{return (!contextValid||contextValid())&&owns()&&document->revision()==revision&&document->visualRevision()==visual&&document->snapshot().activeId()==original.activeId();}
    void pending(bool value){if(dialog)dialog->setProperty("previewPending",value);if(apply)apply->setEnabled(!value&&ready);}
    void fail(const QString &message){ready=false;pending(false);if(status)status->setText(message);}
};
static void requestPreview(const std::shared_ptr<AdjustmentPreview> &state){
    if(state->closed||!state->dialog)return;const auto generation=++state->generation;state->ready=false;const auto previous=std::exchange(state->job,0);if(previous&&state->scheduler)state->scheduler->cancel(previous);state->pending(true);
    if(!state->valid()){state->fail(QStringLiteral("文档已经变化，请取消后重新打开调整。"));return;}
    try{
        if(state->kind.isEmpty()&&state->settings==state->defaults){state->document->preview([&](Snapshot &snapshot){snapshot=state->original;});state->visual=state->document->visualRevision();state->ready=true;state->pending(false);state->status->clear();state->notify();return;}
        const auto *layer=state->original.find(state->original.activeId());const auto reservation=quickAdjustmentReservation(*layer,state->selection,state->kind.isEmpty()?state->settings:quickAdjustmentDefaults());if(reservation>512LL*1024*1024)throw std::runtime_error("当前选区和变换超出调整工作区，请减小范围后重试。");if(!state->scheduler)throw std::runtime_error("调整任务已经结束。");state->status->setText(QStringLiteral("正在预览…"));const auto before=state->original;const auto selection=state->selection;const auto settings=state->settings;const auto kind=state->kind;auto output=std::make_shared<Snapshot>();
        state->job=state->scheduler->submit(state->document->id(),QStringLiteral("图像调整"),reservation,[before,selection,settings,kind,output](const Scheduler::Cancellation &cancel)->QVariant{*output=kind.isEmpty()?quickAdjustedSnapshot(before,selection,settings,[cancel]{return cancel->load();}):parameterAdjustedSnapshot(before,selection,kind,settings,[cancel]{return cancel->load();});return true;},[state,output,generation](const Scheduler::Result &result){
            if(state->closed||!state->dialog||state->generation!=generation)return;state->job=0;if(!state->valid()){state->fail(QStringLiteral("文档已经变化，请取消后重新打开调整。"));return;}if(result.cancelled){state->fail(QStringLiteral("预览已停止，可修改参数后重试。"));return;}if(!result.error.isEmpty()){state->fail(QStringLiteral("预览失败：")+result.error);return;}
            state->document->preview([&](Snapshot &snapshot){snapshot=*output;});state->visual=state->document->visualRevision();state->ready=true;state->pending(false);state->status->clear();state->notify();
        });
    }catch(const std::exception &error){state->fail(QStringLiteral("预览失败：")+QString::fromUtf8(error.what()));}
}
static bool finishPreview(const std::shared_ptr<AdjustmentPreview> &state,bool accept){
    const bool apply=accept&&state->ready&&state->valid();state->closed=true;++state->generation;const auto job=std::exchange(state->job,0);if(job&&state->scheduler)state->scheduler->cancel(job);bool committed=false;if(state->owns()){if(apply)committed=state->document->commit();else state->document->cancel();}state->notify();return committed;
}
static bool editAdjustmentPreview(QWidget *parent,std::shared_ptr<Document> document,Selection selection,Scheduler &scheduler,const std::function<void()> &notify,const QString &kind,const QJsonObject &definition,const std::function<bool()> &contextValid){
    const auto *layer=document->snapshot().find(document->snapshot().activeId());if(layer&&layer->properties.contains(s("smartObject")))throw std::runtime_error("请先编辑智能对象内容、添加调整层或栅格化智能对象。");if(!layer||layer->type()!=s("raster")||layer->pixels.isNull()||layerLocked(document->snapshot(),*layer)||!layerVisible(document->snapshot(),*layer))throw std::runtime_error("请先选择可见且未锁定的像素图层。");
    auto state=std::make_shared<AdjustmentPreview>();state->document=std::move(document);state->original=state->document->snapshot();state->selection=std::move(selection);state->scheduler=&scheduler;state->kind=kind;state->contextValid=contextValid;if(!kind.isEmpty()){state->defaults=definition.value(s("defaults")).toObject();state->defaults=editableAdjustmentValues(kind,state->defaults);state->settings=state->defaults;}const QPointer<QWidget> owner=parent;state->notify=[owner,hasParent=parent!=nullptr,notify]{if((!hasParent||owner)&&notify)notify();};
    QPointer<QDialog> dialog=new QDialog(parent);const auto deleteDialog=qScopeGuard([&]{delete dialog.data();});dialog->setObjectName(kind.isEmpty()?s("quick-adjust-dialog"):s("adjustment-dialog"));dialog->setWindowTitle(kind.isEmpty()?QStringLiteral("图像调整"):definition.value(s("name")).toString());dialog->resize(580,390);state->dialog=dialog;auto *layout=new QVBoxLayout(dialog);auto *description=new QLabel(QStringLiteral("实时预览当前像素图层；有选区时仅修改选区内的像素。"),dialog);description->setWordWrap(true);layout->addWidget(description);auto *form=new QFormLayout;layout->addLayout(form);
    struct Field {const char *key;QString label;double low,high,step,factor;};const std::vector<Field> fields{{"brightness",QStringLiteral("亮度"),0,200,1,1},{"contrast",QStringLiteral("对比度"),0,200,1,1},{"saturation",QStringLiteral("饱和度"),0,200,1,1},{"hue",QStringLiteral("色相"),-180,180,1,1},{"grayscale",QStringLiteral("灰度"),0,100,1,1},{"invert",QStringLiteral("反相"),0,100,1,1},{"blur",QStringLiteral("模糊"),0,30,.5,2}};
    if(!kind.isEmpty())adjustmentFields(form,definition,state->settings,[state](const QJsonObject &settings){state->settings=settings;requestPreview(state);},kind);
    else for(const auto &field:fields){const auto key=s(field.key);auto *row=new QWidget(dialog);auto *line=new QHBoxLayout(row);line->setContentsMargins(0,0,0,0);auto *slider=new QSlider(Qt::Horizontal,row);slider->setObjectName(s("adjust-")+key+s("-slider"));slider->setRange(qRound(field.low*field.factor),qRound(field.high*field.factor));slider->setValue(qRound(state->settings.value(key).toDouble()*field.factor));auto *spin=new EditorNumber(row);spin->setObjectName(s("adjust-")+key);spin->setRange(field.low,field.high);spin->setDecimals(field.factor==2?1:0);spin->setSingleStep(field.step);spin->setSuffix(key==s("hue")?QStringLiteral("°"):key==s("blur")?s(" px"):s("%"));spin->setValue(state->settings.value(key).toDouble());line->addWidget(slider,1);line->addWidget(spin);form->addRow(field.label,row);state->controls[key]={spin,slider,field.factor};
        QObject::connect(spin,&QDoubleSpinBox::valueChanged,dialog,[state,key,slider,factor=field.factor](double value){QSignalBlocker block(slider);slider->setValue(qRound(value*factor));state->settings[key]=value;requestPreview(state);});QObject::connect(slider,&QSlider::valueChanged,dialog,[state,key,spin,factor=field.factor](int value){QSignalBlocker block(spin);spin->setValue(value/factor);state->settings[key]=value/factor;requestPreview(state);});
    }
    auto *status=new QLabel(dialog);status->setObjectName(s("quick-adjust-status"));status->setWordWrap(true);layout->addWidget(status);state->status=status;auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,dialog);buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用"));buttons->button(QDialogButtonBox::Ok)->setObjectName(s("quick-adjust-apply"));state->apply=buttons->button(QDialogButtonBox::Ok);auto *reset=buttons->addButton(QStringLiteral("重置"),QDialogButtonBox::ResetRole);reset->setObjectName(s("quick-adjust-reset"));QObject::connect(reset,&QPushButton::clicked,dialog,[state,form,definition]{state->settings=state->defaults;if(!state->kind.isEmpty()){while(form->rowCount())form->removeRow(0);adjustmentFields(form,definition,state->settings,[state](const QJsonObject &settings){state->settings=settings;requestPreview(state);},state->kind);}for(auto it=state->controls.begin();it!=state->controls.end();++it){QSignalBlocker spin(it->spin),slider(it->slider);const auto value=state->settings.value(it.key()).toDouble();it->spin->setValue(value);it->slider->setValue(qRound(value*it->factor));}requestPreview(state);});QObject::connect(buttons,&QDialogButtonBox::accepted,dialog,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);layout->addWidget(buttons);
    state->document->begin(QStringLiteral("图像调整"));state->transaction=state->document->transactionSerial();state->revision=state->document->revision();state->visual=state->document->visualRevision();const auto rollback=qScopeGuard([state]{if(!state->closed||state->owns())finishPreview(state,false);});QObject::connect(dialog,&QObject::destroyed,[state]{state->closed=true;++state->generation;if(state->job&&state->scheduler)state->scheduler->cancel(state->job);if(state->owns())state->document->cancel();});requestPreview(state);const bool accepted=(prepareLegacyDialog(*dialog),dialog->exec())==QDialog::Accepted;return finishPreview(state,accepted);
}
bool editQuickAdjustment(QWidget *parent,std::shared_ptr<Document> document,Selection selection,Scheduler &scheduler,const std::function<void()> &notify){return editAdjustmentPreview(parent,std::move(document),std::move(selection),scheduler,notify,{},{},{});}
bool editRasterAdjustment(QWidget *parent,std::shared_ptr<Document> document,Selection selection,Scheduler &scheduler,const QString &kind,const QJsonObject &definition,const std::function<void()> &notify,const std::function<bool()> &contextValid){if(kind.isEmpty()||definition.isEmpty())throw std::runtime_error("Unknown adjustment");return editAdjustmentPreview(parent,std::move(document),std::move(selection),scheduler,notify,kind,definition,contextValid);}

}
