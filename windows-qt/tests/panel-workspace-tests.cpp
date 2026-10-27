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
        QTest::mouseRelease(receiver,Qt::LeftButton,Qt::NoModifier,receiver->mapFromGlobal(destination));QTest::qWait(200);
    }
private slots:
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
            auto *manager=window.findChild<PanelWorkspace *>();QVERIFY(manager);QCOMPARE(manager->dockWidgetsMap().size(),11);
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
        auto *swatches=manager->findDockWidget(s("swatches-dock"));groupGrip=brush->dockAreaWidget()->titleBar()->findChild<QWidget *>(s("panel-group-grip"));drag(groupGrip,swatches->tabWidget()->mapToGlobal(swatches->tabWidget()->rect().center()));QTRY_COMPARE(brush->dockAreaWidget(),swatches->dockAreaWidget());
        auto *collapse=brush->dockAreaWidget()->titleBar()->findChild<QToolButton *>(s("panel-column-collapse"));QVERIFY(collapse);QTest::mouseClick(collapse,Qt::LeftButton);QTRY_VERIFY(properties->isAutoHide());QVERIFY(brush->isAutoHide());capture(window,s("07-column-collapsed"));
        auto *bar=manager->autoHideSideBar(ads::SideBarRight);auto *expand=bar->findChild<QToolButton *>(s("rail-expand"));QVERIFY(expand);QTest::mouseClick(expand,Qt::LeftButton);QTRY_VERIFY(!properties->isAutoHide());QCOMPARE(properties->dockAreaWidget(),brush->dockAreaWidget());capture(window,s("08-column-expanded"));
        manager->resetLayout();QTest::qWait(100);
        drag(properties->tabWidget(),bar->mapToGlobal(QPoint(bar->width()/2,bar->height()-80)));capture(window,s("08a-rail-drop-result"));QTRY_VERIFY(properties->isAutoHide());manager->showPanel(s("properties-dock"));QTRY_VERIFY(properties->autoHideDockContainer()->isVisible());QVERIFY(properties->autoHideDockContainer()->geometry().right()<bar->geometry().left());capture(window,s("08b-drag-to-rail"));
        manager->resetLayout();QTest::qWait(100);manager->togglePanels();QVERIFY(properties->isClosed());manager->togglePanels();QVERIFY(!properties->isClosed());QTest::qWait(100);auto *grip=bar->findChild<QWidget *>(s("rail-resize-grip"));QVERIFY(grip);const auto end=grip->mapToGlobal(grip->rect().center())-QPoint(90,0);drag(grip,end);QVERIFY(bar->width()>=100);QVERIFY(!bar->tab(0)->text().isEmpty());capture(window,s("09-icon-labels"));
    }
};
QTEST_MAIN(PanelWorkspaceTests)
#include "panel-workspace-tests.moc"
