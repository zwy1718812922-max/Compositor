#include "adjustment-panel.h"
#include "cloud-ai-panel.h"
#include "histogram-panel.h"
#include "navigator-panel.h"
#include "panel-workspace.h"
#include <DockWidget.h>
#include "dock-activation.h"
#include "color-picker.h"
#include "main-window.h"
#include <QAction>
#include <QApplication>
#include <QColorDialog>
#include <QDockWidget>
#include <QGridLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QMenuBar>
#include <QPushButton>
#include <QScrollArea>
#include <QStatusBar>
#include <QVBoxLayout>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
void MainWindow::setupWorkspacePanels(){
    setDockNestingEnabled(true);
    auto *brush=findChild<QDockWidget *>(s("brush-dock")),*properties=findChild<QDockWidget *>(s("properties-dock"));
    auto *canvasDock=new QDockWidget(QStringLiteral("画布"),this);canvasDock->setObjectName(s("canvas-dock"));canvasDock->setWidget(takeCentralWidget());canvasDock->setMinimumSize(320,200);addDockWidget(Qt::LeftDockWidgetArea,canvasDock);splitDockWidget(brush,canvasDock,Qt::Horizontal);
    auto *swatches=new QDockWidget(QStringLiteral("色板"),this);swatches->setObjectName(s("swatches-dock"));auto *body=new QWidget(swatches);auto *layout=new QVBoxLayout(body);layout->setContentsMargins(8,6,8,6);auto *colors=new QHBoxLayout;
    for(const bool background:{false,true}){auto *button=new QPushButton(background?QStringLiteral("背景色"):QStringLiteral("前景色"),body);button->setObjectName(background?s("background-color"):s("foreground-color"));colors->addWidget(button);connect(button,&QPushButton::clicked,this,[this,background]{if(!canvas())return;const QPointer<CanvasView> view=canvas();const auto preview=[view,background](QColor color){if(!view)return;if(view->maskTarget){const int gray=qRound(color.red()*.2126+color.green()*.7152+color.blue()*.0722);color=QColor(gray,gray,gray);}view->setToolColors(background?view->color:color,background?color:view->backgroundColor,false);};const auto chosen=chooseNativeColor(background?view->backgroundColor:view->color,this,background?QStringLiteral("背景色"):QStringLiteral("前景色"),background?s("background"):s("foreground"),preview);if(chosen.isValid()&&view)view->setToolColors(view->color,view->backgroundColor);});}layout->addLayout(colors);
    auto *search=new QLineEdit(body);search->setObjectName(s("swatch-search"));search->setPlaceholderText(QStringLiteral("搜索色板"));layout->addWidget(search);auto *scroll=new QScrollArea(body);scroll->setWidgetResizable(true);auto *palette=new QWidget(scroll);auto *families=new QVBoxLayout(palette);families->setContentsMargins(0,0,0,0);families->setSpacing(4);
    const std::vector<std::pair<QString,QStringList>> definitions{{s("RGB"),{s("#000000"),s("#ffffff"),s("#c29a72"),s("#d89784"),s("#45413d"),s("#9ba1a3"),s("#decda0"),s("#f2e6cc"),s("#203642"),s("#178291"),s("#246de2"),s("#bc3750")}},{QStringLiteral("中性色"),{s("#222222"),s("#444444"),s("#666666"),s("#888888"),s("#aaaaaa"),s("#cccccc"),s("#ffffff")}},{QStringLiteral("浅色"),{s("#e4dcec"),s("#e1e5ee"),s("#d0dede"),s("#e9d5c2"),s("#f0e5c9"),s("#f1e1e4"),s("#a9c4ff")}}};
    for(const auto &[family,values]:definitions){auto *group=new QGroupBox(family,palette);auto *grid=new QGridLayout(group);grid->setContentsMargins(3,3,3,3);grid->setSpacing(3);grid->setAlignment(Qt::AlignLeft|Qt::AlignTop);int index=0;for(const auto &value:values){auto *button=new QPushButton(group);button->setObjectName(s("swatch-")+family+s("-")+value);button->setProperty("swatchFamily",family);button->setToolTip(family+s(" ")+value);button->setAccessibleName(button->toolTip());button->setFixedSize(18,18);button->setStyleSheet(s("background:")+value+s(";border:1px solid #737373;border-radius:3px;border-radius:3px;"));grid->addWidget(button,index/12,index%12);++index;connect(button,&QPushButton::clicked,this,[this,value]{if(!canvas())return;QColor color(value);if(canvas()->maskTarget){const int gray=qRound(color.red()*.2126+color.green()*.7152+color.blue()*.0722);color=QColor(gray,gray,gray);}canvas()->setToolColors(color,canvas()->backgroundColor);});connect(search,&QLineEdit::textChanged,button,[button](const QString &text){button->setVisible(button->toolTip().contains(text,Qt::CaseInsensitive));});}families->addWidget(group);}auto *custom=new QGroupBox(QStringLiteral("自定义色板"),palette);custom->setObjectName(s("user-swatches"));new QGridLayout(custom);families->addWidget(custom);families->addStretch();scroll->setWidget(palette);rebuildUserSwatches();layout->addWidget(scroll);swatches->setWidget(body);addDockWidget(Qt::LeftDockWidgetArea,swatches);splitDockWidget(brush,swatches,Qt::Vertical);
    auto *mask=new QDockWidget(QStringLiteral("蒙版"),this);mask->setObjectName(s("mask-dock"));maskInspector_=new LayerInspector(nullptr,true);maskInspector_->changed=[this]{refresh();};maskInspector_->error=[this](const QString &message){statusBar()->showMessage(message,15000);};mask->setWidget(maskInspector_);addDockWidget(Qt::RightDockWidgetArea,mask);tabifyDockWidget(properties,mask);activateDock(properties);
    auto *windowMenu=menuBar()->addMenu(QStringLiteral("窗口"));const std::vector<std::pair<QString,QDockWidget *>> entries{{s("panelSwatches"),swatches},{s("panelProperties"),properties},{s("panelMask"),mask},{s("panelBrush"),brush},{s("panelLayers"),findChild<QDockWidget *>(s("layers-dock"))},{s("panelCanvas"),canvasDock}};
    for(const auto &[command,dock]:entries)windowMenu->addAction(action(command,dock->windowTitle(),{},[dock]{dock->show();activateDock(dock);}));windowMenu->addSeparator();windowMenu->addAction(action(s("resetPanels"),QStringLiteral("重置面板布局"),{},[this]{restoreState(defaultLayout_,1);for(auto *dock:findChildren<QDockWidget *>())dock->show();activateDock(findChild<QDockWidget *>(s("properties-dock")));}));
    resizeDocks({brush,canvasDock,properties},{220,850,280},Qt::Horizontal);defaultLayout_=saveState(1);
}
void MainWindow::rebuildUserSwatches(){
    auto *group=findChild<QGroupBox *>(s("user-swatches"));if(!group&&panelWorkspace_)if(auto *dock=panelWorkspace_->findDockWidget(s("swatches-dock")))group=dock->findChild<QGroupBox *>(s("user-swatches"));if(!group)return;auto *grid=static_cast<QGridLayout *>(group->layout());grid->setContentsMargins(3,3,3,3);grid->setSpacing(3);grid->setAlignment(Qt::AlignLeft|Qt::AlignTop);while(auto *item=grid->takeAt(0)){delete item->widget();delete item;}auto *search=findChild<QLineEdit *>(s("swatch-search"));int index=0;for(const auto &value:userSwatches()){auto *button=new QPushButton(group);button->setObjectName(s("user-swatch-")+value);button->setFixedSize(18,18);button->setToolTip(value);button->setAccessibleName(value);button->setStyleSheet(s("background:")+value+s(";border:1px solid #737373;border-radius:3px;"));grid->addWidget(button,index/12,index%12);++index;connect(button,&QPushButton::clicked,this,[this,value]{if(!canvas())return;QColor color(value);if(canvas()->maskTarget){const int gray=qRound(color.red()*.2126+color.green()*.7152+color.blue()*.0722);color=QColor(gray,gray,gray);}canvas()->setToolColors(color,canvas()->backgroundColor);});if(search){button->setVisible(button->toolTip().contains(search->text(),Qt::CaseInsensitive));connect(search,&QLineEdit::textChanged,button,[button](const QString &text){button->setVisible(button->toolTip().contains(text,Qt::CaseInsensitive));});}}
}
void MainWindow::refreshWorkspacePanels(){
    if(cloudAiPanel_)cloudAiPanel_->refreshTarget(canvas());
    if(histogramPanel_)histogramPanel_->setDocument(canvas()?canvas()->document():nullptr);
    if(navigatorPanel_)navigatorPanel_->setCanvas(canvas());
    if(adjustmentPanel_)adjustmentPanel_->setDocument(canvas()?canvas()->document():nullptr);
    if(canvas())canvas()->syncMaskTarget();
    if(maskInspector_)maskInspector_->setDocument(canvas()?canvas()->document():nullptr);
    const auto key=canvas()&&canvas()->maskTarget?canvas()->document()->id()+s("|")+canvas()->document()->snapshot().activeId():QString();
    if(key!=shownMaskTarget_){if(!key.isEmpty()){showPanel(s("mask-dock"));}shownMaskTarget_=key;}
    for(const bool background:{false,true})if(auto *button=findChild<QPushButton *>(background?s("background-color"):s("foreground-color"))){button->setEnabled(canvas());if(canvas()){const auto color=background?canvas()->backgroundColor:canvas()->color;button->setToolTip(color.name());button->setStyleSheet(s("background:")+color.name()+s(";color:")+(color.lightness()<128?s("white"):s("black"))+s(";padding:6px;"));}}
}
}
