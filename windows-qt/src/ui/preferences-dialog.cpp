#include "render/compositor.h"
#include <QCryptographicHash>
#include <QDateTime>
#include "render/cancellation.h"
#include <QDir>
#include "panel-workspace.h"
#include "dialog-layout.h"
#include "main-window.h"
#include "ai-service-settings.h"
#include "cloud-ai-panel.h"
#include <QTabWidget>
#include <QVBoxLayout>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QStatusBar>
#include <QFileInfo>
#include <QSaveFile>
#include <QAction>
#include <QJsonDocument>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
void MainWindow::rememberLayerDefaults(){
    auto *view=canvas();if(!view)return;const auto document=view->document();if(document->inTransaction()||view->textEditor())return;const auto marker=qMakePair(document->revision(),document->snapshot().activeId());const auto previous=defaultsSeen_.constFind(document->id());if(previous==defaultsSeen_.cend()){defaultsSeen_.insert(document->id(),marker);return;}if(*previous==marker)return;const bool contentChanged=previous->first!=marker.first;defaultsSeen_[document->id()]=marker;if(!contentChanged)return;const auto *layer=document->snapshot().find(marker.second);if(!layer)return;auto next=layerDefaults_;if(!next.remember(layer->properties))return;const auto bytes=QJsonDocument(next.values()).toJson(QJsonDocument::Compact);if(bytes.size()>32*1024*1024){statusBar()->showMessage(QStringLiteral("默认参数过大，未记住；当前图层内容保持。"),15000);return;}layerDefaults_=std::move(next);settings_->setValue(s("layerDefaults"),bytes);
}
void MainWindow::resetLayerDefaults(){
    layerDefaults_.clear();settings_->remove(s("layerDefaults"));for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i)))defaultsSeen_[view->document()->id()]=qMakePair(view->document()->revision(),view->document()->snapshot().activeId());settings_->sync();statusBar()->showMessage(QStringLiteral("已恢复新建对象的默认参数。"),10000);
}
void MainWindow::rememberRecent(const QString &path,std::optional<Snapshot> explicitState){
    if(path.isEmpty())return;const auto absolute=QFileInfo(path).absoluteFilePath();auto paths=settings_->value(s("recentProjects")).toStringList();paths.removeAll(absolute);paths.prepend(absolute);while(paths.size()>recentLimit_)paths.removeLast();settings_->setValue(s("recentProjects"),paths);auto times=settings_->value(s("recentOpenedAt")).toMap();times[absolute]=QDateTime::currentMSecsSinceEpoch();for(auto it=times.begin();it!=times.end();)if(!paths.contains(it.key()))it=times.erase(it);else ++it;settings_->setValue(s("recentOpenedAt"),times);settings_->sync();refreshRecents();
    if(explicitState||canvas()){const auto state=explicitState?*explicitState:canvas()->document()->snapshot();if(state.size().isEmpty())return;const auto owner=s("workspace");const auto directory=QFileInfo(settings_->fileName()).absolutePath()+s("/thumbnails");QDir().mkpath(directory);const auto key=QString::fromLatin1(QCryptographicHash::hash(absolute.toUtf8(),QCryptographicHash::Sha256).toHex());const double scale=std::min(384./state.size().width(),256./state.size().height());
        try{jobs_.submit(owner,QStringLiteral("最近项目缩略图"),renderReservation(state),[state,directory,key,scale](const Scheduler::Cancellation &cancel)->QVariant{RenderCancellationScope scope([cancel]{return cancel->load();});const auto image=compositor::render(state,QRect({},state.size()),scale,true,false,true);checkRenderCancellation();QSaveFile out(directory+s("/")+key+s(".png"));if(!out.open(QIODevice::WriteOnly)||!image.save(&out,"PNG"))return false;return out.commit();},[this](const Scheduler::Result &result){if(result.cancelled||!result.error.isEmpty())return;homeRecentPaths_.clear();refreshWorkspaceWelcome();});}catch(const std::exception &){}
    }
}
void MainWindow::refreshRecents(){if(!recentMenu_)return;recentMenu_->clear();auto paths=settings_->value(s("recentProjects")).toStringList();while(paths.size()>recentLimit_)paths.removeLast();settings_->setValue(s("recentProjects"),paths);for(const auto &path:paths){if(path.isEmpty()||path.size()>32768)continue;auto *item=recentMenu_->addAction(QFileInfo(path).fileName());item->setToolTip(path);item->setData(path);connect(item,&QAction::triggered,this,[this,path]{run([&]{openPath(path);});});}if(paths.isEmpty()){auto *empty=recentMenu_->addAction(QStringLiteral("暂无最近项目"));empty->setEnabled(false);}else{recentMenu_->addSeparator();auto *clear=recentMenu_->addAction(QStringLiteral("清除最近项目记录"));connect(clear,&QAction::triggered,this,[this]{settings_->remove(s("recentProjects"));settings_->sync();refreshRecents();homeRecentPaths_.clear();refreshWorkspaceWelcome();});}}
void MainWindow::saveSettings(){
    settings_->setValue(s("canvasBackground"),workspaceBackground_.name());settings_->setValue(s("checkerSize"),checkerSize_);settings_->setValue(s("historySteps"),historySteps_);settings_->setValue(s("recentLimit"),recentLimit_);settings_->setValue(s("snapping"),snappingEnabled_);settings_->setValue(s("showTransform"),showTransform_);settings_->setValue(s("geometry"),saveGeometry());if(panelWorkspace_)panelWorkspace_->saveCurrent();settings_->setValue(s("workspaceUiVersion"),5);
    if(auto *view=canvas()){settings_->setValue(s("brush/diameter"),view->diameter);settings_->setValue(s("brush/hardness"),view->hardness);settings_->setValue(s("brush/opacity"),view->opacity);const auto colors=view->persistentToolColors();settings_->setValue(s("foreground"),colors.first.name());settings_->setValue(s("background"),colors.second.name());settings_->setValue(s("curve/tool"),view->preferredPenTool);settings_->setValue(s("curve/degree"),view->curveDegree);settings_->setValue(s("curve/style"),view->curveStyle);settings_->setValue(s("curve/snapping"),view->curveSnapping);settings_->setValue(s("curve/reference"),view->curveReference);settings_->setValue(s("curve/distance"),view->curveDistance);settings_->setValue(s("gradient/defaults"),QJsonDocument(view->gradientDefaults).toJson(QJsonDocument::Compact));settings_->setValue(s("gradient/opacity"),view->gradientOpacity);settings_->setValue(s("gradient/colorSource"),view->gradientColorSource);}
    refreshRecents();settings_->sync();if(settings_->status()!=QSettings::NoError)statusBar()->showMessage(QStringLiteral("设置无法写入磁盘，当前会话中的设置仍有效。"),15000);
}
void MainWindow::preferencesDialog(bool aiServices){
    QDialog dialog(this);dialog.setObjectName(s("preferences-dialog"));dialog.setWindowTitle(QStringLiteral("首选项"));auto *outer=new QVBoxLayout(&dialog);auto *tabs=new QTabWidget(&dialog);outer->addWidget(tabs);auto *general=new QWidget(tabs);auto *form=new QFormLayout(general);tabs->addTab(general,QStringLiteral("常规"));auto *ai=new AiServiceSettings(settings_.get(),tabs);tabs->addTab(ai,QStringLiteral("AI 服务"));if(aiServices)tabs->setCurrentWidget(ai);auto *background=new QComboBox(&dialog),*checker=new QComboBox(&dialog),*history=new QComboBox(&dialog),*recent=new QComboBox(&dialog);background->setObjectName(s("preferences-background"));checker->setObjectName(s("preferences-checker"));history->setObjectName(s("preferences-history"));recent->setObjectName(s("preferences-recent"));for(const auto &[label,color]:std::vector<std::pair<QString,QString>>{{QStringLiteral("深灰"),s("#262626")},{QStringLiteral("中灰"),s("#404040")},{QStringLiteral("浅灰"),s("#606060")}})background->addItem(label,color);for(int value:{8,16,32})checker->addItem(QString::number(value)+QStringLiteral(" 像素"),value);for(int value:{5,10,25,50})history->addItem(QString::number(value),value);for(int value:{5,10,20})recent->addItem(QString::number(value),value);background->setCurrentIndex(background->findData(workspaceBackground_.name()));checker->setCurrentIndex(checker->findData(checkerSize_));history->setCurrentIndex(history->findData(historySteps_));recent->setCurrentIndex(recent->findData(recentLimit_));form->addRow(QStringLiteral("工作区背景"),background);form->addRow(QStringLiteral("透明网格大小"),checker);form->addRow(QStringLiteral("历史记录步数"),history);form->addRow(QStringLiteral("最近项目数量"),recent);auto *snap=new QCheckBox(QStringLiteral("智能吸附"),&dialog);snap->setObjectName(s("preferences-snap"));snap->setChecked(snappingEnabled_);form->addRow(snap);auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel|QDialogButtonBox::RestoreDefaults,&dialog);buttons->button(QDialogButtonBox::RestoreDefaults)->setText(QStringLiteral("恢复常规默认值"));outer->addWidget(buttons);connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(ai->save())dialog.accept();});connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);connect(buttons->button(QDialogButtonBox::RestoreDefaults),&QPushButton::clicked,&dialog,[=]{background->setCurrentIndex(0);checker->setCurrentIndex(1);history->setCurrentIndex(2);recent->setCurrentIndex(2);snap->setChecked(true);});prepareLegacyDialog(dialog);buttons->button(QDialogButtonBox::RestoreDefaults)->setText(QStringLiteral("恢复常规默认值"));if(dialog.exec()!=QDialog::Accepted)return;
    if(cloudAiPanel_)cloudAiPanel_->reloadConfig();
    workspaceBackground_=QColor(background->currentData().toString());checkerSize_=checker->currentData().toInt();historySteps_=history->currentData().toInt();recentLimit_=recent->currentData().toInt();snappingEnabled_=snap->isChecked();findChild<QAction *>(s("snap"))->setChecked(snappingEnabled_);for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i))){view->workspaceBackground=workspaceBackground_;view->checkerSize=checkerSize_;view->snappingEnabled=snappingEnabled_;view->document()->setHistoryLimit(historySteps_);view->update();}saveSettings();refresh();
}
}
