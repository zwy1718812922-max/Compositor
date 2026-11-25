#include "adjustment-panel.h"
#include "cloud-ai-panel.h"
#include "histogram-panel.h"
#include "navigator-panel.h"
#include <QMessageBox>
#include <QFileDialog>
#include <QSaveFile>
#include <QFile>
#include "panel-workspace.h"
#include "main-window.h"
#include "editor-icons.h"
#include "editor-theme.h"
#include <AutoHideDockContainer.h>
#include <AutoHideSideBar.h>
#include <AutoHideTab.h>
#include <DockAreaTitleBar.h>
#include <DockAreaWidget.h>
#include <DockWidget.h>
#include <DockWidgetTab.h>
#include <DockSplitter.h>
#include <FloatingDockContainer.h>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDockWidget>
#include <QGridLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QKeyEvent>
#include <QToolBar>
#include <QAbstractSpinBox>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QScreen>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QToolButton>
#include <QTranslator>
#include <algorithm>
#include <utility>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
static QIcon chromeIcon(const QString &key){
    static QHash<QString,QIcon> cache;if(cache.contains(key))return cache.value(key);
    if(key==s("chevron-down"))return editorIcon(key);
    QIcon icon;for(int scale:{1,2,3}){QPixmap pixmap(16*scale,16*scale);pixmap.fill(Qt::transparent);QPainter painter(&pixmap);painter.scale(scale,scale);painter.setRenderHint(QPainter::Antialiasing);painter.setPen(QPen(QColor(s("#d5d5d5")),1));
        if(key==s("close")){painter.drawLine(QPointF(5,5),QPointF(11,11));painter.drawLine(QPointF(11,5),QPointF(5,11));}
        else if(key==s("float")){painter.drawRect(QRectF(4.5,6.5,6,5));painter.drawLine(QPointF(7,4.5),QPointF(12,4.5));painter.drawLine(QPointF(12,4.5),QPointF(12,9));}
        else {painter.drawLine(QPointF(5,4),QPointF(9,8));painter.drawLine(QPointF(9,8),QPointF(5,12));painter.drawLine(QPointF(9,4),QPointF(13,8));painter.drawLine(QPointF(13,8),QPointF(9,12));}
        painter.end();icon.addPixmap(pixmap);
    }cache.insert(key,icon);return icon;
}
static QString dockingStyle(){return QStringLiteral(R"(
ads--CDockContainerWidget,ads--CDockAreaWidget,ads--CDockWidget{background:#535353;border:0;border-radius:5px;}
ads--CDockAreaTitleBar{background:#454545;border-bottom:1px solid #383838;border-top-left-radius:5px;border-top-right-radius:5px;}
ads--CDockWidgetTab{background:#454545;border:0;border-right:1px solid #393939;border-top-left-radius:4px;border-top-right-radius:4px;padding:3px 4px;}
ads--CDockWidgetTab[activeTab="true"]{background:#5b5b5b;}
ads--CDockWidgetTab QLabel{color:#dedede;background:transparent;font-size:12px;}
ads--CTitleBarButton{padding:0;border:0;background:transparent;min-width:18px;max-width:18px;min-height:20px;max-height:20px;}
ads--CTitleBarButton:hover{background:#676767;}
ads--CDockSplitter::handle{background:#3c3c3c;}
ads--CAutoHideSideBar{background:#454545;border:0;}
ads--CAutoHideSideBar QWidget{background:#454545;}
ads--CAutoHideTab{background:#454545;border:1px solid transparent;border-radius:4px;padding:3px;color:#dedede;text-align:left;}
ads--CAutoHideTab:hover{background:#606060;}
ads--CAutoHideTab[activeTab="true"]{background:#363636;border-color:#828282;}
ads--CAutoHideDockContainer{background:#535353;border:1px solid #333333;border-radius:6px;}
QWidget#rail-resize-grip{background:transparent;}
QToolButton#rail-expand{background:#454545;border:0;border-bottom:1px solid #393939;border-radius:3px;padding:0;}
QToolButton#rail-expand:hover{background:#626262;}
)" );}

PanelWorkspace::PanelWorkspace(QMainWindow *window,QSettings *settings):CDockManager(window),settings_(settings){
    setObjectName(s("panel-workspace"));
    if(layout())layout()->setContentsMargins(0,0,8,6);
    compactInitialColumn_=settings_->value(s("panels/compactWidthsVersion")).toInt()<1;
    setStyleSheet(editorWorkspaceStyle()+dockingStyle());
    saveTimer_.setSingleShot(true);saveTimer_.setInterval(600);
    decorateTimer_.setSingleShot(true);decorateTimer_.setInterval(0);
    connect(&saveTimer_,&QTimer::timeout,this,&PanelWorkspace::saveCurrent);
    connect(&decorateTimer_,&QTimer::timeout,this,&PanelWorkspace::decorate);
    connect(this,&CDockManager::dockAreaCreated,this,[this](ads::CDockAreaWidget *area){decorateArea(area);scheduleSave();});
    connect(this,&CDockManager::floatingWidgetCreated,this,[this](ads::CFloatingDockContainer *floating){if(!floating||!parentWidget())return;for(auto *action:parentWidget()->actions())if(action&&!action->shortcuts().isEmpty()&&!floating->actions().contains(action))floating->addAction(action);});
    connect(this,&CDockManager::stateRestored,this,[this]{decorateTimer_.start();});
    qApp->installEventFilter(this);
}
ads::CDockWidget *PanelWorkspace::addPanel(const QString &id,const QString &title,const QIcon &icon,QWidget *content){
    auto *dock=new ads::CDockWidget(this,title,this);dock->setObjectName(id);dock->setIcon(icon);
    dock->setMinimumSize(160,70);dock->setMinimumSizeHintMode(ads::CDockWidget::MinimumSizeHintFromDockWidgetMinimumSize);
    dock->setWidget(content,id==s("canvas-dock")?ads::CDockWidget::ForceNoScrollArea:ads::CDockWidget::AutoScrollArea);
    dock->setFeature(ads::CDockWidget::DockWidgetDeleteOnClose,false);
    if(id==s("canvas-dock")){dock->setFeature(ads::CDockWidget::DockWidgetClosable,false);dock->setFeature(ads::CDockWidget::DockWidgetPinnable,false);dock->setMinimumSize(240,180);}
    addDockWidget(ads::RightDockWidgetArea,dock);
    connect(dock,&ads::CDockWidget::viewToggled,this,[this]{scheduleSave();});
    connect(dock->toggleViewAction(),&QAction::triggered,this,[this,dock](bool open){if(open&&!restoring_&&!homeMode_){const auto size=panelSizes_.value(dock->objectName());QTimer::singleShot(0,dock,[this,dock,size]{restorePanelSize(dock,size);});}});
    return dock;
}
void PanelWorkspace::collapseOtherAutoHide(ads::CAutoHideDockContainer *automatic){
    if(!automatic||!automatic->dockContainer())return;
    for(auto *other:automatic->dockContainer()->autoHideWidgets())if(other!=automatic&&other->sideBarLocation()==automatic->sideBarLocation()&&!other->isHidden())other->collapseView(true);
}
void PanelWorkspace::showPanel(const QString &id){
    if(!hiddenLayout_.isEmpty())togglePanels();
    if(auto *dock=findDockWidget(id)){const bool closed=dock->isClosed();const auto size=panelSizes_.value(id);dock->toggleView(true);if(closed)QTimer::singleShot(0,dock,[this,dock,size]{restorePanelSize(dock,size);});dock->setAsCurrentTab();if(auto *automatic=dock->autoHideDockContainer()){collapseOtherAutoHide(automatic);automatic->collapseView(false);}if(dock->isFloating()){dock->window()->show();dock->window()->raise();}scheduleSave();}
}
void PanelWorkspace::resetLayout(){
    if(!hiddenLayout_.isEmpty())togglePanels();
    compactInitialColumn_=true;
    const bool wasRestoring=restoring_;restoring_=true;setUpdatesEnabled(false);
    if(railSplitter_)railSplitter_->setHandleWidth(4);railSplitter_.clear();
    if(auto *grid=qobject_cast<QGridLayout *>(layout()))if(auto *bar=autoHideSideBar(ads::SideBarRight))grid->addWidget(bar,1,2);
    const auto map=dockWidgetsMap();
    for(auto *dock:map){dock->setProperty("expandedRail",QVariant());if(dock->isAutoHide())dock->setAutoHide(false);removeDockWidget(dock);}
    auto *canvasArea=addDockWidget(ads::CenterDockWidgetArea,map.value(s("canvas-dock")));
    auto *top=addDockWidget(ads::RightDockWidgetArea,map.value(s("swatches-dock")),canvasArea);
    for(const auto &name:{s("properties-dock"),s("mask-dock")})addDockWidgetTabToArea(map.value(name),top);
    auto *brush=addDockWidget(ads::BottomDockWidgetArea,map.value(s("brush-dock")),top);
    auto *layers=addDockWidget(ads::BottomDockWidgetArea,map.value(s("layers-dock")),brush);
    for(const auto &name:{s("history-dock"),s("information-dock"),s("histogram-dock"),s("navigator-dock"),s("character-dock"),s("paragraph-dock"),s("adjustments-dock"),s("cloud-ai-dock")}){
        if(auto *dock=map.value(name)){addAutoHideDockWidget(ads::SideBarRight,dock);dock->toggleView(true);if(auto *automatic=dock->autoHideDockContainer()){automatic->setSize(320);automatic->collapseView(true);}}
    }
    for(const auto &name:{s("canvas-dock"),s("swatches-dock"),s("properties-dock"),s("mask-dock"),s("brush-dock"),s("layers-dock")})map.value(name)->toggleView(true);
    map.value(s("properties-dock"))->setAsCurrentTab();
    setSplitterSizes(layers,{330,210,280});setSplitterSizes(canvasArea,{1000,340});
    collapsedGroups_=QJsonArray{QJsonObject{{s("ids"),QJsonArray{s("history-dock"),s("information-dock")}},{s("active"),s("history-dock")}},QJsonObject{{s("ids"),QJsonArray{s("character-dock"),s("paragraph-dock")}},{s("active"),s("character-dock")}}};railWidths_.clear();currentWorkspace_.clear();
    setUpdatesEnabled(true);restoring_=wasRestoring;decorateTimer_.start();scheduleSave();
}
QByteArray PanelWorkspace::layoutState()const{
    if(homeMode_&&!homeLayout_.isEmpty())return homeLayout_;
    if(!hiddenLayout_.isEmpty()){auto state=QJsonDocument::fromJson(hiddenLayout_).object();state[s("panelsHidden")]=true;state[s("toolsHidden")]=!hiddenTools_.isEmpty();return QJsonDocument(state).toJson(QJsonDocument::Compact);}
    QJsonObject widths,sizes,rails;QJsonArray expanded;
    for(auto *dock:dockWidgetsMap())if(dock->property("expandedRail").isValid())rails[dock->objectName()]=dock->property("expandedRail").toInt();
    for(auto it=railWidths_.begin();it!=railWidths_.end();++it)widths[QString::number(it.key())]=it.value();
    for(auto it=panelSizes_.begin();it!=panelSizes_.end();++it)sizes[it.key()]=QJsonArray{it.value().width(),it.value().height()};
    for(auto *dock:dockWidgetsMap())if(auto *automatic=dock->autoHideDockContainer();automatic&&!dock->isClosed()&&!automatic->isHidden())expanded.append(dock->objectName());
    return QJsonDocument(QJsonObject{{s("version"),1},{s("docks"),QString::fromLatin1(saveState(1).toBase64())},{s("groups"),collapsedGroups_},{s("railWidths"),widths},{s("panelSizes"),sizes},{s("expandedRails"),rails},{s("expandedPanels"),expanded},{s("workspace"),currentWorkspace_}}).toJson(QJsonDocument::Compact);
}
void PanelWorkspace::restoreExpandedPanels(){
    if(homeMode_||!isVisible())return;
    const auto expanded=std::exchange(expandedPanels_,{});
    for(const auto &id:expanded)if(auto *dock=findDockWidget(id.toString());dock&&!dock->isClosed())if(auto *automatic=dock->autoHideDockContainer()){collapseOtherAutoHide(automatic);automatic->collapseView(false);}
}
void PanelWorkspace::restorePanelSize(ads::CDockWidget *dock,QSize size){
    if(!size.isValid()||dock->isClosed()||dock->isAutoHide()||dock->isInFloatingContainer())return;
    auto *area=dock->dockAreaWidget();if(!area)return;
    const bool previous=restoring_;restoring_=true;
    QWidget *child=area;QSet<int> adjusted;
    for(auto *parent=child->parentWidget();parent&&parent!=this;child=parent,parent=parent->parentWidget())if(auto *splitter=qobject_cast<QSplitter *>(parent);splitter&&!adjusted.contains(int(splitter->orientation()))){
        const int index=splitter->indexOf(child);if(index<0)continue;auto values=splitter->sizes();const int target=splitter->orientation()==Qt::Horizontal?size.width():size.height();
        int other=-1;for(int i=0;i<values.size();++i)if(i!=index&&splitter->widget(i)->isVisible()&&(other<0||values[i]>values[other]))other=i;
        if(other>=0){values[other]=std::max(70,values[other]+values[index]-target);values[index]=target;splitter->setSizes(values);adjusted.insert(int(splitter->orientation()));}
    }
    restoring_=previous;positionRail();
}
bool PanelWorkspace::restoreLayout(const QByteArray &bytes){
    if(bytes.isEmpty()||bytes.size()>2*1024*1024)return false;
    const auto state=QJsonDocument::fromJson(bytes).object();if(state.value(s("version")).toInt()!=1)return false;
    const auto payload=QByteArray::fromBase64(state.value(s("docks")).toString().toLatin1());if(payload.isEmpty()||payload.size()>1024*1024)return false;
    if(railSplitter_)railSplitter_->setHandleWidth(4);railSplitter_.clear();
    const auto previous=saveState(1);restoring_=true;const bool okay=restoreState(payload,1);
    // Older workspaces do not contain newer docks. ADS leaves unmatched docks
    // detached; setAutoHide() requires an attached container and would crash.
    if(okay)for(const auto &name:{s("cloud-ai-dock"),s("histogram-dock"),s("navigator-dock")})if(auto *dock=findDockWidget(name);dock&&!dock->dockAreaWidget()&&!dock->isAutoHide()){
        auto *automatic=addAutoHideDockWidget(ads::SideBarRight,dock);dock->toggleView(true);automatic->setSize(320);automatic->collapseView(true);
    }
    if(okay){const auto rails=state.value(s("expandedRails")).toObject();for(auto *dock:dockWidgetsMap())dock->setProperty("expandedRail",rails.contains(dock->objectName())?QVariant(rails.value(dock->objectName()).toInt()):QVariant());restoredLayout_=bytes;expandedPanels_=state.value(s("expandedPanels")).toArray();panelSizes_.clear();const auto sizes=state.value(s("panelSizes")).toObject();for(auto it=sizes.begin();it!=sizes.end();++it){const auto size=it.value().toArray();panelSizes_[it.key()]={size.at(0).toInt(),size.at(1).toInt()};}collapsedGroups_=state.value(s("groups")).toArray();railWidths_.clear();const auto widths=state.value(s("railWidths")).toObject();for(auto it=widths.begin();it!=widths.end();++it)railWidths_[it.key().toInt()]=std::clamp(it.value().toInt(36),36,180);currentWorkspace_=state.value(s("workspace")).toString();}
    else restoreState(previous,1);
    if(okay){hiddenLayout_.clear();if(state.value(s("panelsHidden")).toBool()){
        auto original=state;original.remove(s("panelsHidden"));original.remove(s("toolsHidden"));hiddenLayout_=QJsonDocument(original).toJson(QJsonDocument::Compact);
        for(auto *dock:dockWidgetsMap())if(dock->objectName()!=s("canvas-dock")&&!dock->isClosed())dock->toggleView(false);
        if(state.value(s("toolsHidden")).toBool()){for(auto *bar:parentWidget()->findChildren<QToolBar *>())if(!bar->isHidden()){if(!hiddenTools_.contains(bar))hiddenTools_.append(bar);bar->hide();}}
    }}
    restoring_=false;decorateTimer_.start();QTimer::singleShot(0,this,[this]{if(!homeMode_){recoverFloatingWindows();restoreExpandedPanels();}});return okay;
}
void PanelWorkspace::setHomeMode(bool home){
    if(homeMode_==home)return;
    if(home){
        // Capture the editing layout before hiding any child or floating window.
        // At startup use the saved state, not the not-yet-laid-out hidden widgets.
        homeLayout_=!isVisible()&&!restoredLayout_.isEmpty()?restoredLayout_:layoutState();
        if(isVisible())saveCurrent();homeMode_=true;saveTimer_.stop();decorateTimer_.stop();
        for(auto *floating:floatingWidgets())if(floating->isVisible())floating->hide();hide();
    }else{
        homeMode_=false;const auto saved=std::exchange(homeLayout_,{});
        if(!saved.isEmpty())restoreLayout(saved);show();decorateTimer_.start();
        QTimer::singleShot(0,this,[this]{restoreExpandedPanels();scheduleSave();});
    }
}
void PanelWorkspace::saveCurrent(){
    if(homeMode_||!isVisible())return;
    if(!ready_||restoring_)return;
    for(auto *dock:dockWidgetsMap())if(!dock->isClosed()&&!dock->isAutoHide()&&dock->dockAreaWidget()&&dock->dockAreaWidget()->isVisible())panelSizes_[dock->objectName()]=dock->dockAreaWidget()->size();
    settings_->setValue(s("panels/v1/layout"),layoutState());settings_->sync();
}
void PanelWorkspace::scheduleSave(){if(!ready_||restoring_||homeMode_)return;saveTimer_.start();decorateTimer_.start();}
void PanelWorkspace::initialize(QMenu *menu){
    resetLayout();
    if(!restoreLayout(settings_->value(s("panels/v1/layout")).toByteArray()))resetLayout();
    if(!settings_->value(s("cloudAi/panelIntroduced")).toBool()){if(auto *dock=findDockWidget(s("cloud-ai-dock"))){dock->setAutoHide(true,ads::SideBarRight);dock->toggleView(true);if(auto *automatic=dock->autoHideDockContainer()){automatic->setSize(320);automatic->collapseView(true);}}settings_->setValue(s("cloudAi/panelIntroduced"),true);}
    compactInitialColumn_=settings_->value(s("panels/compactWidthsVersion")).toInt()<1;
    ready_=true;
    menu->clear();
    for(const auto &id:{s("swatches-dock"),s("properties-dock"),s("mask-dock"),s("brush-dock"),s("layers-dock"),s("history-dock"),s("information-dock"),s("histogram-dock"),s("navigator-dock"),s("character-dock"),s("paragraph-dock"),s("adjustments-dock"),s("cloud-ai-dock"),s("canvas-dock")}){
        auto *dock=findDockWidget(id);menu->addAction(dock->toggleViewAction());
        const QHash<QString,QString> keys{{s("brush-dock"),s("F5")},{s("layers-dock"),s("F7")},{s("information-dock"),s("F8")}};
        if(keys.contains(id)){dock->toggleViewAction()->setShortcut(QKeySequence(keys.value(id)));parentWidget()->addAction(dock->toggleViewAction());}
    }
    if(parentWidget())for(auto *floating:floatingWidgets())for(auto *action:parentWidget()->actions())if(action&&!action->shortcuts().isEmpty()&&!floating->actions().contains(action))floating->addAction(action);
    menu->addSeparator();workspaceMenu_=menu->addMenu(QStringLiteral("工作区"));workspaceMenu_->setObjectName(s("panel-workspaces-menu"));updateWorkspaceMenu();
    auto *reset=menu->addAction(QStringLiteral("重置面板布局"),this,&PanelWorkspace::resetLayout);reset->setObjectName(s("resetPanelWorkspace"));
    menu->addAction(QStringLiteral("找回屏幕外的浮动面板"),this,&PanelWorkspace::recoverFloatingWindows);
    menu->addSeparator();menu->addAction(QStringLiteral("隐藏 / 显示面板（Shift+Tab）"),this,[this]{togglePanels();});
    connect(qApp,&QGuiApplication::screenRemoved,this,[this]{QTimer::singleShot(0,this,&PanelWorkspace::recoverFloatingWindows);});
    decorate();
}
void PanelWorkspace::updateWorkspaceMenu(){
    workspaceMenu_->clear();
    workspaceMenu_->addAction(QStringLiteral("导出工作区…"),this,[this]{const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出工作区"),{},QStringLiteral("Compositor 工作区 (*.cworkspace)"));if(path.isEmpty())return;QSaveFile file(path);if(file.open(QIODevice::WriteOnly)){file.write(layoutState());file.commit();}});
    workspaceMenu_->addAction(QStringLiteral("导入工作区…"),this,[this]{const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("导入工作区"),{},QStringLiteral("Compositor 工作区 (*.cworkspace)"));if(path.isEmpty())return;QFile file(path);if(file.open(QIODevice::ReadOnly)&&file.size()<=2*1024*1024&&restoreLayout(file.readAll()))saveCurrent();});
    workspaceMenu_->addAction(QStringLiteral("新建工作区…"),this,[this]{
        bool okay=false;const auto name=QInputDialog::getText(this,QStringLiteral("保存工作区"),QStringLiteral("名称"),QLineEdit::Normal,currentWorkspace_,&okay).trimmed();if(!okay||name.isEmpty())return;
        const auto key=QString::fromLatin1(name.toUtf8().toHex());currentWorkspace_=name;settings_->setValue(s("panels/v1/workspaces/")+key,layoutState());saveCurrent();updateWorkspaceMenu();
    });
    workspaceMenu_->addAction(QStringLiteral("重置当前工作区"),this,[this]{const auto key=QString::fromLatin1(currentWorkspace_.toUtf8().toHex());if(currentWorkspace_.isEmpty()||!restoreLayout(settings_->value(s("panels/v1/workspaces/")+key).toByteArray()))resetLayout();saveCurrent();});
    auto *remove=workspaceMenu_->addMenu(QStringLiteral("删除工作区"));workspaceMenu_->addSeparator();
    settings_->beginGroup(s("panels/v1/workspaces"));const auto names=settings_->childKeys();settings_->endGroup();
    for(const auto &key:names){const auto name=QString::fromUtf8(QByteArray::fromHex(key.toLatin1()));auto *entry=workspaceMenu_->addAction(name,this,[this,key]{if(restoreLayout(settings_->value(s("panels/v1/workspaces/")+key).toByteArray()))saveCurrent();updateWorkspaceMenu();});entry->setCheckable(true);entry->setChecked(name==currentWorkspace_);
        remove->addAction(name,this,[this,key,name]{settings_->remove(s("panels/v1/workspaces/")+key);if(currentWorkspace_==name)currentWorkspace_.clear();saveCurrent();updateWorkspaceMenu();});
    }
    remove->setEnabled(!names.isEmpty());
}
void PanelWorkspace::expandPanelGroup(const QString &id){
    auto *source=findDockWidget(id);if(!source||!source->isAutoHide())return;
    QJsonObject group;for(const auto &value:collapsedGroups_)if(value.toObject().value(s("ids")).toArray().contains(id)){group=value.toObject();break;}
    if(group.isEmpty())group={{s("ids"),QJsonArray{id}},{s("active"),id}};
    const auto side=source->autoHideDockContainer()->sideBarLocation();
    auto *anchor=findDockWidget(group.value(s("anchor")).toString());auto *target=anchor&&!anchor->isAutoHide()&&!anchor->isClosed()?anchor->dockAreaWidget():nullptr;
    const auto location=target?ads::DockWidgetArea(group.value(s("side")).toInt(int(ads::RightDockWidgetArea))):side==ads::SideBarLeft?ads::LeftDockWidgetArea:ads::RightDockWidgetArea;
    ads::CDockAreaWidget *area=nullptr;const bool previous=restoring_;restoring_=true;
    for(const auto &value:group.value(s("ids")).toArray()){
        auto *dock=findDockWidget(value.toString());if(!dock||(!dock->isAutoHide()&&!dock->isClosed()))continue;
        const bool closed=dock->isClosed();if(dock->isAutoHide())dock->setAutoHide(false);
        area=area?addDockWidgetTabToArea(dock,area):addDockWidget(location,dock,target);dock->toggleView(!closed);dock->setProperty("expandedRail",int(side));
    }
    restoring_=previous;if(!area)return;
    if(auto *active=findDockWidget(group.value(s("active")).toString());active&&active->dockAreaWidget()==area&&!active->isClosed())active->setAsCurrentTab();
    const QPointer<ads::CDockWidget> member=area->currentDockWidget();const QSize size(group.value(s("width")).toInt(300),group.value(s("height")).toInt(250));
    QTimer::singleShot(0,this,[this,member,size]{if(member){restorePanelSize(member,size);scheduleSave();}});scheduleSave();
}
void PanelWorkspace::toggleColumn(ads::SideBarLocation side){
    auto *bar=autoHideSideBar(side);if(!bar)return;
    const bool expanded=!bar->hasVisibleTabs();
    if(!expanded){
        QList<ads::CDockWidget *> candidates;for(int i=0;i<bar->count();++i)if(auto *tab=bar->tab(i))if(auto *dock=tab->dockWidget();dock&&!dock->isClosed())candidates.append(dock);
        if(candidates.isEmpty())return;
        // Restore remembered tab groups; moving or closing a panel after collapse
        // removes it from this list, so expansion does not undo unrelated changes.
        ads::CDockAreaWidget *previous=nullptr;
        const auto dockSide=side==ads::SideBarLeft?ads::LeftDockWidgetArea:ads::RightDockWidgetArea;
        QSet<QString> used;
        auto groups=collapsedGroups_;for(auto *dock:candidates){bool found=false;for(const auto &value:groups)if(value.toObject().value(s("ids")).toArray().contains(dock->objectName()))found=true;if(!found)groups.append(QJsonObject{{s("ids"),QJsonArray{dock->objectName()}},{s("active"),dock->objectName()}});}
        for(const auto &value:groups){const auto group=value.toObject();ads::CDockAreaWidget *area=nullptr;for(const auto &id:group.value(s("ids")).toArray()){
            auto *dock=findDockWidget(id.toString());if(!dock||!candidates.contains(dock)||used.contains(id.toString()))continue;
            auto *anchor=findDockWidget(group.value(s("anchor")).toString());auto *target=anchor&&!anchor->isAutoHide()&&!anchor->isClosed()?anchor->dockAreaWidget():previous;const auto location=target&&anchor&&target==anchor->dockAreaWidget()?ads::DockWidgetArea(group.value(s("side")).toInt(int(dockSide))):previous?ads::BottomDockWidgetArea:dockSide;
            dock->setAutoHide(false);area=area?addDockWidgetTabToArea(dock,area):addDockWidget(location,dock,target);dock->toggleView(true);dock->setProperty("expandedRail",int(side));used.insert(id.toString());
        }if(area){previous=area;const QSize size(group.value(s("width")).toInt(300),group.value(s("height")).toInt(250));const QPointer<ads::CDockWidget> member=area->currentDockWidget();QTimer::singleShot(0,this,[this,member,size]{if(member)restorePanelSize(member,size);});if(auto *active=findDockWidget(group.value(s("active")).toString());active&&active->dockAreaWidget()==area)active->setAsCurrentTab();}}
        bar->setProperty("columnExpanded",true);
    }else{
        QList<ads::CDockAreaWidget *> areas;for(auto *dock:dockWidgetsMap())if(dock->property("expandedRail").isValid()&&dock->property("expandedRail").toInt()==int(side)&&!dock->isAutoHide()&&!dock->isClosed()&&!dock->isFloating()&&dock->dockAreaWidget()&&!areas.contains(dock->dockAreaWidget()))areas.append(dock->dockAreaWidget());
        for(auto *area:areas){rememberGroup(area);QJsonArray ids;for(auto *dock:area->dockWidgets())if(dock->objectName()!=s("canvas-dock"))ids.append(dock->objectName());if(ids.isEmpty())continue;area->setAutoHide(true,side);}
        bar->setProperty("columnExpanded",false);
    }
    decorateTimer_.start();scheduleSave();
}
void PanelWorkspace::togglePanels(bool includeTools){
    if(hiddenLayout_.isEmpty()){
        hiddenLayout_=layoutState();restoring_=true;
        for(auto *dock:dockWidgetsMap())if(dock->objectName()!=s("canvas-dock")&&!dock->isClosed())dock->toggleView(false);
        if(includeTools)for(auto *bar:parentWidget()->findChildren<QToolBar *>())if(bar->isVisible()){hiddenTools_.append(bar);bar->hide();}
        restoring_=false;
    }else{
        const auto saved=hiddenLayout_;hiddenLayout_.clear();restoreLayout(saved);
        for(auto &bar:hiddenTools_)if(bar)bar->show();hiddenTools_.clear();
    }
    scheduleSave();
}
void PanelWorkspace::recoverFloatingWindows(){
    for(auto *floating:floatingWidgets()){
        if(!floating->isVisible())continue;auto frame=floating->frameGeometry();QScreen *best=nullptr;int largest=0;
        for(auto *screen:QGuiApplication::screens()){const auto overlap=screen->availableGeometry().intersected(frame);const int area=overlap.width()*overlap.height();if(area>largest){best=screen;largest=area;}}
        if(!best)best=screen();if(!best)continue;const auto available=best->availableGeometry().adjusted(8,8,-8,-8);
        const auto overhead=frame.size()-floating->size();floating->resize(floating->size().boundedTo(available.size()-overhead));frame=floating->frameGeometry();
        floating->move(floating->pos()+QPoint(std::clamp(frame.left(),available.left(),std::max(available.left(),available.right()-frame.width()+1))-frame.left(),std::clamp(frame.top(),available.top(),std::max(available.top(),available.bottom()-frame.height()+1))-frame.top()));
        prepareEditorWindow(*floating);
    }
}
void PanelWorkspace::rememberGroup(ads::CDockAreaWidget *area){
    if(!area||area->isAutoHide()||!area->currentDockWidget())return;QJsonArray ids;
    for(auto *dock:area->dockWidgets())if(dock->objectName()!=s("canvas-dock"))ids.append(dock->objectName());if(ids.isEmpty())return;
    QJsonArray previous;for(const auto &value:collapsedGroups_){auto group=value.toObject();QJsonArray remaining;for(const auto &id:group.value(s("ids")).toArray())if(!ids.contains(id))remaining.append(id);if(!remaining.isEmpty()){group[s("ids")]=remaining;previous.append(group);}}
    QJsonObject group{{s("ids"),ids},{s("active"),area->currentDockWidget()->objectName()},{s("height"),area->height()},{s("width"),area->width()}};
    if(auto *splitter=area->parentSplitter()){
        const int index=splitter->indexOf(area);for(int offset:{-1,1}){const int at=index+offset;if(at<0||at>=splitter->count())continue;auto *sibling=qobject_cast<ads::CDockAreaWidget *>(splitter->widget(at));if(!sibling||!sibling->currentDockWidget())continue;
            group[s("anchor")]=sibling->currentDockWidget()->objectName();group[s("side")]=int(splitter->orientation()==Qt::Vertical?(offset<0?ads::BottomDockWidgetArea:ads::TopDockWidgetArea):(offset<0?ads::RightDockWidgetArea:ads::LeftDockWidgetArea));break;}
    }
    previous.append(group);collapsedGroups_=previous;
}
void PanelWorkspace::positionRail(){
    if(positioning_||restoring_||homeMode_)return;positioning_=true;
    const auto resetGuard=qScopeGuard([this]{positioning_=false;});
    auto *bar=autoHideSideBar(ads::SideBarRight);auto *canvas=findDockWidget(s("canvas-dock"));auto *grid=qobject_cast<QGridLayout *>(layout());QSplitter *root=nullptr;
    if(canvas)for(auto *parent=canvas->parentWidget();parent&&parent!=this;parent=parent->parentWidget())if(auto *splitter=qobject_cast<QSplitter *>(parent);splitter&&splitter->orientation()==Qt::Horizontal&&splitter->count()==2&&splitter->widget(0)->isAncestorOf(canvas)){root=splitter;break;}
    // Reserve the existing splitter gutter, without putting a non-dock widget
    // into ADS's saved splitter tree. Complex custom layouts use the outer edge.
    const bool interior=grid&&bar&&bar->hasVisibleTabs()&&root&&root->orientation()==Qt::Horizontal&&root->count()==2&&root->handle(1)&&canvas&&!canvas->isInFloatingContainer()&&root->widget(0)->isAncestorOf(canvas)&&root->widget(1)->isVisible();
    auto *columnGrip=findChild<QWidget *>(s("panel-column-resize"),Qt::FindDirectChildrenOnly);
    if(!columnGrip){columnGrip=new QWidget(this);columnGrip->setObjectName(s("panel-column-resize"));columnGrip->setCursor(Qt::SizeHorCursor);columnGrip->setToolTip(QStringLiteral("拖动调整右侧面板宽度"));columnGrip->setStyleSheet(s("background:#424242;"));}
    if(root){
        if(!root->property("panelColumnSizing").toBool()){root->setStretchFactor(0,1);root->setStretchFactor(1,0);root->setProperty("panelColumnSizing",true);}
        if(compactInitialColumn_&&ready_&&isVisible()){
            const auto sizes=root->sizes();const int total=sizes.value(0)+sizes.value(1);if(total>540){root->setSizes({total-300,300});compactInitialColumn_=false;settings_->setValue(s("panels/compactWidthsVersion"),1);}
        }
    }
    if(railSplitter_&&(!interior||railSplitter_!=root)){railSplitter_->setHandleWidth(4);railSplitter_.clear();}
    if(interior){
        grid->removeWidget(bar);railSplitter_=root;bar->setProperty("interiorRail",true);root->setHandleWidth(bar->width()+12);grid->activate();
        auto *handle=root->handle(1);const auto position=handle->mapTo(this,QPoint());bar->setGeometry(position.x()+4,root->mapTo(this,QPoint()).y(),bar->width(),root->height());bar->show();bar->raise();
        columnGrip->setProperty("splitter",QVariant::fromValue<QObject *>(root));columnGrip->setGeometry(bar->geometry().right()+1,bar->y(),8,bar->height());columnGrip->show();columnGrip->raise();
    }else if(bar&&grid){bar->setProperty("interiorRail",false);if(grid->indexOf(bar)<0)grid->addWidget(bar,1,2);grid->activate();columnGrip->hide();}
    // ADS may have processed the initiating resize before the manually placed
    // rail moved. Reflow against its final position without changing saved sizes.
    for(auto *container:dockContainers())for(auto *automatic:container->autoHideWidgets())if(!automatic->isHidden())automatic->refreshGeometry();
}
void PanelWorkspace::decorateArea(ads::CDockAreaWidget *area){
    area->setDockAreaFlag(ads::CDockAreaWidget::HideSingleWidgetTitleBar,area->dockWidgetsCount()==1&&area->currentDockWidget()&&area->currentDockWidget()->objectName()==s("canvas-dock")&&!area->dockContainer()->isFloating());
    auto *title=area->titleBar();if(!title)return;title->setVisible(!(area->dockWidgetsCount()==1&&area->currentDockWidget()&&area->currentDockWidget()->objectName()==s("canvas-dock")&&!area->dockContainer()->isFloating()));
    for(const auto &entry:std::vector<std::tuple<ads::TitleBarButton,const char *,QString>>{{ads::TitleBarButtonClose,"close",QStringLiteral("关闭当前面板")},{ads::TitleBarButtonUndock,"float",QStringLiteral("浮动整个面板组")},{ads::TitleBarButtonAutoHide,"chevron-right",area->isAutoHide()?QStringLiteral("收起面板"):QStringLiteral("收起面板组到边栏")},{ads::TitleBarButtonTabsMenu,"chevron-down",QStringLiteral("面板组菜单")}}){const auto &[which,icon,tip]=entry;if(auto *button=title->button(which)){button->setIcon(chromeIcon(s(icon)));button->setToolTip(tip);}}
    if(!title->property("panelDecorated").toBool()){
        title->setProperty("panelDecorated",true);title->setProperty("allowFloatingGroupDrag",true);
        if(auto *pin=title->button(ads::TitleBarButtonAutoHide)){disconnect(pin,&QAbstractButton::clicked,nullptr,nullptr);connect(pin,&QAbstractButton::clicked,this,[this,area=QPointer<ads::CDockAreaWidget>(area)]{if(!area)return;if(area->isAutoHide()){if(auto *automatic=area->autoHideDockContainer())automatic->collapseView(true);}else{rememberGroup(area);saveCurrent();area->setAutoHide(true);}scheduleSave();});}title->setToolTip(QStringLiteral("拖动空白标题区域移动整组；拖动标签移动单个面板"));
        auto *grip=new QLabel(QStringLiteral("⋮"),title);grip->setObjectName(s("panel-group-grip"));grip->setFixedSize(10,22);grip->setToolTip(QStringLiteral("拖动整个面板组"));grip->setAttribute(Qt::WA_TransparentForMouseEvents);title->insertWidget(0,grip);
    }

}
void PanelWorkspace::decorate(){
    for(auto *container:dockContainers()){
        for(auto *area:container->openedDockAreas()){if(ready_&&!restoring_)rememberGroup(area);decorateArea(area);}
        for(const auto side:{ads::SideBarLeft,ads::SideBarRight,ads::SideBarTop,ads::SideBarBottom}){
            auto *bar=container->autoHideSideBar(side);if(!bar)continue;
            const bool vertical=side==ads::SideBarLeft||side==ads::SideBarRight;
            const int width=railWidths_.value(int(side),36);
            for(int i=0;i<bar->count();++i){auto *tab=bar->tab(i);if(!tab||!tab->dockWidget())continue;tab->setOrientation(Qt::Horizontal);tab->setIconSize({19,19});tab->setToolTip(tab->dockWidget()->windowTitle());tab->setText(vertical&&width<72?QString():tab->dockWidget()->windowTitle());if(vertical)tab->setFixedSize(width-4,32);}
            if(!vertical||container!=this)continue;
            bar->setFixedWidth(width);if(bar->widget()&&bar->widget()->layout())bar->widget()->layout()->setContentsMargins(2,22,2,2);
            auto *expand=bar->findChild<QToolButton *>(s("rail-expand"));if(!expand){expand=new QToolButton(bar);expand->setObjectName(s("rail-expand"));expand->setText(QStringLiteral("«"));expand->setToolTip(QStringLiteral("展开 / 收起整列面板"));connect(expand,&QToolButton::clicked,this,[this,side]{toggleColumn(side);});}
            expand->setGeometry(2,0,width-4,20);expand->show();expand->raise();
            auto *grip=bar->findChild<QWidget *>(s("rail-resize-grip"));if(!grip){grip=new QWidget(bar);grip->setObjectName(s("rail-resize-grip"));grip->setCursor(Qt::SizeHorCursor);grip->setToolTip(QStringLiteral("拖动调节边栏宽度，展开图标名称"));grip->setProperty("railSide",int(side));}
            grip->setGeometry(side==ads::SideBarRight?0:width-4,22,4,std::max(0,bar->height()-22));grip->show();grip->raise();
        }
    }
    positionRail();
}
bool PanelWorkspace::eventFilter(QObject *object,QEvent *event){
    if(homeMode_&&event->type()==QEvent::Shortcut)for(auto *dock:dockWidgetsMap())if(object==dock->toggleViewAction())return true;
    auto *widget=qobject_cast<QWidget *>(object);if(!widget)return false;
    if(widget->objectName()==s("panel-column-resize")){
        auto *mouse=dynamic_cast<QMouseEvent *>(event);
        if(event->type()==QEvent::MouseButtonPress&&mouse&&mouse->button()==Qt::LeftButton){resizingColumn_=qobject_cast<QSplitter *>(widget->property("splitter").value<QObject *>());if(resizingColumn_){columnStartSizes_=resizingColumn_->sizes();resizeStart_=mouse->globalPosition().toPoint();widget->grabMouse();return true;}}
        if(event->type()==QEvent::MouseMove&&mouse&&resizingColumn_){const int delta=mouse->globalPosition().toPoint().x()-resizeStart_.x();resizingColumn_->setSizes({std::max(240,columnStartSizes_.value(0)+delta),std::max(160,columnStartSizes_.value(1)-delta)});positionRail();return true;}
        if((event->type()==QEvent::MouseButtonRelease||event->type()==QEvent::UngrabMouse||event->type()==QEvent::WindowDeactivate)&&resizingColumn_){if(QWidget::mouseGrabber()==widget)widget->releaseMouse();resizingColumn_.clear();scheduleSave();return event->type()==QEvent::MouseButtonRelease;}
    }
    if(widget->objectName()==s("rail-resize-grip")){
        auto *mouse=dynamic_cast<QMouseEvent *>(event);
        if(event->type()==QEvent::MouseButtonPress&&mouse&&mouse->button()==Qt::LeftButton){resizingRail_=widget;resizeStart_=mouse->globalPosition().toPoint();resizeWidth_=widget->parentWidget()->width();widget->grabMouse();return true;}
        if(event->type()==QEvent::MouseMove&&mouse&&resizingRail_==widget){const int side=widget->property("railSide").toInt();railWidths_[side]=std::clamp(resizeWidth_+(mouse->globalPosition().toPoint().x()-resizeStart_.x())*(side==int(ads::SideBarRight)?-1:1),36,180);decorate();return true;}
        if((event->type()==QEvent::MouseButtonRelease||event->type()==QEvent::UngrabMouse||event->type()==QEvent::WindowDeactivate)&&resizingRail_==widget){if(QWidget::mouseGrabber()==widget)widget->releaseMouse();resizingRail_.clear();scheduleSave();return event->type()==QEvent::MouseButtonRelease;}
    }
    bool ours=widget==this||isAncestorOf(widget);
    if(!ours)for(auto *floating:floatingWidgets())if(widget==floating||floating->isAncestorOf(widget)){ours=true;break;}
    const bool canvasSurface=widget->objectName()==s("canvas")||widget->objectName()==s("native-gpu-surface");
    if(ours&&ready_&&!restoring_&&!homeMode_&&event->type()==QEvent::Show)if(auto *automatic=qobject_cast<ads::CAutoHideDockContainer *>(widget)){collapseOtherAutoHide(automatic);positionRail();}
    if(ours&&!canvasSurface&&event->type()==QEvent::MouseButtonPress&&ready_&&!restoring_&&!homeMode_){for(auto *dock:dockWidgetsMap())if(!dock->isClosed()&&!dock->isAutoHide()&&dock->dockAreaWidget()&&dock->dockAreaWidget()->isVisible())panelSizes_[dock->objectName()]=dock->dockAreaWidget()->size();}
    if(ours&&event->type()==QEvent::KeyPress&&!QApplication::activeModalWidget()){
        auto *key=static_cast<QKeyEvent *>(event);auto *focus=QApplication::focusWidget();
        const bool typing=focus&&focus->objectName()!=s("canvas")&&(qobject_cast<QLineEdit *>(focus)||qobject_cast<QAbstractSpinBox *>(focus)||qobject_cast<QPlainTextEdit *>(focus)||qobject_cast<QTextEdit *>(focus)||focus->testAttribute(Qt::WA_InputMethodEnabled));
        if(!typing&&(key->key()==Qt::Key_Tab||key->key()==Qt::Key_Backtab)&&(key->modifiers()==Qt::NoModifier||key->modifiers()==Qt::ShiftModifier)){togglePanels(key->modifiers()==Qt::NoModifier);key->accept();return true;}
    }
    if(ours&&!(canvasSurface&&(event->type()==QEvent::MouseButtonRelease||event->type()==QEvent::Move))&&(event->type()==QEvent::MouseButtonRelease||event->type()==QEvent::Move||event->type()==QEvent::Resize||event->type()==QEvent::Show||event->type()==QEvent::Hide)){
        // Never rebuild chrome during a drag or resize. One queued pass after
        // the gesture keeps canvas rendering and splitter movement independent.
        if(QApplication::mouseButtons()==Qt::NoButton&&ready_&&!restoring_){saveTimer_.start();if(event->type()==QEvent::Show||event->type()==QEvent::MouseButtonRelease)decorateTimer_.start();}
    }
    if(ours&&event->type()==QEvent::ContextMenu){
        ads::CDockWidget *dock=nullptr;ads::CDockAreaWidget *area=nullptr;
        if(auto *tab=qobject_cast<ads::CDockWidgetTab *>(widget))dock=tab->dockWidget();
        if(auto *tab=qobject_cast<ads::CAutoHideTab *>(widget))dock=tab->dockWidget();
        if(auto *title=qobject_cast<ads::CDockAreaTitleBar *>(widget))area=qobject_cast<ads::CDockAreaWidget *>(title->parentWidget());
        if(dock)area=dock->dockAreaWidget();if(!dock&&area)dock=area->currentDockWidget();
        if(dock&&dock->objectName()!=s("canvas-dock")){
            const QPointer<ads::CDockWidget> safeDock(dock);const QPointer<ads::CDockAreaWidget> safeArea(area);
            QMenu menu(this);menu.addAction(QStringLiteral("浮动面板"),dock,&ads::CDockWidget::setFloating);
            menu.addAction(dock->isAutoHide()?QStringLiteral("展开并停靠"):QStringLiteral("收起为图标"),this,[this,safeDock]{if(!safeDock)return;if(safeDock->isAutoHide())expandPanelGroup(safeDock->objectName());else{rememberGroup(safeDock->dockAreaWidget());safeDock->setAutoHide(true);}});
            menu.addAction(QStringLiteral("关闭面板"),this,[safeDock]{if(safeDock)safeDock->toggleView(false);});
            if(area){menu.addSeparator();menu.addAction(QStringLiteral("收起整个面板组"),this,[safeArea]{if(safeArea)safeArea->setAutoHide(true);});menu.addAction(QStringLiteral("关闭整个面板组"),this,[safeArea]{if(!safeArea)return;for(auto *member:safeArea->dockWidgets())if(member)member->toggleView(false);});}
            menu.exec(static_cast<QContextMenuEvent *>(event)->globalPos());scheduleSave();return true;
        }
    }
    if(ours&&event->type()==QEvent::Resize&&!restoring_)positionRail();
    return CDockManager::eventFilter(object,event);
}

QList<QWidget *> MainWindow::panelContentRoots()const{QList<QWidget *> roots;if(panelWorkspace_)for(auto *dock:panelWorkspace_->dockWidgetsMap())if(dock->widget())roots.append(dock->widget());return roots;}
void MainWindow::showPanel(const QString &name){if(panelWorkspace_)panelWorkspace_->showPanel(name);}
void MainWindow::setupPanelDocking(){
    using Manager=ads::CDockManager;
    Manager::setConfigFlags(Manager::DefaultOpaqueConfig|Manager::DockAreaCloseButtonClosesTab|Manager::AlwaysShowTabs|Manager::DragPreviewIsDynamic);
    Manager::setConfigFlag(Manager::ActiveTabHasCloseButton,false);
    Manager::setConfigFlag(Manager::DockAreaHasUndockButton,false);
    Manager::setConfigFlag(Manager::DoubleClickUndocksWidget,false);
    Manager::setAutoHideConfigFlags(Manager::AutoHideFlags(Manager::DefaultAutoHideConfig)|Manager::AutoHideButtonTogglesArea|Manager::AutoHideHasCloseButton);
    Manager::setAutoHideConfigFlag(Manager::AutoHideCloseOnOutsideMouseClick,false);
    Manager::setAutoHideConfigFlag(Manager::AutoHideHasMinimizeButton,false);
    // Existing controls are transferred once. No duplicate editors or document
    // state is created by docking, floating, closing or restoring a layout.
    const auto oldDocks=findChildren<QDockWidget *>();
    panelWorkspace_=new PanelWorkspace(this,settings_.get());
    const QHash<QString,QString> icons{{s("canvas-dock"),s("photo")},{s("properties-dock"),s("properties")},{s("swatches-dock"),s("folder")},{s("mask-dock"),s("mask")},{s("brush-dock"),s("brush")},{s("layers-dock"),s("document")},{s("history-dock"),s("history")},{s("information-dock"),s("info")}};
    for(auto *old:oldDocks){auto *content=old->widget();if(!content)continue;const auto id=old->objectName();content->setParent(nullptr);old->setWidget(nullptr);removeDockWidget(old);old->hide();panelWorkspace_->addPanel(id,old->windowTitle(),editorIcon(icons.value(id,s("properties"))),content);}
    for(const auto &section:{s("character"),s("paragraph")}){
        auto *editor=new LayerInspector;editor->setObjectName(section+s("-inspector"));editor->setProperty("settingsPath",settings_->fileName());editor->setProperty("visibleSection",section);editor->changed=[this]{refresh();};editor->error=[this](const QString &message){statusBar()->showMessage(message,10000);};
        panelWorkspace_->addPanel(section+s("-dock"),section==s("character")?QStringLiteral("字符"):QStringLiteral("段落"),editorIcon(section),editor);
    }
    adjustmentPanel_=new AdjustmentPanel;
    adjustmentPanel_->create=[this](const QString &kind){run([this,kind]{createParameterLayer(s("adjustment"),kind,true);});};
    adjustmentPanel_->changed=[this]{refresh();};
    adjustmentPanel_->previewChanged=[this]{if(canvas())canvas()->refreshPreview();};
    adjustmentPanel_->error=[this](const QString &message){statusBar()->showMessage(message,10000);};
    panelWorkspace_->addPanel(s("adjustments-dock"),QStringLiteral("调整"),editorIcon(s("adjustments")),adjustmentPanel_);
    cloudAiPanel_=new CloudAiPanel(settings_.get(),&jobs_,pool_);
    cloudAiPanel_->configure=[this]{preferencesDialog(true);};
    cloudAiPanel_->changed=[this]{refresh();};
    cloudAiPanel_->openResult=[this](TiledImage pixels){auto state=blankDocument(pixels.size(),pool_);state.layers.front().pixels=std::move(pixels);state.layers.front().properties[s("name")]=QStringLiteral("AI 生成");addDocument(std::move(state),true,{},QStringLiteral("AI 生成"));};
    panelWorkspace_->addPanel(s("cloud-ai-dock"),QStringLiteral("AI 图像处理"),editorIcon(s("photo")),cloudAiPanel_);
    histogramPanel_=new HistogramPanel(&jobs_);
    panelWorkspace_->addPanel(s("histogram-dock"),QStringLiteral("直方图"),editorIcon(s("adjustments")),histogramPanel_);
    navigatorPanel_=new NavigatorPanel(&jobs_);
    panelWorkspace_->addPanel(s("navigator-dock"),QStringLiteral("导航器"),editorIcon(s("zoom")),navigatorPanel_);
    QMenu *menu=nullptr;for(auto *entry:menuBar()->actions())if(entry->menu()&&entry->menu()->title().contains(QStringLiteral("窗口"))){menu=entry->menu();break;}
    for(const auto &entry:std::vector<std::pair<QString,QString>>{{s("panelSwatches"),s("swatches-dock")},{s("panelProperties"),s("properties-dock")},{s("panelMask"),s("mask-dock")},{s("panelBrush"),s("brush-dock")},{s("panelLayers"),s("layers-dock")},{s("panelCanvas"),s("canvas-dock")}}){if(auto *command=findChild<QAction *>(entry.first)){disconnect(command,nullptr,this,nullptr);connect(command,&QAction::triggered,this,[this,id=entry.second]{showPanel(id);});}}
    if(auto *reset=findChild<QAction *>(s("resetPanels"))){disconnect(reset,nullptr,this,nullptr);connect(reset,&QAction::triggered,panelWorkspace_,&PanelWorkspace::resetLayout);}
    if(auto *floating=findChild<QAction *>(s("floatCanvas"))){disconnect(floating,nullptr,this,nullptr);connect(floating,&QAction::triggered,this,[this]{auto *dock=panelWorkspace_->findDockWidget(s("canvas-dock"));if(dock->isFloating())panelWorkspace_->addDockWidget(ads::LeftDockWidgetArea,dock);else dock->setFloating();dock->toggleView(true);});}
    for(auto *old:oldDocks)delete old;
    panelWorkspace_->initialize(menu);
    menu->addAction(QStringLiteral("PSD 兼容报告…"),this,[this]{QMessageBox::information(this,QStringLiteral("PSD 兼容报告"),property("lastPsdReport").toString().isEmpty()?QStringLiteral("本次会话尚未导入 PSD。"):property("lastPsdReport").toString());});
    if(auto *row=findChild<QToolBar *>(s("workspace-options-row"))){auto *button=new QToolButton(row);button->setObjectName(s("workspace-menu-button"));button->setText(QStringLiteral("工作区"));button->setToolTip(QStringLiteral("保存、导入或导出工作区"));button->setPopupMode(QToolButton::InstantPopup);button->setMenu(findChild<QMenu *>(s("panel-workspaces-menu")));row->addWidget(button);}
}
}
