#include "ui/main-window.h"
#include "ui/editor-theme.h"
#include "interop/psd-store.h"
#include "domain/artboards.h"
#include "render/compositor.h"
#include <DockWidget.h>
#include <FloatingDockContainer.h>
#include "persistence/project-store.h"
#include "ui/panel-workspace.h"
#include <QDialog>
#include <QPushButton>
#include <QtTest>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QDir>
#include <QAction>
#include <QToolButton>
#include <QMenuBar>
#include <QWheelEvent>
#include <QListWidget>
#include <QSettings>
#include <QCryptographicHash>
#include <QScrollBar>
using namespace compositor;
static QString s(const char *v){return QString::fromLatin1(v);}
class HomePerformanceTests:public QObject {
    Q_OBJECT
    QString output=qEnvironmentVariable("COMPOSITOR_PERF_OUTPUT");
    static void mouse(CanvasView *v,QEvent::Type type,QPointF at,Qt::MouseButtons buttons){QMouseEvent event(type,at,v->mapToGlobal(at.toPoint()),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,buttons,Qt::NoModifier);QCoreApplication::sendEvent(v,&event);}
    QJsonObject measure(MainWindow &window,const QString &name){
        auto *v=window.canvas();if(!v)qFatal("No canvas after addDocument");v->tool=s("move");const bool defaults=name.endsWith(s("defaults"));v->showTransform=defaults;v->autoSelect=defaults;v->snappingEnabled=defaults;window.refresh();QTest::qWait(100);QElapsedTimer wait;wait.start();while(!v->effectsReady()&&wait.elapsed()<90000)QTest::qWait(20);
        auto *surface=v->findChild<QWidget *>(s("native-gpu-surface"));QPointF start(v->width()/2.,v->height()/2.);QJsonArray samples;int changedFrames=0;QImage previous=v->grab().toImage();QElapsedTimer timer;timer.start();mouse(v,QEvent::MouseButtonPress,start,Qt::LeftButton);double press=timer.nsecsElapsed()/1e6;QJsonArray workerMs;const auto completedBefore=v->property("previewCompleted").toInt();
        for(int i=1;i<=18;++i){timer.restart();mouse(v,QEvent::MouseMove,start+QPointF(i*3,i),Qt::LeftButton);v->repaint();if(surface)surface->repaint();const auto ms=timer.nsecsElapsed()/1e6;samples.append(ms);QTest::qWait(17);const auto current=v->grab().toImage();workerMs.append(v->property("lastPreviewWorkMs").toDouble());if(current!=previous)++changedFrames;previous=current;QCoreApplication::processEvents(QEventLoop::AllEvents,1);}
        const int completedDuringGesture=v->property("previewCompleted").toInt()-completedBefore;mouse(v,QEvent::MouseButtonRelease,start+QPointF(54,18),Qt::NoButton);QTest::qWait(50);wait.restart();while(!v->effectsReady()&&wait.elapsed()<90000)QTest::qWait(20);window.grab().save(output+s("/")+name+s(".png"));const bool ready=v->effectsReady();qInfo()<<"DRAG-RESULT"<<name<<"frames"<<changedFrames<<"undo"<<v->document()->canUndo()<<"transaction"<<v->document()->inTransaction()<<"revision"<<v->document()->revision()<<"current"<<(window.canvas()==v);if(changedFrames==0)qFatal("Drag did not update the material");if(!v->document()->canUndo())qFatal("Drag did not create an edit: %s",qPrintable(name));v->document()->undo();window.refresh();
        return {{s("name"),name},{s("previewCompletedDuringGesture"),completedDuringGesture},{s("workerMs"),workerMs},{s("pressMs"),press},{s("dragEventAndPaintMs"),samples},{s("changedFrames"),changedFrames},{s("ready"),ready},{s("backend"),v->renderBackend()}};
    }
private slots:
    void recentGridSettlesWithoutRepaintLoop(){
        QTemporaryDir profile;QStringList paths;QDir().mkpath(profile.path()+s("/thumbnails"));
        for(int i=0;i<3;++i){const auto path=profile.filePath(QStringLiteral("synthetic-%1.bmp").arg(i));QImage image(320,200,QImage::Format_RGB32);image.fill(QColor::fromHsv(i*100,150,200));QVERIFY(image.save(path));paths.append(path);const auto hash=QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(),QCryptographicHash::Sha256).toHex());QVERIFY(image.save(profile.path()+s("/thumbnails/")+hash+s(".png")));}
        {QSettings settings(profile.filePath(s("native-settings.ini")),QSettings::IniFormat);settings.setValue(s("recentProjects"),paths);settings.sync();}
        MainWindow window(nullptr,profile.path());window.resize(1442,920);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));auto *list=window.findChild<QListWidget *>(s("welcome-recents"));QVERIFY(list);QCOMPARE(list->count(),3);
        class Events:public QObject {public:int paints=0,resizes=0,layouts=0;QSet<QSize> sizes;bool eventFilter(QObject *object,QEvent *event)override{if(event->type()==QEvent::Paint)++paints;if(event->type()==QEvent::Resize){++resizes;if(auto *widget=qobject_cast<QWidget *>(object))sizes.insert(widget->size());}if(event->type()==QEvent::LayoutRequest)++layouts;return false;}} events;
        list->installEventFilter(&events);list->viewport()->installEventFilter(&events);QTest::qWait(350);events.paints=events.resizes=events.layouts=0;events.sizes.clear();QTest::qWait(900);
        qInfo()<<"HOME_IDLE"<<events.paints<<events.resizes<<events.layouts<<events.sizes<<list->gridSize()<<list->viewport()->size()<<list->verticalScrollBar()->maximum();
        qInfo()<<"HOME_RECTS"<<list->visualItemRect(list->item(0))<<list->visualItemRect(list->item(1))<<list->visualItemRect(list->item(2));QVERIFY2(list->visualItemRect(list->item(0)).top()==list->visualItemRect(list->item(2)).top(),"Third card wraps although the grid reserves three columns");
        QVERIFY2(events.resizes<=2,"Recent grid keeps resizing while idle");QVERIFY2(events.paints<=4,"Recent grid keeps repainting while idle");
        for(int width:{1220,1225,1230,1240,1250,1420,1429,1430,1442,1458,1540,1550}){window.resize(width,920);QTest::qWait(80);const int columns=std::clamp((list->viewport()->width()-1)/290,1,4);const auto first=list->visualItemRect(list->item(0));for(int i=0;i<list->count();++i)QCOMPARE(list->visualItemRect(list->item(i)).top(),first.top()+(i/columns)*list->gridSize().height());}QTest::qWait(350);events.paints=events.resizes=events.layouts=0;QTest::qWait(600);qInfo()<<"HOME_RESIZED_IDLE"<<events.paints<<events.resizes<<events.layouts;QVERIFY(events.resizes<=2);QVERIFY(events.paints<=4);
    }
    void homeAndToolRules(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1600,900);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));QTest::qWait(80);QVERIFY(!window.canvas());auto *tabs=window.findChild<QTabWidget *>(s("document-tabs"));QCOMPARE(tabs->count(),0);auto *home=window.findChild<QWidget *>(s("empty-workspace"));QVERIFY(home&&home->isVisible());QVERIFY(!window.menuBar()->isVisible());
        bool opened=false;QTimer::singleShot(80,&window,[&]{if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())){opened=dialog->objectName()==s("new-document-dialog");dialog->reject();}});QTest::keyClick(home,Qt::Key_N,Qt::ControlModifier);QVERIFY(opened);QCOMPARE(tabs->count(),0);
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({600,400},pool);QImage ink(120,100,QImage::Format_RGBA8888);ink.fill(Qt::red);snapshot.layers[0].pixels=TiledImage::fromImage(ink,pool);snapshot.layers[0].properties[s("x")]=180;snapshot.layers[0].properties[s("y")]=120;window.addDocument(snapshot,false);auto *v=window.canvas();QVERIFY(v);QTest::qWait(180);v->actualSize();QTest::qWait(180);QVERIFY(!home->isVisible());QVERIFY(window.menuBar()->isVisible());const auto before=ProjectStore::metadata(v->document()->snapshot());
        QTest::mouseClick(v,Qt::LeftButton,Qt::NoModifier,((QPointF(-30,150)-v->documentPoint({}))*v->zoom()).toPoint());QVERIFY(v->showTransform);QVERIFY(!v->transformControlsVisible());QCOMPARE(ProjectStore::metadata(v->document()->snapshot()),before);v->document()->selectLayer(v->document()->snapshot().activeId());window.refresh();QVERIFY(v->transformControlsVisible());
        const auto screen=[&](QPointF point){return (point-v->documentPoint({}))*v->zoom();};v->snappingEnabled=false;const auto start=screen({240,170});mouse(v,QEvent::MouseButtonPress,start,Qt::LeftButton);mouse(v,QEvent::MouseMove,start+QPointF(30,20),Qt::LeftButton);mouse(v,QEvent::MouseButtonRelease,start+QPointF(30,20),Qt::NoButton);QVERIFY(v->document()->canUndo());QVERIFY(v->document()->undo());QCOMPARE(ProjectStore::metadata(v->document()->snapshot()),before);window.refresh();
        const auto zoom=v->zoom();const auto point=v->documentPoint({200,200});QWheelEvent scroll(QPointF(200,200),v->mapToGlobal(QPoint(200,200)),{},QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(v,&scroll);QCOMPARE(v->zoom(),zoom);QTRY_VERIFY_WITH_TIMEOUT(v->documentPoint({200,200})!=point&&v->effectsReady(),5000);QWheelEvent scale(QPointF(200,200),v->mapToGlobal(QPoint(200,200)),{},QPoint(120,0),Qt::NoButton,Qt::AltModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(v,&scale);QTRY_VERIFY_WITH_TIMEOUT(v->zoom()>zoom&&v->effectsReady()&&!v->interacting(),5000);
        auto *panels=window.findChild<PanelWorkspace *>();auto *floatingDock=panels->findDockWidget(s("properties-dock"));floatingDock->setFloating();QTest::qWait(80);auto *floating=floatingDock->floatingDockContainer();QVERIFY(floating&&floating->isVisible());const auto layout=panels->layoutState();QTest::mouseClick(window.findChild<QToolButton *>(s("workspace-home")),Qt::LeftButton);QVERIFY(home->isVisible());QVERIFY(!floating->isVisible());QCOMPARE(tabs->count(),1);QTest::mouseClick(home->findChild<QPushButton *>(s("welcome-resume")),Qt::LeftButton);QVERIFY(!home->isVisible());QCOMPARE(window.canvas(),v);QVERIFY(floatingDock->floatingDockContainer()->isVisible());QVERIFY(!floatingDock->isClosed());QTest::qWait(160);const auto restored=window.findChild<PanelWorkspace *>()->layoutState();if(!output.isEmpty()){QDir().mkpath(output);for(const auto &entry:{qMakePair(s("layout-before.json"),layout),qMakePair(s("layout-after.json"),restored)}){QFile file(output+s("/")+entry.first);if(file.open(QIODevice::WriteOnly))file.write(entry.second);}}QCOMPARE(QJsonDocument::fromJson(restored).object().value(s("docks")),QJsonDocument::fromJson(layout).object().value(s("docks")));
        auto boards=blankDocument({600,400},pool);const auto boardId=createArtboard(boards,QRect(0,0,600,400),s("#ffffff"));window.addDocument(boards,false);v=window.canvas();v->tool=s("move");v->showTransform=true;QTest::qWait(180);const auto boardBefore=ProjectStore::metadata(v->document()->snapshot());const QPointF center(v->width()/2.,v->height()/2.);mouse(v,QEvent::MouseButtonPress,center,Qt::LeftButton);mouse(v,QEvent::MouseMove,center+QPointF(30,20),Qt::LeftButton);mouse(v,QEvent::MouseButtonRelease,center+QPointF(30,20),Qt::NoButton);QCOMPARE(ProjectStore::metadata(v->document()->snapshot()),boardBefore);QVERIFY(!v->document()->canUndo());
        v->tool=s("artboard");mouse(v,QEvent::MouseButtonPress,center,Qt::LeftButton);mouse(v,QEvent::MouseMove,center+QPointF(30,20),Qt::LeftButton);QVERIFY(v->document()->inTransaction());v->cancelGesture();QCOMPARE(ProjectStore::metadata(v->document()->snapshot()),boardBefore);
    }
    void realPsdColor(){
        const auto path=qEnvironmentVariable("COMPOSITOR_PERF_PSD");if(path.isEmpty()||output.isEmpty())QSKIP("Set PSD and output");QDir().mkpath(output);auto pool=std::make_shared<PagePool>();auto loaded=PsdStore::load(path,pool,{},{},{},true);QVERIFY(!loaded.preview.isNull());const QRect area({},loaded.snapshot.size());auto actual=renderTiled(loaded.snapshot,area,pool);quint64 sum=0,count=0;int maximum=0;
        for(int row=0;row<area.height();row+=64){const QRect patch(0,row,area.width(),std::min(64,area.height()-row));const auto a=actual.region(patch).convertToFormat(QImage::Format_RGBA8888),b=loaded.preview.region(patch).convertToFormat(QImage::Format_RGBA8888);for(int y=0;y<patch.height();++y){const auto *pa=a.constScanLine(y),*pb=b.constScanLine(y);for(int x=0;x<patch.width();++x)for(int c=0;c<3;++c){const int delta=std::abs(pa[x*4+c]-pb[x*4+c]);sum+=delta;++count;maximum=std::max(maximum,delta);}}}
        const double mean=double(sum)/count;QFile file(output+s("/color.json"));QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(QJsonObject{{s("rgbMeanAbsoluteError"),mean},{s("maximum"),maximum},{s("width"),area.width()},{s("height"),area.height()}}).toJson());QVERIFY2(mean<=.044,qPrintable(QString::number(mean,'g',15)));QVERIFY(maximum<=4);
    }
    void interactionMeasurement(){
        if(output.isEmpty())QSKIP("Set COMPOSITOR_PERF_OUTPUT");QDir().mkpath(output);QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1600,900);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));QTest::qWait(80);window.grab().save(output+s("/startup.png"));QJsonArray results;
        auto pool=std::make_shared<PagePool>();auto blank=blankDocument({3508,4961},pool);QImage material(700,550,QImage::Format_RGBA8888);material.fill(QColor(s("#b89369")));Layer layer{baseLayer(s("raster"),QStringLiteral("拖动素材")),TiledImage::fromImage(material,pool),{}};layer.properties[s("x")]=1400;layer.properties[s("y")]=1900;blank.properties[s("activeId")]=layer.id();blank.layers.push_back(layer);window.addDocument(blank,false,{},s("A3"));results.append(measure(window,s("a3")));
        auto white=blank;white.layers[0].properties=baseLayer(s("fill"),s("White"));white.layers[0].properties[s("width")]=3508;white.layers[0].properties[s("height")]=4961;white.layers[0].properties[s("fill")]=QJsonObject{{s("kind"),s("solid")},{s("color"),s("#ffffff")},{s("alpha"),1},{s("color2"),s("#ffffff")},{s("angle"),0},{s("scale"),100},{s("pattern"),s("checker")}};white.layers[0].pixels={};Layer group{baseLayer(s("group"),s("Group")),{},{}};group.properties[s("collapsed")]=false;white.layers[1].properties[s("parentId")]=group.id();white.layers.push_back(group);white.properties[s("activeId")]=group.id();window.addDocument(white,false,{},s("White A3 group"));results.append(measure(window,s("a3-white-group")));
        const auto psd=qEnvironmentVariable("COMPOSITOR_PERF_PSD");if(!psd.isEmpty()){QElapsedTimer timer;timer.start();window.openPath(psd);auto *before=window.canvas();while(window.canvas()==before&&timer.elapsed()<120000)QTest::qWait(30);QVERIFY(window.canvas()!=before);const double openMs=timer.nsecsElapsed()/1e6;auto doc=window.canvas()->document();for(const auto &item:doc->snapshot().layers)if(item.properties.contains(s("smartObject"))){doc->selectLayer(item.id());break;}auto result=measure(window,s("real-psd"));result[s("parseAndCreateDocumentMs")]=openMs;results.append(result);results.append(measure(window,s("real-psd-defaults")));QTest::qWait(80);QTest::mouseClick(window.findChild<QToolButton *>(s("workspace-home")),Qt::LeftButton);QTest::qWait(80);window.grab().save(output+s("/home-recent.png"));}
        QFile file(output+s("/measurement.json"));QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(results).toJson());
    }
};
QTEST_MAIN(HomePerformanceTests)
#include "home-performance-tests.moc"
