#include "ui/main-window.h"
#include "ui/panel-workspace.h"
#include "ui/editor-theme.h"
#include "ui/editor-icons.h"
#include "persistence/project-store.h"
#include <AutoHideDockContainer.h>
#include <AutoHideSideBar.h>
#include <AutoHideTab.h>
#include <DockAreaWidget.h>
#include <DockAreaTitleBar.h>
#include <DockAreaTabBar.h>
#include <DockOverlay.h>
#include <DockWidget.h>
#include <DockWidgetTab.h>
#include <FloatingDockContainer.h>
#include <QPainter>
#include <QInputDialog>
#include <QMenu>
#include <QScreen>
#include <QSettings>
#include <QSplitter>
#include <QToolButton>
#include <QWindow>
#include <QtTest>
#include <QProcess>
#include <QPushButton>
#include <DockSplitter.h>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QDoubleSpinBox>
#include <QToolBar>
#include "domain/affine.h"
#include "render/compositor.h"
#include <QAbstractNativeEventFilter>
#include <QScopeGuard>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
using namespace compositor;
static QString s(const char *value){return QString::fromLatin1(value);}
class PanelWorkspaceTests:public QObject {
    Q_OBJECT
    static void capture(QWidget &widget,const QString &name){QTest::qWait(100);const auto path=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!path.isEmpty()){QDir().mkpath(path);QVERIFY(widget.grab().save(path+QLatin1Char('/')+name+s(".png")));}}
    static void scene(MainWindow &window){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({960,640},pool);QImage image(960,640,QImage::Format_RGBA8888);image.fill(QColor(s("#e5e1d8")));QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);painter.setPen(Qt::NoPen);painter.setBrush(QColor(s("#d2c6b2")));painter.drawRoundedRect(QRectF(70,70,820,500),26,26);painter.setBrush(QColor(s("#496a68")));painter.drawEllipse(QRectF(550,110,270,270));painter.setBrush(QColor(s("#aab9a2")));painter.drawRoundedRect(QRectF(470,280,270,230),22,22);painter.setPen(QColor(s("#2c4141")));painter.setFont(QFont(s("Segoe UI"),43,QFont::DemiBold));painter.drawText(QRect(110,170,430,150),Qt::AlignLeft,s("COMPOSITOR"));painter.setFont(QFont(s("Microsoft YaHei"),21));painter.drawText(QRect(115,305,320,140),Qt::AlignLeft,QStringLiteral("自由组织你的工作区"));painter.end();snapshot.layers[0].pixels=TiledImage::fromImage(image,pool);snapshot.layers[0].properties[s("name")]=QStringLiteral("工作区示例");window.addDocument(snapshot,false);window.refresh();
    }
    static void drag(QWidget *source,const QPoint &destination){
        QWidget *receiver=source->testAttribute(Qt::WA_TransparentForMouseEvents)?source->parentWidget():source;const QPoint start=source->mapToGlobal(source->rect().center());const auto originalCursor=QCursor::pos();
#ifdef Q_OS_WIN
        // QCursor updates the native position used by ADS hit testing. Do not
        // let the resulting real, button-up mouse moves cancel a QtTest drag.
        struct NativeMoveGuard:QAbstractNativeEventFilter{bool nativeEventFilter(const QByteArray &,void *message,qintptr *)override{const auto *msg=static_cast<MSG *>(message);return msg->message==WM_MOUSEMOVE||msg->message==WM_NCMOUSEMOVE;}} guard;
        qApp->installNativeEventFilter(&guard);auto cleanup=qScopeGuard([&]{qApp->removeNativeEventFilter(&guard);QCursor::setPos(originalCursor);});
#endif
        PanelWorkspace *manager=nullptr;for(auto *parent=source;parent;parent=parent->parentWidget())if((manager=qobject_cast<PanelWorkspace *>(parent)))break;
        qInfo()<<"DRAG start"<<source->objectName()<<source->isVisible()<<start<<destination<<source->geometry();
        QCursor::setPos(start);QTest::mousePress(receiver,Qt::LeftButton,Qt::NoModifier,receiver->mapFromGlobal(start));
        for(int i=1;i<=16;++i){const QPoint at=start+(destination-start)*i/16;QCursor::setPos(at);QMouseEvent move(QEvent::MouseMove,receiver->mapFromGlobal(at),at,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(receiver,&move);QTest::qWait(25);}
        QTest::qWait(100);if(manager){qInfo()<<"DROP"<<QCursor::pos()<<manager->dockAreaAt(QCursor::pos());for(auto *overlay:manager->findChildren<ads::CDockOverlay *>())qInfo()<<"overlay"<<overlay->visibleDropAreaUnderCursor()<<overlay->isVisible();capture(*manager->parentWidget(),s("debug-drop-")+QString::number(destination.y()));}
        QCursor::setPos(destination);QMouseEvent finalMove(QEvent::MouseMove,receiver->mapFromGlobal(destination),destination,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(receiver,&finalMove);QTest::mouseRelease(receiver,Qt::LeftButton,Qt::NoModifier,receiver->mapFromGlobal(destination));QTest::qWait(200);
    }
private slots:
    void editingRequirements(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1400,900);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({960,640},pool);
        QImage image(240,160,QImage::Format_RGBA8888);image.fill(QColor(s("#e6aa51")));Layer layer{baseLayer(s("raster"),QStringLiteral("中心旋转与锁定示例")),TiledImage::fromImage(image,pool),{}};layer.properties[s("x")]=3.25;layer.properties[s("y")]=180.5;layer.properties[s("locked")]=true;const auto id=layer.id();snapshot.layers.push_back(layer);window.addDocument(snapshot,false);window.refresh();QTest::qWait(200);
        auto *view=window.canvas();auto document=view->document();view->tool=s("move");view->autoSelect=true;
        auto screen=[&](QPointF point){return ((point-view->documentPoint({}))*view->zoom()).toPoint();};
        QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen({120,240}));QCOMPARE(document->snapshot().activeId(),id);QVERIFY(!document->inTransaction());
        auto *tree=window.findChild<QTreeWidget *>(s("layer-tree"));QVERIFY(tree);auto *row=tree->currentItem();QVERIFY(row);QVERIFY(row->data(0,Qt::UserRole+5).toBool());
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({120,240}));QMouseEvent move(QEvent::MouseMove,screen({180,280}),view->mapToGlobal(screen({180,280})),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(view,&move);QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({180,280}));QCOMPARE(document->snapshot().find(id)->properties.value(s("x")).toDouble(),3.25);
        capture(window,s("locked-layer-selected"));
        document->edit(s("unlock"),[&](Snapshot &state){state.find(id)->properties[s("locked")]=false;});window.refresh();const auto revision=document->revision();
        QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen({120,240}));QCOMPARE(document->revision(),revision);QCOMPARE(document->snapshot().find(id)->properties.value(s("x")).toDouble(),3.25);QVERIFY(!document->inTransaction());
        auto *rotation=window.findChild<QDoubleSpinBox *>(s("property-rotation"));QVERIFY(rotation);const auto center=layerTransform(document->snapshot().find(id)->properties).map(QPointF(120,80));rotation->setValue(43);QMetaObject::invokeMethod(rotation,"editingFinished",Qt::DirectConnection);QVERIFY(QLineF(center,layerTransform(document->snapshot().find(id)->properties).map(QPointF(120,80))).length()<1e-8);
        rotation->setValue(0);QMetaObject::invokeMethod(rotation,"editingFinished",Qt::DirectConnection);const auto corner=screen({3.25,180.5});QMouseEvent hover(QEvent::MouseMove,corner-QPoint(10,10),view->mapToGlobal(corner-QPoint(10,10)),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&hover);QCOMPARE(view->cursor().shape(),Qt::BitmapCursor);QMouseEvent resizeHover(QEvent::MouseMove,corner,view->mapToGlobal(corner),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&resizeHover);QCOMPARE(view->cursor().shape(),Qt::SizeFDiagCursor);
        auto *opacity=window.findChild<QDoubleSpinBox *>(s("property-opacity"));QVERIFY(opacity);QCOMPARE(opacity->decimals(),0);opacity->setValue(67.3);QCOMPARE(opacity->value(),67.);QMetaObject::invokeMethod(opacity,"editingFinished",Qt::DirectConnection);QCOMPARE(document->snapshot().find(id)->properties.value(s("opacity")).toDouble(),.67);
        auto *rowOpacity=window.findChild<QLineEdit *>(s("layer-opacity"));QVERIFY(rowOpacity);QVERIFY(!rowOpacity->text().contains(QLatin1Char('.')));
        view->setToolColors(QColor(s("#284f73")),QColor(s("#e5d8bc")));window.addDocument(blankDocument({240,160},pool),false);QCOMPARE(window.canvas()->color,QColor(s("#284f73")));QCOMPARE(window.canvas()->backgroundColor,QColor(s("#e5d8bc")));
        QVERIFY(!window.findChild<QToolBar *>(s("history-actions")));QVERIFY(window.findChild<QAction *>(s("undo")));QVERIFY(window.findChild<QAction *>(s("redo")));
        auto *tabs=window.findChild<QTabWidget *>();QVERIFY(tabs);tabs->setCurrentWidget(view);window.refresh();
        // Right-click a member of a multi-selection, and inspect the real popup.
        document->selectLayers({id,snapshot.layers[0].id()},id);window.refresh();row=tree->currentItem();QVERIFY(row);
        QTimer::singleShot(60,&window,[&]{auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());QVERIFY(menu);QCOMPARE(menu->objectName(),s("layer-context-menu"));QCOMPARE(document->snapshot().selectedLayers.size(),2);QVERIFY(menu->findChild<QAction *>(s("duplicate")));capture(window,s("layer-context-menu"));menu->close();});
        const auto at=tree->visualItemRect(row).center();QTest::mousePress(tree->viewport(),Qt::RightButton,Qt::NoModifier,at);QTest::mouseRelease(tree->viewport(),Qt::RightButton,Qt::NoModifier,at);QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,at));
        capture(window,s("editing-controls"));
        {auto *field=window.findChild<QDoubleSpinBox *>(s("property-opacity"));QVERIFY(field);QVERIFY(field->width()>=64);QVERIFY(field->width()<=104);capture(*field->parentWidget(),s("image-properties"));}
    }
    void collapsedGroupPlacement(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1400,900);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));scene(window);QTest::qWait(200);
        auto *manager=window.findChild<PanelWorkspace *>();auto *properties=manager->findDockWidget(s("properties-dock"));auto *mask=manager->findDockWidget(s("mask-dock"));auto *brush=manager->findDockWidget(s("brush-dock"));mask->toggleView(false);properties->setAsCurrentTab();QTest::qWait(100);
        const auto original=properties->dockAreaWidget()->geometry();QStringList originalIds;for(auto *dock:properties->dockAreaWidget()->dockWidgets())originalIds.append(dock->objectName());
        auto *collapse=properties->dockAreaWidget()->titleBar()->button(ads::TitleBarButtonAutoHide);QVERIFY(collapse);QTest::mouseClick(collapse,Qt::LeftButton);QVERIFY(properties->isAutoHide());QVERIFY(!brush->isAutoHide());manager->expandPanelGroup(s("properties-dock"));QTest::qWait(100);
        QVERIFY(!properties->isAutoHide());QCOMPARE(properties->dockAreaWidget(),mask->dockAreaWidget());QVERIFY(mask->isClosed());QCOMPARE(properties->dockAreaWidget()->currentDockWidget(),properties);QStringList actualIds;for(auto *dock:properties->dockAreaWidget()->dockWidgets())actualIds.append(dock->objectName());QCOMPARE(actualIds,originalIds);
        const auto actual=properties->dockAreaWidget()->geometry();qInfo()<<"COLLAPSE"<<original<<actual;QVERIFY(qAbs(original.width()-actual.width())<=5);QVERIFY(qAbs(original.height()-actual.height())<=5);QVERIFY(properties->dockAreaWidget()->mapTo(manager,QPoint()).y()<brush->dockAreaWidget()->mapTo(manager,QPoint()).y());capture(window,s("restored-panel-group"));
        manager->togglePanels();QVERIFY(properties->isClosed());manager->saveCurrent();QSettings saved(profile.path()+s("/native-settings.ini"),QSettings::IniFormat);const auto hidden=saved.value(s("panels/v1/layout")).toByteArray();QVERIFY(QJsonDocument::fromJson(hidden).object().value(s("panelsHidden")).toBool());manager->togglePanels();QVERIFY(!properties->isClosed());QVERIFY(manager->restoreLayout(hidden));QVERIFY(properties->isClosed());manager->togglePanels();QVERIFY(!properties->isClosed());QCOMPARE(properties->dockAreaWidget(),mask->dockAreaWidget());QVERIFY(mask->isClosed());
    }
    void restartPersistence(){
        QTemporaryDir profile;QVERIFY(profile.isValid());
        for(const auto &phase:{s("write"),s("read"),s("read")}){
            QProcess child;auto environment=QProcessEnvironment::systemEnvironment();environment.insert(s("COMPOSITOR_SESSION_PROFILE"),profile.path());environment.insert(s("COMPOSITOR_SESSION_PHASE"),phase);child.setProcessEnvironment(environment);child.setProcessChannelMode(QProcess::MergedChannels);child.start(QCoreApplication::applicationFilePath(),{s("sessionChild"),s("-o"),profile.path()+s("/")+phase+s(".txt,txt")});QVERIFY(child.waitForStarted());
            QElapsedTimer elapsed;elapsed.start();while(!child.waitForFinished(50)&&elapsed.elapsed()<25000)QCoreApplication::processEvents();
            QFile childLog(profile.path()+s("/")+phase+s(".txt"));QVERIFY(childLog.open(QIODevice::ReadOnly));const auto output=childLog.readAll()+child.readAll();qInfo().noquote()<<output;QVERIFY2(child.state()==QProcess::NotRunning,output.constData());QCOMPARE(child.exitCode(),0);
        }
    }
    void sessionChild(){
        const auto profile=qEnvironmentVariable("COMPOSITOR_SESSION_PROFILE");if(profile.isEmpty())QSKIP("Only invoked by the restart test in a separate process");const bool write=qEnvironmentVariable("COMPOSITOR_SESSION_PHASE")==s("write");
        QSettings settings(profile+s("/native-settings.ini"),QSettings::IniFormat);const auto prior=settings.value(s("panels/v1/layout")).toByteArray();
        MainWindow window(nullptr,profile);if(write)window.resize(1400,900);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));QTest::qWait(150);QVERIFY(!window.canvas());if(!write){settings.sync();QCOMPARE(settings.value(s("panels/v1/layout")).toByteArray(),prior);}
        scene(window);QTest::qWait(300);auto *manager=window.findChild<PanelWorkspace *>();auto *properties=manager->findDockWidget(s("properties-dock"));auto *brush=manager->findDockWidget(s("brush-dock"));auto *history=manager->findDockWidget(s("history-dock"));auto *mask=manager->findDockWidget(s("mask-dock"));auto *information=manager->findDockWidget(s("information-dock"));
        if(write){
            manager->addDockWidgetTabToArea(brush,properties->dockAreaWidget());brush->setAsCurrentTab();information->setFloating();QTest::qWait(80);auto *floating=information->floatingDockContainer();floating->resize(340,420);floating->move(window.pos()+QPoint(160,120));
            auto *grip=manager->findChild<QWidget *>(s("panel-column-resize"));QVERIFY(grip);auto *splitter=qobject_cast<QSplitter *>(grip->property("splitter").value<QObject *>());QVERIFY(splitter);auto sizes=splitter->sizes();splitter->setSizes({sizes.value(0)+sizes.value(1)-340,340});
            mask->toggleView(false);history->autoHideDockContainer()->setSize(275);manager->showPanel(s("history-dock"));window.canvas()->setToolColors(QColor(s("#284f73")),QColor(s("#e5d8bc")));QTest::qWait(250);
            settings.setValue(s("test/propertySize"),properties->dockAreaWidget()->size());settings.setValue(s("test/floatingGeometry"),floating->geometry());settings.sync();
            capture(window,s("session-before-exit"));
        }else{
            QCOMPARE(properties->dockAreaWidget(),brush->dockAreaWidget());QCOMPARE(brush->dockAreaWidget()->currentDockWidget(),brush);QVERIFY(mask->isClosed());QVERIFY(information->isInFloatingContainer());QVERIFY(information->floatingDockContainer()->isVisible());QVERIFY(history->isAutoHide());QVERIFY(history->autoHideDockContainer()->isVisible());
            const auto expected=settings.value(s("test/propertySize")).toSize(),actual=properties->dockAreaWidget()->size();qInfo()<<"PANEL SIZE"<<expected<<actual;QVERIFY(qAbs(expected.width()-actual.width())<=5);QVERIFY(qAbs(expected.height()-actual.height())<=5);
            const auto geometry=settings.value(s("test/floatingGeometry")).toRect();const auto actualGeometry=information->floatingDockContainer()->geometry();qInfo()<<"FLOAT"<<geometry<<actualGeometry;QVERIFY((geometry.topLeft()-actualGeometry.topLeft()).manhattanLength()<=4);QCOMPARE(geometry.size(),actualGeometry.size());QVERIFY(qAbs(history->autoHideDockContainer()->width()-275)<=5);
            QCOMPARE(window.canvas()->color,QColor(s("#284f73")));QCOMPARE(window.canvas()->backgroundColor,QColor(s("#e5d8bc")));capture(window,s("session-after-restart"));
            // Closing and reopening keeps the group; home must not erase it.
            properties->toggleView(false);manager->showPanel(s("properties-dock"));QCOMPARE(properties->dockAreaWidget(),brush->dockAreaWidget());brush->setAsCurrentTab();
            auto *home=window.findChild<QToolButton *>(s("workspace-home"));QVERIFY(home);home->click();QTest::qWait(100);auto *resume=window.findChild<QPushButton *>(s("welcome-resume"));QVERIFY(resume);resume->click();QTest::qWait(150);QVERIFY(history->autoHideDockContainer()->isVisible());QVERIFY(information->floatingDockContainer()->isVisible());
        }
        QVERIFY(window.close());QTest::qWait(50);
    }

    void exclusiveFlyoutsFollowRailAndRestore(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1360,860);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));scene(window);QTest::qWait(200);
        auto *manager=window.findChild<PanelWorkspace *>();QVERIFY(manager);auto *adjustments=manager->findDockWidget(s("adjustments-dock")),*properties=manager->findDockWidget(s("properties-dock")),*history=manager->findDockWidget(s("history-dock"));QVERIFY(adjustments&&properties&&history);const auto original=manager->layoutState();
        manager->showPanel(s("adjustments-dock"));QTRY_VERIFY(adjustments->autoHideDockContainer()->isVisible());
        properties->setAutoHide(true,ads::SideBarRight);manager->showPanel(s("properties-dock"));QTRY_VERIFY(properties->autoHideDockContainer()->isVisible());QVERIFY(adjustments->autoHideDockContainer()->isHidden());
        QTest::mouseClick(adjustments->autoHideDockContainer()->autoHideTab(),Qt::LeftButton);QTRY_VERIFY(adjustments->autoHideDockContainer()->isVisible());QVERIFY(properties->autoHideDockContainer()->isHidden());
        QVERIFY(manager->restoreLayout(original));QTRY_VERIFY(!properties->isAutoHide());manager->showPanel(s("adjustments-dock"));QTRY_VERIFY(adjustments->autoHideDockContainer()->isVisible());
        const auto followsRail=[&]{auto *popup=adjustments->autoHideDockContainer();auto *bar=manager->autoHideSideBar(ads::SideBarRight);if(!popup||!popup->isVisible()||!bar->property("interiorRail").toBool())return false;const QRect fixedPanel(properties->dockAreaWidget()->mapTo(manager,QPoint()),properties->dockAreaWidget()->size());auto *grip=manager->findChild<QWidget *>(s("panel-column-resize"));auto *column=grip?qobject_cast<QSplitter *>(grip->property("splitter").value<QObject *>()):nullptr;return column&&bar->x()==column->handle(1)->mapTo(manager,QPoint()).x()+4&&popup->geometry().right()+1==bar->geometry().left()&&!popup->geometry().intersects(fixedPanel);};
        QTRY_VERIFY(followsRail());QTest::mouseClick(window.canvas(),Qt::LeftButton,Qt::NoModifier,QPoint(25,25));QVERIFY(adjustments->autoHideDockContainer()->isVisible());
        auto *columnGrip=manager->findChild<QWidget *>(s("panel-column-resize"));QVERIFY(columnGrip);auto *splitter=qobject_cast<QSplitter *>(columnGrip->property("splitter").value<QObject *>());QVERIFY(splitter);const auto sizes=splitter->sizes();const int total=sizes[0]+sizes[1];
        adjustments->autoHideDockContainer()->setSize(360);const int preferred=adjustments->autoHideDockContainer()->width();
        splitter->setSizes({total-520,520});QTRY_VERIFY(followsRail());splitter->setSizes({total-300,300});QTRY_VERIFY(followsRail());QCOMPARE(adjustments->autoHideDockContainer()->width(),preferred);
        auto *bar=manager->autoHideSideBar(ads::SideBarRight);auto *railGrip=bar->findChild<QWidget *>(s("rail-resize-grip"));QVERIFY(railGrip);const int oldWidth=bar->width();const QPoint start=railGrip->mapToGlobal(railGrip->rect().center()),finish=start-QPoint(48,0);
        QTest::mousePress(railGrip,Qt::LeftButton,Qt::NoModifier,railGrip->rect().center());QMouseEvent move(QEvent::MouseMove,railGrip->mapFromGlobal(finish),finish,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(railGrip,&move);QTest::mouseRelease(railGrip,Qt::LeftButton,Qt::NoModifier,railGrip->mapFromGlobal(finish));QTRY_VERIFY(bar->width()>oldWidth);QTRY_VERIFY(followsRail());
        // Repair older saved layouts that contain several expanded panels on one rail.
        auto saved=QJsonDocument::fromJson(manager->layoutState()).object();saved[s("expandedPanels")]=QJsonArray{s("adjustments-dock"),s("history-dock")};QVERIFY(manager->restoreLayout(QJsonDocument(saved).toJson(QJsonDocument::Compact)));QTRY_VERIFY(history->autoHideDockContainer()->isVisible());QVERIFY(adjustments->autoHideDockContainer()->isHidden());
        manager->showPanel(s("adjustments-dock"));QTRY_VERIFY(followsRail());QVERIFY(history->autoHideDockContainer()->isHidden());
        // Changing from an interior to an outer rail must also refresh its anchor.
        auto *canvas=manager->findDockWidget(s("canvas-dock"));QVERIFY(canvas);canvas->setFloating();QTRY_VERIFY(!manager->autoHideSideBar(ads::SideBarRight)->property("interiorRail").toBool());manager->showPanel(s("adjustments-dock"));QTRY_COMPARE(adjustments->autoHideDockContainer()->geometry().right(),manager->contentRect().right());
        QVERIFY(manager->restoreLayout(original));QTRY_VERIFY(!canvas->isInFloatingContainer());manager->showPanel(s("adjustments-dock"));QTRY_VERIFY(followsRail());QVERIFY(properties->isVisible());capture(window,s("exclusive-flyout-final"));
    }
    void persistentFlyoutAndColumnResize(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1360,860);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));scene(window);QTest::qWait(200);
        auto *manager=window.findChild<PanelWorkspace *>();QVERIFY(manager);auto *history=manager->findDockWidget(s("history-dock"));auto *properties=manager->findDockWidget(s("properties-dock"));auto *bar=manager->autoHideSideBar(ads::SideBarRight);
        auto *tab=bar->tab(0);QTest::mouseClick(tab,Qt::LeftButton);QTRY_VERIFY(history->autoHideDockContainer()->isVisible());
        QTest::mouseClick(window.canvas(),Qt::LeftButton,Qt::NoModifier,QPoint(25,25));QVERIFY(history->autoHideDockContainer()->isVisible());QTest::mouseClick(properties->widget(),Qt::LeftButton,Qt::NoModifier,QPoint(20,20));QVERIFY(history->autoHideDockContainer()->isVisible());
        capture(window,s("flyout-stays-open"));QTest::mouseClick(tab,Qt::LeftButton);QTRY_VERIFY(!history->autoHideDockContainer()->isVisible());
        auto *grip=manager->findChild<QWidget *>(s("panel-column-resize"));QVERIFY(grip&&grip->isVisible());QVERIFY(grip->width()>=8);auto *splitter=qobject_cast<QSplitter *>(grip->property("splitter").value<QObject *>());QVERIFY(splitter);
        auto sizes=splitter->sizes();const int total=sizes[0]+sizes[1];splitter->setSizes({total-520,520});QTest::qWait(50);const int wide=properties->dockAreaWidget()->width();QVERIFY(wide>450);
        const auto start=grip->mapToGlobal(grip->rect().center());QTest::mousePress(grip,Qt::LeftButton,Qt::NoModifier,grip->rect().center());
        const auto destination=start+QPoint(230,0);QMouseEvent move(QEvent::MouseMove,grip->mapFromGlobal(destination),destination,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(grip,&move);QTest::mouseRelease(grip,Qt::LeftButton,Qt::NoModifier,grip->mapFromGlobal(destination));QTest::qWait(100);
        const int narrow=properties->dockAreaWidget()->width();qInfo()<<"Column width"<<wide<<"->"<<narrow;QVERIFY(narrow<wide-150);QVERIFY(narrow<=330);capture(window,s("column-narrow"));
        const auto state=manager->layoutState();manager->saveCurrent();window.resize(window.width()+100,window.height());QTest::qWait(100);QVERIFY(qAbs(properties->dockAreaWidget()->width()-narrow)<=5);
        splitter->setSizes({total-500,500});QVERIFY(manager->restoreLayout(state));QTest::qWait(100);QVERIFY(qAbs(properties->dockAreaWidget()->width()-narrow)<=5);
    }
    void lifecycleAndPersistence(){
        QTemporaryDir profile;QByteArray saved;QStringList original;
        {
            MainWindow window(nullptr,profile.path());window.resize(1360,860);window.show();window.raise();window.activateWindow();QVERIFY(QTest::qWaitForWindowExposed(&window));scene(window);QTest::qWait(400);
            auto *manager=window.findChild<PanelWorkspace *>();QVERIFY(manager);QCOMPARE(manager->dockWidgetsMap().size(),14);QVERIFY(manager->findDockWidget(s("histogram-dock")));QVERIFY(manager->findDockWidget(s("navigator-dock")));
            auto *properties=manager->findDockWidget(s("properties-dock"));auto *brush=manager->findDockWidget(s("brush-dock"));auto *history=manager->findDockWidget(s("history-dock"));QVERIFY(properties&&brush&&history);auto *content=properties->widget();
            
            capture(window,s("01-docked"));
            QVERIFY(history->isAutoHide());auto *rail=manager->autoHideSideBar(ads::SideBarRight);auto *tab=rail->tab(0);QVERIFY(tab);QTest::mouseClick(tab,Qt::LeftButton);QTRY_VERIFY(history->autoHideDockContainer()->isVisible());QVERIFY(history->autoHideDockContainer()->geometry().right()<rail->geometry().left());QVERIFY(properties->isVisible());capture(window,s("02-icon-panel"));QTest::mouseClick(tab,Qt::LeftButton);QTRY_VERIFY(!history->autoHideDockContainer()->isVisible());
            manager->addDockWidgetTabToArea(brush,properties->dockAreaWidget());brush->setAsCurrentTab();QCOMPARE(brush->dockAreaWidget(),properties->dockAreaWidget());
            properties->setFloating();QTRY_VERIFY(properties->isFloating());auto *floating=properties->floatingDockContainer();QVERIFY(floating);floating->resize(390,520);floating->move(window.pos()+QPoint(350,160));QTest::qWait(100);QCOMPARE(properties->widget(),content);capture(*floating,s("03-floating-properties"));
            manager->addDockWidgetTabToArea(history,properties->dockAreaWidget());QVERIFY(history->isInFloatingContainer());history->setAsCurrentTab();QCOMPARE(history->dockAreaWidget(),properties->dockAreaWidget());capture(*floating,s("04-floating-group"));
            properties->toggleView(false);QVERIFY(properties->isClosed());manager->showPanel(s("properties-dock"));QVERIFY(!properties->isClosed());QCOMPARE(properties->widget(),content);
            auto *splitter=manager->findChild<QSplitter *>();QVERIFY(splitter);auto sizes=splitter->sizes();if(sizes.size()>1){sizes[0]+=40;sizes[1]=std::max(100,sizes[1]-40);splitter->setSizes(sizes);}
            floating->move(-12000,-12000);manager->recoverFloatingWindows();QVERIFY(window.screen()->availableGeometry().intersects(floating->frameGeometry()));
            for(auto *dock:history->dockAreaWidget()->dockWidgets())original.append(dock->objectName());saved=manager->layoutState();manager->saveCurrent();
            auto *workspaces=window.findChild<QMenu *>(s("panel-workspaces-menu"));QVERIFY(workspaces);QTimer::singleShot(0,&window,[]{auto *dialog=qobject_cast<QInputDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->setTextValue(QStringLiteral("修图工作区"));dialog->accept();});for(auto *entry:workspaces->actions())if(entry->text()==QStringLiteral("新建工作区…")){entry->trigger();break;}
            QVERIFY(!manager->restoreLayout("invalid"));QCOMPARE(properties->widget(),content);QVERIFY(history->isInFloatingContainer());
        }
        {
            MainWindow reopened(nullptr,profile.path());reopened.show();QVERIFY(QTest::qWaitForWindowExposed(&reopened));QTest::qWait(250);auto *manager=reopened.findChild<PanelWorkspace *>();QVERIFY(manager);auto *history=manager->findDockWidget(s("history-dock"));QVERIFY(history->isInFloatingContainer());QStringList actual;for(auto *dock:history->dockAreaWidget()->dockWidgets())actual.append(dock->objectName());QCOMPARE(actual,original);QVERIFY(manager->restoreLayout(saved));bool workspaceFound=false;for(auto *entry:reopened.findChild<QMenu *>(s("panel-workspaces-menu"))->actions())if(entry->text()==QStringLiteral("修图工作区")){workspaceFound=true;entry->trigger();break;}QVERIFY(workspaceFound);manager->resetLayout();QVERIFY(history->isAutoHide());QVERIFY(!manager->findDockWidget(s("properties-dock"))->isInFloatingContainer());capture(reopened,s("05-reset"));
        }
    }
    void dragAndColumn(){
        MainWindow window;window.resize(1360,860);window.show();window.raise();window.activateWindow();QVERIFY(QTest::qWaitForWindowExposed(&window));scene(window);QTest::qWait(350);auto *manager=window.findChild<PanelWorkspace *>();auto *properties=manager->findDockWidget(s("properties-dock"));auto *brush=manager->findDockWidget(s("brush-dock"));
        // Exercise the real drag/drop handlers, not just the docking API.
        drag(properties->tabWidget(),brush->tabWidget()->mapToGlobal(brush->tabWidget()->rect().center()));
        QTRY_COMPARE(properties->dockAreaWidget(),brush->dockAreaWidget());capture(window,s("06-drag-grouped"));
        auto *groupGrip=brush->dockAreaWidget()->titleBar()->findChild<QWidget *>(s("panel-group-grip"));QVERIFY(groupGrip);drag(groupGrip,window.mapToGlobal(QPoint(520,40)));QTRY_VERIFY(brush->isInFloatingContainer());QVERIFY(properties->isInFloatingContainer());QCOMPARE(properties->dockAreaWidget(),brush->dockAreaWidget());capture(*brush->floatingDockContainer(),s("06b-drag-floating-group"));
        auto *swatches=manager->findDockWidget(s("swatches-dock"));swatches->setAsCurrentTab();QTest::qWait(80);groupGrip=brush->dockAreaWidget()->titleBar()->findChild<QWidget *>(s("panel-group-grip"));drag(groupGrip,swatches->tabWidget()->mapToGlobal(swatches->tabWidget()->rect().center()));QTRY_COMPARE(brush->dockAreaWidget(),swatches->dockAreaWidget());
        auto *collapse=brush->dockAreaWidget()->titleBar()->button(ads::TitleBarButtonAutoHide);QVERIFY(collapse);QTest::mouseClick(collapse,Qt::LeftButton);QTRY_VERIFY(properties->isAutoHide());QVERIFY(brush->isAutoHide());capture(window,s("07-column-collapsed"));
        auto *bar=manager->autoHideSideBar(ads::SideBarRight);auto *expand=bar->findChild<QToolButton *>(s("rail-expand"));QVERIFY(expand);QTest::mouseClick(expand,Qt::LeftButton);QTRY_VERIFY(!properties->isAutoHide());QCOMPARE(properties->dockAreaWidget(),brush->dockAreaWidget());capture(window,s("08-column-expanded"));
        manager->resetLayout();QTest::qWait(100);
        drag(properties->tabWidget(),bar->mapToGlobal(QPoint(bar->width()/2,bar->height()-80)));capture(window,s("08a-rail-drop-result"));QTRY_VERIFY(properties->isAutoHide());manager->showPanel(s("properties-dock"));QTRY_VERIFY(properties->autoHideDockContainer()->isVisible());QVERIFY(properties->autoHideDockContainer()->geometry().right()<bar->geometry().left());capture(window,s("08b-drag-to-rail"));
        manager->resetLayout();QTest::qWait(100);manager->togglePanels();QVERIFY(properties->isClosed());manager->togglePanels();QVERIFY(!properties->isClosed());QTest::qWait(100);auto *grip=bar->findChild<QWidget *>(s("rail-resize-grip"));QVERIFY(grip);const auto end=grip->mapToGlobal(grip->rect().center())-QPoint(90,0);drag(grip,end);QVERIFY(bar->width()>=100);QVERIFY(!bar->tab(0)->text().isEmpty());capture(window,s("09-icon-labels"));
    }
};
QTEST_MAIN(PanelWorkspaceTests)
#include "panel-workspace-tests.moc"
