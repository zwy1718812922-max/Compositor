#include "main-window.h"
#include "domain/layer-commands.h"
#include "interop/smart-object.h"
#include "persistence/project-store.h"
#include <QCryptographicHash>
#include <QFileDialog>
#include <QFile>
#include <QStatusBar>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static QByteArray sourceHash(const Layer &layer){return QCryptographicHash::hash(layer.attachments.value(s("smartSource")),QCryptographicHash::Sha256);}
void MainWindow::editSmartObject(){
    if(!canvas())return;canvas()->finishText(true);const auto parent=canvas()->document();const auto *layer=parent->snapshot().find(parent->snapshot().activeId());if(!layer||!layer->properties.contains(s("smartObject")))throw std::runtime_error("Choose a smart object layer");
    for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i))){const auto session=smartSessions_.value(view->document()->id());if(session.parent.lock()==parent&&session.layerId==layer->id()){tabs_->setCurrentIndex(i);return;}}
    const auto source=*layer;const auto pool=pool_;auto content=std::make_shared<Snapshot>();const auto revision=parent->revision();
    jobs_.submit(parent->id(),QStringLiteral("打开智能对象内容"),64LL*1024*1024,[source,pool,content](const Scheduler::Cancellation &cancel)->QVariant{if(cancel->load())return false;*content=openSmartObject(source,pool);return true;},[this,parent,source,content,revision](const Scheduler::Result &result){if(result.cancelled)return;if(!result.error.isEmpty()){statusBar()->showMessage(result.error,15000);return;}if(parent->revision()!=revision||closingDocuments_.contains(parent->id())){statusBar()->showMessage(QStringLiteral("父文档已更改，请重新打开对象内容。"),12000);return;}addDocument(*content,false,{},source.properties.value(s("name")).toString()+QStringLiteral(" — 内容"));smartSessions_[canvas()->document()->id()]={parent,source.id(),sourceHash(source)};statusBar()->showMessage(QStringLiteral("在此标签编辑；Ctrl+S 更新父文档中的全部关联实例，随后保存父文档。"),12000);});
}
bool MainWindow::saveSmartObject(){
    if(!canvas())return false;auto child=canvas()->document();const auto session=smartSessions_.value(child->id());auto parent=session.parent.lock();if(!parent)throw std::runtime_error("The parent document is closed; use Save As to retain this content");const auto *layer=parent->snapshot().find(session.layerId);if(!layer||sourceHash(*layer)!=session.sourceHash)throw std::runtime_error("Smart object source changed or was removed; use Save As to keep these edits");if(parent->inTransaction()||parent->isSaving())throw std::runtime_error("Finish editing or saving the parent document before updating its smart object");
    const auto revision=parent->revision();auto replacement=std::make_shared<Snapshot>(parent->snapshot());const auto token=child->beginSave();const auto pool=pool_;const auto owner=child->id();
    try{jobs_.submit(owner,QStringLiteral("更新智能对象内容"),128LL*1024*1024,[replacement,token,session,pool](const Scheduler::Cancellation &cancel)->QVariant{if(cancel->load())return false;replaceSmartObject(*replacement,session.layerId,token.snapshot,pool,[cancel]{return cancel->load();});return !cancel->load();},[this,parent,child,replacement,token,session,revision,owner](const Scheduler::Result &result){
        if(!result.cancelled&&result.error.isEmpty()&&result.value.toBool()&&parent->revision()==revision&&!parent->inTransaction()&&!parent->isSaving()&&!closingDocuments_.contains(parent->id())){parent->edit(QStringLiteral("更新智能对象内容"),[&](Snapshot &state){state=*replacement;});child->completeSave(token,{});auto updated=session;updated.sourceHash=sourceHash(*replacement->find(session.layerId));smartSessions_[owner]=updated;statusBar()->showMessage(QStringLiteral("对象内容已更新；保存父文档以写入项目文件。"),12000);}
        else{child->cancelSave(token);statusBar()->showMessage(result.error.isEmpty()?QStringLiteral("父文档状态已变化，内容尚未写回，请再次保存。"):result.error,15000);}refresh();
        if(closeAfterSave_.remove(owner)){if(!child->dirty()){for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i));view&&view->document()==child){closeDocument(i);break;}if(quitAfterSave_)QTimer::singleShot(0,this,[this]{close();});}else quitAfterSave_=false;}
    });}catch(...){child->cancelSave(token);throw;}return true;
}
void MainWindow::replaceSmartObjectFile(){
    if(!canvas())return;canvas()->finishText(true);auto parent=canvas()->document();const auto *layer=parent->snapshot().find(parent->snapshot().activeId());if(!layer||!layer->properties.contains(s("smartObject")))throw std::runtime_error("Choose a smart object layer");if(layerLocked(parent->snapshot(),*layer))throw std::runtime_error("Unlock this smart object before replacing its content");auto source=*layer;const auto revision=parent->revision();const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("替换智能对象内容"),{},QStringLiteral("图片或 PSD (*.psd *.psb *.png *.jpg *.jpeg *.tif *.tiff *.webp *.bmp)"));if(path.isEmpty())return;
    if(parent->revision()!=revision||parent->inTransaction()||closingDocuments_.contains(parent->id())){statusBar()->showMessage(QStringLiteral("文档已更改，替换未应用，请重试。"),12000);return;}
    const auto pool=pool_;auto replacement=std::make_shared<Snapshot>(parent->snapshot());
    jobs_.submit(parent->id(),QStringLiteral("替换智能对象内容"),128LL*1024*1024,[path,source,pool,replacement](const Scheduler::Cancellation &cancel)mutable->QVariant{if(cancel->load())return false;QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>512LL*1024*1024)throw std::runtime_error("Cannot read replacement source");source.attachments[s("smartSource")]=file.readAll();auto content=openSmartObject(source,pool);replaceSmartObject(*replacement,source.id(),content,pool,[cancel]{return cancel->load();});return !cancel->load();},[this,parent,replacement,revision](const Scheduler::Result &result){if(result.cancelled)return;if(!result.error.isEmpty()){statusBar()->showMessage(result.error,15000);return;}if(parent->revision()!=revision||parent->inTransaction()||closingDocuments_.contains(parent->id())){statusBar()->showMessage(QStringLiteral("文档已更改，替换未应用，请重试。"),12000);return;}parent->edit(QStringLiteral("替换智能对象内容"),[&](Snapshot &state){state=*replacement;});refresh();});
}
}
