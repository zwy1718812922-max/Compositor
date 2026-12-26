#include "ui/panel-workspace.h"
#include "ui/production.h"
#include "ui/studio-update.h"
#include "ui/studio-language.h"
#include "domain/shapes.h"
#include "persistence/project-cache.h"
#include <QJsonDocument>
#include <QBuffer>
#include "render/studio-path.h"
#include "render/adaptive-upscale.h"
#include "domain/artboards.h"
#include "raster/liquify.h"
#include "platform/cloud-ai.h"
#include "interop/psd-store.h"
#include "render/text-layout.h"
#include "domain/affine.h"
#include "persistence/project-store.h"
#include <DockWidget.h>
#include <DockAreaWidget.h>
#include <AutoHideDockContainer.h>
#include <AutoHideSideBar.h>
#include <AutoHideTab.h>
#include <FloatingDockContainer.h>
#include "ui/brush-library.h"
#include "fill-ui-reference.h"
#include "ui/main-window.h"
#include "ui/editor-number.h"
#include "ui/editor-theme.h"
#include "render/compositor.h"
#include "render/gpu-compositor.h"
#include "interop/image-export.h"
#include "ui/filter-dialog.h"
#include "ui/fill-dialog.h"
#include "ui/ai-setup-dialog.h"
#include "ui/beauty-dialog.h"
#include "ui/layer-inspector.h"
#include "ui/histogram-panel.h"
#include "ui/navigator-panel.h"
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include "ui/quick-adjust-dialog.h"
#include "ui/color-picker.h"
#include "ui/geometry-dialog.h"
#include "domain/guides.h"
#include "domain/artboards.h"
#include "domain/shapes.h"
#include "domain/pixel-commands.h"
#include "platform/translations.h"
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QScopeGuard>
#include <QSemaphore>
#include "persistence/project-store.h"
#include "interop/psd-store.h"
#include "interop/smart-object.h"
#include "render/text-layout.h"
#include "domain/generated/parameter-schema.h"
#include <QSettings>
#include <QThread>
#include <QFontMetricsF>
#include <QFile>
#include <QPushButton>
#include <QToolButton>
#include <QToolBar>
#include <QMessageBox>
#include <QStatusBar>
#include <QProgressBar>
#include <QFontDatabase>
#include <QFontComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QInputMethodEvent>
#include <QInputDialog>
#include <QWheelEvent>
#include <QElapsedTimer>
#include <QMenuBar>
#include <QAction>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTableWidget>
#include <QTimer>
#include <QDialog>
#include <QDockWidget>
#include <QWindow>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QStyledItemDelegate>
#include <QCheckBox>
#include <QColorDialog>
#include <QScreen>
#include <QGraphicsView>
#include <QGraphicsItem>
#include <QMimeData>
#include <QDropEvent>
#include <QDragEnterEvent>
#include <QUrl>
#include <QCryptographicHash>
#include <QtTest>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

using namespace compositor;
static LayerInspector *propertiesInspector(MainWindow &window){auto *manager=window.findChild<PanelWorkspace *>();auto *dock=manager?manager->findDockWidget(QStringLiteral("properties-dock")):nullptr;return dock?dynamic_cast<LayerInspector *>(dock->widget()):nullptr;}
static QByteArray jpegQuantizationTables(const QByteArray &bytes){QByteArray result;int at=2;while(at+4<=bytes.size()){if(uchar(bytes[at++])!=255)return {};while(at<bytes.size()&&uchar(bytes[at])==255)++at;if(at>=bytes.size())return {};const int marker=uchar(bytes[at++]);if(marker==0xda||marker==0xd9)break;if(at+2>bytes.size())return {};const int length=(uchar(bytes[at])<<8)|uchar(bytes[at+1]);if(length<2||at+length>bytes.size())return {};if(marker==0xdb)result.append(bytes.mid(at+2,length-2));at+=length;}return result;}
// Existing editing checks start with a document; startup/Home has its own fixture.
class EditorTestWindow : public MainWindow {
public:
    explicit EditorTestWindow(QWidget *parent=nullptr,const QString &profile={}):MainWindow(parent,profile){addDocument(blankDocument({1280,800},std::make_shared<PagePool>()));}
};
class GuiTests : public QObject {
    Q_OBJECT
    std::unique_ptr<QTranslator> translator_;
    QTemporaryDir qtSettings_;
private slots:
    void derivedShadowPagesKeepMoveOriginAndUndo(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1440,940);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));auto pool=std::make_shared<PagePool>();auto state=blankDocument({400,300},pool);QImage background(400,300,QImage::Format_RGBA8888);background.fill(Qt::white);state.layers[0].pixels=TiledImage::fromImage(background,pool);QImage card(137,145,QImage::Format_RGBA8888);card.fill(QColor(190,80,30,173));Layer layer{baseLayer(QStringLiteral("raster"),QStringLiteral("Fractional card")),TiledImage::fromImage(card,pool),{}};layer.properties[QStringLiteral("x")]=65.25;layer.properties[QStringLiteral("y")]=70.75;layer.properties[QStringLiteral("scale")]=.75;layer.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("dropShadow"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("size"),12},{QStringLiteral("spread"),0},{QStringLiteral("distance"),8},{QStringLiteral("angle"),90},{QStringLiteral("opacity"),.18},{QStringLiteral("color"),QStringLiteral("#845747")},{QStringLiteral("blend"),QStringLiteral("multiply")}}}};const auto id=layer.id();auto lower=layer;lower.properties[QStringLiteral("id")]=QUuid::createUuid().toString(QUuid::WithoutBraces);lower.properties[QStringLiteral("x")]=230.25;lower.properties[QStringLiteral("y")]=95.75;state.layers.push_back(lower);state.layers.push_back(layer);state.properties[QStringLiteral("activeId")]=id;state.selectedLayers={id};window.addDocument(state,false);auto *view=window.canvas();QTRY_VERIFY_WITH_TIMEOUT(view->effectsReady(),10000);view->actualSize();QTRY_VERIFY(view->effectsReady());view->tool=QStringLiteral("move");view->autoSelect=false;view->snappingEnabled=false;view->showTransform=false;
        const auto screen=[&](QPointF p){return ((p-view->documentPoint({}))*view->zoom()).toPoint();};QTRY_COMPARE(view->zoom(),1.);QVERIFY(view->rect().contains(QRect(screen({20,20}),QSize(360,260))));const auto start=screen({100,100});QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,start);QTest::mouseMove(view,start+QPoint(20,10));QTRY_VERIFY_WITH_TIMEOUT(view->property("moveSceneActive").toBool(),10000);QVERIFY(view->property("moveSceneDerivedLayers").toInt()>=2);view->repaint();const QRect area(20,20,360,260);const auto actual=view->grab().toImage().copy(QRect(screen(area.topLeft()),area.size())).convertToFormat(QImage::Format_RGBA8888);const auto expected=renderTiled(view->document()->snapshot(),area,pool).region(QRect({},area.size())).convertToFormat(QImage::Format_RGBA8888);QCOMPARE(actual.size(),expected.size());int difference=0;for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width()*4;++x)difference=std::max(difference,std::abs(int(actual.constScanLine(y)[x])-int(expected.constScanLine(y)[x])));QCOMPARE(difference,0);
        QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,start+QPoint(20,10));QVERIFY(view->document()->canUndo());QVERIFY(view->document()->undo());QCOMPARE(ProjectStore::metadata(view->document()->snapshot()),ProjectStore::metadata(state));
    }
    void nativeProjectSourcePixelReference(){
        const auto path=qEnvironmentVariable("COMPOSITOR_SOURCE_ORACLE");if(path.isEmpty())QSKIP("Set COMPOSITOR_SOURCE_ORACLE to a read-only native project");
        QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto before=QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256);file.close();auto pool=std::make_shared<PagePool>();const auto state=ProjectStore::load(path,pool);SourcePresentationStats stats;const auto actual=renderPresentationSource(state,pool,{},&stats);const auto reference=renderTiled(state,QRect({},state.size()),pool);qInfo()<<"Reference source SHA256"<<reference.pixelHash().toHex()<<"prepared source SHA256"<<actual.pixelHash().toHex()<<"reused"<<stats.reused;QCOMPARE(actual.pixelHash(),reference.pixelHash());QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256),before);
    }
    void selectionTransformPreviewDoesNotAllocateFullMask(){
        auto pool=std::make_shared<PagePool>();auto document=std::make_shared<Document>(blankDocument({16000,16000},pool));CanvasView view(document);view.setSelection(Selection(50,50,15000,15000));const auto before=pool->stats().pages;view.beginSelectionTransform();view.applyTransformValues(10,5,100,100,0);QCOMPARE(pool->stats().pages,before);QVERIFY(!view.selection.sampled());QCOMPARE(view.selection.bounds().topLeft(),QPoint(60,55));view.cancelGesture();QVERIFY(!document->inTransaction());QCOMPARE(view.selection.bounds(),QRect(50,50,15000,15000));
    }
    void largeCameraPublishesBeforeSharpRender(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1200,800);window.show();auto pool=std::make_shared<PagePool>();auto state=blankDocument({8000,4000},pool);QImage patch(512,512,QImage::Format_RGBA8888);patch.fill(Qt::red);state.layers[0].pixels.replaceRegion({3500,1500},patch);window.addDocument(state,false);auto *view=window.canvas();QTRY_VERIFY_WITH_TIMEOUT(view->effectsReady(),30000);const auto metadata=ProjectStore::metadata(view->document()->snapshot());
        const QPointF anchor(view->width()/2.,view->height()/2.);const auto world=view->documentPoint(anchor);const double target=view->zoom()*2.;view->setZoom(target,anchor);QCOMPARE(view->zoom(),target);QVERIFY(QLineF(world,view->documentPoint(anchor)).length()<1e-7);
        QWheelEvent pan(anchor,view->mapToGlobal(anchor),{},QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(view,&pan);QVERIFY(QLineF(world,view->documentPoint(anchor)).length()>1.);
        for(int i=0;i<8;++i){const double next=view->zoom()*1.08;view->setZoom(next,anchor);QCOMPARE(view->zoom(),next);}QTRY_VERIFY_WITH_TIMEOUT(view->effectsReady(),30000);QCOMPARE(ProjectStore::metadata(view->document()->snapshot()),metadata);QVERIFY(!view->document()->canUndo());
        view->tool=QStringLiteral("move");view->autoSelect=false;view->snappingEnabled=false;view->setZoom(view->zoom()*2,anchor);QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,anchor.toPoint());QTest::mouseMove(view,(anchor+QPointF(20,10)).toPoint());QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,(anchor+QPointF(20,10)).toPoint());QVERIFY(view->document()->canUndo());QVERIFY(view->document()->undo());QCOMPARE(ProjectStore::metadata(view->document()->snapshot()),metadata);
    }
    void asynchronousSelectionsCancelAndCommitOnce(){
        Scheduler jobs;auto pool=std::make_shared<PagePool>();auto document=std::make_shared<Document>(blankDocument({1800,1200},pool));CanvasView view(document);view.scheduler=&jobs;view.setSelection(Selection(QRect(100,100,1400,900)));const auto initial=view.selection.region({90,90,40,40});
        view.modifySelection(QStringLiteral("feather"),32);QVERIFY(view.selectionBusy());view.cancelSelection();QTRY_COMPARE_WITH_TIMEOUT(jobs.pending(),0,10000);QCOMPARE(view.selection.region({90,90,40,40}),initial);
        view.modifySelection(QStringLiteral("feather"),8);QTRY_VERIFY_WITH_TIMEOUT(!view.selectionBusy(),10000);QVERIFY(view.selection.sampled());QVERIFY(view.selection.region({98,500,1,1}).pixelColor(0,0).alpha()>0);QVERIFY(document->undo());QCOMPARE(view.selection.region({90,90,40,40}),initial);QVERIFY(document->redo());
        view.quickMask=true;view.resize(700,500);view.show();QVERIFY(QTest::qWaitForWindowExposed(&view));view.update();QTRY_COMPARE_WITH_TIMEOUT(jobs.pending(),0,10000);view.quickMask=false;view.update();QTRY_COMPARE_WITH_TIMEOUT(jobs.pending(),0,10000);
    }
    void asynchronousRetouchPreservesSeparateStrokesAndCancel(){
        Scheduler jobs;auto pool=std::make_shared<PagePool>();auto state=blankDocument({160,120},pool);QImage image(160,120,QImage::Format_RGBA8888);image.fill(Qt::white);{QPainter p(&image);p.fillRect(0,0,50,50,Qt::red);}state.layers[0].pixels=TiledImage::fromImage(image,pool);auto document=std::make_shared<Document>(state);CanvasView view(document);view.scheduler=&jobs;view.resize(400,300);view.show();view.actualSize();view.tool=QStringLiteral("clone");view.retouchNewLayer=false;view.diameter=12;view.hardness=1;view.opacity=1;view.brushProfile.flow=1;const auto screen=[&](QPointF p){return ((p-view.documentPoint({}))*view.zoom()).toPoint();};
        QTest::mouseClick(&view,Qt::LeftButton,Qt::AltModifier,screen({20,20}));QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen({80,60}));QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen({100,60}));QTRY_VERIFY_WITH_TIMEOUT(!document->inTransaction()&&jobs.pending()==0,10000);QCOMPARE(document->snapshot().layers[0].pixels.pixel(80,60),QColor(Qt::red));QCOMPARE(document->snapshot().layers[0].pixels.pixel(100,60),QColor(Qt::red));QVERIFY(document->undo());QCOMPARE(document->snapshot().layers[0].pixels.pixel(100,60),QColor(Qt::white));QVERIFY(document->undo());QCOMPARE(document->snapshot().layers[0].pixels.pixelHash(),state.layers[0].pixels.pixelHash());
        QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen({80,60}));view.cancelGesture();QTRY_COMPARE_WITH_TIMEOUT(jobs.pending(),0,10000);QCOMPARE(document->snapshot().layers[0].pixels.pixelHash(),state.layers[0].pixels.pixelHash());
    }
    void retouchSamplingKeepsAncestorGroupsVisible(){
        for(const auto &scope:{QStringLiteral("current"),QStringLiteral("below"),QStringLiteral("visible")}){
            auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({128,96},pool);QImage red(128,96,QImage::Format_RGBA8888);red.fill(Qt::red);snapshot.layers[0].pixels=TiledImage::fromImage(red,pool);const auto original=snapshot.layers[0].id();
            Layer outer{baseLayer(QStringLiteral("group"),QStringLiteral("Outer")),{},{}},inner{baseLayer(QStringLiteral("group"),QStringLiteral("Inner")),{},{}},above{baseLayer(QStringLiteral("raster"),QStringLiteral("Above")),{}, {}};outer.properties[QStringLiteral("blend")]=QStringLiteral("pass-through");inner.properties[QStringLiteral("blend")]=QStringLiteral("pass-through");inner.properties[QStringLiteral("parentId")]=outer.id();snapshot.layers[0].properties[QStringLiteral("parentId")]=inner.id();above.properties[QStringLiteral("parentId")]=inner.id();QImage blue=red;blue.fill(Qt::blue);above.pixels=TiledImage::fromImage(blue,pool);snapshot.layers.push_back(above);snapshot.layers.push_back(inner);snapshot.layers.push_back(outer);snapshot.selectedLayers={original};
            auto document=std::make_shared<Document>(snapshot);CanvasView view(document);view.resize(400,300);view.show();QVERIFY(QTest::qWaitForWindowExposed(&view));view.actualSize();view.tool=QStringLiteral("clone");view.retouchScope=scope;view.retouchNewLayer=true;view.diameter=18;view.hardness=1;view.opacity=1;view.brushProfile.flow=1;const auto screen=[&](QPointF point){return ((point-view.documentPoint({}))*view.zoom()).toPoint();};QTest::mouseClick(&view,Qt::LeftButton,Qt::AltModifier,screen({20,20}));QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen({80,60}));
            QCOMPARE(document->snapshot().layers.size(),size_t(5));const auto *painted=document->snapshot().find(document->snapshot().activeId());QVERIFY(painted);QCOMPARE(painted->properties.value(QStringLiteral("parentId")).toString(),inner.id());QCOMPARE(painted->pixels.pixel(80,60),QColor(scope==QStringLiteral("visible")?Qt::blue:Qt::red));QCOMPARE(document->snapshot().find(original)->pixels.pixelHash(),snapshot.find(original)->pixels.pixelHash());QVERIFY(document->undo());QCOMPARE(ProjectStore::metadata(document->snapshot()),ProjectStore::metadata(snapshot));QVERIFY(!document->dirty());
        }
    }
    void narrowInspectorKeepsCommonFieldsVisible_data(){
        QTest::addColumn<int>("width");QTest::addColumn<bool>("text");for(int width:{260,280,300,340})for(bool text:{false,true})QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(text?QStringLiteral("text"):QStringLiteral("raster")).arg(width)))<<width<<text;
    }
    void narrowInspectorKeepsCommonFieldsVisible(){
        QFETCH(int,width);QFETCH(bool,text);auto snapshot=blankDocument({3508,4961},std::make_shared<PagePool>());if(text){Layer layer{baseLayer(QStringLiteral("text"),QStringLiteral("A long layer name remains inside the properties panel")),{},{}};layer.properties[QStringLiteral("font")]=QStringLiteral("Segoe UI");layer.properties[QStringLiteral("fontSize")]=18.4;layer.properties[QStringLiteral("text")]=QStringLiteral("Inspector sample");layer.properties[QStringLiteral("bold")]=false;layer.properties[QStringLiteral("color")]=QStringLiteral("#203040");snapshot.layers={layer};snapshot.properties[QStringLiteral("activeId")]=layer.id();}snapshot.layers[0].properties[QStringLiteral("x")]=-1234.5;snapshot.layers[0].properties[QStringLiteral("y")]=9876.5;auto document=std::make_shared<Document>(snapshot);const auto before=ProjectStore::metadata(document->snapshot());
        LayerInspector inspector;inspector.setStyleSheet(editorWorkspaceStyle());inspector.setDocument(document);inspector.resize(width,600);inspector.show();const QString longStyle=QStringLiteral("Extra Condensed Semi Bold Extended Italic Style");if(text){auto *style=inspector.widget()->findChild<QComboBox *>(QStringLiteral("property-font-style"));QVERIFY(style);style->addItem(longStyle);style->setCurrentIndex(style->count()-1);}QTest::qWait(30);QCOMPARE(inspector.width(),width);QCOMPARE(inspector.horizontalScrollBar()->maximum(),0);
        QStringList names{QStringLiteral("property-width"),QStringLiteral("property-height"),QStringLiteral("property-x"),QStringLiteral("property-y"),QStringLiteral("property-rotation")};if(text)names.append({QStringLiteral("property-font"),QStringLiteral("property-font-style"),QStringLiteral("property-fontSize"),QStringLiteral("property-lineHeight"),QStringLiteral("property-letterSpacing")});else names.append({QStringLiteral("property-opacity"),QStringLiteral("image-radius")});
        for(const auto &name:names){auto *field=inspector.widget()->findChild<QWidget *>(name);QVERIFY2(field&&field->isVisible(),qPrintable(name));const QRect bounds(field->mapTo(inspector.viewport(),QPoint()),field->size());QVERIFY2(inspector.viewport()->rect().contains(bounds),qPrintable(QStringLiteral("%1 escapes viewport: x=%2 width=%3 viewport=%4").arg(name).arg(bounds.x()).arg(bounds.width()).arg(inspector.viewport()->width())));if(auto *number=qobject_cast<QDoubleSpinBox *>(field)){auto *line=number->findChild<QLineEdit *>();QVERIFY(line);QVERIFY2(line->width()>=line->fontMetrics().horizontalAdvance(line->text())+2,qPrintable(name+QStringLiteral(" clips its value")));}}
        if(text){auto *style=inspector.widget()->findChild<QComboBox *>(QStringLiteral("property-font-style"));QCOMPARE(style->currentText(),longStyle);QVERIFY(style->width()>=64);QCOMPARE(inspector.widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-fontSize"))->width(),76);}QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QVERIFY(!document->dirty());
        if(text){auto *align=inspector.widget()->findChild<QComboBox *>(QStringLiteral("property-align"));QVERIFY(align);QCOMPARE(align->count(),7);for(int i=0;i<align->count();++i){auto *button=inspector.widget()->findChild<QToolButton *>(QStringLiteral("paragraph-align-")+align->itemData(i).toString());QVERIFY(button&&button->isVisible());QCOMPARE(button->toolTip(),align->itemText(i));QCOMPARE(button->accessibleName(),align->itemText(i));QVERIFY(inspector.viewport()->rect().contains(QRect(button->mapTo(inspector.viewport(),QPoint()),button->size())));}auto *justify=inspector.widget()->findChild<QToolButton *>(QStringLiteral("paragraph-align-justify-right"));justify->click();QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("align")).toString(),QStringLiteral("justify-right"));QVERIFY(document->undo());QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QVERIFY(!document->dirty());}
    }
    void numericFieldsScrubWithoutChangingLayout(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.show();QTest::qWait(30);auto document=window.canvas()->document();auto *opacity=window.findChild<QLineEdit *>(QStringLiteral("layer-opacity"));QVERIFY(opacity);const QPoint center=opacity->rect().center();QTest::mousePress(opacity,Qt::LeftButton,Qt::NoModifier,center);QMouseEvent move(QEvent::MouseMove,center-QPoint(20,0),opacity->mapToGlobal(center-QPoint(20,0)),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(opacity,&move);QTest::mouseRelease(opacity,Qt::LeftButton,Qt::NoModifier,center-QPoint(20,0));QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("opacity")).toDouble(),.8);QVERIFY(document->undo());QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("opacity")).toDouble(),1.);
        EditorInteger field;field.setRange(0,100);field.setValue(20);field.show();auto *line=field.findChild<QLineEdit *>();QVERIFY(line);const QPoint start=line->rect().center();QTest::mousePress(line,Qt::LeftButton,Qt::NoModifier,start);QMouseEvent integerMove(QEvent::MouseMove,start+QPoint(12,0),line->mapToGlobal(start+QPoint(12,0)),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(line,&integerMove);QTest::mouseRelease(line,Qt::LeftButton,Qt::NoModifier,start+QPoint(12,0));QCOMPARE(field.value(),32);
    }
    void paragraphCursorPositionsAndPsdRemainEditable(){try{
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({400,240},pool);Layer text{baseLayer(QStringLiteral("text"),QStringLiteral("Paragraph")),{},{}};auto &p=text.properties;p[QStringLiteral("font")]=QStringLiteral("Arial");p[QStringLiteral("fontSize")]=24.5;p[QStringLiteral("bold")]=false;p[QStringLiteral("color")]=QStringLiteral("#203040");p[QStringLiteral("text")]=QStringLiteral("alpha beta");p[QStringLiteral("textMode")]=QStringLiteral("paragraph");p[QStringLiteral("boxWidth")]=300;p[QStringLiteral("boxHeight")]=180;p[QStringLiteral("paragraph")]=QJsonObject{{QStringLiteral("leftIndent"),12},{QStringLiteral("firstIndent"),5}};QTemporaryDir dir;
        for(const auto &align:{QStringLiteral("left"),QStringLiteral("center"),QStringLiteral("right"),QStringLiteral("justify-left"),QStringLiteral("justify-center"),QStringLiteral("justify-right"),QStringLiteral("justify-all")}){p[QStringLiteral("align")]=align;const auto cursors=textCursorGeometry(p);QCOMPARE(cursors.size(),p.value(QStringLiteral("text")).toString().size()+1);for(int i=0;i<cursors.size();++i)QCOMPARE(textPositionAt(cursors,cursors[i].topLeft()+QPointF(0,2)),i);if(align==QStringLiteral("justify-all"))QVERIFY(std::abs(cursors.back().x()-300)<1.);if(align==QStringLiteral("right")||align==QStringLiteral("justify-right"))QVERIFY(cursors.front().x()>100);scene.layers={text};scene.properties[QStringLiteral("activeId")]=text.id();const auto path=dir.filePath(align+QStringLiteral(".psd"));PsdStore::save(path,scene);const auto imported=PsdStore::load(path,pool);QCOMPARE(imported.snapshot.layers[0].type(),QStringLiteral("text"));QCOMPARE(imported.snapshot.layers[0].properties.value(QStringLiteral("align")).toString(),align);QCOMPARE(imported.snapshot.layers[0].properties.value(QStringLiteral("paragraph")).toObject().value(QStringLiteral("leftIndent")).toDouble(),12.);}
        p[QStringLiteral("align")]=QStringLiteral("justify-center");scene.layers={text};scene.properties[QStringLiteral("activeId")]=text.id();auto document=std::make_shared<Document>(scene);CanvasView view(document);view.resize(640,400);view.show();view.fit();view.tool=QStringLiteral("text");QTest::qWait(20);const QPoint point=((QPointF(80,25)-view.documentPoint(QPointF()))*view.zoom()).toPoint();QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,point);auto *editor=view.textEditor();QVERIFY(editor);const auto cursors=textCursorGeometry(p);QTest::mouseClick(editor->viewport(),Qt::LeftButton,Qt::NoModifier,(cursors[6].center()/textFontScale(p)).toPoint());QCOMPARE(editor->textCursor().position(),6);QTest::keyClick(editor,Qt::Key_End);QCOMPARE(editor->textCursor().position(),10);view.finishText(false);
        p[QStringLiteral("text")]=QStringLiteral("1234");p[QStringLiteral("textOptions")]=QJsonObject{{QStringLiteral("digits"),QStringLiteral("arabic")}};QCOMPARE(layoutText(p).lines[0].text,QStringLiteral("١٢٣٤"));
    }catch(const std::exception &error){QFAIL(error.what());}}
    void realPsdSmartObjectUi(){
        const auto path=qEnvironmentVariable("COMPOSITOR_REAL_PSD_PATH");if(path.isEmpty())QSKIP("Set COMPOSITOR_REAL_PSD_PATH to inspect a real PSD");
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1400,920);window.show();const auto initial=window.canvas()->document();window.openPath(path);QTRY_VERIFY_WITH_TIMEOUT(window.canvas()->document()!=initial,120000);auto parent=window.canvas()->document();QString smartId;int count=0;for(const auto &layer:parent->snapshot().layers)if(layer.properties.contains(QStringLiteral("smartObject"))&&++count==2){smartId=layer.id();break;}QVERIFY(!smartId.isEmpty());parent->selectLayer(smartId);window.refresh();const auto originalSource=parent->snapshot().find(smartId)->attachments;const auto originalPixels=parent->snapshot().find(smartId)->pixels.pixelHash();
        const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");QTRY_VERIFY_WITH_TIMEOUT(window.canvas()->effectsReady()&&window.canvas()->scheduler->pending()==0,120000);QTest::qWait(100);if(!evidence.isEmpty())window.grab().save(evidence+QStringLiteral("/real-psd-workspace.png"));
        auto *open=window.findChild<QAction *>(QStringLiteral("editSmartObject"));QVERIFY(open);open->trigger();QTRY_VERIFY_WITH_TIMEOUT(window.canvas()->document()!=parent,120000);auto child=window.canvas()->document();QVERIFY(child->snapshot().size().width()>64);QVERIFY(child->snapshot().size().height()>64);window.canvas()->color=QColor(QStringLiteral("#2baf78"));window.canvas()->selection=Selection(QRect(40,40,32,32));
        auto *fill=window.findChild<QAction *>(QStringLiteral("fillSelection"));QVERIFY(fill);fill->trigger();QTRY_VERIFY_WITH_TIMEOUT(child->dirty(),30000);if(!evidence.isEmpty())window.grab().save(evidence+QStringLiteral("/smart-object-content-editor.png"));
        auto *save=window.findChild<QAction *>(QStringLiteral("save"));QVERIFY(save);save->trigger();QTRY_VERIFY_WITH_TIMEOUT(!child->dirty()&&!child->isSaving(),120000);QVERIFY(parent->dirty());QVERIFY(parent->snapshot().find(smartId)->attachments!=originalSource);QVERIFY(parent->snapshot().find(smartId)->pixels.pixelHash()!=originalPixels);QVERIFY(parent->undo());QCOMPARE(parent->snapshot().find(smartId)->attachments,originalSource);QCOMPARE(parent->snapshot().find(smartId)->pixels.pixelHash(),originalPixels);QVERIFY(parent->redo());auto *tabs=window.findChild<QTabWidget *>(QStringLiteral("document-tabs"));QVERIFY(tabs);for(int i=0;i<tabs->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs->widget(i));view&&view->document()==parent){tabs->setCurrentIndex(i);break;}const auto countBefore=parent->snapshot().layers.size();auto *independent=window.findChild<QAction *>(QStringLiteral("newSmartObjectCopy"));QVERIFY(independent);independent->trigger();QCOMPARE(parent->snapshot().layers.size(),countBefore+1);const auto *copy=parent->snapshot().find(parent->snapshot().activeId());QVERIFY(copy&&copy->properties.value(QStringLiteral("smartObject")).toObject().value(QStringLiteral("id"))!=parent->snapshot().find(smartId)->properties.value(QStringLiteral("smartObject")).toObject().value(QStringLiteral("id")));QVERIFY(parent->undo());QCOMPARE(parent->snapshot().layers.size(),countBefore);
    }
    void requirementsUiEntries(){
        MainWindow window;window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));QTest::qWait(100);auto *welcome=window.findChild<QWidget *>(QStringLiteral("empty-workspace"));QVERIFY(welcome&&welcome->isVisible());
        window.addDocument(blankDocument({1280,800},std::make_shared<PagePool>()),false);auto *step=window.findChild<QSlider *>(QStringLiteral("zoom-step"));QVERIFY(step);QVERIFY(!step->isVisible());QTest::keyPress(window.canvas(),Qt::Key_Alt);QTRY_VERIFY(step->isVisible());step->setValue(12);QCOMPARE(window.canvas()->wheelZoomStep,1.12);QTest::keyRelease(window.canvas(),Qt::Key_Alt);QTRY_VERIFY(!step->isVisible());
        auto *menu=window.findChild<QMenu *>(QStringLiteral("panel-workspaces-menu"));QVERIFY(menu);QStringList entries;for(auto *action:menu->actions())entries.append(action->text());QVERIFY(entries.contains(QStringLiteral("导入工作区…")));QVERIFY(entries.contains(QStringLiteral("导出工作区…")));
    }
    void curveHoverPreviewDoesNotCommitPoints(){
        struct Observer final:QObject{bool eventFilter(QObject *object,QEvent *event)override{if(event->type()==QEvent::MouseMove)qInfo()<<"Curve hover receiver"<<object->objectName()<<static_cast<QMouseEvent *>(event)->position()<<static_cast<QMouseEvent *>(event)->buttons();return false;}} observer;qApp->installEventFilter(&observer);
        for(const auto &mode:{QStringLiteral("penControl"),QStringLiteral("penInterpolate")}){
            auto document=std::make_shared<Document>(blankDocument({400,300},std::make_shared<PagePool>()));CanvasView view(document);view.resize(640,480);view.show();view.raise();view.activateWindow();QVERIFY(QTest::qWaitForWindowExposed(&view));
            view.tool=mode;view.curveSnapping=false;view.actualSize();QTest::qWait(30);const auto initial=ProjectStore::metadata(document->snapshot());const auto screen=[&](QPointF p){return ((p-view.documentPoint({}))*view.zoom()).toPoint();};
            const auto moveCursor=[&](QPoint position){QTest::mouseMove(view.windowHandle(),position);};
            moveCursor(screen({50,60}));QTest::qWait(40);QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen({50,60}));QVERIFY(view.curveDrawing());QCOMPARE(view.curveToolSettings().value(QStringLiteral("points")).toArray().size(),1);const auto before=view.grab().toImage();auto *surface=view.findChild<QWidget *>(QStringLiteral("native-gpu-surface"));const auto frames=surface?surface->property("presentedFrames").toULongLong():0;moveCursor(screen({160,170}));QTest::qWait(60);if(surface)QVERIFY(surface->property("presentedFrames").toULongLong()>frames);QVERIFY(view.grab().toImage()!=before);QCOMPARE(view.curveToolSettings().value(QStringLiteral("points")).toArray().size(),1);QCOMPARE(ProjectStore::metadata(document->snapshot()),initial);QVERIFY(!document->canUndo());
            QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen({160,170}));const auto fixed=view.grab().toImage();moveCursor(screen({280,80}));QTest::qWait(60);QVERIFY(view.grab().toImage()!=fixed);QCOMPARE(view.curveToolSettings().value(QStringLiteral("points")).toArray().size(),2);const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())view.grab().save(evidence+QStringLiteral("/curve-hover-")+mode+QStringLiteral(".png"));QTest::keyClick(&view,Qt::Key_Return);QVERIFY(!view.curveDrawing());const auto id=document->snapshot().activeId();QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("points")).toArray().size(),2);
            document->edit(QStringLiteral("Rotate curve"),[&](Snapshot &state){state.find(id)->properties[QStringLiteral("rotation")]=25;});const auto rotated=ProjectStore::metadata(document->snapshot());view.continueCurve(false);const auto prior=view.grab().toImage();moveCursor(screen({310,210}));QTest::qWait(60);QVERIFY(view.grab().toImage()!=prior);QCOMPARE(ProjectStore::metadata(document->snapshot()),rotated);QTest::keyClick(&view,Qt::Key_Escape);QVERIFY(!view.curveDrawing());QCOMPARE(ProjectStore::metadata(document->snapshot()),rotated);
        }
    }
    void psdProgressAndApplicationIcon(){
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({96,64},pool);QImage pixels(96,64,QImage::Format_RGBA8888);pixels.fill(QColor("#527ba8"));snapshot.layers[0].pixels=TiledImage::fromImage(pixels,pool);const auto path=directory.filePath(QStringLiteral("sample.psd"));(void)PsdStore::save(path,snapshot);
        QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto bytes=file.readAll();file.close();QVERIFY(bytes.contains("8BIMnorm"));bytes.replace("8BIMnorm","8BIMzzzz");QVERIFY(file.open(QIODevice::WriteOnly));QCOMPARE(file.write(bytes),bytes.size());file.close();std::vector<int> progress;const auto result=PsdStore::load(path,pool,{}, {},[&](int percent){progress.push_back(percent);});QVERIFY(result.needsConfirmation);QCOMPARE(progress.front(),0);QCOMPARE(progress.back(),100);QVERIFY(std::is_sorted(progress.begin(),progress.end()));
        EditorTestWindow window(nullptr,directory.filePath(QStringLiteral("profile")));window.show();QVERIFY(!window.windowIcon().pixmap(32,32).isNull());const auto original=window.canvas()->document();window.openPath(path);QPointer<QDialog> dialog=window.findChild<QDialog *>(QStringLiteral("psd-import-progress"));QVERIFY(dialog&&dialog->isVisible());QVERIFY(dialog->findChild<QProgressBar *>(QStringLiteral("psd-import-bar")));QVERIFY(dialog->findChild<QLabel *>(QStringLiteral("file-open-stage")));QVERIFY(!dialog->findChildren<QPushButton *>().isEmpty());const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())dialog->grab().save(evidence+QStringLiteral("/psd-progress.png"));QTRY_VERIFY_WITH_TIMEOUT(window.canvas()->document()!=original,10000);QTRY_VERIFY(!dialog||!dialog->isVisible());QVERIFY(window.canvas()->property("firstFrameVisual").isValid());QCOMPARE(window.canvas()->property("firstFrameVisual").toULongLong(),window.canvas()->document()->visualRevision());QVERIFY(!window.findChild<QDialog *>(QStringLiteral("psd-warning-dialog")));QCOMPARE(window.canvas()->document()->snapshot().layers.size(),size_t(1));QCOMPARE(window.canvas()->document()->snapshot().layers[0].pixels.pixelHash(),snapshot.layers[0].pixels.pixelHash());QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),bytes);
        QTRY_VERIFY_WITH_TIMEOUT(([&]{QDirIterator journal(directory.filePath(QStringLiteral("profile/Recovery")),{window.canvas()->document()->id()+QStringLiteral(".journal")},QDir::Files,QDirIterator::Subdirectories);return journal.hasNext();})(),5000);
    }
    void fileOpeningWaitsForPaintAndCancels(){
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();
        const auto path=directory.filePath(QStringLiteral("large.ccompx"));auto snapshot=blankDocument({4000,3000},pool);
        QImage patch(512,512,QImage::Format_RGBA8888);patch.fill(QColor("#527ba8"));snapshot.layers[0].pixels.replaceRegion({1600,1200},patch);ProjectStore::save(path,snapshot);
        EditorTestWindow window(nullptr,directory.filePath(QStringLiteral("profile")));window.resize(1280,800);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));const auto original=window.canvas()->document();
        window.openPath(path);QPointer<QDialog> cancelled=window.findChild<QDialog *>(QStringLiteral("file-open-progress"));QVERIFY(cancelled);cancelled->reject();QTRY_VERIFY(window.canvas()->scheduler->pending()==0);QCOMPARE(window.canvas()->document(),original);
        window.openPath(path);QTRY_VERIFY_WITH_TIMEOUT(window.canvas()->document()!=original,10000);QPointer<CanvasView> first(window.canvas());
        window.openPath(path);QTRY_VERIFY_WITH_TIMEOUT(first->property("firstFrameVisual").isValid(),10000);QVERIFY(first->effectsReady());
        // The first sharp frame is usable while the remaining zoom levels warm up.
        QTRY_VERIFY_WITH_TIMEOUT(first->property("zoomPresentationRevision").isValid()&&!first->property("sourcePresentationPending").toBool(),30000);
        QCOMPARE(first->property("zoomPresentationRevision").toULongLong(),first->document()->visualRevision());
        // A second request for the same path must reuse the loaded tab.
        QCOMPARE(window.canvas(),first.data());
        const auto second=directory.filePath(QStringLiteral("second.ccompx"));
        QVERIFY(QFile::copy(path,second));
        window.openPath(second);
        QTRY_VERIFY_WITH_TIMEOUT(window.canvas()!=first,10000);QTRY_VERIFY_WITH_TIMEOUT(window.canvas()->property("firstFrameVisual").isValid(),10000);
        QTRY_VERIFY(([&]{for(auto *dialog:window.findChildren<QDialog *>())if(dialog->objectName()==QStringLiteral("file-open-progress")&&dialog->isVisible())return false;return true;})());
    }
    void imageCornerHandlesEditAndUndo(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1280,800);window.show();auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({360,280},pool);QImage pixels(240,160,QImage::Format_RGBA8888);pixels.fill(QColor("#527ba8"));snapshot.layers[0].pixels=TiledImage::fromImage(pixels,pool);snapshot.layers[0].properties[QStringLiteral("x")]=40;snapshot.layers[0].properties[QStringLiteral("y")]=40;const auto id=snapshot.layers[0].id();snapshot.selectedLayers={id};window.addDocument(snapshot,false);auto *view=window.canvas();view->actualSize();view->tool=QStringLiteral("move");window.refresh();QTest::qWait(100);auto document=view->document();const auto initial=ProjectStore::metadata(document->snapshot());const auto screen=[&](QPointF p){return ((p-view->documentPoint({}))*view->zoom()).toPoint();};auto *radius=propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("image-radius"));auto *link=propertiesInspector(window)->widget()->findChild<QToolButton *>(QStringLiteral("image-corners-link"));QVERIFY(radius&&link);link->setChecked(true);
        QTest::mouseMove(view,screen({48.5,48.5}));QTest::qWait(30);QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({48.5,48.5}));QVERIFY(document->inTransaction());QTest::mouseMove(view,screen({72,72}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({72,72}));QVERIFY(!document->inTransaction());auto radii=document->snapshot().find(id)->properties.value(QStringLiteral("cornerRadii")).toArray();QVERIFY(radii[0].toDouble()>25);QCOMPARE(radii[0],radii[3]);QVERIFY(std::abs(radius->value()-radii[0].toDouble())<.01);QCOMPARE(render(document->snapshot(),QRect(40,40,2,2),1,false).pixelColor(0,0).alpha(),0);const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){window.findChild<ads::CDockWidget *>(QStringLiteral("properties-dock"))->raise();QTest::qWait(60);window.grab().save(evidence+QStringLiteral("/image-radius-handles.png"));}
        QVERIFY(document->undo());window.refresh();QCOMPARE(ProjectStore::metadata(document->snapshot()),initial);link->setChecked(false);QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({48.5,48.5}));QTest::mouseMove(view,screen({65,65}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({65,65}));radii=document->snapshot().find(id)->properties.value(QStringLiteral("cornerRadii")).toArray();QVERIFY(radii[0].toDouble()>15);QCOMPARE(radii[1].toDouble(),0.);QVERIFY(document->undo());window.refresh();QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({48.5,48.5}));QTest::mouseMove(view,screen({65,65}));QTest::keyClick(view,Qt::Key_Escape);QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({65,65}));QCOMPARE(ProjectStore::metadata(document->snapshot()),initial);QVERIFY(!document->inTransaction());
    }
    void nativeAltWheelInput(){
#ifdef Q_OS_WIN
        if(QGuiApplication::platformName()!=QStringLiteral("windows")||!qEnvironmentVariableIsSet("COMPOSITOR_NATIVE_INPUT_TEST"))QSKIP("Native input check requires explicit opt-in");
        if(GetAsyncKeyState(VK_MENU)&0x8000)QSKIP("Alt is already held outside the test");
        const auto previous=GetForegroundWindow();POINT cursor;GetCursorPos(&cursor);bool altHeld=false;
        auto key=[&](bool down){INPUT input{};input.type=INPUT_KEYBOARD;input.ki.wVk=VK_LMENU;input.ki.dwFlags=down?0:KEYEVENTF_KEYUP;return SendInput(1,&input,sizeof(INPUT))==1;};
        auto restore=qScopeGuard([&]{if(altHeld)key(false);SetCursorPos(cursor.x,cursor.y);if(previous)SetForegroundWindow(previous);});
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1200,720);window.addDocument(blankDocument({3508,4961},std::make_shared<PagePool>()),false);window.show();window.raise();window.activateWindow();const auto hwnd=reinterpret_cast<HWND>(window.winId());SetForegroundWindow(hwnd);QTRY_VERIFY_WITH_TIMEOUT(GetForegroundWindow()==hwnd,2000);auto *view=window.canvas();view->setFocus();QTest::qWait(100);
        struct Observer final:QObject{bool eventFilter(QObject *object,QEvent *event)override{if(event->type()==QEvent::Wheel){auto *wheel=static_cast<QWheelEvent *>(event);qInfo()<<"Native wheel receiver"<<object->objectName()<<object->metaObject()->className()<<wheel->modifiers()<<wheel->angleDelta();}return false;}} observer;qApp->installEventFilter(&observer);
        const QPoint anchor(view->width()/2,view->height()/2);const auto client=view->mapTo(&window,anchor);POINT target{qRound(client.x()*window.devicePixelRatioF()),qRound(client.y()*window.devicePixelRatioF())};ClientToScreen(hwnd,&target);QVERIFY(SetCursorPos(target.x,target.y));QTest::qWait(60);
        const auto sendWheel=[&](int amount){INPUT input{};input.type=INPUT_MOUSE;input.mi.dwFlags=MOUSEEVENTF_WHEEL;input.mi.mouseData=DWORD(amount);return SendInput(1,&input,sizeof(INPUT))==1;};
        const double zoom=view->zoom();const auto origin=view->documentPoint(anchor);QVERIFY(key(true));altHeld=true;QTest::qWait(40);QVERIFY(sendWheel(120));QTest::qWait(150);qInfo()<<"Native Alt wheel zoom"<<zoom<<view->zoom()<<"key state"<<bool(GetAsyncKeyState(VK_MENU)&0x8000);QVERIFY(view->zoom()>zoom);QVERIFY(QLineF(origin,view->documentPoint(anchor)).length()<2.);QVERIFY(sendWheel(-120));QTest::qWait(100);QVERIFY(std::abs(view->zoom()-zoom)<.000001);QVERIFY(key(false));altHeld=false;const auto zoomed=view->zoom();QVERIFY(sendWheel(-120));QTest::qWait(100);QCOMPARE(view->zoom(),zoomed);QVERIFY(QLineF(origin,view->documentPoint(anchor)).length()>1.);
#else
        QSKIP("Windows native input check");
#endif
    }
    void continuousWheelResponsiveness(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1200,720);window.show();
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({2400,1800},pool);QImage image(2400,1800,QImage::Format_ARGB32_Premultiplied);image.fill(QColor("#4679ab"));
        snapshot.layers[0].pixels=TiledImage::fromImage(image,pool);for(int i=0;i<2;++i){auto properties=baseLayer(QStringLiteral("raster"),QStringLiteral("Wheel sample"));properties[QStringLiteral("opacity")]=.4;snapshot.layers.push_back(Layer{properties,snapshot.layers[0].pixels,{}});}
        window.addDocument(snapshot,false);auto *view=window.canvas();const QPointF anchor(view->width()/2.,view->height()/2.);view->setZoom(.4,anchor);QTest::qWait(200);const auto metadata=ProjectStore::metadata(view->document()->snapshot());auto *surface=view->findChild<QWidget *>(QStringLiteral("native-gpu-surface"));QVERIFY(surface);const auto framesBefore=surface->property("presentedFrames").toULongLong();QJsonArray timings;QElapsedTimer total;total.start();
        for(int i=0;i<48;++i){const bool zoom=i>=24;const int direction=(i%24)<12?1:-1;const auto point=view->documentPoint(anchor);const double scale=view->zoom();const auto frameBefore=surface->property("presentedFrames").toULongLong();QElapsedTimer elapsed;elapsed.start();QWheelEvent wheel(anchor,view->mapToGlobal(anchor),{},QPoint(0,direction*120),Qt::NoButton,zoom?Qt::AltModifier:Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(view,&wheel);QCoreApplication::processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::UpdateRequest);QTRY_VERIFY_WITH_TIMEOUT(surface->property("presentedFrames").toULongLong()>frameBefore,1000);timings.append(elapsed.nsecsElapsed()/1e6);if(zoom)QVERIFY(QLineF(point,view->documentPoint(anchor)).length()<.0001);else QCOMPARE(view->zoom(),scale);}
        const double elapsed=total.nsecsElapsed()/1e6;qInfo()<<"Natural frames before/after wheel:"<<framesBefore<<surface->property("presentedFrames").toULongLong();QTRY_VERIFY_WITH_TIMEOUT(surface->property("presentedFrames").toULongLong()>framesBefore,1000);QTRY_VERIFY_WITH_TIMEOUT(view->effectsReady()&&view->scheduler->pending()==0,15000);QTest::qWait(100);QCOMPARE(ProjectStore::metadata(view->document()->snapshot()),metadata);auto sorted=timings.toVariantList();std::sort(sorted.begin(),sorted.end(),[](const QVariant &a,const QVariant &b){return a.toDouble()<b.toDouble();});QJsonObject result{{QStringLiteral("events"),48},{QStringLiteral("elapsedMs"),elapsed},{QStringLiteral("p95Ms"),sorted[45].toDouble()},{QStringLiteral("scale"),window.devicePixelRatioF()},{QStringLiteral("samplesMs"),timings}};qInfo().noquote()<<QJsonDocument(result).toJson(QJsonDocument::Compact);const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QFile file(evidence+QStringLiteral("/wheel.json"));QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(result).toJson());}
    }
    void nativeWindowResizeLatency(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());const auto available=QGuiApplication::primaryScreen()->availableGeometry();window.resize(std::min(1280,available.width()-60),std::min(800,available.height()-60));window.addDocument(blankDocument({3508,4961},std::make_shared<PagePool>()),false);window.show();QTest::qWait(200);auto *view=window.canvas();const auto metadata=ProjectStore::metadata(view->document()->snapshot());const auto original=window.size();QCOMPARE(window.windowHandle()->surfaceType(),QSurface::RasterSurface);QJsonArray timings;QElapsedTimer total;total.start();
        for(int i=0;i<60;++i){QElapsedTimer frame;frame.start();const int step=i<30?i:59-i;window.resize(std::max(window.minimumWidth(),original.width()-step*6),std::max(window.minimumHeight(),original.height()-step));QCoreApplication::processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::UpdateRequest);timings.append(frame.nsecsElapsed()/1000000.);}
        const double elapsed=total.nsecsElapsed()/1000000.;QTest::qWait(200);QCOMPARE(ProjectStore::metadata(view->document()->snapshot()),metadata);QVERIFY(view->grab().toImage().pixelColor(3,40).isValid());auto values=timings.toVariantList();std::sort(values.begin(),values.end(),[](const QVariant &a,const QVariant &b){return a.toDouble()<b.toDouble();});QJsonObject result{{QStringLiteral("events"),60},{QStringLiteral("elapsedMs"),elapsed},{QStringLiteral("medianMs"),values[30].toDouble()},{QStringLiteral("p95Ms"),values[56].toDouble()},{QStringLiteral("scale"),window.devicePixelRatioF()},{QStringLiteral("windowSurface"),int(window.windowHandle()->surfaceType())},{QStringLiteral("backend"),view->renderBackend()},{QStringLiteral("samplesMs"),timings}};qInfo().noquote()<<QJsonDocument(result).toJson(QJsonDocument::Compact);const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QFile file(evidence+QStringLiteral("/native-resize.json"));QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(result).toJson());}
    }
    void referenceLayoutWheelAndResize(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1440,900);window.show();auto scene=blankDocument({960,640},std::make_shared<PagePool>());const auto id=createShape(scene,QStringLiteral("rect"),{120,120},{400,360},QStringLiteral("#bbccdd"),1);window.addDocument(scene,false);QTest::qWait(160);auto *view=window.canvas();window.findChild<PanelWorkspace *>()->showPanel(QStringLiteral("properties-dock"));
        const auto before=ProjectStore::metadata(view->document()->snapshot());const auto initialZoom=view->zoom();const auto origin=view->documentPoint({});const QPointF point(210,180);int notifications=0;const auto changed=view->changed;view->changed=[&]{++notifications;if(changed)changed();};QWheelEvent scroll(point,view->mapToGlobal(point.toPoint()),{},QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(view,&scroll);QCOMPARE(view->zoom(),initialZoom);QTRY_VERIFY_WITH_TIMEOUT(view->documentPoint({}).y()<origin.y(),10000);QCOMPARE(notifications,0);const auto anchor=view->documentPoint(point);QWheelEvent zoom(point,view->mapToGlobal(point.toPoint()),{},QPoint(0,120),Qt::NoButton,Qt::AltModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(view,&zoom);QTRY_VERIFY_WITH_TIMEOUT(view->zoom()>initialZoom,10000);QVERIFY(QLineF(view->documentPoint(point),anchor).length()<.001);QCOMPARE(notifications,0);view->changed=changed;QCOMPARE(ProjectStore::metadata(view->document()->snapshot()),before);
        auto *surface=view->findChild<QWidget *>(QStringLiteral("native-gpu-surface"));QTest::qWait(100);const int allocations=surface?surface->property("bufferAllocations").toInt():0;QElapsedTimer timer;timer.start();for(int i=0;i<30;++i){window.resize(1200+i*5,760+i*3);QCoreApplication::processEvents();}const auto resizeMs=timer.elapsed();QTest::qWait(180);if(surface){QCOMPARE(surface->size(),view->size());QVERIFY(surface->property("bufferAllocations").toInt()-allocations<12);}QCOMPARE(ProjectStore::metadata(view->document()->snapshot()),before);
        window.showMaximized();QTest::qWait(80);window.showNormal();window.resize(1000,700);QTest::qWait(150);QVERIFY(window.frameGeometry().right()<=window.screen()->availableGeometry().right()+2);QVERIFY(window.frameGeometry().bottom()<=window.screen()->availableGeometry().bottom()+2);for(auto *dock:window.findChildren<ads::CDockWidget *>())if(dock->isVisible()&&!dock->isFloating()){QVERIFY2(dock->geometry().right()<=window.width(),qPrintable(dock->objectName()));QVERIFY2(dock->geometry().bottom()<=window.height(),qPrintable(dock->objectName()));}
        const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QVERIFY(window.grab().save(evidence+QStringLiteral("/restored-small-window.png")));QFile metrics(evidence+QStringLiteral("/resize-metrics.json"));QVERIFY(metrics.open(QIODevice::WriteOnly));metrics.write(QJsonDocument(QJsonObject{{QStringLiteral("resizeEvents"),30},{QStringLiteral("elapsedMs"),double(resizeMs)},{QStringLiteral("bufferReallocations"),surface?surface->property("bufferAllocations").toInt()-allocations:0}}).toJson());}
        window.resize(1440,900);QTest::qWait(100);for(const auto &tool:QStringList{QStringLiteral("move"),QStringLiteral("objectSelect"),QStringLiteral("brush"),QStringLiteral("text")}){view->changeTool(tool);window.refresh();QTest::qWait(80);if(!evidence.isEmpty())QVERIFY(window.grab().save(evidence+QStringLiteral("/toolbar-")+tool+QStringLiteral(".png")));}
        view->changeTool(QStringLiteral("move"));window.refresh();window.findChild<QAction *>(QStringLiteral("align-0"))->trigger();QCOMPARE(view->document()->snapshot().find(id)->properties.value(QStringLiteral("x")).toDouble(),0.);QVERIFY(view->document()->undo());QCOMPARE(ProjectStore::metadata(view->document()->snapshot()),before);
    }
    void restoredInspectorAndDialogsVisualReview(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1440,900);window.show();QTimer::singleShot(0,&window,[&]{auto *prompt=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());QVERIFY(prompt);prompt->done(QMessageBox::Discard);});window.findChild<QAction *>(QStringLiteral("closeDocument"))->trigger();QVERIFY(!window.canvas());auto *welcome=window.findChild<QWidget *>(QStringLiteral("empty-workspace"));QVERIFY(welcome&&welcome->isVisible());const auto reviewPath=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");QTest::qWait(60);if(!reviewPath.isEmpty())QVERIFY(window.grab().save(reviewPath+QStringLiteral("/empty-workspace.png")));QTimer::singleShot(80,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);QCOMPARE(dialog->objectName(),QStringLiteral("new-document-dialog"));dialog->reject();});window.findChild<QPushButton *>(QStringLiteral("welcome-new"))->click();QVERIFY(!window.canvas());auto pool=std::make_shared<PagePool>();auto scene=blankDocument({960,640},pool);QImage background(960,640,QImage::Format_RGBA8888);background.fill(QColor(QStringLiteral("#ece9e1")));QPainter painter(&background);QLinearGradient gradient(80,80,800,520);gradient.setColorAt(0,QColor(QStringLiteral("#376a6d")));gradient.setColorAt(1,QColor(QStringLiteral("#173e4c")));painter.fillRect(QRect(80,80,800,480),gradient);painter.setPen(Qt::NoPen);painter.setBrush(QColor(QStringLiteral("#dcbf87")));painter.drawEllipse(QRect(580,150,230,230));painter.end();scene.layers[0].pixels=TiledImage::fromImage(background,pool);scene.layers[0].properties[QStringLiteral("name")]=QStringLiteral("背景图像");const auto raster=scene.layers[0].id();const auto shapeId=createShape(scene,QStringLiteral("rect"),{130,390},{500,470},QStringLiteral("#f3e8ce"),1);Layer title{baseLayer(QStringLiteral("text"),QStringLiteral("标题文字")),{},{}};title.properties[QStringLiteral("text")]=QStringLiteral("构图与光影");title.properties[QStringLiteral("font")]=QStringLiteral("Microsoft YaHei");title.properties[QStringLiteral("bold")]=false;title.properties[QStringLiteral("fontSize")]=52;title.properties[QStringLiteral("color")]=QStringLiteral("#f3e8ce");title.properties[QStringLiteral("x")]=130;title.properties[QStringLiteral("y")]=180;const auto textId=title.id();scene.layers.push_back(title);scene.properties[QStringLiteral("activeId")]=shapeId;scene.selectedLayers={shapeId};validateMetadata(ProjectStore::metadata(scene));window.addDocument(scene,false);auto *view=window.canvas();auto document=view->document();auto *properties=window.findChild<ads::CDockWidget *>(QStringLiteral("properties-dock"));QVERIFY(properties);window.findChild<PanelWorkspace *>()->showPanel(QStringLiteral("properties-dock"));window.findChild<PanelWorkspace *>()->setSplitterSizes(properties->dockAreaWidget(),{330,230,260});QTRY_COMPARE_WITH_TIMEOUT(view->scheduler->pending(),0,10000);
        const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");const auto capture=[&](QWidget *widget,const QString &name){QTest::qWait(60);if(!evidence.isEmpty())QVERIFY(widget->grab().save(evidence+QStringLiteral("/")+name+QStringLiteral(".png")));};if(!evidence.isEmpty())ProjectStore::save(evidence+QStringLiteral("/UI示例.ccompx"),scene);capture(&window,QStringLiteral("properties-shape"));auto *rotation=properties->findChild<QDoubleSpinBox *>(QStringLiteral("property-rotation"));auto *inspector=propertiesInspector(window);QVERIFY(rotation);QVERIFY(rotation->mapTo(inspector->viewport(),QPoint(rotation->width(),0)).x()<=inspector->viewport()->width());auto *fileMenu=window.menuBar()->actions().front()->menu();QVERIFY(fileMenu);fileMenu->popup(window.menuBar()->mapToGlobal(QPoint(0,window.menuBar()->height())));capture(fileMenu,QStringLiteral("file-menu"));fileMenu->hide();auto *width=properties->findChild<QDoubleSpinBox *>(QStringLiteral("property-width"));QVERIFY(width);const auto before=ProjectStore::metadata(document->snapshot());width->setValue(400);QVERIFY(QMetaObject::invokeMethod(width,"editingFinished"));QVERIFY(document->canUndo());QVERIFY(document->undo());QCOMPARE(ProjectStore::metadata(document->snapshot()),before);window.refresh();
        document->selectLayer(textId);view->changeTool(QStringLiteral("text"));window.refresh();window.findChild<PanelWorkspace *>()->showPanel(QStringLiteral("properties-dock"));capture(&window,QStringLiteral("properties-text"));QCOMPARE(properties->findChild<QFontComboBox *>(QStringLiteral("property-font"))->currentFont().family(),QStringLiteral("Microsoft YaHei"));QVERIFY(!window.findChild<QCheckBox *>(QStringLiteral("move-auto-select"))->isVisible());QVERIFY(!window.findChild<QPushButton *>(QStringLiteral("type-cancel"))->isVisible());auto *typeSize=window.findChild<QDoubleSpinBox *>(QStringLiteral("type-size"));QVERIFY(typeSize);typeSize->setValue(60);QVERIFY(QMetaObject::invokeMethod(typeSize,"editingFinished"));QCOMPARE(document->snapshot().find(textId)->properties.value(QStringLiteral("fontSize")).toDouble(),60.);QVERIFY(document->undo());QCOMPARE(document->snapshot().find(textId)->properties.value(QStringLiteral("fontSize")).toDouble(),52.);view->changeTool(QStringLiteral("move"));document->selectLayer(raster);window.refresh();window.findChild<QAction *>(QStringLiteral("addMask"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(view->scheduler->pending(),0,10000);window.findChild<PanelWorkspace *>()->showPanel(QStringLiteral("mask-dock"));capture(&window,QStringLiteral("properties-mask"));view->setMaskTarget(false);window.refresh();
        for(const auto &command:QStringList{QStringLiteral("new"),QStringLiteral("foreground"),QStringLiteral("preferences"),QStringLiteral("export"),QStringLiteral("imageSize"),QStringLiteral("canvasSize"),QStringLiteral("layerStyles"),QStringLiteral("filter:gaussian"),QStringLiteral("adjust"),QStringLiteral("help"),QStringLiteral("about"),QStringLiteral("licenses")}){auto *action=window.findChild<QAction *>(command);QVERIFY2(action,qPrintable(command));bool visited=false;QTimer::singleShot(80,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);const auto close=qScopeGuard([dialog]{dialog->reject();});QVERIFY2(!qobject_cast<QMessageBox *>(dialog),qPrintable(command));if(command==QStringLiteral("foreground")){auto *picker=qobject_cast<QColorDialog *>(dialog);QVERIFY(picker);QCOMPARE(picker->currentColor(),view->color);}if(command==QStringLiteral("filter:curves")||command==QStringLiteral("filter:gaussian")){auto *buttons=dialog->findChild<QDialogButtonBox *>();QVERIFY(buttons);QTRY_VERIFY_WITH_TIMEOUT(buttons->button(QDialogButtonBox::Ok)->isEnabled(),10000);}capture(dialog,QString(command).replace(QLatin1Char(':'),QLatin1Char('-')));visited=true;});action->trigger();QVERIFY2(visited,qPrintable(command));QTRY_COMPARE_WITH_TIMEOUT(view->scheduler->pending(),0,10000);QVERIFY(!document->inTransaction());}
        for(const auto &command:QStringList{QStringLiteral("removeBackground"),QStringLiteral("filter:curves"),QStringLiteral("filter:lut")}){QTimer::singleShot(100,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);if(command==QStringLiteral("filter:curves")||command==QStringLiteral("filter:gaussian")){auto *buttons=dialog->findChild<QDialogButtonBox *>();QVERIFY(buttons);QTRY_VERIFY_WITH_TIMEOUT(buttons->button(QDialogButtonBox::Ok)->isEnabled(),10000);}capture(dialog,QString(command).replace(QLatin1Char(':'),QLatin1Char('-')));dialog->reject();});window.findChild<QAction *>(command)->trigger();QTRY_COMPARE_WITH_TIMEOUT(view->scheduler->pending(),0,10000);}
        Scheduler reviewJobs;AiConfiguration configuration;configuration.root=profile.filePath(QStringLiteral("AI"));for(bool beauty:{false,true}){QTimer::singleShot(100,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);capture(dialog,beauty?QStringLiteral("beauty"):QStringLiteral("ai-setup"));dialog->reject();});if(beauty)editBeautyValues(&window,scene.layers[0].pixels,{},reviewJobs,configuration);else prepareAiComponents(&window,reviewJobs,configuration,false);}
        QTimer::singleShot(100,&window,[&]{auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(picker);capture(picker,QStringLiteral("color-reference"));const auto initial=picker->currentColor();const auto oldPlane=picker->findChild<QWidget *>(QStringLiteral("picker-square"))->grab().toImage();picker->findChild<QRadioButton *>(QStringLiteral("picker-channel-r"))->click();QCOMPARE(picker->currentColor(),initial);QVERIFY(picker->findChild<QWidget *>(QStringLiteral("picker-square"))->grab().toImage()!=oldPlane);QTest::mouseClick(picker->findChild<QWidget *>(QStringLiteral("picker-square")),Qt::LeftButton,Qt::NoModifier,{128,128});QCOMPARE(picker->currentColor().red(),initial.red());picker->findChild<QCheckBox *>(QStringLiteral("picker-web-only"))->setChecked(true);QCOMPARE(picker->currentColor().red()%51,0);QCOMPARE(picker->currentColor().green()%51,0);QCOMPARE(picker->currentColor().blue()%51,0);picker->reject();});QVERIFY(!chooseNativeColor(QColor(QStringLiteral("#fdf9ed")),&window,QStringLiteral("前景色")).isValid());
        QTimer::singleShot(80,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);capture(dialog,QStringLiteral("gradient-fill"));dialog->reject();});editFill(&window,QJsonObject{{QStringLiteral("kind"),QStringLiteral("gradient")},{QStringLiteral("color"),QStringLiteral("#376a6d")},{QStringLiteral("color2"),QStringLiteral("#dcbf87")}},QSizeF(960,640));
        QTimer::singleShot(80,&window,[&]{auto *dialog=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());QVERIFY(dialog);capture(dialog,QStringLiteral("save-prompt"));dialog->reject();});QMessageBox::question(&window,QStringLiteral("保存更改"),QStringLiteral("是否保存对“UI 示例”的更改？"),QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);
        QTimer::singleShot(80,&window,[&]{auto *dialog=qobject_cast<QInputDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);capture(dialog,QStringLiteral("rename-prompt"));dialog->reject();});QInputDialog::getText(&window,QStringLiteral("重命名图层"),QStringLiteral("名称"),QLineEdit::Normal,QStringLiteral("标题文字"));

    }
    void panelRailOpensHistoryAndCollapsesPanels(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1440,900);window.show();QTest::qWait(100);
        auto *manager=window.findChild<PanelWorkspace *>();QVERIFY(manager);auto *rail=manager->autoHideSideBar(ads::SideBarRight);auto *properties=manager->findDockWidget(QStringLiteral("properties-dock"));auto *canvas=manager->findDockWidget(QStringLiteral("canvas-dock"));QVERIFY(rail&&properties&&canvas);QVERIFY(rail->isVisible());QVERIFY(rail->width()>=36&&rail->width()<=180);manager->showPanel(QStringLiteral("properties-dock"));QTest::qWait(30);QVERIFY(rail->mapTo(manager,QPoint()).x()>=canvas->mapTo(manager,QPoint(canvas->width(),0)).x());QVERIFY(rail->mapTo(manager,QPoint(rail->width(),0)).x()<=properties->mapTo(manager,QPoint()).x());
        window.findChild<QAction *>(QStringLiteral("newLayer"))->trigger();auto document=window.canvas()->document();const auto count=document->snapshot().layers.size();auto *historyDock=manager->findDockWidget(QStringLiteral("history-dock"));QVERIFY(historyDock&&historyDock->isAutoHide());QTest::mouseClick(historyDock->autoHideDockContainer()->autoHideTab(),Qt::LeftButton);auto *history=window.findChild<QListWidget *>(QStringLiteral("history-list"));QVERIFY(history&&history->isVisible());QCOMPARE(history->count(),2);QTest::mouseClick(history->viewport(),Qt::LeftButton,Qt::NoModifier,history->visualItemRect(history->item(0)).center());QCOMPARE(document->snapshot().layers.size(),count-1);QTest::mouseClick(history->viewport(),Qt::LeftButton,Qt::NoModifier,history->visualItemRect(history->item(1)).center());QCOMPARE(document->snapshot().layers.size(),count);
        manager->showPanel(QStringLiteral("information-dock"));QVERIFY(window.findChild<QLabel *>(QStringLiteral("document-information"))->isVisible());QVERIFY(historyDock->autoHideDockContainer()->isHidden());manager->toggleColumn(ads::SideBarRight);QTRY_VERIFY(!historyDock->isAutoHide());manager->toggleColumn(ads::SideBarRight);QTRY_VERIFY(historyDock->isAutoHide());QTRY_VERIFY(rail->isVisible());manager->showPanel(QStringLiteral("properties-dock"));const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QTest::qWait(100);window.grab().save(evidence+QStringLiteral("/panel-rail.png"));}
    }
    void compactInspectorTransactionsAndAutoSelect(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.show();auto scene=blankDocument({100,100},std::make_shared<PagePool>());QImage blue(100,100,QImage::Format_RGBA8888);blue.fill(Qt::blue);scene.layers[0].pixels=TiledImage::fromImage(blue,scene.layers[0].pixels.pool());const auto raster=scene.layers[0].id();const auto shape=createShape(scene,QStringLiteral("rect"),{30,30},{70,70},QStringLiteral("#ff0000"),1);scene.properties[QStringLiteral("activeId")]=raster;scene.selectedLayers={raster};window.addDocument(scene,false);auto *view=window.canvas();auto document=view->document();view->actualSize();auto *propertiesDock=window.findChild<ads::CDockWidget *>(QStringLiteral("properties-dock"));QVERIFY(propertiesDock);propertiesDock->toggleView(true);propertiesDock->setAsCurrentTab();QTest::qWait(60);auto *inspector=propertiesInspector(window);auto *radius=inspector->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("image-radius"));QVERIFY(radius);radius->setValue(35);QVERIFY(QMetaObject::invokeMethod(radius,"editingFinished"));QCOMPARE(document->snapshot().find(raster)->properties.value(QStringLiteral("cornerRadii")).toArray(),QJsonArray({35,35,35,35}));QCOMPARE(render(document->snapshot(),QRect(0,0,100,100),1,false).pixelColor(0,0).alpha(),0);QCOMPARE(render(document->snapshot(),QRect(0,0,100,100),1,false).pixelColor(50,50),QColor(Qt::red));QVERIFY(document->undo());QCOMPARE(render(document->snapshot(),QRect(0,0,100,100),1,false).pixelColor(0,0),QColor(Qt::blue));window.refresh();const auto original=ProjectStore::metadata(document->snapshot());auto *x=inspector->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-x"));QVERIFY(x);auto *edit=x->findChild<QLineEdit *>();QVERIFY(edit);for(bool cancel:{false,true}){QTest::mousePress(edit,Qt::LeftButton,Qt::NoModifier,{6,10});QTest::mouseMove(edit,{22,10});QVERIFY(document->inTransaction());QVERIFY(document->snapshot().find(raster)->properties.value(QStringLiteral("x")).toDouble()!=0);if(cancel)QTest::keyClick(edit,Qt::Key_Escape);QTest::mouseRelease(edit,Qt::LeftButton,Qt::NoModifier,{22,10});QVERIFY(!document->inTransaction());if(!cancel)QVERIFY(document->undo());QCOMPARE(ProjectStore::metadata(document->snapshot()),original);window.refresh();}view->autoSelect=true;view->tool=QStringLiteral("move");window.refresh();const auto screen=[&](QPointF p){return ((p-view->documentPoint({}))*view->zoom()).toPoint();};QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen({45,45}));QCOMPARE(document->snapshot().activeId(),shape);
    }
    void familiarWorkspaceKeepsLayerActionsAndLegacyShortcuts(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1440,900);window.show();QTest::qWait(100);auto *view=window.canvas();const auto doc=view->document();auto *tools=window.findChild<QToolBar *>(QStringLiteral("tools"));QVERIFY(tools);QVERIFY(tools->width()<=52);QVERIFY(!window.findChild<QAction *>(QStringLiteral("tool-brush"))->icon().isNull());QVERIFY(window.findChild<QWidget *>(QStringLiteral("tool-color-squares")));for(const auto &name:{QStringLiteral("swatches-dock"),QStringLiteral("brush-dock"),QStringLiteral("layers-dock")}){auto *dock=window.findChild<PanelWorkspace *>()->findDockWidget(name);QVERIFY(dock&&dock->dockAreaWidget());QVERIFY(!dock->isInFloatingContainer());QVERIFY(!dock->isClosed());QVERIFY(dock->dockAreaWidget()->mapTo(&window,QPoint()).x()>window.canvas()->mapTo(&window,QPoint()).x());}auto *footer=window.findChild<QToolBar *>(QStringLiteral("layer-actions"));QVERIFY(footer);QVERIFY(footer->actions().contains(window.findChild<QAction *>(QStringLiteral("newLayer"))));window.findChild<QAction *>(QStringLiteral("newLayer"))->trigger();QCOMPARE(doc->snapshot().layers.size(),size_t(2));QTest::keyClick(view,Qt::Key_Z,Qt::ControlModifier);QCOMPARE(doc->snapshot().layers.size(),size_t(1));QTest::keyClick(view,Qt::Key_Y,Qt::ControlModifier);QCOMPARE(doc->snapshot().layers.size(),size_t(2));QCOMPARE(window.findChild<QAction *>(QStringLiteral("toggleGuides"))->shortcut(),QKeySequence(QStringLiteral("Ctrl+;")));auto *opacity=window.findChild<QLineEdit *>(QStringLiteral("layer-opacity"));QVERIFY(opacity);QCOMPARE(opacity->text(),QStringLiteral("100"));opacity->setText(QStringLiteral("50"));QVERIFY(QMetaObject::invokeMethod(opacity,"editingFinished"));QCOMPARE(doc->snapshot().find(doc->snapshot().activeId())->properties.value(QStringLiteral("opacity")).toDouble(),.5);QVERIFY(doc->undo());window.refresh();const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QTest::qWait(100);window.grab().save(evidence+QStringLiteral("/restored-workspace.png"));view->changeTool(QStringLiteral("brush"));window.refresh();QTest::qWait(100);window.grab().save(evidence+QStringLiteral("/restored-brush.png"));view->changeTool(QStringLiteral("eyedropper"));window.refresh();QTest::qWait(100);window.grab().save(evidence+QStringLiteral("/restored-eyedropper.png"));}
    }
    void cancelledForegroundPreviewKeepsNewShapeDefaults(){
        EditorTestWindow window;window.show();auto *view=window.canvas();view->changeTool(QStringLiteral("rect"));window.refresh();auto *property=window.findChild<QPushButton *>(QStringLiteral("shape-tool-fill"));QVERIFY(property);QTimer::singleShot(0,&window,[]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto *color=dialog->findChild<QPushButton *>(QStringLiteral("fill-color"));QVERIFY(color);QTimer::singleShot(0,dialog,[]{auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(picker);picker->setCurrentColor(Qt::green);picker->accept();});color->click();dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();});property->click();const auto before=view->color;
        QTimer::singleShot(0,&window,[]{auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->setCurrentColor(Qt::red);dialog->reject();});window.findChild<QAction *>(QStringLiteral("foreground"))->trigger();QCOMPARE(view->color,before);const auto screen=[&](QPointF point){return ((point-view->documentPoint({}))*view->zoom()).toPoint();};QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({30,30}));QTest::mouseMove(view,screen({90,80}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({90,80}));const auto *layer=view->document()->snapshot().find(view->document()->snapshot().activeId());QCOMPARE(layer->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("fill")).toString(),QStringLiteral("#00ff00"));
    }
    void remainingLayerAndFilterMenusPreserveUndoAndCancel(){
        EditorTestWindow window;window.show();const auto pool=std::make_shared<PagePool>();
        for(const auto &command:QStringList{QStringLiteral("deleteLayer"),QStringLiteral("raise"),QStringLiteral("lower"),QStringLiteral("clipping"),QStringLiteral("hideMask"),QStringLiteral("toggleMask"),QStringLiteral("linkMask"),QStringLiteral("invertMask"),QStringLiteral("applyMask"),QStringLiteral("deleteMask"),QStringLiteral("clearStyles"),QStringLiteral("clearGuides"),QStringLiteral("resetRulerOrigin")}){
            auto scene=blankDocument({32,24},pool);auto layer=scene.layers[0];layer.properties[QStringLiteral("id")]=QStringLiteral("menu-top");layer.pixels=TiledImage(32,24,pool);layer.pixels.setPixel(2,2,QColor(25,91,173));if(command.endsWith(QStringLiteral("Mask"))&&command!=QStringLiteral("hideMask")){layer.mask=TiledImage(32,24,pool);layer.mask.setPixel(2,2,QColor(128,128,128));layer.properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),0},{QStringLiteral("y"),0},{QStringLiteral("scale"),1},{QStringLiteral("scaleY"),1},{QStringLiteral("rotation"),0},{QStringLiteral("skew"),0},{QStringLiteral("flipX"),false},{QStringLiteral("flipY"),false},{QStringLiteral("defaultColor"),255},{QStringLiteral("enabled"),true},{QStringLiteral("linked"),true},{QStringLiteral("density"),1},{QStringLiteral("feather"),0}};}if(command==QStringLiteral("clearStyles"))layer.properties[QStringLiteral("styles")]=QJsonObject();scene.layers.push_back(layer);const auto active=command==QStringLiteral("raise")?scene.layers[0].id():layer.id();scene.properties[QStringLiteral("activeId")]=active;scene.selectedLayers={active};if(command==QStringLiteral("clearGuides"))addGuide(scene,QStringLiteral("x"),7);if(command==QStringLiteral("resetRulerOrigin"))setRulerOrigin(scene,{7,9});window.addDocument(scene,false);const auto document=window.canvas()->document();const auto before=ProjectStore::metadata(document->snapshot());auto *action=window.findChild<QAction *>(command);QVERIFY2(action,qPrintable(command));action->trigger();QTRY_COMPARE(window.canvas()->scheduler->pending(),0);QVERIFY2(ProjectStore::metadata(document->snapshot())!=before,qPrintable(command));QVERIFY2(document->canUndo(),qPrintable(command));QVERIFY(document->undo());QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QVERIFY(!document->dirty());
        }
        const auto definitions=QJsonDocument::fromJson(CompositorParameterSchema).object().value(QStringLiteral("filters")).toObject();for(const auto &kind:definitions.keys()){
            if(kind==QStringLiteral("beauty"))continue;auto scene=blankDocument({32,24},pool);scene.layers[0].pixels.setPixel(2,2,QColor(25,91,173));window.addDocument(scene,false);const auto document=window.canvas()->document();const auto before=ProjectStore::metadata(document->snapshot());bool shown=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);const auto close=qScopeGuard([dialog]{dialog->reject();});auto *list=dialog->findChild<QListWidget *>(QStringLiteral("filter-stack"));QVERIFY(list);QCOMPARE(list->count(),1);QVERIFY(list->item(0)->text().contains(definitions.value(kind).toObject().value(QStringLiteral("name")).toString()));QVERIFY(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("filter-strength")));shown=true;});auto *entry=window.findChild<QAction *>(QStringLiteral("filter:")+kind);QVERIFY(entry);entry->trigger();QVERIFY2(shown,qPrintable(kind));QTRY_COMPARE(window.canvas()->scheduler->pending(),0);QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QVERIFY(!document->dirty());QVERIFY(!document->inTransaction());
        }
    }
    void recentProjectsReopenAndQtScreenPicker(){
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto profile=directory.filePath(QStringLiteral("profile")),path=directory.filePath(QStringLiteral("recent.ccompx"));auto scene=blankDocument({16,12},std::make_shared<PagePool>());scene.layers[0].pixels.setPixel(3,3,QColor(25,91,173));ProjectStore::save(path,scene);
        {EditorTestWindow window(nullptr,profile);window.show();window.openPath(path);QTRY_COMPARE(window.canvas()->document()->path(),path);auto *recent=window.findChild<QMenu *>(QStringLiteral("recent-projects"));QVERIFY(recent);QTRY_COMPARE(recent->actions().front()->data().toString(),path);}
        {EditorTestWindow window(nullptr,profile);window.show();auto *recent=window.findChild<QMenu *>(QStringLiteral("recent-projects"));QVERIFY(recent);QTRY_COMPARE(recent->actions().front()->data().toString(),path);recent->actions().front()->trigger();QTRY_COMPARE(window.canvas()->document()->path(),path);QCOMPARE(window.canvas()->document()->snapshot().layers[0].pixels.pixel(3,3),QColor(25,91,173));QVERIFY(!window.canvas()->document()->dirty());
            QWidget patch(nullptr,Qt::Tool|Qt::WindowStaysOnTopHint);patch.setAutoFillBackground(true);auto palette=patch.palette();palette.setColor(QPalette::Window,QColor(25,91,173));patch.setPalette(palette);patch.resize(96,96);patch.move(QGuiApplication::primaryScreen()->availableGeometry().topLeft()+QPoint(30,30));patch.show();QTest::qWait(50);const auto target=patch.mapToGlobal(QPoint(48,48));auto *screen=QGuiApplication::screenAt(target);QVERIFY(screen);const auto image=screen->grabWindow(0,target.x()-screen->geometry().x(),target.y()-screen->geometry().y(),1,1).toImage();QVERIFY(!image.isNull());const auto expected=image.pixelColor(image.width()/2,image.height()/2);QCOMPARE(expected,QColor(25,91,173));
            bool picked=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto *button=dialog->findChild<QPushButton *>(QStringLiteral("picker-screen"));QVERIFY(button);button->click();QTimer::singleShot(50,dialog,[&,dialog]{auto close=qScopeGuard([dialog]{dialog->reject();});auto *receiver=QWidget::mouseGrabber();if(!receiver)receiver=dialog;QTest::mouseClick(receiver,Qt::LeftButton,Qt::NoModifier,receiver->mapFromGlobal(target));QTRY_COMPARE(dialog->currentColor(),expected);picked=true;dialog->accept();close.dismiss();});});const auto selected=chooseNativeColor(Qt::red,&window,QStringLiteral("系统取色验证"));QVERIFY(picked);QCOMPARE(selected,expected);patch.hide();
        }
    }
    void colorPropertyAndStrokePreviewCommitSingleUndo(){
        EditorTestWindow window;window.show();auto scene=blankDocument({80,60},std::make_shared<PagePool>());const auto id=createShape(scene,QStringLiteral("rect"),{10,10},{50,40},QStringLiteral("#123456"),1);window.addDocument(scene,false);const auto doc=window.canvas()->document();window.canvas()->changeTool(QStringLiteral("rect"));window.refresh();const auto before=ProjectStore::metadata(doc->snapshot());
        auto *button=window.findChild<QPushButton *>(QStringLiteral("shape-tool-stroke"));QVERIFY(button);bool observed=false;
        QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->setCurrentColor(Qt::red);QVERIFY(doc->inTransaction());QCOMPARE(doc->snapshot().find(id)->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("stroke")).toString(),QStringLiteral("#ff0000"));observed=true;dialog->reject();});button->click();QVERIFY(observed);QCOMPARE(ProjectStore::metadata(doc->snapshot()),before);QVERIFY(!doc->dirty());QVERIFY(!doc->canUndo());
        QTimer::singleShot(0,&window,[]{auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->setCurrentColor(Qt::red);dialog->setCurrentColor(Qt::blue);dialog->accept();});button->click();QCOMPARE(doc->snapshot().find(id)->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("stroke")).toString(),QStringLiteral("#0000ff"));QVERIFY(doc->undo());QCOMPARE(ProjectStore::metadata(doc->snapshot()),before);QVERIFY(!doc->canUndo());
        window.refresh();auto *property=propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("property-shape.stroke"));QVERIFY(property);QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->setCurrentColor(Qt::green);QVERIFY(doc->inTransaction());dialog->reject();});property->click();QCOMPARE(ProjectStore::metadata(doc->snapshot()),before);QVERIFY(!doc->inTransaction());QVERIFY(!doc->dirty());
    }
    void nativeColorPickerSamplingCancelAndSwatches(){
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto profile=directory.filePath(QStringLiteral("profile"));
        {EditorTestWindow window(nullptr,profile);window.show();auto scene=blankDocument({64,48},std::make_shared<PagePool>());scene.layers[0].pixels=TiledImage(64,48,scene.layers[0].pixels.pool());scene.layers[0].pixels.setPixel(20,20,Qt::red);window.addDocument(scene,false);auto *view=window.canvas();view->actualSize();view->changeTool(QStringLiteral("eyedropper"));QTRY_COMPARE(view->scheduler->pending(),0);int remembered=0;view->colorChosen=[&](QColor){++remembered;};const auto screen=[&](QPointF point){return ((point-view->documentPoint({}))*view->zoom()).toPoint();};
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({20,20}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({20,20}));QTRY_VERIFY(!view->colorSampleDragging());QCOMPARE(view->color,QColor(Qt::red));QCOMPARE(remembered,1);QVERIFY(!view->document()->dirty());QVERIFY(!view->document()->canUndo());
        const auto original=view->color;QTest::mousePress(view,Qt::LeftButton,Qt::AltModifier,screen({20,20}));QTRY_COMPARE(view->backgroundColor,QColor(Qt::red));QTest::keyClick(view,Qt::Key_Escape);QCOMPARE(view->color,original);QCOMPARE(view->backgroundColor,QColor(Qt::white));QTRY_COMPARE(view->scheduler->pending(),0);QCOMPARE(remembered,1);
        bool changed=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);QVERIFY(dialog->testOption(QColorDialog::DontUseNativeDialog));QVERIFY(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("picker-L")));QVERIFY(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("picker-K")));dialog->setCurrentColor(QColor(12,34,56));dialog->findChild<QPushButton *>(QStringLiteral("picker-add-swatch"))->click();changed=true;dialog->reject();});QColor preview=Qt::red;QVERIFY(!chooseNativeColor(Qt::red,&window,QStringLiteral("取色验证"),{},[&](QColor color){preview=color;}).isValid());QVERIFY(changed);QCOMPARE(preview,QColor(Qt::red));QCOMPARE(window.userSwatches().front(),QStringLiteral("#0c2238"));QVERIFY(window.findChild<QPushButton *>(QStringLiteral("user-swatch-#0c2238")));
        QTimer timer;timer.setInterval(10);bool sampled=false;connect(&timer,&QTimer::timeout,&window,[&]{if(auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){if(!sampled){sampled=true;dialog->findChild<QPushButton *>(QStringLiteral("picker-canvas"))->click();QTimer::singleShot(20,view,[&]{QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({20,20}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({20,20}));});}else if(dialog->currentColor()==QColor(Qt::red))dialog->accept();}});timer.start();const auto picked=chooseNativeColor(Qt::black,&window,QStringLiteral("画布取色验证"));timer.stop();QCOMPARE(picked,QColor(Qt::red));QVERIFY(!view->document()->dirty());
        const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())window.grab().save(evidence+QStringLiteral("/color-sampling-window.png"));}
        {EditorTestWindow reopened(nullptr,profile);QCOMPARE(reopened.userSwatches().front(),QStringLiteral("#0c2238"));}
    }
    void affineGradientProjectsOpenSaveAndReopenThroughRealWindow_data(){
        QTest::addColumn<QJsonObject>("reference");QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/fill-ui-affine-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const QStringList selected{QStringLiteral("fill-linear-normal-alpha-thin"),QStringLiteral("shape-linear-normal-alpha-thin"),QStringLiteral("fill-radial-normal-alpha-mirror-y"),QStringLiteral("shape-radial-normal-alpha-mirror-y"),QStringLiteral("fill-angle-normal-alpha-quarter-turn"),QStringLiteral("shape-angle-normal-alpha-quarter-turn")};for(const auto &value:QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto reference=value.toObject();const auto name=reference.value(QStringLiteral("name")).toString();if(selected.contains(name))QTest::newRow(name.toUtf8())<<reference;}
    }
    void affineGradientProjectsOpenSaveAndReopenThroughRealWindow(){
        QFETCH(QJsonObject,reference);QTemporaryDir directory;QVERIFY(directory.isValid());const auto source=directory.filePath(QStringLiteral("source.ccompx")),copy=directory.filePath(QStringLiteral("copy.ccompx"));const auto snapshot=fillUiSnapshot(reference,1);ProjectStore::save(source,snapshot);QFile original(source);QVERIFY(original.open(QIODevice::ReadOnly));const auto originalBytes=original.readAll();original.close();const auto expected=QImage::fromData(QByteArray::fromBase64(reference.value(QStringLiteral("png")).toString().toLatin1()),"PNG");
        {EditorTestWindow window(nullptr,directory.filePath(QStringLiteral("profile")));window.show();window.openPath(source);QTRY_COMPARE(window.canvas()->document()->snapshot().activeId(),QStringLiteral("fixture-gradient"));auto *view=window.canvas();view->actualSize();window.refresh();QTRY_COMPARE(view->scheduler->pending(),0);QVERIFY(view->effectsReady());const auto actual=view->contentPreview(QRect({},snapshot.size()));const auto difference=fillUiDifference(actual,expected);QVERIFY2(difference.alpha<=1&&difference.color<=2,qPrintable(QStringLiteral("Window alpha %1 RGB %2").arg(difference.alpha).arg(difference.color)));QVERIFY(view->document()->snapshot().layers[0].pixels.isNull());
            QTimer::singleShot(0,&window,[copy]{auto *dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->selectFile(copy);static_cast<QDialog *>(dialog)->accept();});window.findChild<QAction *>(QStringLiteral("saveAs"))->trigger();QTRY_VERIFY(QFileInfo::exists(copy));QTRY_COMPARE(view->scheduler->pending(),0);QVERIFY(!view->document()->dirty());const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())window.grab().save(evidence+QStringLiteral("/fill-window-")+QString::fromLatin1(QTest::currentDataTag())+QStringLiteral(".png"));}
        {EditorTestWindow window(nullptr,directory.filePath(QStringLiteral("reopened-profile")));window.show();window.openPath(copy);QTRY_COMPARE(window.canvas()->document()->snapshot().activeId(),QStringLiteral("fixture-gradient"));auto *view=window.canvas();view->actualSize();window.refresh();QTRY_COMPARE(view->scheduler->pending(),0);QCOMPARE(view->document()->snapshot().layers[0].properties,snapshot.layers[0].properties);QVERIFY(view->document()->snapshot().layers[0].pixels.isNull());const auto difference=fillUiDifference(view->contentPreview(QRect({},snapshot.size())),expected);QVERIFY2(difference.alpha<=1&&difference.color<=2,qPrintable(QStringLiteral("Reopened window alpha %1 RGB %2").arg(difference.alpha).arg(difference.color)));QVERIFY(!view->document()->dirty());QVERIFY(!view->document()->canUndo());}
        QVERIFY(original.open(QIODevice::ReadOnly));QCOMPARE(original.readAll(),originalBytes);
    }
    void minifiedPreviewAdmissionUsesSourceFootprintAndPreservesDocument(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({16384,16384},pool);snapshot.layers[0].pixels=TiledImage(2049,2051,pool);snapshot.layers[0].properties[QStringLiteral("rotation")]=17;snapshot.layers[0].pixels.setPixel(0,0,QColor(31,67,129));snapshot.layers[0].mask=TiledImage(16384,16384,pool);snapshot.layers[0].mask.setPixel(1,1,Qt::white);snapshot.layers[0].properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("feather"),.1}};auto document=std::make_shared<Document>(snapshot);const auto identity=snapshot.layers[0].pixels.contentIdentity(),maskIdentity=snapshot.layers[0].mask.contentIdentity(),hash=snapshot.layers[0].pixels.pixelHash();QVERIFY(renderReservation(snapshot,snapshot.size(),QSize(164,164))>96LL*1024*1024);Scheduler scheduler(nullptr,1,96LL*1024*1024);auto release=std::make_shared<std::atomic_bool>(false);const auto unblock=qScopeGuard([&]{release->store(true);});scheduler.submit(QStringLiteral("blocker"),QStringLiteral("Hold work"),96LL*1024*1024,[release](const Scheduler::Cancellation &cancel)->QVariant{while(!release->load()&&!cancel->load())QThread::msleep(1);return true;},{});
        {CanvasView view(document);view.scheduler=&scheduler;view.resize(320,240);QString error;try{view.contentPreview(QRect({},snapshot.size()),.01);}catch(const std::exception &failure){error=QString::fromUtf8(failure.what());}QCOMPARE(error,QStringLiteral("Background task admission refused"));QCOMPARE(scheduler.pending(),1);QCOMPARE(pool->stats().pages,2);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);QCOMPARE(document->snapshot().layers[0].mask.contentIdentity(),maskIdentity);QCOMPARE(document->snapshot().layers[0].mask.pixel(1,1),QColor(Qt::white));QCOMPARE(document->snapshot().layers[0].pixels.pixelHash(),hash);QCOMPARE(document->revision(),quint64(0));QVERIFY(!document->dirty());}
        release->store(true);QTRY_COMPARE(scheduler.pending(),0);QCOMPARE(scheduler.reserved(),qint64(0));QCOMPARE(pool->stats().pages,2);
    }
    void closingFinalDocumentReleasesInspectorPixelsAndUndo(){
        EditorTestWindow window;window.show();auto pool=std::make_shared<PagePool>();auto source=blankDocument({64,48},pool);QImage image(64,48,QImage::Format_RGBA8888);image.fill(QColor(35,70,120));source.layers[0].pixels=TiledImage::fromImage(image,pool);window.addDocument(std::move(source),false);QPointer<CanvasView> view=window.canvas();QPointer<Scheduler> scheduler=view->scheduler;std::weak_ptr<Document> lifetime=view->document();auto *tabs=window.findChild<QTabWidget *>(QStringLiteral("document-tabs"));QVERIFY(tabs);QTimer discard;discard.setInterval(1);connect(&discard,&QTimer::timeout,&window,[]{if(auto *dialog=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))dialog->button(QMessageBox::Discard)->click();});discard.start();QVERIFY(QMetaObject::invokeMethod(tabs,"tabCloseRequested",Q_ARG(int,0)));QCOMPARE(tabs->count(),1);view->changeTool(QStringLiteral("brush"));view->color=Qt::red;const auto screen=[&](QPointF point){return ((point-view->documentPoint({}))*view->zoom()).toPoint();};QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({10,10}));QTest::mouseMove(view,screen({20,15}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({20,15}));QVERIFY(view->document()->canUndo());QVERIFY(view->document()->dirty());QVERIFY(QMetaObject::invokeMethod(tabs,"tabCloseRequested",Q_ARG(int,0)));discard.stop();QCOMPARE(tabs->count(),0);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QTRY_VERIFY(!view&&lifetime.expired());QTRY_COMPARE(scheduler->pending(),0);QCOMPARE(scheduler->reserved(),qint64(0));QCOMPARE(PagePool::globalStats().pages,0);QCOMPARE(PagePool::globalStats().resident,qint64(0));QCOMPARE(PagePool::globalStats().disk,qint64(0));auto *inspector=dynamic_cast<LayerInspector *>(window.findChild<QWidget *>(QStringLiteral("layer-inspector")));QVERIFY(inspector);QVERIFY(!inspector->findChild<QLineEdit *>(QStringLiteral("property-name")));
    }
    void colorHistorySeparatesLastForegroundTextMaskAndNestedCancel(){
        QTemporaryDir profile;QVERIFY(profile.isValid());const QColor red(QStringLiteral("#b02535")),blue(QStringLiteral("#234ba1")),yellow(QStringLiteral("#d8b130")),green(QStringLiteral("#238754")),orange(QStringLiteral("#cb7134"));
        {
            EditorTestWindow window(nullptr,profile.path());window.show();window.addDocument(blankDocument({160,120},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->setToolColors(red,Qt::white);QCOMPARE(window.lastUsedColor(),red);bool cancelled=false;QTimer::singleShot(0,&window,[&]{if(auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){dialog->setCurrentColor(Qt::green);dialog->reject();cancelled=true;}});QVERIFY(!chooseNativeColor(red,&window,QStringLiteral("Cancel color")).isValid());QVERIFY(cancelled);QCOMPARE(window.lastUsedColor(),red);
            QTimer::singleShot(0,&window,[&]{if(auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){dialog->setCurrentColor(blue);dialog->accept();}});QCOMPARE(chooseNativeColor(red,&window,QStringLiteral("Remember generic color")),blue);QCOMPARE(window.lastUsedColor(),blue);QCOMPARE(view->color,red);const auto document=view->document();const auto before=ProjectStore::metadata(document->snapshot());bool fillCancelled=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog)return;const auto close=qScopeGuard([dialog]{dialog->reject();});auto *color=dialog->findChild<QPushButton *>(QStringLiteral("fill-color"));QVERIFY(color);QCOMPARE(color->text(),blue.name());QTimer::singleShot(0,dialog,[&]{if(auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){picker->setCurrentColor(yellow);picker->accept();}});color->click();QCOMPARE(window.lastUsedColor(),yellow);fillCancelled=true;});window.findChild<QAction *>(QStringLiteral("newFill"))->trigger();QVERIFY(fillCancelled);QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QCOMPARE(window.lastUsedColor(),yellow);QCOMPARE(view->color,red);QVERIFY(!document->dirty());
            view->changeTool(QStringLiteral("text"));const auto point=((QPointF(10,10)-view->documentPoint({}))*view->zoom()).toPoint();QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,point);QVERIFY(view->textEditor());QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("color")).toString(),red.name());QTest::keyClicks(view->textEditor(),QStringLiteral("text"));QTest::keyClick(view->textEditor(),Qt::Key_Return,Qt::ControlModifier);auto *textColor=propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("property-color"));QVERIFY(textColor);QTimer::singleShot(0,&window,[&]{if(auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){picker->setCurrentColor(green);picker->accept();}});textColor->click();QCOMPARE(window.lastTextColor(),green);QCOMPARE(window.lastUsedColor(),green);QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("color")).toString(),green.name());view->setToolColors(orange,Qt::white);QCOMPARE(window.lastUsedColor(),orange);QCOMPARE(window.lastTextColor(),green);
            window.findChild<QAction *>(QStringLiteral("addMask"))->trigger();QTRY_VERIFY(view->maskTarget);QCOMPARE(window.lastUsedColor(),orange);QTimer::singleShot(0,&window,[&]{if(auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){picker->setCurrentColor(Qt::magenta);picker->accept();}});window.findChild<QPushButton *>(QStringLiteral("foreground-color"))->click();QCOMPARE(window.lastUsedColor(),orange);QCOMPARE(window.lastTextColor(),green);QVERIFY(!view->setMaskTarget(false));QVERIFY(!view->maskTarget);QCOMPARE(view->color,orange);const auto revision=document->revision();propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("reset-property-defaults"))->click();QCOMPARE(document->revision(),revision);QCOMPARE(window.lastTextColor(),green);window.addDocument(blankDocument({80,60},std::make_shared<PagePool>()),false);view=window.canvas();view->changeTool(QStringLiteral("text"));QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,((QPointF(5,5)-view->documentPoint({}))*view->zoom()).toPoint());QVERIFY(view->textEditor());QCOMPARE(view->document()->snapshot().find(view->document()->snapshot().activeId())->properties.value(QStringLiteral("color")).toString(),orange.name());QTest::keyClick(view->textEditor(),Qt::Key_Escape);
        }
        {EditorTestWindow restored(nullptr,profile.path());restored.show();QCOMPARE(restored.lastUsedColor(),orange);QCOMPARE(restored.lastTextColor(),green);bool seen=false;QTimer::singleShot(0,&restored,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog)return;const auto close=qScopeGuard([dialog]{dialog->reject();});QCOMPARE(dialog->findChild<QPushButton *>(QStringLiteral("fill-color"))->text(),orange.name());seen=true;});restored.findChild<QAction *>(QStringLiteral("newFill"))->trigger();QVERIFY(seen);}
        {EditorTestWindow isolated;QCOMPARE(isolated.lastUsedColor(),QColor(Qt::black));}
    }
    void parameterLayerMenuEntriesHaveRealPreviews_data(){
        QTest::addColumn<QString>("command");QTest::addColumn<QString>("type");QTest::addColumn<QString>("kind");for(const auto &[command,kind]:std::vector<std::pair<QString,QString>>{{QStringLiteral("newFill"),QStringLiteral("solid")},{QStringLiteral("newGradientFill"),QStringLiteral("gradient")},{QStringLiteral("newPatternFill"),QStringLiteral("pattern")}})QTest::newRow(command.toUtf8())<<command<<QStringLiteral("fill")<<kind;const auto definitions=QJsonDocument::fromJson(CompositorParameterSchema).object().value(QStringLiteral("adjustments")).toObject();for(const auto &kind:definitions.keys())QTest::newRow(kind.toUtf8())<<QStringLiteral("adjustment:")+kind<<QStringLiteral("adjustment")<<kind;
    }
    void parameterLayerMenuEntriesHaveRealPreviews(){
        QFETCH(QString,command);QFETCH(QString,type);QFETCH(QString,kind);EditorTestWindow window;window.show();window.addDocument(blankDocument({64,48},std::make_shared<PagePool>()),false);const auto document=window.canvas()->document();const auto before=ProjectStore::metadata(document->snapshot());const auto source=document->snapshot().layers[0].pixels.contentIdentity();bool seen=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog)return;const auto close=qScopeGuard([dialog]{dialog->reject();});QCOMPARE(dialog->objectName(),type==QStringLiteral("fill")?QStringLiteral("fill-dialog"):QStringLiteral("adjustment-dialog"));QVERIFY(document->inTransaction());QCOMPARE(document->snapshot().layers.size(),size_t(2));const auto *layer=document->snapshot().find(document->snapshot().activeId());QCOMPARE(layer->type(),type);QCOMPARE(layer->properties.value(type==QStringLiteral("fill")?QStringLiteral("fill"):QStringLiteral("adjustment")).toObject().value(QStringLiteral("kind")).toString(),kind);seen=true;});auto *entry=window.findChild<QAction *>(command);QVERIFY(entry);entry->trigger();QVERIFY(seen);QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),source);QVERIFY(!document->inTransaction());QVERIFY(!document->dirty());QVERIFY(!document->canUndo());
    }
    void selectedFillLayerPreviewPixelsDefaultsUndoAndFreshReopen(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({64,48},pool);QImage image(64,48,QImage::Format_RGBA8888);for(int y=0;y<48;++y)for(int x=0;x<64;++x)image.setPixelColor(x,y,QColor((x*17+y*9)%256,(x*7+y*23)%256,(x*29+y*3)%256));snapshot.layers[0].pixels=TiledImage::fromImage(image,pool);EditorTestWindow window;window.show();window.addDocument(snapshot,false);auto *view=window.canvas();const auto document=view->document();const auto source=document->snapshot().layers[0].pixels.contentIdentity();view->setSelection(Selection(QRect(8,8,18,14)));bool done=false;QTimer poll;poll.setInterval(10);connect(&poll,&QTimer::timeout,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog||dialog->objectName()!=QStringLiteral("fill-dialog"))return;poll.stop();auto dismiss=qScopeGuard([dialog]{dialog->reject();});QTimer::singleShot(0,dialog,[]{if(auto *color=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){color->setCurrentColor(QColor(QStringLiteral("#40a020")));color->accept();}});dialog->findChild<QPushButton *>(QStringLiteral("fill-color"))->click();dialog->findChild<QPushButton *>(QStringLiteral("fill-preview-button"))->click();const auto *layer=document->snapshot().find(document->snapshot().activeId());QVERIFY(!layer->mask.isNull());QCOMPARE(layer->properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("defaultColor")).toInt(),0);dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();done=dialog->result()==QDialog::Accepted;if(done)dismiss.dismiss();});poll.start();window.findChild<QAction *>(QStringLiteral("newFill"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(done,10000);QVERIFY(!document->inTransaction());QVERIFY(document->dirty());const auto id=document->snapshot().activeId();const auto frame=render(document->snapshot(),QRect({},document->snapshot().size()));for(int y=0;y<48;++y)for(int x=0;x<64;++x)QCOMPARE(frame.pixelColor(x,y),QRect(8,8,18,14).contains(x,y)?QColor(QStringLiteral("#40a020")):image.pixelColor(x,y));QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),source);QVERIFY(document->undo());QVERIFY(!document->dirty());QCOMPARE(document->snapshot().layers.size(),size_t(1));QVERIFY(document->redo());QCOMPARE(document->snapshot().activeId(),id);QTemporaryDir output;const auto file=output.filePath(QStringLiteral("selected-fill.ccompx"));ProjectStore::save(file,document->snapshot());const auto reopened=ProjectStore::load(file,std::make_shared<PagePool>());QCOMPARE(ProjectStore::metadata(reopened),ProjectStore::metadata(document->snapshot()));QCOMPARE(render(reopened,QRect({},reopened.size())),frame);
        auto *alpha=propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-fill.alpha"));QVERIFY(alpha);alpha->setValue(60);QVERIFY(QMetaObject::invokeMethod(alpha,"editingFinished"));auto *density=window.findChild<QDoubleSpinBox *>(QStringLiteral("mask-property-mask.density"));QVERIFY(density);density->setValue(35);QVERIFY(QMetaObject::invokeMethod(density,"editingFinished"));const auto before=ProjectStore::metadata(document->snapshot());bool checked=false;QTimer second;second.setInterval(10);connect(&second,&QTimer::timeout,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog||dialog->objectName()!=QStringLiteral("fill-dialog"))return;second.stop();const auto close=qScopeGuard([dialog]{dialog->reject();});QCOMPARE(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("fill-opacity"))->value(),.6);QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("density")).toDouble(),.35);checked=true;});second.start();window.findChild<QAction *>(QStringLiteral("newFill"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(checked,10000);QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),source);QTRY_COMPARE(view->scheduler->pending(),0);QCOMPARE(view->scheduler->reserved(),qint64(0));
        auto *fullDensity=window.findChild<QDoubleSpinBox *>(QStringLiteral("mask-property-mask.density"));QVERIFY(fullDensity);fullDensity->setValue(100);QVERIFY(QMetaObject::invokeMethod(fullDensity,"editingFinished"));
        const auto beforeAdjust=ProjectStore::metadata(document->snapshot());const auto beforeFrame=render(document->snapshot(),QRect({},document->snapshot().size()));bool adjusted=false;QTimer adjustPoll;adjustPoll.setInterval(10);connect(&adjustPoll,&QTimer::timeout,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog||dialog->objectName()!=QStringLiteral("adjustment-dialog"))return;adjustPoll.stop();auto dismiss=qScopeGuard([dialog]{dialog->reject();});auto *field=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-brightness"));QVERIFY(field);field->setValue(21);const auto *layer=document->snapshot().find(document->snapshot().activeId());QCOMPARE(layer->properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("density")).toDouble(),1.);dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();adjusted=dialog->result()==QDialog::Accepted;if(adjusted)dismiss.dismiss();});adjustPoll.start();window.findChild<QAction *>(QStringLiteral("adjustment:brightness"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(adjusted,10000);const auto *adjustment=document->snapshot().find(document->snapshot().activeId());QCOMPARE(adjustment->type(),QStringLiteral("adjustment"));QVERIFY(adjustment->pixels.isNull());QCOMPARE(adjustment->properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("values")).toObject().value(QStringLiteral("brightness")).toDouble(),21.);const auto adjustedFrame=render(document->snapshot(),QRect({},document->snapshot().size()));int changed=0;for(int y=0;y<48;++y)for(int x=0;x<64;++x){if(QRect(8,8,18,14).contains(x,y))changed+=adjustedFrame.pixel(x,y)!=beforeFrame.pixel(x,y);else QCOMPARE(adjustedFrame.pixelColor(x,y),beforeFrame.pixelColor(x,y));}QVERIFY(changed>0);QVERIFY(document->undo());QCOMPARE(ProjectStore::metadata(document->snapshot()),beforeAdjust);QVERIFY(document->redo());const auto adjustmentFile=output.filePath(QStringLiteral("selected-adjustment.ccompx"));ProjectStore::save(adjustmentFile,document->snapshot());const auto reopenedAdjustment=ProjectStore::load(adjustmentFile,std::make_shared<PagePool>());QCOMPARE(ProjectStore::metadata(reopenedAdjustment),ProjectStore::metadata(document->snapshot()));QCOMPARE(render(reopenedAdjustment,QRect({},reopenedAdjustment.size())),adjustedFrame);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),source);
    }
    void parameterLayerMaskPreparationRejectsChangedSelectionAndCancelsQueue(){
        EditorTestWindow window;
        window.show();
        window.addDocument(blankDocument({80,60},std::make_shared<PagePool>()),false);
        auto *view=window.canvas();
        const auto document=view->document();
        const auto before=ProjectStore::metadata(document->snapshot());
        auto *scheduler=view->scheduler.data();
        auto *fill=window.findChild<QAction *>(QStringLiteral("newFill"));
        auto *cancel=window.findChild<QAction *>(QStringLiteral("cancelPixelOperation"));
        QVERIFY(fill&&cancel);
        QTRY_COMPARE_WITH_TIMEOUT(scheduler->pending(),0,10000);
        for(int iteration=0;iteration<2;++iteration){
            auto gate=std::make_shared<QSemaphore>();
            auto unblock=qScopeGuard([gate]{gate->release(2);});
            for(int i=0;i<2;++i)scheduler->submit(QStringLiteral("mask-blocker"),QStringLiteral("Controlled wait"),0,
                [gate](const Scheduler::Cancellation &){gate->acquire();return QVariant(true);},[](const Scheduler::Result &){});
            view->setSelection(Selection(QRect(5,5,20,15)));
            // Selection changes may enqueue a preview. Keep unrelated work in
            // the queue to verify that cancelling the mask removes only its job.
            auto delivered=std::make_shared<bool>(false);
            scheduler->submit(QStringLiteral("preview-control"),QStringLiteral("Independent task"),0,
                [](const Scheduler::Cancellation &){return QVariant(true);},
                [delivered](const Scheduler::Result &r){*delivered=!r.cancelled&&r.value.toBool();});
            const int baseline=scheduler->pending();
            fill->trigger();
            QCOMPARE(scheduler->pending(),baseline+1);
            if(!iteration)view->setSelection(Selection(QRect(30,20,10,10)));
            else{
                cancel->trigger();
                QCOMPARE(scheduler->pending(),baseline);
            }
            gate->release(2);
            QTRY_COMPARE_WITH_TIMEOUT(scheduler->pending(),0,10000);
            QVERIFY(*delivered);
            QVERIFY(!QApplication::activeModalWidget());
            QCOMPARE(ProjectStore::metadata(document->snapshot()),before);
            QVERIFY(!document->dirty());
            QCOMPARE(document->historyPosition(),iteration?3:2);
            QVERIFY(!document->inTransaction());
            QCOMPARE(scheduler->reserved(),qint64(0));
        }
    }
    void shapeToolbarDefaultsMultiSelectionFillCancelAndLockAreAtomic(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({320,240},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->snappingEnabled=false;view->showTransform=false;view->changeTool(QStringLiteral("rect"));const auto document=view->document();const auto original=document->snapshot().layers[0].pixels.contentIdentity();const auto number=[&](const char *key,double value){auto *field=window.findChild<QDoubleSpinBox *>(QStringLiteral("shape-tool-")+QString::fromLatin1(key));if(!field)return false;field->setValue(value);return QMetaObject::invokeMethod(field,"editingFinished");};const auto choose=[&](const char *key,const char *value){auto *field=window.findChild<QComboBox *>(QStringLiteral("shape-tool-")+QString::fromLatin1(key));if(!field)return false;const int index=field->findData(QString::fromLatin1(value));if(index<0)return false;field->setCurrentIndex(index);return QMetaObject::invokeMethod(field,"activated",Q_ARG(int,index));};const auto screen=[&](QPointF point){return ((point-view->documentPoint({}))*view->zoom()).toPoint();};const auto draw=[&](QPointF from,QPointF to){QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen(from));QTest::mouseMove(view,screen(to));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen(to));};
        auto *bar=window.findChild<QToolBar *>(QStringLiteral("shape-options"));QVERIFY(bar&&bar->isVisible());QVERIFY(!window.findChild<QDoubleSpinBox *>(QStringLiteral("shape-tool-width"))->isEnabled());window.findChild<QCheckBox *>(QStringLiteral("shape-tool-noStroke"))->click();QVERIFY(number("strokeWidth",4.5));QVERIFY(number("radius",8));QVERIFY(choose("dash","dot"));QVERIFY(choose("strokeAlign","outside"));QVERIFY(choose("lineJoin","bevel"));QVERIFY(!document->dirty());QVERIFY(!document->canUndo());draw({20,20},{100,80});const auto first=document->snapshot().activeId();const auto properties=document->snapshot().find(first)->properties.value(QStringLiteral("shape")).toObject();QCOMPARE(properties.value(QStringLiteral("strokeWidth")).toDouble(),4.5);QCOMPARE(properties.value(QStringLiteral("lineJoin")).toString(),QStringLiteral("bevel"));QCOMPARE(properties.value(QStringLiteral("radii")).toArray().first().toDouble(),8.);
        auto *proportion=window.findChild<QCheckBox *>(QStringLiteral("shape-tool-proportion"));QVERIFY(proportion);proportion->click();const double ratio=properties.value(QStringLiteral("height")).toDouble()/properties.value(QStringLiteral("width")).toDouble();QVERIFY(number("width",160));const auto resized=document->snapshot().find(first)->properties.value(QStringLiteral("shape")).toObject();QCOMPARE(resized.value(QStringLiteral("width")).toDouble(),160.);QVERIFY(std::abs(resized.value(QStringLiteral("height")).toDouble()-160*ratio)<.000001);QVERIFY(document->undo());window.refresh();
        QVERIFY(choose("kind","ellipse"));draw({180,130},{220,160});const auto second=document->snapshot().activeId();document->selectLayers({first,second},first);window.refresh();auto *width=window.findChild<QDoubleSpinBox *>(QStringLiteral("shape-tool-strokeWidth"));QVERIFY(width);QVERIFY(width->property("mixed").toBool());QVERIFY(width->cleanText().isEmpty());const auto before=ProjectStore::metadata(document->snapshot());QVERIFY(number("strokeWidth",6.75));QCOMPARE(document->snapshot().find(first)->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("strokeWidth")).toDouble(),6.75);QCOMPARE(document->snapshot().find(second)->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("strokeWidth")).toDouble(),6.75);QVERIFY(document->undo());window.refresh();QCOMPARE(ProjectStore::metadata(document->snapshot()),before);
        const auto revision=document->revision();bool previewed=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog)return;const auto close=qScopeGuard([dialog]{dialog->reject();});auto *kind=dialog->findChild<QComboBox *>(QStringLiteral("fill-kind"));if(!kind)return;kind->setCurrentIndex(kind->findData(QStringLiteral("gradient")));dialog->findChild<QPushButton *>(QStringLiteral("gradient-add-stop"))->click();dialog->findChild<QPushButton *>(QStringLiteral("fill-preview-button"))->click();previewed=document->inTransaction()&&document->snapshot().find(first)->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("paint")).toObject().value(QStringLiteral("kind"))==QStringLiteral("gradient")&&document->snapshot().find(second)->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("paint")).toObject().value(QStringLiteral("kind"))==QStringLiteral("gradient");});window.findChild<QPushButton *>(QStringLiteral("shape-tool-fill"))->click();QVERIFY(previewed);QCOMPARE(document->revision(),revision);QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QCOMPARE(document->snapshot().selectedLayers,QSet<QString>({first,second}));
        document->edit(QStringLiteral("Lock one target"),[&](Snapshot &state){state.find(second)->properties[QStringLiteral("locked")]=true;});window.refresh();QVERIFY(!width->isEnabled());const auto locked=ProjectStore::metadata(document->snapshot());const auto lockedRevision=document->revision();bool warned=false;QTimer::singleShot(0,&window,[&]{if(auto *warning=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())){warned=true;warning->reject();}});QVERIFY(number("strokeWidth",9.5));QVERIFY(warned);QCOMPARE(document->revision(),lockedRevision);QCOMPARE(ProjectStore::metadata(document->snapshot()),locked);
        window.findChild<QAction *>(QStringLiteral("shapeToolNew"))->trigger();QVERIFY(width->isEnabled());QVERIFY(number("strokeWidth",9.5));QCOMPARE(document->revision(),lockedRevision);QCOMPARE(ProjectStore::metadata(document->snapshot()),locked);bool accepted=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog)return;auto dismiss=qScopeGuard([dialog]{dialog->reject();});auto *kind=dialog->findChild<QComboBox *>(QStringLiteral("fill-kind"));kind->setCurrentIndex(kind->findData(QStringLiteral("gradient")));dialog->findChild<QPushButton *>(QStringLiteral("gradient-add-stop"))->click();auto *buttons=dialog->findChild<QDialogButtonBox *>();buttons->button(QDialogButtonBox::Ok)->click();accepted=dialog->result()==QDialog::Accepted;if(accepted)dismiss.dismiss();});window.findChild<QPushButton *>(QStringLiteral("shape-tool-fill"))->click();QVERIFY(accepted);QCOMPARE(document->revision(),lockedRevision);QCOMPARE(ProjectStore::metadata(document->snapshot()),locked);document->selectLayer(first);window.refresh();draw({180,40},{235,85});const auto *created=document->snapshot().find(document->snapshot().activeId());QCOMPARE(created->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("strokeWidth")).toDouble(),9.5);QCOMPARE(created->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("paint")).toObject().value(QStringLiteral("gradient")).toObject().value(QStringLiteral("stops")).toArray().size(),3);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),original);view->setToolColors(QColor(QStringLiteral("#23904d")),Qt::white);view->changeTool(QStringLiteral("rect"));draw({20,180},{70,220});QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("fill")).toString(),QStringLiteral("#23904d"));const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QTest::qWait(60);window.grab().save(evidence+QStringLiteral("/native-shape-options.png"));}
    }
    void curveToolbarEditsDraftsExistingPathsDefaultsAndNestedCancel(){
        QTemporaryDir profile;QVERIFY(profile.isValid());
        {
            EditorTestWindow window(nullptr,profile.path());window.show();window.addDocument(blankDocument({240,180},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->changeTool(QStringLiteral("penControl"));const auto document=view->document();
            auto *degree=window.findChild<QSpinBox *>(QStringLiteral("curve-degree"));QVERIFY(degree);degree->setValue(7);
            for(const auto &[key,value]:std::vector<std::pair<QString,double>>{{QStringLiteral("strokeWidth"),4.25},{QStringLiteral("dashLength"),8.75},{QStringLiteral("dashGap"),13.5}}){auto *field=window.findChild<QDoubleSpinBox *>(QStringLiteral("curve-tool-")+key);QVERIFY(field);field->setValue(value);QVERIFY(QMetaObject::invokeMethod(field,"editingFinished"));}
            for(const auto &[key,value]:std::vector<std::pair<QString,QString>>{{QStringLiteral("pathStyle"),QStringLiteral("dash")},{QStringLiteral("lineCap"),QStringLiteral("butt")},{QStringLiteral("closure"),QStringLiteral("sharp")}}){auto *field=window.findChild<QComboBox *>(QStringLiteral("curve-tool-")+key);QVERIFY(field);const int index=field->findData(value);QVERIFY(index>=0);field->setCurrentIndex(index);QVERIFY(QMetaObject::invokeMethod(field,"activated",Q_ARG(int,index)));}
            const auto defaults=view->curveToolSettings(true);QCOMPARE(defaults.value(QStringLiteral("degree")).toInt(),7);QCOMPARE(defaults.value(QStringLiteral("strokeWidth")).toDouble(),4.25);QVERIFY(!document->dirty());QVERIFY(!document->canUndo());bool colorCancelled=false;QTimer::singleShot(0,&window,[&]{if(auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){dialog->setCurrentColor(Qt::red);dialog->reject();colorCancelled=true;}});window.findChild<QPushButton *>(QStringLiteral("curve-tool-stroke"))->click();QVERIFY(colorCancelled);QCOMPARE(view->curveToolSettings(true),defaults);
            view->addCurveCoordinate({20,90});view->addCurveCoordinate({90,20});view->addCurveCoordinate({180,120});degree->setValue(11);auto *width=window.findChild<QDoubleSpinBox *>(QStringLiteral("curve-tool-strokeWidth"));width->setValue(99);QVERIFY(QMetaObject::invokeMethod(width,"editingFinished"));QVERIFY(view->curveDrawing());QCOMPARE(view->curveToolSettings().value(QStringLiteral("degree")).toInt(),11);view->setFocus();QTest::keyClick(view,Qt::Key_Escape);QVERIFY(!view->curveDrawing());QCOMPARE(view->curveToolSettings(true),defaults);QVERIFY(!document->dirty());
            view->addCurveCoordinate({20,90});view->addCurveCoordinate({90,20});view->addCurveCoordinate({180,120});QTest::keyClick(view,Qt::Key_Return);QVERIFY(!view->curveDrawing());const auto before=ProjectStore::metadata(document->snapshot());const auto originalFrame=render(document->snapshot(),QRect({},document->snapshot().size()));QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("dashGap")).toDouble(),13.5);degree->setValue(1);QVERIFY(render(document->snapshot(),QRect({},document->snapshot().size()))!=originalFrame);QVERIFY(document->undo());window.refresh();QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QCOMPARE(render(document->snapshot(),QRect({},document->snapshot().size())),originalFrame);
            const auto file=profile.filePath(QStringLiteral("curve.ccompx"));ProjectStore::save(file,document->snapshot());const auto reopened=ProjectStore::load(file,std::make_shared<PagePool>());QCOMPARE(ProjectStore::metadata(reopened),before);QCOMPARE(render(reopened,QRect({},reopened.size())),originalFrame);
            document->edit(QStringLiteral("Lock curve"),[](Snapshot &snapshot){snapshot.find(snapshot.activeId())->properties[QStringLiteral("locked")]=true;});window.refresh();QVERIFY(!degree->isEnabled());QVERIFY(!width->isEnabled());const auto locked=ProjectStore::metadata(document->snapshot());const auto revision=document->revision();bool rejected=false;try{view->setCurveOption(QStringLiteral("strokeWidth"),12);}catch(const std::exception &){rejected=true;}QVERIFY(rejected);QCOMPARE(document->revision(),revision);QCOMPARE(ProjectStore::metadata(document->snapshot()),locked);
        }
        {EditorTestWindow restored(nullptr,profile.path());restored.show();auto *view=restored.canvas();view->changeTool(QStringLiteral("penControl"));const auto defaults=view->curveToolSettings(true);QCOMPARE(defaults.value(QStringLiteral("degree")).toInt(),7);QCOMPARE(defaults.value(QStringLiteral("strokeWidth")).toDouble(),4.25);QCOMPARE(defaults.value(QStringLiteral("lineCap")).toString(),QStringLiteral("butt"));QCOMPARE(defaults.value(QStringLiteral("closure")).toString(),QStringLiteral("sharp"));const auto document=view->document();const auto before=ProjectStore::metadata(document->snapshot());const auto revision=document->revision();restored.findChild<QAction *>(QStringLiteral("curveResetDefaults"))->trigger();QCOMPARE(document->revision(),revision);QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QCOMPARE(view->curveToolSettings(true).value(QStringLiteral("strokeWidth")).toDouble(),2.);QCOMPARE(view->curveToolSettings(true).value(QStringLiteral("degree")).toInt(),3);QCOMPARE(view->preferredPenTool,QStringLiteral("penInterpolate"));}
    }
    void layerDefaultsFollowCommittedPropertiesRestartAndReset(){
        QTemporaryDir profile;QVERIFY(profile.isValid());
        for(int phase=0;phase<2;++phase){EditorTestWindow window(nullptr,profile.path());window.show();window.addDocument(blankDocument({320,240},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->snappingEnabled=false;const auto document=view->document();const auto screen=[&](QPointF point){return ((point-view->documentPoint({}))*view->zoom()).toPoint();};const auto draw=[&](QPointF from,QPointF to){view->changeTool(QStringLiteral("rect"));QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen(from));QTest::mouseMove(view,screen(to));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen(to));};
            draw({20,20},{100,80});QCOMPARE(document->snapshot().layers.size(),size_t(2));
            if(!phase){for(const auto &[name,value]:std::vector<std::pair<QString,double>>{{QStringLiteral("property-opacity"),40},{QStringLiteral("property-shape.strokeWidth"),2.75},{QStringLiteral("property-shape.radii.0"),8}}){auto *field=propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(name);QVERIFY(field);field->setValue(value);QVERIFY(QMetaObject::invokeMethod(field,"editingFinished"));}const auto original=document->snapshot().layers[0].pixels.contentIdentity();draw({180,130},{220,150});QCOMPARE(document->snapshot().layers.size(),size_t(3));const auto *created=document->snapshot().find(document->snapshot().activeId());QCOMPARE(created->properties.value(QStringLiteral("opacity")).toDouble(),.4);const auto shape=created->properties.value(QStringLiteral("shape")).toObject();QCOMPARE(shape.value(QStringLiteral("strokeWidth")).toDouble(),2.75);QVERIFY(shape.value(QStringLiteral("width")).toDouble()<41&&shape.value(QStringLiteral("height")).toDouble()<21);QVERIFY(document->undo());QCOMPARE(document->snapshot().layers.size(),size_t(2));QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),original);}
            else{const auto *created=document->snapshot().find(document->snapshot().activeId());QCOMPARE(created->properties.value(QStringLiteral("opacity")).toDouble(),.4);QCOMPARE(created->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("strokeWidth")).toDouble(),2.75);const auto revision=document->revision();const auto metadata=ProjectStore::metadata(document->snapshot());auto *reset=propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("reset-property-defaults"));QVERIFY(reset);reset->click();QCOMPARE(document->revision(),revision);QCOMPARE(ProjectStore::metadata(document->snapshot()),metadata);draw({180,130},{220,150});created=document->snapshot().find(document->snapshot().activeId());QCOMPARE(created->properties.value(QStringLiteral("opacity")).toDouble(),1.);QCOMPARE(created->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("strokeWidth")).toDouble(),1.);}
        }
    }
    void textAndMaskDefaultsIgnoreCancelledInlinePreviews(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({240,180},std::make_shared<PagePool>()),false);auto *view=window.canvas();const auto document=view->document();const auto screen=[&](QPointF point){return ((point-view->documentPoint({}))*view->zoom()).toPoint();};const auto createText=[&](QPointF point){view->changeTool(QStringLiteral("text"));QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen(point));};createText({20,20});QVERIFY(view->textEditor());QTest::keyClicks(view->textEditor(),QStringLiteral("first"));QTest::keyClick(view->textEditor(),Qt::Key_Return,Qt::ControlModifier);auto *size=propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-fontSize"));QVERIFY(size);size->setValue(18.4);QVERIFY(QMetaObject::invokeMethod(size,"editingFinished"));const auto committed=document->snapshot().activeId();createText({150,100});QVERIFY(view->textEditor());QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("fontSize")).toDouble(),18.4);size=propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-fontSize"));size->setValue(99);QVERIFY(QMetaObject::invokeMethod(size,"editingFinished"));QTest::keyClick(view->textEditor(),Qt::Key_Escape);QCOMPARE(document->snapshot().activeId(),committed);createText({150,100});QVERIFY(view->textEditor());QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("fontSize")).toDouble(),18.4);QTest::keyClicks(view->textEditor(),QStringLiteral("second"));QTest::keyClick(view->textEditor(),Qt::Key_Return,Qt::ControlModifier);
        window.findChild<QAction *>(QStringLiteral("newLayer"))->trigger();window.findChild<QAction *>(QStringLiteral("addMask"))->trigger();QTRY_VERIFY(!document->snapshot().find(document->snapshot().activeId())->mask.isNull());auto *density=window.findChild<QDoubleSpinBox *>(QStringLiteral("mask-property-mask.density"));QVERIFY(density);density->setValue(35);QVERIFY(QMetaObject::invokeMethod(density,"editingFinished"));window.findChild<QAction *>(QStringLiteral("newLayer"))->trigger();window.findChild<QAction *>(QStringLiteral("addMask"))->trigger();QTRY_VERIFY(!document->snapshot().find(document->snapshot().activeId())->mask.isNull());const auto *layer=document->snapshot().find(document->snapshot().activeId());QCOMPARE(layer->properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("density")).toDouble(),.35);QCOMPARE(layer->mask.pixel(0,0),QColor(Qt::white));QVERIFY(!document->inTransaction());
    }
    void nativeToolGroupsRememberPenCycleAndProtectDrafts(){
        QTemporaryDir profile;QVERIFY(profile.isValid());
        {
            EditorTestWindow window(nullptr,profile.path());window.show();window.addDocument(blankDocument({160,120},std::make_shared<PagePool>()),false);window.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&window));auto *view=window.canvas();const auto document=view->document();const auto revision=document->revision();auto *pen=window.findChild<QToolButton *>(QStringLiteral("tool-group-penInterpolate"));auto *move=window.findChild<QToolButton *>(QStringLiteral("tool-group-move"));auto *shape=window.findChild<QToolButton *>(QStringLiteral("tool-group-rect"));QVERIFY(pen&&move&&shape);QCOMPARE(pen->menu()->actions().size(),2);QCOMPARE(move->menu()->actions().size(),2);QCOMPARE(shape->menu()->actions().size(),5);QVERIFY(window.findChild<QAction *>(QStringLiteral("tool-line")));
            bool selected=false;QTimer::singleShot(0,&window,[&]{auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());if(!menu)return;const auto close=qScopeGuard([menu]{menu->close();});for(auto *item:menu->actions())if(item->objectName()==QStringLiteral("tool-penControl")){QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,menu->actionGeometry(item).center());selected=true;return;}});pen->showMenu();QVERIFY(selected);QCOMPARE(view->tool,QStringLiteral("penControl"));QCOMPARE(pen->defaultAction()->objectName(),QStringLiteral("tool-penControl"));
            QSignalSpy oldClick(window.findChild<QAction *>(QStringLiteral("tool-penControl")),&QAction::triggered),newClick(window.findChild<QAction *>(QStringLiteral("tool-penInterpolate")),&QAction::triggered);bool heldMenu=false;
            QTimer::singleShot(520,&window,[&]{auto *menu=pen->menu();const auto close=qScopeGuard([menu]{menu->close();});heldMenu=menu->isVisible();if(heldMenu)QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,menu->actionGeometry(menu->actions().front()).center());});QTest::mousePress(pen,Qt::LeftButton,Qt::NoModifier,{8,pen->height()/2});QTest::qWait(550);QTest::mouseRelease(pen,Qt::LeftButton,Qt::NoModifier,{8,pen->height()/2});QVERIFY(heldMenu);QCOMPARE(oldClick.count(),0);QCOMPARE(newClick.count(),1);QCOMPARE(view->tool,QStringLiteral("penInterpolate"));window.findChild<QAction *>(QStringLiteral("tool-penControl"))->trigger();
            view->setFocus();QTest::keyClick(view,Qt::Key_B);QTest::keyClick(view,Qt::Key_P);QCOMPARE(view->tool,QStringLiteral("penControl"));QTest::keyClick(view,Qt::Key_P,Qt::ShiftModifier);QCOMPARE(view->tool,QStringLiteral("penInterpolate"));QCOMPARE(pen->defaultAction()->objectName(),QStringLiteral("tool-penInterpolate"));QTest::keyClick(view,Qt::Key_P,Qt::ShiftModifier);QCOMPARE(view->tool,QStringLiteral("penControl"));
            QTest::keyClick(view,Qt::Key_V);QTest::keyClick(view,Qt::Key_V,Qt::ShiftModifier);QCOMPARE(view->tool,QStringLiteral("artboard"));QTest::keyClick(view,Qt::Key_V,Qt::ShiftModifier);QCOMPARE(view->tool,QStringLiteral("move"));QTest::keyClick(view,Qt::Key_U);for(const auto &expected:QStringList{QStringLiteral("ellipse"),QStringLiteral("triangle"),QStringLiteral("polygon"),QStringLiteral("line"),QStringLiteral("rect")}){QTest::keyClick(view,Qt::Key_U,Qt::ShiftModifier);QCOMPARE(view->tool,expected);if(expected==QStringLiteral("ellipse")){auto *entry=window.findChild<QAction *>(QStringLiteral("tool-ellipse"));QVERIFY(entry->isChecked());QVERIFY(shape->isVisible());QCOMPARE(shape->defaultAction(),entry);}else QCOMPARE(shape->defaultAction()->objectName(),QStringLiteral("tool-")+expected);}
            QTest::keyClick(view,Qt::Key_B);QTest::keyPress(view,Qt::Key_P);QCOMPARE(view->tool,QStringLiteral("penControl"));QTest::qWait(270);QTest::keyRelease(view,Qt::Key_P);QCOMPARE(view->tool,QStringLiteral("brush"));QCOMPARE(view->preferredPenTool,QStringLiteral("penControl"));QCOMPARE(document->revision(),revision);QVERIFY(!document->dirty());
            QTest::keyClick(view,Qt::Key_P);view->addCurveCoordinate({20,20});view->addCurveCoordinate({70,45});QVERIFY(view->curveDrawing());QTest::keyClick(view,Qt::Key_P,Qt::ShiftModifier);QVERIFY(view->curveDrawing());QCOMPARE(view->tool,QStringLiteral("penInterpolate"));QVERIFY(!document->dirty());view->addCurveCoordinate({100,30});QTest::keyClick(view,Qt::Key_Return);QVERIFY(!view->curveDrawing());QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("mode")).toString(),QStringLiteral("interpolate"));QVERIFY(document->undo());QVERIFY(!document->dirty());
            window.findChild<QAction *>(QStringLiteral("tool-penControl"))->trigger();window.addDocument(blankDocument({80,60},std::make_shared<PagePool>()),false);view=window.canvas();QTest::keyClick(view,Qt::Key_P);QCOMPARE(view->tool,QStringLiteral("penControl"));const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())window.grab().save(evidence+QStringLiteral("/native-tool-groups.png"));
        }
        {EditorTestWindow restored(nullptr,profile.path());restored.show();auto *view=restored.canvas();QCOMPARE(view->preferredPenTool,QStringLiteral("penControl"));restored.findChild<QAction *>(QStringLiteral("tool-penShortcut"))->trigger();QCOMPARE(view->tool,QStringLiteral("penControl"));QVERIFY(!view->document()->inTransaction());}
    }
    void quickAdjustmentParentDestructionCancelsOwnedPreview(){
        auto parent=std::make_unique<QWidget>();parent->show();QSemaphore gate;Scheduler scheduler(nullptr,1);auto unblock=qScopeGuard([&]{gate.release();});scheduler.submit(QStringLiteral("blocker"),QStringLiteral("Controlled wait"),0,[&](const Scheduler::Cancellation &){gate.acquire();return QVariant(true);},[](const Scheduler::Result &){});auto snapshot=blankDocument({48,32},std::make_shared<PagePool>());snapshot.layers[0].pixels.setPixel(7,9,Qt::red);auto document=std::make_shared<Document>(snapshot);const auto original=document->snapshot().layers[0].pixels.contentIdentity();int lateNotifications=0;bool destroyed=false;QTimer::singleShot(0,&scheduler,[&]{QPointer<QDialog> dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto dismiss=qScopeGuard([dialog]{if(dialog)dialog->reject();});dialog->findChild<QDoubleSpinBox *>(QStringLiteral("adjust-brightness"))->setValue(137);QVERIFY(dialog->property("previewPending").toBool());parent.reset();destroyed=true;QVERIFY(!dialog);});QVERIFY(!editQuickAdjustment(parent.get(),document,{},scheduler,[&]{if(!parent)++lateNotifications;}));gate.release();QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,10000);QVERIFY(destroyed);QVERIFY(!document->inTransaction());QVERIFY(!document->dirty());QVERIFY(!document->canUndo());QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),original);QCOMPARE(lateNotifications,0);QCOMPARE(scheduler.reserved(),qint64(0));
    }
    void quickAdjustmentMenuRejectsMaskAndLockedAncestors(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({48,32},pool);source=pixelCommand(source,QStringLiteral("addMask"),{},Qt::black,1,false,pool);EditorTestWindow window;window.show();window.addDocument(source,false);auto *view=window.canvas();QVERIFY(view->setMaskTarget(true));const auto identity=view->document()->snapshot().layers[0].pixels.contentIdentity();window.findChild<QAction *>(QStringLiteral("adjust"))->trigger();QVERIFY(!QApplication::activeModalWidget());QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("蒙版")));QVERIFY(!view->document()->inTransaction());QVERIFY(!view->document()->dirty());QCOMPARE(view->document()->snapshot().layers[0].pixels.contentIdentity(),identity);
        auto locked=blankDocument({48,32},pool);Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Locked ancestor")),{}, {}};group.properties[QStringLiteral("locked")]=true;locked.layers[0].properties[QStringLiteral("parentId")]=group.id();locked.layers.push_back(group);window.addDocument(locked,false);bool warned=false;QTimer::singleShot(0,&window,[&]{if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())){const auto *box=qobject_cast<QMessageBox *>(dialog);warned=box&&box->text().contains(QStringLiteral("未锁定"));dialog->reject();}});window.findChild<QAction *>(QStringLiteral("adjust"))->trigger();QVERIFY(warned);QVERIFY(!QApplication::activeModalWidget());QVERIFY(!window.canvas()->document()->inTransaction());QVERIFY(!window.canvas()->document()->dirty());
    }
    void quickAdjustmentMenuPreviewResetCancelAndSingleUndo(){
        QFile fixture(QStringLiteral(COMPOSITOR_FIXTURES "/quick-adjust-oracles.json"));QVERIFY(fixture.open(QIODevice::ReadOnly));const auto root=QJsonDocument::fromJson(fixture.readAll()).object();QJsonObject reference;for(const auto &value:root.value(QStringLiteral("cases")).toArray())if(value.toObject().value(QStringLiteral("name"))==QStringLiteral("rectangle-mixed-blur"))reference=value.toObject();QVERIFY(!reference.isEmpty());const auto input=QImage::fromData(QByteArray::fromBase64(root.value(QStringLiteral("input")).toString().toLatin1()),"PNG");const auto expected=QImage::fromData(QByteArray::fromBase64(reference.value(QStringLiteral("png")).toString().toLatin1()),"PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument(input.size(),pool);snapshot.layers[0].pixels=TiledImage::fromImage(input,pool);EditorTestWindow window;window.show();window.addDocument(snapshot,false);window.canvas()->setSelection(Selection(13,11,57,41));const auto document=window.canvas()->document();const auto original=document->snapshot().layers[0].pixels.contentIdentity();const auto historyBefore=document->historyPosition();auto *command=window.findChild<QAction *>(QStringLiteral("adjust"));QVERIFY(command);
        for(const bool apply:{false,true}){bool observed=false;QTimer::singleShot(0,&window,[&]{QPointer<QDialog> dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto dismiss=qScopeGuard([dialog]{if(dialog)dialog->reject();});QCOMPARE(dialog->objectName(),QStringLiteral("quick-adjust-dialog"));auto *buttons=dialog->findChild<QDialogButtonBox *>();QVERIFY(buttons);const auto defaults=root.value(QStringLiteral("defaults")).toObject();for(auto it=defaults.begin();it!=defaults.end();++it){auto *control=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("adjust-")+it.key());QVERIFY(control);QCOMPARE(control->value(),it.value().toDouble());control->setValue(reference.value(QStringLiteral("settings")).toObject().value(it.key()).toDouble());}QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("previewPending").toBool(),10000);QVERIFY(buttons->button(QDialogButtonBox::Ok)->isEnabled());const auto actual=document->snapshot().layers[0].pixels.region(QRect({},input.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);int alpha=0,color=0;for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width();++x){const auto a=actual.pixel(x,y),e=expected.pixel(x,y);alpha=std::max(alpha,std::abs(qAlpha(a)-qAlpha(e)));color=std::max({color,std::abs(qRed(a)-qRed(e)),std::abs(qGreen(a)-qGreen(e)),std::abs(qBlue(a)-qBlue(e))});}QVERIFY(alpha<=1);QVERIFY(color<=2);
                if(!apply){dialog->findChild<QPushButton *>(QStringLiteral("quick-adjust-reset"))->click();QTRY_VERIFY(!dialog->property("previewPending").toBool());QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),original);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("adjust-brightness"))->setValue(150);QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("previewPending").toBool(),10000);}const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(apply&&!evidence.isEmpty()){QTest::qWait(30);dialog->grab().save(evidence+QStringLiteral("/native-quick-adjust.png"));}observed=true;dismiss.dismiss();buttons->button(apply?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();});command->trigger();QVERIFY(observed);QVERIFY(!document->inTransaction());if(!apply){QVERIFY(!document->dirty());QCOMPARE(document->historyPosition(),historyBefore);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),original);}}
        QVERIFY(document->dirty());const auto adjusted=document->snapshot().layers[0].pixels.pixelHash();QVERIFY(document->undo());QVERIFY(!document->dirty());QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),original);QVERIFY(document->redo());QCOMPARE(document->snapshot().layers[0].pixels.pixelHash(),adjusted);QTemporaryDir output;const auto path=output.filePath(QStringLiteral("adjusted.ccompx"));ProjectStore::save(path,document->snapshot());QCOMPARE(ProjectStore::load(path,std::make_shared<PagePool>()).layers[0].pixels.pixelHash(),adjusted);
    }
    void quickAdjustmentCancelledQueueAndForeignTransactionAreProtected(){
        for(const bool replacement:{false,true}){QWidget parent;parent.show();QSemaphore gate;Scheduler scheduler(nullptr,1);auto unblock=qScopeGuard([&]{gate.release();});scheduler.submit(QStringLiteral("blocker"),QStringLiteral("Controlled wait"),0,[&](const Scheduler::Cancellation &){gate.acquire();return QVariant(true);},[](const Scheduler::Result &){});auto snapshot=blankDocument({48,32},std::make_shared<PagePool>());snapshot.layers[0].pixels.setPixel(7,9,QColor(110,70,190));auto document=std::make_shared<Document>(snapshot);const auto original=document->snapshot().layers[0].pixels.contentIdentity();quint64 foreign=0;bool observed=false;
            QTimer::singleShot(0,&parent,[&]{QPointer<QDialog> dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto dismiss=qScopeGuard([dialog]{if(dialog)dialog->reject();});dialog->findChild<QDoubleSpinBox *>(QStringLiteral("adjust-brightness"))->setValue(137);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("adjust-hue"))->setValue(67);QVERIFY(dialog->property("previewPending").toBool());QVERIFY(!dialog->findChild<QPushButton *>(QStringLiteral("quick-adjust-apply"))->isEnabled());QCOMPARE(scheduler.pending(),2);if(replacement){QVERIFY(!document->commit());document->begin(QStringLiteral("Replacement transaction"));foreign=document->transactionSerial();gate.release();QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,10000);QVERIFY(document->inTransaction());QCOMPARE(document->transactionSerial(),foreign);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),original);QVERIFY(dialog->findChild<QLabel *>(QStringLiteral("quick-adjust-status"))->text().contains(QStringLiteral("文档已经变化")));document->preview([](Snapshot &state){state.layers[0].properties[QStringLiteral("opacity")]=.25;});}observed=true;dismiss.dismiss();dialog->reject();});QVERIFY(!editQuickAdjustment(&parent,document,{},scheduler,[]{}));gate.release();QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,10000);QCOMPARE(scheduler.reserved(),qint64(0));QVERIFY(observed);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),original);if(replacement){QVERIFY(document->inTransaction());QCOMPARE(document->transactionSerial(),foreign);QCOMPARE(document->snapshot().layers[0].properties.value(QStringLiteral("opacity")).toDouble(),.25);QVERIFY(document->commit());QVERIFY(document->undo());}else QVERIFY(!document->inTransaction());QVERIFY(!document->dirty());}
    }
    void maskTargetRestoresColorsAcrossCommandsAndSavedDefaults(){
        QTemporaryDir directory;const QColor foreground(QStringLiteral("#24739b")),background(QStringLiteral("#e8b143"));
        {EditorTestWindow window(nullptr,directory.path());window.show();window.addDocument(blankDocument({64,48},std::make_shared<PagePool>()),false);auto *view=window.canvas();auto document=view->document();view->setToolColors(foreground,background);window.findChild<QAction *>(QStringLiteral("addMask"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(view->maskTarget,10000);QVERIFY(window.findChild<QWidget *>(QStringLiteral("mask-inspector"))->isVisible());QCOMPARE(view->color,QColor(Qt::black));QCOMPARE(view->backgroundColor,QColor(Qt::white));QVERIFY(!document->snapshot().layers[0].mask.isNull());auto *workspace=window.findChild<PanelWorkspace *>();QVERIFY(workspace);auto *maskDock=workspace->findDockWidget(QStringLiteral("mask-dock"));QVERIFY(maskDock);maskDock->toggleView(false);window.refresh();QVERIFY(maskDock->isHidden());auto *toggle=window.findChild<QAction *>(QStringLiteral("toggleMaskTarget"));toggle->trigger();QVERIFY(!view->maskTarget);QCOMPARE(view->color,foreground);QCOMPARE(view->backgroundColor,background);toggle->trigger();QVERIFY(view->maskTarget);QVERIFY(window.findChild<QWidget *>(QStringLiteral("mask-inspector"))->isVisible());window.findChild<QPushButton *>(QStringLiteral("swatch-RGB-#bc3750"))->click();QCOMPARE(view->color.red(),view->color.green());window.findChild<QAction *>(QStringLiteral("applyMask"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(!view->maskTarget,10000);QVERIFY(document->snapshot().layers[0].mask.isNull());QCOMPARE(view->color,foreground);QCOMPARE(view->backgroundColor,background);window.findChild<QAction *>(QStringLiteral("undo"))->trigger();QVERIFY(!document->snapshot().layers[0].mask.isNull());QVERIFY(!view->maskTarget);toggle->trigger();QVERIFY(view->maskTarget);window.findChild<QAction *>(QStringLiteral("newLayer"))->trigger();QVERIFY(!view->maskTarget);QCOMPARE(view->color,foreground);window.findChild<QAction *>(QStringLiteral("undo"))->trigger();toggle->trigger();QVERIFY(view->maskTarget);QTimer discard;connect(&discard,&QTimer::timeout,&window,[]{if(auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))box->button(QMessageBox::Discard)->click();});discard.start(1);QVERIFY(window.close());discard.stop();}
        {EditorTestWindow window(nullptr,directory.path());QVERIFY(!window.canvas()->maskTarget);QCOMPARE(window.canvas()->color,foreground);QCOMPARE(window.canvas()->backgroundColor,background);window.findChild<QAction *>(QStringLiteral("toggleMaskTarget"))->trigger();QVERIFY(!window.canvas()->maskTarget);QCOMPARE(window.canvas()->color,foreground);QCOMPARE(window.canvas()->backgroundColor,background);}
    }
    void floatingCanvasKeepsPresentationShortcutsAndReleasesGpu(){
        QCOMPARE(GpuCompositor::allocatedBytes(),qint64(0));
        {EditorTestWindow window;window.show();auto snapshot=blankDocument({160,120},std::make_shared<PagePool>());QImage image(160,120,QImage::Format_RGBA8888);for(int y=0;y<120;++y)for(int x=0;x<160;++x)image.setPixelColor(x,y,QColor(31+(x/32)*29,49+(y/24)*17,123));snapshot.layers[0].pixels=TiledImage::fromImage(image,snapshot.layers[0].pixels.pool());window.addDocument(snapshot,false);auto *view=window.canvas();view->actualSize();auto document=view->document();auto *manager=window.findChild<PanelWorkspace *>();auto *dock=manager->findDockWidget(QStringLiteral("canvas-dock"));QVERIFY(dock);QTest::qWait(80);const auto original=manager->layoutState();
            for(int step=0;step<6;++step){if(step%2==0)dock->setFloating();else QVERIFY(manager->restoreLayout(original));QTRY_COMPARE(dock->isInFloatingContainer(),step%2==0);manager->showPanel(QStringLiteral("canvas-dock"));QTRY_VERIFY_WITH_TIMEOUT(!view->interacting()&&view->effectsReady(),10000);if(QGuiApplication::platformName()==QStringLiteral("windows")){QTRY_COMPARE(view->renderBackend(),view->devicePixelRatioF()==1?QStringLiteral("gpu"):QStringLiteral("cpu-presented"));auto *surface=view->findChild<QWidget *>(QStringLiteral("native-gpu-surface"));QVERIFY(surface);const auto actual=surface->grab().toImage();QVERIFY(!actual.isNull());const auto point=(QPointF(48,48)-view->documentPoint({}))*view->zoom();const QPoint physical(qRound(point.x()*view->devicePixelRatioF()),qRound(point.y()*view->devicePixelRatioF()));QVERIFY(actual.rect().contains(physical));const auto pixel=actual.pixelColor(physical),expected=image.pixelColor(48,48);QVERIFY(std::abs(pixel.red()-expected.red())<=2);QVERIFY(std::abs(pixel.green()-expected.green())<=2);QVERIFY(std::abs(pixel.blue()-expected.blue())<=2);}}
            dock->setFloating();auto *floating=dock->floatingDockContainer();QVERIFY(floating);floating->show();floating->raise();floating->activateWindow();QVERIFY(QTest::qWaitForWindowActive(floating));view->setFocus();QTRY_VERIFY(view->hasFocus());QVERIFY(document->edit(QStringLiteral("Pixel edit"),[](Snapshot &state){state.layers[0].pixels.setPixel(4,5,Qt::red);}));QTest::keyClick(view,Qt::Key_Z,Qt::ControlModifier);QTRY_VERIFY(!document->dirty());QCOMPARE(document->snapshot().layers[0].pixels.pixel(4,5),image.pixelColor(4,5));QTest::keyClick(view,Qt::Key_O);QCOMPARE(view->tool,QStringLiteral("ellipse"));
        }QCOMPARE(GpuCompositor::allocatedBytes(),qint64(0));
    }
    void toolColorsButtonsFitAndExposeBothSwatches(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.resize(1440,900);window.show();window.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&window));auto *view=window.canvas();const auto revision=view->document()->revision();auto *colors=window.findChild<QWidget *>(QStringLiteral("tool-color-squares"));auto *toolbar=window.findChild<QToolBar *>(QStringLiteral("tools"));QVERIFY(colors&&toolbar);QTRY_VERIFY(colors->isVisible());QVERIFY(toolbar->rect().contains(QRect(colors->mapTo(toolbar,QPoint()),colors->size())));
        auto *swap=colors->findChild<QToolButton *>(QStringLiteral("tool-colors-swap"));auto *defaults=colors->findChild<QToolButton *>(QStringLiteral("tool-colors-default"));QVERIFY(swap&&defaults);for(auto *button:{swap,defaults}){QCOMPARE(button->size(),QSize(16,16));QCOMPARE(button->iconSize(),QSize(16,16));QVERIFY(!button->icon().isNull());QVERIFY(colors->rect().contains(QRect(button->mapTo(colors,QPoint()),button->size())));}QVERIFY(!swap->geometry().intersects(defaults->geometry()));
        const QColor foreground(QStringLiteral("#24739b")),background(QStringLiteral("#e8b143"));view->setToolColors(foreground,background);QTest::mouseClick(swap,Qt::LeftButton,Qt::NoModifier,swap->rect().center());QCOMPARE(view->color,background);QCOMPARE(view->backgroundColor,foreground);QTest::mouseClick(defaults,Qt::LeftButton,Qt::NoModifier,defaults->rect().center());QCOMPARE(view->color,QColor(Qt::black));QCOMPARE(view->backgroundColor,QColor(Qt::white));view->setToolColors(foreground,background);
        const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QVERIFY(QDir().mkpath(evidence));QVERIFY(colors->grab().save(QDir(evidence).filePath(QStringLiteral("tool-colors-detail.png"))));const QRect area(colors->mapTo(toolbar,QPoint()),colors->size());QVERIFY(toolbar->grab(area.adjusted(-2,-4,2,4).intersected(toolbar->rect())).save(QDir(evidence).filePath(QStringLiteral("tool-colors-toolbar-detail.png"))));}
        for(bool back:{false,true}){const QPoint point=back?QPoint(36,38):QPoint(12,12);QVERIFY2(colors->childAt(point)==nullptr,back?"Background swatch is covered by a child button":"Foreground swatch is covered by a child button");bool opened=false;QColor initial;QTimer::singleShot(0,&window,[&]{if(auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){const auto close=qScopeGuard([picker]{picker->reject();});opened=true;initial=picker->currentColor();picker->setCurrentColor(QColor(QStringLiteral("#a359d1")));}});QTest::mouseClick(colors,Qt::LeftButton,Qt::NoModifier,point);QVERIFY(opened);QCOMPARE(initial,back?background:foreground);QCOMPARE(view->color,foreground);QCOMPARE(view->backgroundColor,background);}
        QCOMPARE(view->document()->revision(),revision);QVERIFY(!view->document()->canUndo());for(auto *button:{swap,defaults}){QCOMPARE(button->size(),QSize(16,16));QVERIFY(colors->rect().contains(button->geometry()));}
    }
    void toolColorsSwapResetGradientAndPersist(){
        QTemporaryDir directory;
        {EditorTestWindow window(nullptr,directory.path());window.show();window.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&window));auto *view=window.canvas();view->setFocus();QTRY_VERIFY(view->hasFocus());const auto document=view->document();const auto revision=document->revision();view->gradientDefaults=QJsonObject{{QStringLiteral("type"),QStringLiteral("linear")},{QStringLiteral("stops"),QJsonArray{QJsonObject{{QStringLiteral("position"),0},{QStringLiteral("color"),QStringLiteral("#111111")},{QStringLiteral("opacity"),.4}},QJsonObject{{QStringLiteral("position"),.37},{QStringLiteral("color"),QStringLiteral("#70a930")},{QStringLiteral("opacity"),.6}},QJsonObject{{QStringLiteral("position"),1},{QStringLiteral("color"),QStringLiteral("#eeeeee")},{QStringLiteral("opacity"),.8}}}}};const QJsonValue middle=view->gradientDefaults.value(QStringLiteral("stops")).toArray()[1];view->setToolColors(QColor(QStringLiteral("#123456")),QColor(QStringLiteral("#abcdef")));QTest::keyClick(view,Qt::Key_X);QCOMPARE(view->color,QColor(QStringLiteral("#abcdef")));QCOMPARE(view->backgroundColor,QColor(QStringLiteral("#123456")));auto stops=view->currentGradient().value(QStringLiteral("stops")).toArray();QCOMPARE(stops[0].toObject().value(QStringLiteral("color")).toString(),QStringLiteral("#111111"));QCOMPARE(stops[1],middle);QCOMPARE(stops[2].toObject().value(QStringLiteral("opacity")).toDouble(),.8);QTest::keyClick(view,Qt::Key_D);QCOMPARE(view->color,QColor(Qt::black));QCOMPARE(view->backgroundColor,QColor(Qt::white));QCOMPARE(document->revision(),revision);QVERIFY(!document->canUndo());view->setToolColors(QColor(QStringLiteral("#176f9d")),QColor(QStringLiteral("#e3a13b")));QTimer::singleShot(0,&window,[]{if(auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))box->button(QMessageBox::Discard)->click();});QVERIFY(window.close());}
        {EditorTestWindow window(nullptr,directory.path());QCOMPARE(window.canvas()->color,QColor(QStringLiteral("#176f9d")));QCOMPARE(window.canvas()->backgroundColor,QColor(QStringLiteral("#e3a13b")));QCOMPARE(window.canvas()->gradientDefaults.value(QStringLiteral("stops")).toArray().size(),3);QVERIFY(!window.canvas()->document()->canUndo());}
    }
    void nativePanelsExposeAllSixAndRestoreTheirLayout(){
        QTemporaryDir directory;const QStringList names{QStringLiteral("swatches"),QStringLiteral("properties"),QStringLiteral("mask"),QStringLiteral("brush"),QStringLiteral("layers"),QStringLiteral("canvas")};const QStringList commands{QStringLiteral("panelSwatches"),QStringLiteral("panelProperties"),QStringLiteral("panelMask"),QStringLiteral("panelBrush"),QStringLiteral("panelLayers"),QStringLiteral("panelCanvas")};
        {EditorTestWindow window(nullptr,directory.path());window.show();window.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&window));auto snapshot=blankDocument({64,48},std::make_shared<PagePool>());snapshot=pixelCommand(snapshot,QStringLiteral("addMask"),{},Qt::black,1,false,snapshot.layers[0].pixels.pool());window.addDocument(snapshot,false);auto document=window.canvas()->document();const auto revision=document->revision();auto *manager=window.findChild<PanelWorkspace *>();QVERIFY(manager);QTest::qWait(80);const auto original=manager->layoutState();
            for(int i=0;i<names.size();++i){auto *dock=manager->findDockWidget(names[i]+QStringLiteral("-dock"));QVERIFY2(dock,qPrintable(names[i]));auto *command=window.findChild<QAction *>(commands[i]);QVERIFY(command);dock->toggleView(false);command->trigger();QTRY_VERIFY(dock->isVisible());dock->setFloating();QTRY_VERIFY(dock->isInFloatingContainer());QVERIFY(manager->restoreLayout(original));QTRY_VERIFY(!dock->isInFloatingContainer());}QCOMPARE(document->revision(),revision);QVERIFY(!document->dirty());
            manager->showPanel(QStringLiteral("mask-dock"));auto *mask=window.findChild<QDoubleSpinBox *>(QStringLiteral("mask-property-mask.density"));QVERIFY(mask);mask->setValue(60);QVERIFY(QMetaObject::invokeMethod(mask,"editingFinished"));QCOMPARE(document->snapshot().layers[0].properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("density")).toDouble(),.6);QVERIFY(document->undo());QVERIFY(!document->dirty());manager->showPanel(QStringLiteral("swatches-dock"));
            auto *swatch=window.findChild<QPushButton *>(QStringLiteral("swatch-RGB-#bc3750"));QVERIFY(swatch);swatch->click();QCOMPARE(window.canvas()->color,QColor(QStringLiteral("#bc3750")));QVERIFY(!document->dirty());auto *search=window.findChild<QLineEdit *>(QStringLiteral("swatch-search"));QVERIFY(search);search->setText(QStringLiteral("no-match"));for(auto *button:window.findChildren<QPushButton *>())if(button->property("swatchFamily").isValid())QVERIFY(button->isHidden());search->clear();QVERIFY(!swatch->isHidden());
            manager->findDockWidget(QStringLiteral("canvas-dock"))->setFloating();manager->findDockWidget(QStringLiteral("layers-dock"))->setFloating();manager->findDockWidget(QStringLiteral("properties-dock"))->toggleView(false);QTimer discard;connect(&discard,&QTimer::timeout,&window,[]{if(auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))box->button(QMessageBox::Discard)->click();});discard.start(1);QVERIFY(window.close());discard.stop();}
        {EditorTestWindow window(nullptr,directory.path());window.show();auto *manager=window.findChild<PanelWorkspace *>();auto *canvas=manager->findDockWidget(QStringLiteral("canvas-dock")),*layers=manager->findDockWidget(QStringLiteral("layers-dock")),*properties=manager->findDockWidget(QStringLiteral("properties-dock"));QVERIFY(canvas&&layers&&properties);QTRY_VERIFY(canvas->isInFloatingContainer());QVERIFY(layers->isInFloatingContainer());QVERIFY(properties->isClosed());auto *reset=window.findChild<QAction *>(QStringLiteral("resetPanelWorkspace"));QVERIFY(reset);const auto revision=window.canvas()->document()->revision();reset->trigger();for(const auto &name:names){auto *dock=manager->findDockWidget(name+QStringLiteral("-dock"));QVERIFY(!dock->isInFloatingContainer());QVERIFY(!dock->isClosed());}QCOMPARE(window.canvas()->document()->revision(),revision);}

    }
    void textToolShortcutKeepsInlineInputAndRestoresAfterCommit_data(){QTest::addColumn<bool>("held");QTest::newRow("tap")<<false;QTest::newRow("hold")<<true;}
    void textToolShortcutKeepsInlineInputAndRestoresAfterCommit(){
        QFETCH(bool,held);EditorTestWindow window;window.show();window.addDocument(blankDocument({160,120},std::make_shared<PagePool>()),false);window.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&window));auto *view=window.canvas();view->setFocus();QTRY_VERIFY(view->hasFocus());const auto document=view->document();QTest::keyPress(view,Qt::Key_T);QCOMPARE(view->tool,QStringLiteral("text"));if(held)QTest::qWait(270);QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,((QPointF(30,30)-view->documentPoint({}))*view->zoom()).toPoint());QVERIFY(view->textEditor());QTest::keyRelease(view->textEditor(),Qt::Key_T);QTest::keyClicks(view->textEditor(),QStringLiteral("bov"));QCOMPARE(view->textEditor()->toPlainText(),QStringLiteral("bov"));QCOMPARE(view->tool,QStringLiteral("text"));QTest::keyClick(view->textEditor(),Qt::Key_Return,Qt::ControlModifier);QVERIFY(!view->textEditor());QCOMPARE(view->tool,held?QStringLiteral("move"):QStringLiteral("text"));QCOMPARE(document->snapshot().layers.size(),size_t(2));QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("text")).toString(),QStringLiteral("bov"));QVERIFY(document->undo());QCOMPARE(document->snapshot().layers.size(),size_t(1));QVERIFY(!document->dirty());
    }
    void toolShortcutsSupportHeldGesturesAndFocusCancellation(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({64,64},std::make_shared<PagePool>()),false);window.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&window));auto *view=window.canvas();view->setFocus();QTRY_VERIFY(view->hasFocus());const auto document=view->document();const auto original=document->snapshot().layers[0].pixels.contentIdentity();const auto screen=[&](QPointF point){return ((point-view->documentPoint({}))*view->zoom()).toPoint();};
        QTest::keyClick(view,Qt::Key_B);QCOMPARE(view->tool,QStringLiteral("brush"));QTest::keyPress(view,Qt::Key_O);QCOMPARE(view->tool,QStringLiteral("ellipse"));QTest::qWait(140);QKeyEvent repeated(QEvent::KeyPress,Qt::Key_O,Qt::NoModifier,QStringLiteral("o"),true);QApplication::sendEvent(view,&repeated);QTest::qWait(140);QTest::keyRelease(view,Qt::Key_O);QCOMPARE(view->tool,QStringLiteral("brush"));QVERIFY(!document->dirty());
        view->changeTool(QStringLiteral("move"));QTest::keyPress(view,Qt::Key_B);QTest::qWait(270);QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({10,10}));QVERIFY(document->inTransaction());QTest::keyRelease(view,Qt::Key_B);QCOMPARE(view->tool,QStringLiteral("brush"));QVERIFY(document->inTransaction());QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({20,15}));QCOMPARE(view->tool,QStringLiteral("move"));QVERIFY(document->dirty());QVERIFY(document->undo());QVERIFY(!document->dirty());QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),original);
        QTest::keyPress(view,Qt::Key_B);QTest::qWait(270);QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({10,10}));QVERIFY(document->inTransaction());QFocusEvent lost(QEvent::FocusOut,Qt::ActiveWindowFocusReason);QApplication::sendEvent(view,&lost);QCOMPARE(view->tool,QStringLiteral("move"));QVERIFY(!document->inTransaction());QVERIFY(!document->dirty());QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),original);QTest::keyRelease(view,Qt::Key_B);
        view->setFocus();QTest::keyPress(view,Qt::Key_B);QTest::qWait(270);window.findChild<QAction *>(QStringLiteral("tool-ellipse"))->trigger();QTest::keyRelease(view,Qt::Key_B);QCOMPARE(view->tool,QStringLiteral("ellipse"));auto *name=propertiesInspector(window)->widget()->findChild<QLineEdit *>(QStringLiteral("property-name"));QVERIFY(name);name->setFocus();name->selectAll();QTest::keyClicks(name,QStringLiteral("bov"));QCOMPARE(name->text(),QStringLiteral("bov"));QCOMPARE(view->tool,QStringLiteral("ellipse"));
    }
    void helpAndExitMenusPreserveCancelledDocuments(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({32,24},std::make_shared<PagePool>()),true);auto *tabs=window.findChild<QTabWidget *>(QStringLiteral("document-tabs"));QCOMPARE(tabs->count(),2);const auto active=window.canvas()->document();const auto revision=active->revision();auto *exit=window.findChild<QAction *>(QStringLiteral("close")),*help=window.findChild<QAction *>(QStringLiteral("help"));QVERIFY(exit);QVERIFY(help);QCOMPARE(window.findChild<QAction *>(QStringLiteral("tool-ellipse"))->shortcut(),QKeySequence(QStringLiteral("O")));
        window.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&window));window.canvas()->setFocus();QTRY_VERIFY(window.canvas()->hasFocus());QTest::keyClick(window.canvas(),Qt::Key_O);QTRY_COMPARE(window.canvas()->tool,QStringLiteral("ellipse"));
        bool inspected=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog)return;auto *table=dialog->findChild<QTableWidget *>(QStringLiteral("shortcut-table"));if(table){bool save=false,ellipse=false;for(int row=0;row<table->rowCount();++row){save|=table->item(row,1)->text()==QKeySequence::keyBindings(QKeySequence::Save).front().toString(QKeySequence::NativeText);ellipse|=table->item(row,1)->text()==QStringLiteral("O");}inspected=dialog->objectName()==QStringLiteral("help-dialog")&&save&&ellipse;}const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QTest::qWait(30);dialog->grab().save(evidence+QStringLiteral("/native-help.png"));}dialog->accept();});help->trigger();QVERIFY(inspected);QCOMPARE(active->revision(),revision);QVERIFY(active->dirty());
        bool cancelled=false;QTimer::singleShot(0,&window,[&]{auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());if(box){cancelled=true;box->button(QMessageBox::Cancel)->click();}});exit->trigger();QVERIFY(cancelled);QVERIFY(window.isVisible());QCOMPARE(tabs->count(),2);QCOMPARE(window.canvas()->document(),active);QCOMPARE(active->revision(),revision);QVERIFY(active->dirty());
        QTimer discard;int prompts=0;connect(&discard,&QTimer::timeout,&window,[&]{auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());if(box){++prompts;box->button(QMessageBox::Discard)->click();}});discard.start(1);exit->trigger();discard.stop();QCOMPARE(prompts,2);QCOMPARE(tabs->count(),0);QVERIFY(!window.isVisible());
    }
    void jpegExportDialogQualityCancellationAndPersistence(){
        const bool previous=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);const auto restore=qScopeGuard([&]{QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,previous);});QTemporaryDir directory;const auto profile=directory.filePath(QStringLiteral("profile")),target=directory.filePath(QStringLiteral("image.jpg"));{QFile original(target);QVERIFY(original.open(QIODevice::WriteOnly));original.write("protected output");}
        auto source=blankDocument({600,140},std::make_shared<PagePool>());QImage pixels(source.size(),QImage::Format_RGBA8888);pixels.fill(QColor(220,10,80,128));source.layers[0].pixels=TiledImage::fromImage(pixels,source.layers[0].pixels.pool());const auto identity=source.layers[0].pixels.contentIdentity();QByteArray referenceTables;{QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/jpeg-export-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));for(const auto &value:QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();if(entry.value(QStringLiteral("quality")).toInt()==76){referenceTables=jpegQuantizationTables(QByteArray::fromBase64(entry.value(QStringLiteral("jpeg")).toString().toLatin1()));break;}}}QVERIFY(!referenceTables.isEmpty());
        const auto exportDialog=[&](EditorTestWindow &window,bool accept,int initial){bool fileVisited=false,optionsVisited=false;QTimer watchdog;watchdog.setSingleShot(true);connect(&watchdog,&QTimer::timeout,&window,[&]{if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget()))dialog->reject();});watchdog.start(10000);QTimer::singleShot(0,&window,[&]{auto *options=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(options);const auto close=qScopeGuard([options]{if(options->isVisible())options->reject();});QCOMPARE(options->objectName(),QStringLiteral("export-dialog"));auto *quality=options->findChild<QSlider *>(QStringLiteral("export-quality"));QVERIFY(quality);QCOMPARE(quality->minimum(),10);QCOMPARE(quality->maximum(),100);QCOMPARE(quality->value(),initial);quality->setValue(76);auto *format=options->findChild<QComboBox *>(QStringLiteral("export-format"));QVERIFY(format);format->setCurrentIndex(format->findData(QStringLiteral("jpeg")));optionsVisited=true;if(accept)QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);fileVisited=true;dialog->setOption(QFileDialog::DontConfirmOverwrite,true);dialog->selectFile(target);static_cast<QDialog *>(dialog)->accept();});options->findChild<QDialogButtonBox *>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();});window.findChild<QAction *>(QStringLiteral("export"))->trigger();watchdog.stop();QVERIFY(optionsVisited);QCOMPARE(fileVisited,accept);};
        {EditorTestWindow window(nullptr,profile);window.show();window.addDocument(source,false);const auto document=window.canvas()->document();exportDialog(window,false,92);{QFile unchanged(target);QVERIFY(unchanged.open(QIODevice::ReadOnly));QCOMPARE(unchanged.readAll(),QByteArray("protected output"));}exportDialog(window,true,92);QTRY_VERIFY2_WITH_TIMEOUT(window.statusBar()->currentMessage().startsWith(QStringLiteral("导出完成")),qPrintable(window.statusBar()->currentMessage()),15000);const auto image=QImage(target);QVERIFY(!image.isNull());QCOMPARE(image.size(),source.size());QCOMPARE(qRound(image.dotsPerMeterX()*.0254),300);QFile encoded(target);QVERIFY(encoded.open(QIODevice::ReadOnly));QCOMPARE(jpegQuantizationTables(encoded.readAll()),referenceTables);QVERIFY(!document->dirty());QCOMPARE(document->revision(),quint64(0));QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);}
        {EditorTestWindow restored(nullptr,profile);restored.show();restored.addDocument(source,false);exportDialog(restored,false,76);}
    }
    void standardQtDialogButtonsAreChinese(){QVERIFY(translator_);QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);QCOMPARE(buttons.button(QDialogButtonBox::Cancel)->text(),QStringLiteral("取消"));QVERIFY(buttons.button(QDialogButtonBox::Ok)->text().contains(QStringLiteral("确")));}
    void propertyCallbacksAndJobsRespectDocumentAndWindowLifetime(){
        const auto textDocument=[](){auto source=blankDocument({120,90},std::make_shared<PagePool>());Layer text{baseLayer(QStringLiteral("text"),QStringLiteral("Text")),{},{}};text.properties[QStringLiteral("text")]=QStringLiteral("Text");text.properties[QStringLiteral("font")]=QStringLiteral("Segoe UI");text.properties[QStringLiteral("fontSize")]=20;text.properties[QStringLiteral("bold")]=false;text.properties[QStringLiteral("color")]=QStringLiteral("#225588");const auto id=text.id();source.layers.push_back(text);source.properties[QStringLiteral("activeId")]=id;source.selectedLayers={id};return std::make_shared<Document>(source);};
        auto first=textDocument(),second=textDocument();LayerInspector inspector;inspector.setDocument(first);QPointer<QDoubleSpinBox> previous=inspector.findChild<QDoubleSpinBox *>(QStringLiteral("property-fontSize"));QVERIFY(previous);previous->setValue(26);inspector.setDocument(second);QVERIFY(previous);QVERIFY(QMetaObject::invokeMethod(previous,"editingFinished"));QCOMPARE(first->snapshot().find(first->snapshot().activeId())->properties.value(QStringLiteral("fontSize")).toDouble(),20.);QCOMPARE(second->snapshot().find(second->snapshot().activeId())->properties.value(QStringLiteral("fontSize")).toDouble(),20.);QVERIFY(!first->dirty());QVERIFY(!second->dirty());
        auto pool=std::make_shared<PagePool>();std::weak_ptr<Document> closed;std::atomic_bool started=false,finished=false;{
            auto window=std::make_unique<EditorTestWindow>();window->show();auto source=blankDocument({120,90},pool);source.layers[0].pixels.setPixel(50,40,Qt::blue);window->addDocument(std::move(source),false);auto *view=window->canvas();closed=view->document();auto *name=window->findChild<QLineEdit *>(QStringLiteral("property-name"));QVERIFY(name);name->setFocus();name->setText(QStringLiteral("Uncommitted inspector input"));
            view->scheduler->submit(view->document()->id(),QStringLiteral("Owned lifecycle worker"),1024*1024,[&](const Scheduler::Cancellation &cancel)->QVariant{started.store(true);while(!cancel->load())QThread::msleep(1);finished.store(true);return true;},[](const Scheduler::Result &){});QTRY_VERIFY_WITH_TIMEOUT(started.load(),3000);window.reset();
        }QVERIFY(finished.load());QVERIFY(closed.expired());pool->trim();QCOMPARE(pool->stats().pages,0);QCOMPARE(pool->stats().resident,qint64(0));QCOMPARE(pool->stats().disk,qint64(0));
    }
    void styleFieldsDefaultsNestedColorAndCancel(){
        bool expired=false;QTimer watchdog;watchdog.setSingleShot(true);connect(&watchdog,&QTimer::timeout,this,[&]{expired=true;qWarning()<<"Style test dialog watchdog";for(auto *widget:QApplication::topLevelWidgets())qWarning()<<widget->metaObject()->className()<<widget->objectName()<<widget->isVisible();for(auto *widget:QApplication::topLevelWidgets())if(auto *dialog=qobject_cast<QDialog *>(widget);dialog&&dialog->isVisible()){if(auto *message=qobject_cast<QMessageBox *>(dialog))qWarning()<<message->text();dialog->reject();}});watchdog.start(15000);
        QTemporaryDir directory;QSettings settings(directory.filePath(QStringLiteral("settings.ini")),QSettings::IniFormat);Scheduler scheduler;auto source=blankDocument({64,48},std::make_shared<PagePool>());QImage raw(64,48,QImage::Format_RGBA8888);raw.fill(QColor(70,100,150,220));source.layers[0].pixels=TiledImage::fromImage(raw,source.layers[0].pixels.pool());const auto identity=source.layers[0].pixels.contentIdentity();const auto properties=source.layers[0].properties;Document document(source);QWidget parent;int previews=0;const auto definitions=QJsonDocument::fromJson(CompositorParameterSchema).object().value(QStringLiteral("effects")).toObject();
        QTimer::singleShot(0,[&]{auto *dialog=dynamic_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);const auto close=qScopeGuard([&]{if(dialog->isVisible())dialog->reject();});auto *list=dialog->findChild<QListWidget *>(QStringLiteral("styles-list"));QVERIFY(list);QCOMPARE(list->count(),11);
            for(int row=1;row<list->count();++row){qInfo()<<"Style default row"<<row;list->setCurrentRow(row);const auto kind=list->item(row)->data(Qt::UserRole).toString();auto defaults=definitions.value(kind).toObject().value(QStringLiteral("defaults")).toObject();const QJsonObject expanded{{QStringLiteral("bevelStyle"),QStringLiteral("InrB")},{QStringLiteral("highlightBlend"),QStringLiteral("screen")},{QStringLiteral("shadowBlend"),QStringLiteral("multiply")},{QStringLiteral("range"),100},{QStringLiteral("gradientScale"),100},{QStringLiteral("patternScale"),100}};for(auto it=expanded.begin();it!=expanded.end();++it)if(!defaults.contains(it.key()))defaults[it.key()]=it.value();auto *enabled=dialog->findChild<QCheckBox *>(QStringLiteral("effect-enabled"));QVERIFY(enabled);QCOMPARE(enabled->isChecked(),defaults.value(QStringLiteral("enabled")).toBool());list->item(row)->setCheckState(Qt::Checked);QVERIFY(document.snapshot().layers[0].properties.value(QStringLiteral("styles")).toObject().value(kind).toObject().value(QStringLiteral("enabled")).toBool());
                for(auto *field:dialog->findChildren<QDoubleSpinBox *>()){if(!field->objectName().startsWith(QStringLiteral("effect-")))continue;const auto key=field->objectName().mid(7);const double multiplier=key==QStringLiteral("opacity")||key==QStringLiteral("shadowOpacity")?100:1;QCOMPARE(field->value(),defaults.value(key).toDouble()*multiplier);field->setValue(field->value()+.33<=field->maximum()?field->value()+.33:field->value()-.33);QCOMPARE(document.snapshot().layers[0].properties.value(QStringLiteral("styles")).toObject().value(kind).toObject().value(key).toDouble(),field->value()/multiplier);}
                for(auto *field:dialog->findChildren<QComboBox *>()){if(!field->objectName().startsWith(QStringLiteral("effect-")))continue;const auto key=field->objectName().mid(7);QCOMPARE(field->currentData().toString(),defaults.value(key).toString(field->findData(QStringLiteral("source-over"))>=0?QStringLiteral("source-over"):field->itemData(0).toString()));field->setCurrentIndex((field->currentIndex()+1)%field->count());QCOMPARE(document.snapshot().layers[0].properties.value(QStringLiteral("styles")).toObject().value(kind).toObject().value(key).toString(),field->currentData().toString());}
                for(auto *field:dialog->findChildren<QCheckBox *>()){if(field->objectName()!=QStringLiteral("effect-texture")&&field->objectName()!=QStringLiteral("effect-invert"))continue;const auto key=field->objectName().mid(7);QCOMPARE(field->isChecked(),defaults.value(key).toBool());field->setChecked(!field->isChecked());QCOMPARE(document.snapshot().layers[0].properties.value(QStringLiteral("styles")).toObject().value(kind).toObject().value(key).toBool(),field->isChecked());}
            }
            int colorRow=-1;for(int i=1;i<list->count();++i)if(list->item(i)->data(Qt::UserRole).toString()==QStringLiteral("colorOverlay"))colorRow=i;QVERIFY(colorRow>0);list->setCurrentRow(colorRow);const auto previous=document.snapshot().layers[0].properties.value(QStringLiteral("styles"));auto *button=dialog->findChild<QPushButton *>(QStringLiteral("effect-color"));QVERIFY(button);const auto label=button->text();QTimer::singleShot(0,[&]{auto *picker=dynamic_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(picker);picker->setCurrentColor(Qt::green);picker->reject();});button->click();QCOMPARE(button->text(),label);QCOMPARE(document.snapshot().layers[0].properties.value(QStringLiteral("styles")),previous);QVERIFY(previews>20);dialog->reject();
        });
        editStyles(&parent,document,[&]{++previews;},settings,scheduler);QVERIFY(!expired);QVERIFY(!document.inTransaction());QVERIFY(!document.dirty());QVERIFY(!document.canUndo());QCOMPARE(document.snapshot().layers[0].properties,properties);QCOMPARE(document.snapshot().layers[0].pixels.contentIdentity(),identity);QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,5000);
        auto locked=source;Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Locked")),{},{}};group.properties[QStringLiteral("locked")]=true;locked.layers[0].properties[QStringLiteral("parentId")]=group.id();locked.layers.push_back(group);Document guarded(locked);QVERIFY_THROWS_EXCEPTION(std::runtime_error,editStyles(&parent,guarded,[]{},settings,scheduler));QVERIFY(!guarded.inTransaction());QVERIFY(!guarded.dirty());
    }
    void styleMenuGradientPresetsPreviewSaveUndoAndPersistence(){
        QString phase=QStringLiteral("opening");bool expired=false;QTimer watchdog;watchdog.setSingleShot(true);connect(&watchdog,&QTimer::timeout,this,[&]{expired=true;qWarning()<<"Style menu watchdog"<<phase;for(auto *widget:QApplication::topLevelWidgets())qWarning()<<widget->metaObject()->className()<<widget->objectName()<<widget->isVisible();for(auto *widget:QApplication::topLevelWidgets())if(auto *dialog=qobject_cast<QDialog *>(widget);dialog&&dialog->isVisible()){if(auto *message=qobject_cast<QMessageBox *>(dialog))qWarning()<<message->text();dialog->reject();}});watchdog.start(20000);
        QTemporaryDir directory;QJsonObject committedGradient;const auto foreground=QColor(QStringLiteral("#d24466"));
        {
            EditorTestWindow window(nullptr,directory.path());window.show();auto source=blankDocument({120,90},std::make_shared<PagePool>());QImage raw(120,90,QImage::Format_RGBA8888);raw.fill(QColor(30,80,130));source.layers[0].pixels=TiledImage::fromImage(raw,source.layers[0].pixels.pool());const auto id=source.layers[0].id(),identity=QString::fromLatin1(source.layers[0].pixels.contentIdentity().toHex());const auto properties=source.layers[0].properties;window.addDocument(source,false);auto *view=window.canvas();view->color=foreground;auto document=view->document();
            QTimer::singleShot(0,[&]{auto *dialog=dynamic_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);const auto close=qScopeGuard([&]{if(dialog->isVisible())dialog->reject();});auto *list=dialog->findChild<QListWidget *>(QStringLiteral("styles-list"));QVERIFY(list);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("effect-fillOpacity"))->setValue(42);int index=-1;for(int i=1;i<list->count();++i)if(list->item(i)->data(Qt::UserRole).toString()==QStringLiteral("gradientOverlay"))index=i;QVERIFY(index>0);list->setCurrentRow(index);list->item(index)->setCheckState(Qt::Checked);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("effect-angle"))->setValue(37);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("effect-opacity"))->setValue(65);const auto before=document->snapshot().find(id)->properties.value(QStringLiteral("styles"));phase=QStringLiteral("first gradient");qInfo()<<phase;
                QTimer::singleShot(0,[&]{auto *fill=dynamic_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(fill);const auto close=qScopeGuard([&]{if(fill->isVisible())fill->reject();});phase=QStringLiteral("first gradient controls");qInfo()<<phase;auto *kind=fill->findChild<QComboBox *>(QStringLiteral("fill-kind"));QVERIFY(kind);QCOMPARE(kind->count(),1);QCOMPARE(kind->currentData().toString(),QStringLiteral("gradient"));auto *stops=fill->findChild<QTableWidget *>(QStringLiteral("gradient-stops"));fill->findChild<QPushButton *>(QStringLiteral("gradient-add-stop"))->click();QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().find(id)->properties.value(QStringLiteral("styles")).toObject().value(QStringLiteral("gradientOverlay")).toObject().value(QStringLiteral("gradient")).toObject().value(QStringLiteral("stops")).toArray().size(),3,3000);QCOMPARE(stops->rowCount(),3);fill->reject();});dialog->findChild<QPushButton *>(QStringLiteral("effect-gradient-editor"))->click();QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("styles")),before);phase=QStringLiteral("second gradient");qInfo()<<phase;
                QTimer::singleShot(0,[&]{auto *fill=dynamic_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(fill);const auto close=qScopeGuard([&]{if(fill->isVisible())fill->reject();});phase=QStringLiteral("second gradient controls");qInfo()<<phase;auto *preset=fill->findChild<QComboBox *>(QStringLiteral("gradient-preset"));QVERIFY(preset);preset->setCurrentIndex(preset->findData(QStringLiteral("foreground-transparent")));QVERIFY(QMetaObject::invokeMethod(preset,"activated",Q_ARG(int,preset->currentIndex())));fill->findChild<QPushButton *>(QStringLiteral("gradient-add-stop"))->click();auto *stops=fill->findChild<QTableWidget *>(QStringLiteral("gradient-stops"));QCOMPARE(stops->rowCount(),3);static_cast<QDoubleSpinBox *>(stops->cellWidget(2,0))->setValue(.3);static_cast<QDoubleSpinBox *>(stops->cellWidget(2,2))->setValue(.4);auto *buttons=fill->findChild<QDialogButtonBox *>();QVERIFY(buttons);buttons->button(QDialogButtonBox::Ok)->click();});dialog->findChild<QPushButton *>(QStringLiteral("effect-gradient-editor"))->click();const auto effect=document->snapshot().find(id)->properties.value(QStringLiteral("styles")).toObject().value(QStringLiteral("gradientOverlay")).toObject();QCOMPARE(effect.value(QStringLiteral("angle")).toDouble(),37.);committedGradient=effect.value(QStringLiteral("gradient")).toObject();QCOMPARE(committedGradient.value(QStringLiteral("stops")).toArray().size(),3);QCOMPARE(committedGradient.value(QStringLiteral("stops")).toArray()[0].toObject().value(QStringLiteral("color")).toString(),foreground.name());
                phase=QStringLiteral("presets and preview");qInfo()<<phase;auto *preview=dialog->findChild<QCheckBox *>(QStringLiteral("styles-preview"));preview->setChecked(false);QCOMPARE(document->snapshot().find(id)->properties,properties);auto *name=dialog->findChild<QLineEdit *>(QStringLiteral("style-preset-name"));auto *save=dialog->findChild<QPushButton *>(QStringLiteral("style-save-preset"));QVERIFY(name&&save);for(int i=0;i<21;++i){name->setText(QStringLiteral("Style %1").arg(i));save->click();}save->click();auto *presets=dialog->findChild<QComboBox *>(QStringLiteral("style-presets"));QCOMPARE(presets->count(),21);dialog->findChild<QPushButton *>(QStringLiteral("styles-reset"))->click();presets->setCurrentIndex(1);QCOMPARE(document->snapshot().find(id)->properties,properties);preview->setChecked(true);QVERIFY(document->snapshot().find(id)->properties.value(QStringLiteral("styles")).toObject().value(QStringLiteral("gradientOverlay")).toObject().value(QStringLiteral("enabled")).toBool());auto *sample=dialog->findChild<QLabel *>(QStringLiteral("styles-sample"));QVERIFY(sample);QTRY_VERIFY_WITH_TIMEOUT(!sample->property("samplePending").toBool()&&!sample->pixmap().isNull(),5000);QTRY_VERIFY_WITH_TIMEOUT(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("effect-fillOpacity"))->isVisible(),1000);QTest::qWait(30);const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())QVERIFY(dialog->grab().save(evidence+QStringLiteral("/native-layer-styles.png")));preview->setChecked(false);dialog->accept();
            });
            window.findChild<QAction *>(QStringLiteral("layerStyles"))->trigger();QVERIFY(!expired);QCOMPARE(document->revision(),quint64(1));QVERIFY(document->dirty());const auto applied=document->snapshot().find(id)->properties;QCOMPARE(applied.value(QStringLiteral("fillOpacity")).toDouble(),.42);QCOMPARE(applied.value(QStringLiteral("styles")).toObject().value(QStringLiteral("gradientOverlay")).toObject().value(QStringLiteral("gradient")).toObject(),committedGradient);QCOMPARE(QString::fromLatin1(document->snapshot().find(id)->pixels.contentIdentity().toHex()),identity);QCOMPARE(view->gradientDefaults.value(QStringLiteral("stops")),committedGradient.value(QStringLiteral("stops")));QCOMPARE(view->gradientOpacity,.65);const auto path=directory.filePath(QStringLiteral("styles.ccompx"));ProjectStore::save(path,document->snapshot());const auto reopened=ProjectStore::load(path,std::make_shared<PagePool>());QCOMPARE(reopened.find(id)->properties,applied);QVERIFY(document->undo());QVERIFY(!document->dirty());QCOMPARE(document->snapshot().find(id)->properties,properties);
        }
        {EditorTestWindow reopened(nullptr,directory.path());QCOMPARE(reopened.canvas()->gradientDefaults.value(QStringLiteral("stops")),committedGradient.value(QStringLiteral("stops")));QCOMPARE(reopened.canvas()->gradientOpacity,.65);auto document=reopened.canvas()->document();const bool initialDirty=document->dirty();const auto initialRevision=document->revision();QTimer::singleShot(0,[&]{auto *dialog=dynamic_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);const auto close=qScopeGuard([&]{if(dialog->isVisible())dialog->reject();});auto *presets=dialog->findChild<QComboBox *>(QStringLiteral("style-presets"));QVERIFY(presets);QCOMPARE(presets->count(),21);QCOMPARE(presets->itemText(1),QStringLiteral("Style 20"));dialog->accept();});reopened.findChild<QAction *>(QStringLiteral("layerStyles"))->trigger();QCOMPARE(document->dirty(),initialDirty);QCOMPARE(document->revision(),initialRevision);QVERIFY(!document->canUndo());}
    }
    void fractionalTextSizeChangesGlyphMetricsAndRendering(){try{
        auto source=blankDocument({320,100},std::make_shared<PagePool>());Layer text{baseLayer(QStringLiteral("text"),QStringLiteral("Fractional")),{},{}};text.properties[QStringLiteral("text")]=QStringLiteral("MMMMMMMM");text.properties[QStringLiteral("font")]=QStringLiteral("Segoe UI");text.properties[QStringLiteral("fontSize")]=18.1;text.properties[QStringLiteral("bold")]=false;text.properties[QStringLiteral("color")]=QStringLiteral("#124478");text.properties[QStringLiteral("x")]=12;text.properties[QStringLiteral("y")]=10;source.layers.push_back(text);const auto before=render(source,QRect({},source.size()));const double first=layoutText(text.properties).size.width();source.layers.back().properties[QStringLiteral("fontSize")]=18.4;const double last=layoutText(source.layers.back().properties).size.width();QVERIFY2(last>first+.5,qPrintable(QStringLiteral("Fractional glyph advance %1 -> %2").arg(first).arg(last)));QVERIFY(render(source,QRect({},source.size()))!=before);QTemporaryDir directory;ProjectStore::save(directory.filePath(QStringLiteral("fractional.ccompx")),source);const auto restored=ProjectStore::load(directory.filePath(QStringLiteral("fractional.ccompx")),std::make_shared<PagePool>());QCOMPARE(restored.layers.back().properties.value(QStringLiteral("fontSize")).toDouble(),18.4);QCOMPARE(render(restored,QRect({},restored.size())),render(source,QRect({},source.size())));
    }catch(const std::exception &error){QFAIL(error.what());}}
    void fractionalTextInspectorAndInlineEditing(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({400,200},pool);Layer text{baseLayer(QStringLiteral("text"),QStringLiteral("Fractional")),{},{}};const auto id=text.id();text.properties[QStringLiteral("text")]=QStringLiteral("MMMMMMMM");text.properties[QStringLiteral("font")]=QStringLiteral("Segoe UI");text.properties[QStringLiteral("fontSize")]=18.1;text.properties[QStringLiteral("bold")]=false;text.properties[QStringLiteral("color")]=QStringLiteral("#225588");text.properties[QStringLiteral("x")]=40;text.properties[QStringLiteral("y")]=30;source.layers.push_back(text);source.properties[QStringLiteral("activeId")]=id;source.selectedLayers={id};EditorTestWindow window;window.show();window.addDocument(source,false);auto *view=window.canvas();view->actualSize();auto document=view->document();const auto before=render(document->snapshot(),QRect({},source.size()));QTest::qWait(20);auto *field=propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-fontSize"));QVERIFY(field);field->setFocus();field->setValue(18.4);QVERIFY(QMetaObject::invokeMethod(field,"editingFinished"));QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("fontSize")).toDouble(),18.4);QVERIFY(render(document->snapshot(),QRect({},source.size()))!=before);
        view->tool=QStringLiteral("text");const auto point=((QPointF(45,35)-view->documentPoint(QPointF()))*view->zoom()).toPoint();QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,point);auto *editor=view->textEditor();QVERIFY(editor);const auto width=QFontMetricsF(editor->font()).horizontalAdvance(QStringLiteral("MMMMMMMM"))*textFontScale(document->snapshot().find(id)->properties);QVERIFY(width>layoutText(text.properties).size.width()+.5);QTest::keyClick(editor,Qt::Key_End);QTest::keyClicks(editor,QStringLiteral("Z"));view->finishText(true);QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("fontSize")).toDouble(),18.4);QVERIFY(document->snapshot().find(id)->properties.value(QStringLiteral("text")).toString().endsWith(QLatin1Char('Z')));QVERIFY(document->undo());QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("text")).toString(),QStringLiteral("MMMMMMMM"));QVERIFY(document->undo());QVERIFY(!document->dirty());QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("fontSize")).toDouble(),18.1);
    }
    void transformedParagraphHandlesResizeWithinOneEdit(){
        auto source=blankDocument({700,500},std::make_shared<PagePool>());Layer layer{baseLayer(QStringLiteral("text"),QStringLiteral("Paragraph")),{},{}};const auto id=layer.id();for(const auto &[key,value]:QJsonObject{{QStringLiteral("x"),200},{QStringLiteral("y"),100},{QStringLiteral("text"),QStringLiteral("段落文字框")},{QStringLiteral("font"),QStringLiteral("Microsoft YaHei")},{QStringLiteral("fontSize"),24},{QStringLiteral("bold"),false},{QStringLiteral("color"),QStringLiteral("#3377aa")},{QStringLiteral("textMode"),QStringLiteral("paragraph")},{QStringLiteral("boxWidth"),220},{QStringLiteral("boxHeight"),130},{QStringLiteral("rotation"),27},{QStringLiteral("scale"),1.3},{QStringLiteral("scaleY"),.8},{QStringLiteral("skew"),.2}}.asKeyValueRange())layer.properties[key.toString()]=value;source.layers.push_back(layer);source.properties[QStringLiteral("activeId")]=id;source.selectedLayers={id};auto document=std::make_shared<Document>(source);CanvasView view(document);view.resize(860,640);view.show();view.actualSize();view.tool=QStringLiteral("text");const auto screen=[&](QPointF point){return ((point-view.documentPoint(QPointF()))*view.zoom()).toPoint();};const auto originalTransform=layerTransform(layer.properties);QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen(originalTransform.map(QPointF(20,20))));auto *editor=view.textEditor();QVERIFY(editor);auto *surface=view.findChild<QGraphicsView *>(QStringLiteral("native-text-surface"));QVERIFY(surface);
        const auto handle=[&](const QString &name){QPointF result(-1000,-1000);for(auto *item:surface->scene()->items())if(item->data(0).toString()==QStringLiteral("text-handle-")+name)result=item->scenePos();return result.toPoint();};
        const auto endpoint=screen(originalTransform.map(QPointF(280,170)));const auto expectedLocal=originalTransform.inverted().map(view.documentPoint(endpoint));const auto start=handle(QStringLiteral("se"));QVERIFY(start.x()>0);QTest::mousePress(surface->viewport(),Qt::LeftButton,Qt::NoModifier,start);QTest::mouseMove(surface->viewport(),endpoint);QTest::mouseRelease(surface->viewport(),Qt::LeftButton,Qt::NoModifier,endpoint);auto current=document->snapshot().find(id)->properties;QVERIFY(std::abs(current.value(QStringLiteral("boxWidth")).toDouble()-expectedLocal.x())<.00001);QVERIFY(std::abs(current.value(QStringLiteral("boxHeight")).toDouble()-expectedLocal.y())<.00001);QCOMPARE(current.value(QStringLiteral("x")),layer.properties.value(QStringLiteral("x")));QCOMPARE(current.value(QStringLiteral("y")),layer.properties.value(QStringLiteral("y")));QVERIFY(document->inTransaction());QCOMPARE(document->revision(),quint64(0));
        const auto before=current;const auto transform=layerTransform(before);const auto destination=screen(transform.map(QPointF(20,10)));const auto local=transform.inverted().map(view.documentPoint(destination));const auto origin=transform.map(local);QTest::mousePress(surface->viewport(),Qt::LeftButton,Qt::NoModifier,handle(QStringLiteral("nw")));QTest::mouseMove(surface->viewport(),destination);QTest::mouseRelease(surface->viewport(),Qt::LeftButton,Qt::NoModifier,destination);current=document->snapshot().find(id)->properties;QVERIFY(std::abs(current.value(QStringLiteral("x")).toDouble()-origin.x())<.00001);QVERIFY(std::abs(current.value(QStringLiteral("y")).toDouble()-origin.y())<.00001);QVERIFY(std::abs(current.value(QStringLiteral("boxWidth")).toDouble()-(before.value(QStringLiteral("boxWidth")).toDouble()-local.x()))<.00001);QTRY_VERIFY_WITH_TIMEOUT(editor->hasFocus(),1000);QTest::keyClick(editor,Qt::Key_Return,Qt::ControlModifier);QCOMPARE(document->revision(),quint64(1));QVERIFY(document->undo());QCOMPARE(document->snapshot().find(id)->properties,layer.properties);QVERIFY(!document->dirty());QVERIFY(!document->canUndo());
    }
    void transformedTextEditingPreservesImeAndTransaction(){
        QTemporaryDir directory;auto source=blankDocument({700,500},std::make_shared<PagePool>());Layer layer{baseLayer(QStringLiteral("text"),QStringLiteral("Transformed text")),{}, {}};const auto id=layer.id();layer.properties[QStringLiteral("x")]=170;layer.properties[QStringLiteral("y")]=100;layer.properties[QStringLiteral("text")]=QStringLiteral("中文原文");layer.properties[QStringLiteral("font")]=QStringLiteral("Microsoft YaHei");layer.properties[QStringLiteral("fontSize")]=24;layer.properties[QStringLiteral("bold")]=false;layer.properties[QStringLiteral("color")]=QStringLiteral("#45aabb");layer.properties[QStringLiteral("textMode")]=QStringLiteral("paragraph");layer.properties[QStringLiteral("boxWidth")]=220;layer.properties[QStringLiteral("boxHeight")]=130;layer.properties[QStringLiteral("rotation")]=27;layer.properties[QStringLiteral("scale")]=1.3;layer.properties[QStringLiteral("scaleY")]=.8;layer.properties[QStringLiteral("skew")]=.2;source.layers.push_back(layer);source.properties[QStringLiteral("activeId")]=id;source.selectedLayers={id};auto document=std::make_shared<Document>(source);CanvasView view(document);view.resize(860,640);view.show();view.actualSize();view.tool=QStringLiteral("text");const auto transform=layerTransform(layer.properties);const auto screen=[&](QPointF local){return ((transform.map(local)-view.documentPoint(QPointF()))*view.zoom()).toPoint();};
        QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen({20,20}));auto *editor=view.textEditor();QVERIFY(editor);QTRY_VERIFY_WITH_TIMEOUT(editor->hasFocus(),1000);const auto expectedDpr=qEnvironmentVariable("COMPOSITOR_EXPECTED_DPR");if(!expectedDpr.isEmpty())QCOMPARE(view.devicePixelRatioF(),expectedDpr.toDouble());const auto actual=view.textEditorTransform();for(QPointF point:{QPointF(0,0),QPointF(220,0),QPointF(0,130),QPointF(110,65)})QVERIFY(QLineF(actual.map(point),(transform.map(point)-view.documentPoint(QPointF()))*view.zoom()).length()<.000001);
        QVERIFY(editor->testAttribute(Qt::WA_InputMethodEnabled));QCOMPARE(editor->font().pixelSize(),24);QCOMPARE(editor->lineWrapMode(),QPlainTextEdit::WidgetWidth);QCOMPARE(editor->toPlainText(),QStringLiteral("中文原文"));QInputMethodQueryEvent query(Qt::ImCursorRectangle|Qt::ImSurroundingText);QCoreApplication::sendEvent(editor,&query);QCOMPARE(query.value(Qt::ImSurroundingText).toString(),QStringLiteral("中文原文"));QVERIFY(query.value(Qt::ImCursorRectangle).toRectF().isValid());auto *surface=view.findChild<QGraphicsView *>(QStringLiteral("native-text-surface"));QVERIFY(surface);const auto cursor=surface->inputMethodQuery(Qt::ImCursorRectangle).toRectF(),expectedCursor=actual.mapRect(QRectF(editor->cursorRect()));QVERIFY(cursor.isValid());QVERIFY(QLineF(cursor.topLeft(),expectedCursor.topLeft()).length()<2);QVERIFY(QLineF(cursor.bottomRight(),expectedCursor.bottomRight()).length()<2);
        editor->selectAll();QInputMethodEvent preedit(QStringLiteral("zhongwen"),{});QCoreApplication::sendEvent(editor,&preedit);QTest::keyClick(editor,Qt::Key_Escape);QVERIFY(document->inTransaction());QVERIFY(!document->snapshot().find(id)->properties.value(QStringLiteral("text")).toString().contains(QStringLiteral("zhongwen")));QCOMPARE(document->revision(),quint64(0));QVERIFY(!document->dirty());QInputMethodEvent commit;commit.setCommitString(QStringLiteral("旋转中文输入"));QCoreApplication::sendEvent(editor,&commit);QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("text")).toString(),QStringLiteral("旋转中文输入"));const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())QVERIFY(view.grab().save(QDir(evidence).filePath(QStringLiteral("native-transformed-text-editing.png"))));QTest::keyClick(editor,Qt::Key_Return,Qt::ControlModifier);QVERIFY(!document->inTransaction());QVERIFY(!view.textEditor());QCOMPARE(document->revision(),quint64(1));for(const auto key:{QStringLiteral("rotation"),QStringLiteral("scale"),QStringLiteral("scaleY"),QStringLiteral("skew"),QStringLiteral("x"),QStringLiteral("y")})QCOMPARE(document->snapshot().find(id)->properties.value(key),layer.properties.value(key));
        const auto path=directory.filePath(QStringLiteral("transformed-text.ccompx"));ProjectStore::save(path,document->snapshot());const auto reopened=ProjectStore::load(path,std::make_shared<PagePool>());QCOMPARE(reopened.find(id)->properties,document->snapshot().find(id)->properties);QVERIFY(document->undo());QCOMPARE(document->snapshot().find(id)->properties,layer.properties);QVERIFY(!document->dirty());
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen({20,20}));editor=view.textEditor();QVERIFY(editor);editor->setPlainText(QStringLiteral("取消这次编辑"));view.findChild<QPushButton *>(QStringLiteral("text-cancel"))->click();QCOMPARE(document->snapshot().find(id)->properties,layer.properties);QVERIFY(!document->dirty());
    }
    void destroyingTextEditorRollsBackOwnedTransaction(){
        auto document=std::make_shared<Document>(blankDocument({300,200},std::make_shared<PagePool>()));{CanvasView view(document);view.resize(640,400);view.show();view.tool=QStringLiteral("text");QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,{80,80});QVERIFY(view.textEditor());view.textEditor()->setPlainText(QStringLiteral("未确认输入"));QVERIFY(document->inTransaction());}QVERIFY(!document->inTransaction());QVERIFY(!document->dirty());QVERIFY(!document->canUndo());QCOMPARE(document->snapshot().layers.size(),size_t(1));
    }
    void fillPatternImportLimitsOpacityAndCancel(){
        const bool previous=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);const auto restore=qScopeGuard([&]{QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,previous);});
        QTemporaryDir directory;QImage imported(600,400,QImage::Format_RGB32);imported.fill(QColor(QStringLiteral("#6699aa")));const auto pattern=directory.filePath(QStringLiteral("large-pattern.png"));QVERIFY(imported.save(pattern,"PNG"));auto source=blankDocument({180,140},std::make_shared<PagePool>());Layer layer{baseLayer(QStringLiteral("fill"),QStringLiteral("Pattern")),{},{}};const auto id=layer.id();layer.properties[QStringLiteral("width")]=180;layer.properties[QStringLiteral("height")]=140;layer.properties[QStringLiteral("fill")]=QJsonObject{{QStringLiteral("kind"),QStringLiteral("solid")},{QStringLiteral("color"),QStringLiteral("#ff0000")},{QStringLiteral("color2"),QStringLiteral("#ffffff")},{QStringLiteral("angle"),0},{QStringLiteral("scale"),100},{QStringLiteral("pattern"),QStringLiteral("checker")},{QStringLiteral("alpha"),1}};source.layers.push_back(layer);source.properties[QStringLiteral("activeId")]=id;source.selectedLayers={id};EditorTestWindow window;window.show();window.addDocument(source,false);const auto document=window.canvas()->document();
        bool visited=false;QTimer watchdog;watchdog.setSingleShot(true);connect(&watchdog,&QTimer::timeout,&window,[&]{if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget()))dialog->reject();});watchdog.start(10000);
        QTimer::singleShot(0,&window,[&]{auto *dialog=window.findChild<QDialog *>(QStringLiteral("fill-dialog"));QVERIFY(dialog);auto *kind=dialog->findChild<QComboBox *>(QStringLiteral("fill-kind"));kind->setCurrentIndex(kind->findData(QStringLiteral("gradient")));auto *table=dialog->findChild<QTableWidget *>(QStringLiteral("gradient-stops"));auto *add=dialog->findChild<QPushButton *>(QStringLiteral("gradient-add-stop"));for(int i=0;i<40;++i)add->click();QCOMPARE(table->rowCount(),32);QTRY_VERIFY_WITH_TIMEOUT(!add->isEnabled(),1000);table->setCurrentCell(31,0);auto *remove=dialog->findChild<QPushButton *>(QStringLiteral("gradient-remove-stop"));for(int i=0;i<40;++i)remove->click();QCOMPARE(table->rowCount(),2);QTRY_VERIFY_WITH_TIMEOUT(!remove->isEnabled(),1000);
            kind->setCurrentIndex(kind->findData(QStringLiteral("pattern")));const auto old=document->snapshot().find(id)->properties;bool cancelled=false;QTimer::singleShot(0,dialog,[&]{auto *picker=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());QVERIFY(picker);cancelled=true;picker->reject();});dialog->findChild<QPushButton *>(QStringLiteral("pattern-import"))->click();QVERIFY(cancelled);QCOMPARE(document->snapshot().find(id)->properties,old);
            bool selected=false;QTimer::singleShot(0,dialog,[&]{auto *picker=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());QVERIFY(picker);selected=true;picker->selectFile(pattern);static_cast<QDialog *>(picker)->accept();});dialog->findChild<QPushButton *>(QStringLiteral("pattern-import"))->click();QVERIFY(selected);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("fill-opacity"))->setValue(.5);QTest::qWait(60);QCOMPARE(render(document->snapshot(),QRect({},source.size())).pixelColor(40,40).alpha(),127);visited=true;dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("edit-fill"))->click();watchdog.stop();QVERIFY(visited);auto fill=document->snapshot().find(id)->properties.value(QStringLiteral("fill")).toObject();QVERIFY(!fill.contains(QStringLiteral("opacity")));QCOMPARE(fill.value(QStringLiteral("alpha")).toDouble(),.5);const auto data=fill.value(QStringLiteral("data")).toString();const auto decoded=QImage::fromData(QByteArray::fromBase64(data.mid(data.indexOf(QLatin1Char(','))+1).toLatin1()),"PNG");QCOMPARE(decoded.size(),QSize(512,341));
        auto *opacity=propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-fill.alpha"));QVERIFY(opacity);opacity->setValue(25);QMetaObject::invokeMethod(opacity,"editingFinished",Qt::DirectConnection);QCOMPARE(render(document->snapshot(),QRect({},source.size())).pixelColor(40,40).alpha(),63);QVERIFY(document->undo());QCOMPARE(render(document->snapshot(),QRect({},source.size())).pixelColor(40,40).alpha(),127);QVERIFY(document->undo());QVERIFY(!document->dirty());QCOMPARE(document->snapshot().find(id)->properties,layer.properties);
    }
    void fillLivePreviewMultiShapeRampNestedCancelAndPersistence(){
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();auto source=blankDocument({340,200},pool);
        const auto first=createShape(source,QStringLiteral("rect"),{20,20},{140,100},QStringLiteral("#ff0000"),1);
        const auto second=createShape(source,QStringLiteral("rect"),{180,20},{280,100},QStringLiteral("#00ff00"),1);source.properties[QStringLiteral("activeId")]=first;source.selectedLayers={first,second};
        EditorTestWindow window;window.show();window.addDocument(source,false);auto *view=window.canvas();view->color=QColor(QStringLiteral("#336699"));const auto document=view->document();const auto initial=document->snapshot();const auto baseline=render(initial,QRect({},source.size()));
        for(bool accept:{false,true}){
            bool visited=false;QTimer watchdog;watchdog.setSingleShot(true);connect(&watchdog,&QTimer::timeout,&window,[&]{if(auto *modal=qobject_cast<QDialog *>(QApplication::activeModalWidget()))modal->reject();});watchdog.start(10000);
            QTimer::singleShot(0,&window,[&]{
                auto *dialog=window.findChild<QDialog *>(QStringLiteral("fill-dialog"));QVERIFY(dialog);auto *kind=dialog->findChild<QComboBox *>(QStringLiteral("fill-kind"));kind->setCurrentIndex(kind->findData(QStringLiteral("gradient")));
                auto *preset=dialog->findChild<QComboBox *>(QStringLiteral("gradient-preset"));preset->setCurrentIndex(1);preset->setFocus();QTest::keyClick(preset,Qt::Key_Down);
                auto *table=dialog->findChild<QTableWidget *>(QStringLiteral("gradient-stops"));QCOMPARE(table->rowCount(),2);auto *color=static_cast<QPushButton *>(table->cellWidget(0,1));QCOMPARE(color->text(),QStringLiteral("#336699"));QCOMPARE(static_cast<QDoubleSpinBox *>(table->cellWidget(1,2))->value(),0.);
                bool nested=false;QTimer::singleShot(0,dialog,[&]{auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(picker);picker->setCurrentColor(Qt::cyan);nested=true;picker->reject();});color->click();QVERIFY(nested);QCOMPARE(color->text(),QStringLiteral("#336699"));
                auto *ramp=dialog->findChild<QWidget *>(QStringLiteral("gradient-ramp"));QVERIFY(ramp);QTest::mouseClick(ramp,Qt::LeftButton,Qt::NoModifier,{ramp->width()/2,18});QCOMPARE(table->rowCount(),3);QCOMPARE(static_cast<QDoubleSpinBox *>(table->cellWidget(2,2))->value(),.5);
                const QPoint marker(ramp->width()/2,43),destination(8+qRound((ramp->width()-16)*.75),43);QTest::mousePress(ramp,Qt::LeftButton,Qt::NoModifier,marker);QTest::mouseMove(ramp,destination);QTest::mouseRelease(ramp,Qt::LeftButton,Qt::NoModifier,destination);
                auto *position=static_cast<QDoubleSpinBox *>(table->cellWidget(2,0));QVERIFY(std::abs(position->value()-.75)<.002);const auto before=position->value();QTest::keyClick(ramp,Qt::Key_Left);QVERIFY(std::abs(position->value()-(before-.001))<.00001);
                dialog->findChild<QDoubleSpinBox *>(QStringLiteral("gradient-angle"))->setValue(60);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("gradient-length"))->setValue(100);QTest::qWait(80);
                QVERIFY(document->inTransaction());QCOMPARE(document->revision(),quint64(0));QVERIFY(!document->dirty());const auto primary=document->snapshot().find(first)->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("paint"));QCOMPARE(document->snapshot().find(second)->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("paint")),primary);QVERIFY(primary.toObject().value(QStringLiteral("kind"))==QStringLiteral("gradient"));QVERIFY(render(document->snapshot(),QRect({},source.size()))!=baseline);
                visited=true;dialog->findChild<QDialogButtonBox *>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();
            });propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("edit-fill"))->click();watchdog.stop();QVERIFY(visited);QVERIFY(!document->inTransaction());
            if(!accept){QCOMPARE(document->revision(),quint64(0));QVERIFY(!document->dirty());for(const auto &layer:initial.layers)QCOMPARE(document->snapshot().find(layer.id())->properties,layer.properties);QCOMPARE(render(document->snapshot(),QRect({},source.size())),baseline);}
        }
        QCOMPARE(document->revision(),quint64(1));QVERIFY(document->dirty());const auto saved=document->snapshot();const auto file=directory.filePath(QStringLiteral("fill-live.ccompx"));ProjectStore::save(file,saved);const auto loaded=ProjectStore::load(file,std::make_shared<PagePool>());for(const auto &id:{first,second})QCOMPARE(loaded.find(id)->properties.value(QStringLiteral("shape")),saved.find(id)->properties.value(QStringLiteral("shape")));QCOMPARE(render(loaded,QRect({},source.size())),render(saved,QRect({},source.size())));QVERIFY(document->undo());QVERIFY(!document->dirty());QCOMPARE(render(document->snapshot(),QRect({},source.size())),baseline);QVERIFY(!document->canUndo());
    }
    void styledPngExportAndMergeKeepGlobalCoordinates(){
        const bool previous=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);const auto restore=qScopeGuard([&]{QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,previous);});
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();auto source=blankDocument({630,190},pool);QImage raw(source.size(),QImage::Format_RGBA8888);raw.fill(Qt::transparent);{QPainter painter(&raw);painter.fillRect(10,5,610,180,QColor(150,90,60,180));}
        Layer top{baseLayer(QStringLiteral("raster"),QStringLiteral("Gradient")),TiledImage::fromImage(raw,pool),{}};top.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("gradientOverlay"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("color"),QStringLiteral("#ee5577")},{QStringLiteral("color2"),QStringLiteral("#3399dd")},{QStringLiteral("angle"),90},{QStringLiteral("opacity"),1}}}};const auto id=top.id();const auto identity=top.pixels.contentIdentity();source.layers.push_back(top);source.properties[QStringLiteral("activeId")]=id;source.selectedLayers={id};
        const auto expected=render(source,QRect({},source.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);EditorTestWindow window;window.show();window.addDocument(source,false);auto document=window.canvas()->document();const auto revision=document->revision();const auto path=directory.filePath(QStringLiteral("styled.png"));auto *view=window.canvas();QTRY_VERIFY_WITH_TIMEOUT(view->effectsReady(),15000);for(const auto &region:{QRect(0,0,50,50),QRect(430,85,160,80),QRect(535,120,90,65)}){QImage sampled;const auto ready=[&]{try{sampled=view->contentPreview(region).convertToFormat(QImage::Format_ARGB32_Premultiplied);return true;}catch(const std::exception &){return false;}};QTRY_VERIFY_WITH_TIMEOUT(ready(),15000);const auto baseline=expected.copy(region);int maximum=0;for(int y=0;y<sampled.height();++y)for(int x=0;x<sampled.width()*4;++x)maximum=std::max(maximum,std::abs(int(sampled.constScanLine(y)[x])-int(baseline.constScanLine(y)[x])));QVERIFY2(maximum<=1,qPrintable(QString::number(maximum)));}
        document->begin(QStringLiteral("Style preview"));for(int angle:{0,37}){document->preview([&](Snapshot &state){auto styles=state.find(id)->properties.value(QStringLiteral("styles")).toObject();auto gradient=styles.value(QStringLiteral("gradientOverlay")).toObject();gradient[QStringLiteral("angle")]=angle;styles[QStringLiteral("gradientOverlay")]=gradient;state.find(id)->properties[QStringLiteral("styles")]=styles;});window.refresh();try{view->contentPreview(QRect(0,0,4,4));}catch(const std::exception &){} }
        document->cancel();window.refresh();QTRY_VERIFY_WITH_TIMEOUT(view->effectsReady(),15000);QCOMPARE(document->revision(),revision);QVERIFY(!document->dirty());
        
        QTimer::singleShot(0,&window,[&window,path]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);QCOMPARE(dialog->objectName(),QStringLiteral("export-dialog"));QTimer::singleShot(0,&window,[path]{auto *picker=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());QVERIFY(picker);picker->selectFile(path);static_cast<QDialog *>(picker)->accept();});dialog->accept();});window.findChild<QAction *>(QStringLiteral("export"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path),15000);
        const auto compare=[&](QImage actual){actual=actual.convertToFormat(QImage::Format_ARGB32_Premultiplied);QCOMPARE(actual.size(),expected.size());int maximum=0;for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width()*4;++x)maximum=std::max(maximum,std::abs(int(actual.constScanLine(y)[x])-int(expected.constScanLine(y)[x])));QVERIFY2(maximum<=1,qPrintable(QString::number(maximum)));};compare(QImage(path));QCOMPARE(document->revision(),revision);QVERIFY(!document->dirty());QCOMPARE(document->snapshot().find(id)->pixels.contentIdentity(),identity);QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("styles")),top.properties.value(QStringLiteral("styles")));
        window.findChild<QAction *>(QStringLiteral("mergeVisible"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().layers.size(),size_t(1),15000);compare(render(document->snapshot(),QRect({},source.size())));QVERIFY(document->undo());QCOMPARE(document->snapshot().find(id)->pixels.contentIdentity(),identity);QVERIFY(!document->dirty());
    }
    void gradientCanvasHandlesSelectionMaskAndCancellation(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({400,300},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();window.findChild<QAction *>(QStringLiteral("tool-gradient"))->trigger();auto document=view->document();const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};const auto drag=[&](QPointF a,QPointF b,Qt::KeyboardModifiers modifiers=Qt::NoModifier){QTest::mousePress(view,Qt::LeftButton,modifiers,screen(a));QTest::mouseMove(view,screen(b));QTest::mouseRelease(view,Qt::LeftButton,modifiers,screen(b));};drag({60,100},{260,100});QCOMPARE(document->snapshot().layers.size(),size_t(2));const auto id=document->snapshot().activeId();const auto gradient=[&]{return document->snapshot().find(id)->properties.value(QStringLiteral("fill")).toObject().value(QStringLiteral("gradient")).toObject();};QCOMPARE(gradient().value(QStringLiteral("end")).toObject().value(QStringLiteral("x")).toDouble(),260.);drag({260,100},{280,140});QCOMPARE(gradient().value(QStringLiteral("end")).toObject().value(QStringLiteral("y")).toDouble(),140.);QVERIFY(document->undo());window.refresh();drag({160,100},{170,120});QCOMPARE(gradient().value(QStringLiteral("start")).toObject().value(QStringLiteral("x")).toDouble(),70.);QCOMPARE(gradient().value(QStringLiteral("end")).toObject().value(QStringLiteral("y")).toDouble(),120.);QVERIFY(document->undo());window.refresh();const auto before=document->snapshot().find(id)->properties;QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({60,100}));QTest::mouseMove(view,screen({90,150}));QTest::keyClick(view,Qt::Key_Escape);QCOMPARE(document->snapshot().find(id)->properties,before);QVERIFY(!document->inTransaction());
        window.findChild<QAction *>(QStringLiteral("gradientNew"))->trigger();view->setSelection(Selection(QRect(100,100,60,40)));drag({80,100},{200,100});QTRY_VERIFY_WITH_TIMEOUT(!view->selectionBusy(),5000);QCOMPARE(document->snapshot().layers.size(),size_t(3));const auto *created=document->snapshot().find(document->snapshot().activeId());QCOMPARE(created->mask.pixel(110,110),QColor(Qt::white));QCOMPARE(created->mask.pixel(90,90),QColor(Qt::black));const auto maskIdentity=created->mask.contentIdentity();view->maskTarget=true;view->gradientForceNew=false;auto settings=view->currentGradient();settings[QStringLiteral("stops")]=QJsonArray{QJsonObject{{QStringLiteral("position"),0},{QStringLiteral("color"),QStringLiteral("#000000")},{QStringLiteral("opacity"),1}},QJsonObject{{QStringLiteral("position"),1},{QStringLiteral("color"),QStringLiteral("#ffffff")},{QStringLiteral("opacity"),1}}};view->applyGradientSettings(settings,1);drag({100,100},{160,100});QTRY_VERIFY_WITH_TIMEOUT(!view->selectionBusy(),5000);created=document->snapshot().find(document->snapshot().activeId());QVERIFY(created->mask.pixel(110,110).red()<80);QCOMPARE(created->mask.pixel(90,90),QColor(Qt::black));QVERIFY(document->undo());QCOMPARE(document->snapshot().find(document->snapshot().activeId())->mask.contentIdentity(),maskIdentity);
    }
    void fillDialogGradientStopsCancelAndUndo(){
        EditorTestWindow window;window.show();auto source=blankDocument({320,240},std::make_shared<PagePool>());Layer layer{baseLayer(QStringLiteral("fill"),QStringLiteral("Gradient")),{}, {}};layer.properties[QStringLiteral("width")]=320;layer.properties[QStringLiteral("height")]=240;layer.properties[QStringLiteral("fill")]=QJsonObject{{QStringLiteral("kind"),QStringLiteral("solid")},{QStringLiteral("color"),QStringLiteral("#ff0000")}};const auto id=layer.id();source.layers.push_back(layer);source.properties[QStringLiteral("activeId")]=id;source.selectedLayers={id};window.addDocument(source,false);auto document=window.canvas()->document();const auto original=document->snapshot().find(id)->properties;
        for(bool accept:{false,true}){bool visited=false;QTimer::singleShot(0,&window,[&]{auto *dialog=window.findChild<QDialog *>(QStringLiteral("fill-dialog"));QVERIFY(dialog);auto *kind=dialog->findChild<QComboBox *>(QStringLiteral("fill-kind"));kind->setCurrentIndex(kind->findData(QStringLiteral("gradient")));auto *type=dialog->findChild<QComboBox *>(QStringLiteral("gradient-type"));type->setCurrentIndex(type->findData(QStringLiteral("diamond")));dialog->findChild<QPushButton *>(QStringLiteral("gradient-add-stop"))->click();auto *table=dialog->findChild<QTableWidget *>(QStringLiteral("gradient-stops"));QCOMPARE(table->rowCount(),3);static_cast<QDoubleSpinBox *>(table->cellWidget(2,0))->setValue(.3);static_cast<QDoubleSpinBox *>(table->cellWidget(2,2))->setValue(.4);dialog->findChild<QCheckBox *>(QStringLiteral("gradient-reverse"))->setChecked(true);dialog->findChild<QPushButton *>(QStringLiteral("fill-preview-button"))->click();visited=true;const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(accept&&!evidence.isEmpty())QVERIFY(dialog->grab().save(QDir(evidence).filePath(QStringLiteral("native-fill-dialog.png"))));auto *buttons=dialog->findChild<QDialogButtonBox *>();buttons->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();});propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("edit-fill"))->click();QVERIFY(visited);if(!accept)QCOMPARE(document->snapshot().find(id)->properties,original);}
        const auto fill=document->snapshot().find(id)->properties.value(QStringLiteral("fill")).toObject(),gradient=fill.value(QStringLiteral("gradient")).toObject();QCOMPARE(gradient.value(QStringLiteral("type")).toString(),QStringLiteral("diamond"));QVERIFY(gradient.value(QStringLiteral("reverse")).toBool());const auto stops=gradient.value(QStringLiteral("stops")).toArray();QCOMPARE(stops.size(),3);QCOMPARE(stops[1].toObject().value(QStringLiteral("position")).toDouble(),.3);QCOMPARE(stops[1].toObject().value(QStringLiteral("opacity")).toDouble(),.4);QVERIFY(document->undo());QCOMPARE(document->snapshot().find(id)->properties,original);
    }
    void duplicateSelectionCreatesCroppedLayerAndUndo(){
        EditorTestWindow window;window.show();auto pool=std::make_shared<PagePool>();auto source=blankDocument({320,240},pool);QImage image(80,60,QImage::Format_RGBA8888);image.fill(QColor(190,40,70,180));source.layers[0].pixels=TiledImage::fromImage(image,pool);source.layers[0].properties[QStringLiteral("x")]=50;source.layers[0].properties[QStringLiteral("y")]=60;source.layers[0].properties[QStringLiteral("opacity")]=.6;const auto identity=source.layers[0].pixels.contentIdentity();window.addDocument(source,false);auto *view=window.canvas();auto document=view->document();view->setSelection(Selection(QRect(70,80,20,15)));window.findChild<QAction *>(QStringLiteral("duplicate"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().layers.size(),size_t(2),5000);const auto *copy=document->snapshot().find(document->snapshot().activeId());QVERIFY(copy);QCOMPARE(copy->pixels.size(),QSize(20,15));QCOMPARE(copy->properties.value(QStringLiteral("x")).toInt(),70);QCOMPARE(copy->properties.value(QStringLiteral("y")).toInt(),80);QCOMPARE(copy->properties.value(QStringLiteral("opacity")).toDouble(),.6);QCOMPARE(copy->pixels.pixel(10,10).alpha(),180);QVERIFY(view->selection.isEmpty());QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);QVERIFY(document->undo());QCOMPARE(document->snapshot().layers.size(),size_t(1));
        view->setSelection(Selection(QRect(200,180,20,20)));window.findChild<QAction *>(QStringLiteral("duplicate"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(window.statusBar()->currentMessage().contains(QStringLiteral("no pixels")),5000);QCOMPARE(document->snapshot().layers.size(),size_t(1));QVERIFY(!view->selection.isEmpty());
    }
    void curveCoordinatesSnappingDistanceAndDraftUndo(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({400,300},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();view->changeTool(QStringLiteral("penInterpolate"));auto document=view->document();
        const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};
        const auto coordinate=[&](QPointF p,bool append){QTimer::singleShot(0,&window,[&window,p]{auto *dialog=window.findChild<QDialog *>(QStringLiteral("curve-coordinate-dialog"));QVERIFY(dialog);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("curve-coordinate-x"))->setValue(p.x());dialog->findChild<QDoubleSpinBox *>(QStringLiteral("curve-coordinate-y"))->setValue(p.y());dialog->accept();});window.findChild<QAction *>(append?QStringLiteral("curveAddCoordinate"):QStringLiteral("curveCoordinates"))->trigger();};
        coordinate({60,80},true);coordinate({140,160},true);window.findChild<QAction *>(QStringLiteral("undo"))->trigger();QVERIFY(view->curveDrawing());coordinate({240,70},true);window.findChild<QAction *>(QStringLiteral("tool-move"))->trigger();QVERIFY(!view->curveDrawing());QCOMPARE(document->snapshot().layers.size(),size_t(2));
        const auto id=document->snapshot().activeId();const auto points=[&]{const auto *layer=document->snapshot().find(id);std::vector<QPointF> result;for(const auto &value:layer->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("points")).toArray()){const auto p=value.toObject();result.push_back(layerTransform(layer->properties).map(QPointF(p.value(QStringLiteral("x")).toDouble(),p.value(QStringLiteral("y")).toDouble())));}return result;};QCOMPARE(points().size(),size_t(2));QCOMPARE(points()[1],QPointF(240,70));
        view->changeTool(QStringLiteral("penInterpolate"));QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen({60,80}));coordinate({65.5,82.25},false);QCOMPARE(points()[0],QPointF(65.5,82.25));QVERIFY(document->undo());window.refresh();QCOMPARE(points()[0],QPointF(60,80));
        window.findChild<QAction *>(QStringLiteral("curveContinueEnd"))->trigger();view->curveDistance=50;QTest::mouseClick(view,Qt::LeftButton,Qt::ShiftModifier,screen({330,90}));QTest::keyClick(view,Qt::Key_Return);QCOMPARE(points().back(),QPointF(290,70));QVERIFY(document->undo());window.refresh();view->curveDistance=0;
        window.findChild<QAction *>(QStringLiteral("curveContinueEnd"))->trigger();QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen({203,152}));QTest::keyClick(view,Qt::Key_Return);QCOMPARE(points().back(),QPointF(200,150));QVERIFY(document->undo());window.refresh();
        window.findChild<QAction *>(QStringLiteral("curveContinueEnd"))->trigger();QTest::mouseClick(view,Qt::LeftButton,Qt::ControlModifier,screen({203,152}));QTest::keyClick(view,Qt::Key_Return);QCOMPARE(points().back(),QPointF(203,152));
    }
    void curveInsertionBoxSelectionAndDelete(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({400,300},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();view->tool=QStringLiteral("penInterpolate");const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};for(QPointF p:{QPointF(60,80),QPointF(140,160),QPointF(240,70),QPointF(320,160)})QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen(p));QTest::keyClick(view,Qt::Key_Return);auto document=view->document();const auto id=document->snapshot().activeId();const auto shape=[&]{return document->snapshot().find(id)->properties.value(QStringLiteral("shape")).toObject();};window.findChild<QAction *>(QStringLiteral("curveInsert"))->trigger();QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen({100,130}));QCOMPARE(shape().value(QStringLiteral("points")).toArray().size(),5);QVERIFY(!view->curveInsert);QTest::keyClick(view,Qt::Key_Delete);QCOMPARE(shape().value(QStringLiteral("points")).toArray().size(),4);QVERIFY(document->undo());QVERIFY(document->undo());window.refresh();
        QTest::mousePress(view,Qt::LeftButton,Qt::ShiftModifier,screen({45,60}));QTest::mouseMove(view,screen({155,180}));QTest::mouseRelease(view,Qt::LeftButton,Qt::ShiftModifier,screen({155,180}));window.findChild<QAction *>(QStringLiteral("curveDeletePoints"))->trigger();QCOMPARE(shape().value(QStringLiteral("points")).toArray().size(),2);QVERIFY(document->undo());QCOMPARE(shape().value(QStringLiteral("points")).toArray().size(),4);
    }
    void newDocumentPhysicalUnitsPresetAndArtboard(){
        QTemporaryDir profile;EditorTestWindow window(nullptr,profile.path());window.show();auto *tabs=window.findChild<QTabWidget *>(QStringLiteral("document-tabs"));const int count=tabs->count();bool configured=false;QTimer::singleShot(0,&window,[&]{auto *dialog=window.findChild<QDialog *>(QStringLiteral("new-document-dialog"));QVERIFY(dialog);auto *unit=dialog->findChild<QComboBox *>(QStringLiteral("new-unit"));unit->setCurrentIndex(unit->findData(QStringLiteral("in")));auto *width=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("new-width")),*height=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("new-height")),*resolution=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("new-resolution"));width->setValue(1);height->setValue(2);resolution->setValue(100);unit->setCurrentIndex(unit->findData(QStringLiteral("cm")));QCOMPARE(width->value(),2.54);QCOMPARE(height->value(),5.08);auto *resolutionUnit=dialog->findChild<QComboBox *>(QStringLiteral("new-resolution-unit"));resolutionUnit->setCurrentIndex(resolutionUnit->findData(QStringLiteral("ppcm")));auto *background=dialog->findChild<QComboBox *>(QStringLiteral("new-background"));background->setCurrentIndex(background->findData(QStringLiteral("#000000")));dialog->findChild<QCheckBox *>(QStringLiteral("new-artboard"))->setChecked(true);dialog->findChild<QLineEdit *>(QStringLiteral("new-name"))->setText(QStringLiteral("Physical board"));dialog->findChild<QPushButton *>(QStringLiteral("new-save-preset"))->click();configured=true;dialog->findChild<QPushButton *>(QStringLiteral("create-document"))->click();});QTimer watchdog;watchdog.setSingleShot(true);connect(&watchdog,&QTimer::timeout,&window,[&]{if(auto *dialog=window.findChild<QDialog *>(QStringLiteral("new-document-dialog")))dialog->reject();});watchdog.start(10000);window.findChild<QAction *>(QStringLiteral("new"))->trigger();watchdog.stop();QVERIFY(configured);QCOMPARE(tabs->count(),count+1);const auto &snapshot=window.canvas()->document()->snapshot();QCOMPARE(snapshot.size(),QSize(100,200));QCOMPARE(snapshot.properties.value(QStringLiteral("resolution")).toDouble(),100.);QCOMPARE(window.canvas()->document()->displayName(),QStringLiteral("Physical board"));QVERIFY(isArtboard(*snapshot.find(snapshot.activeId())));QCOMPARE(snapshot.find(snapshot.activeId())->properties.value(QStringLiteral("artboard")).toObject().value(QStringLiteral("background")).toString(),QStringLiteral("#000000"));
        QTimer::singleShot(0,&window,[&]{auto *dialog=window.findChild<QDialog *>(QStringLiteral("new-document-dialog"));QVERIFY(dialog);auto *category=dialog->findChild<QComboBox *>(QStringLiteral("new-category"));category->setCurrentIndex(category->findData(QStringLiteral("saved")));QCOMPARE(dialog->findChild<QListWidget *>(QStringLiteral("new-presets"))->count(),1);dialog->reject();});window.findChild<QAction *>(QStringLiteral("new"))->trigger();QCOMPARE(tabs->count(),count+1);
    }
    void preferencesPersistInIsolatedProfile(){
        QTemporaryDir profile;QVERIFY(profile.isValid());{EditorTestWindow window(nullptr,profile.path());window.show();QTimer::singleShot(0,&window,[&]{auto *dialog=window.findChild<QDialog *>(QStringLiteral("preferences-dialog"));QVERIFY(dialog);auto *checker=dialog->findChild<QComboBox *>(QStringLiteral("preferences-checker"));checker->setCurrentIndex(checker->findData(32));auto *history=dialog->findChild<QComboBox *>(QStringLiteral("preferences-history"));history->setCurrentIndex(history->findData(5));dialog->findChild<QCheckBox *>(QStringLiteral("preferences-snap"))->setChecked(false);dialog->accept();});window.findChild<QAction *>(QStringLiteral("preferences"))->trigger();QCOMPARE(window.canvas()->checkerSize,32);QVERIFY(!window.canvas()->snappingEnabled);QVERIFY(QFileInfo::exists(QDir(profile.path()).filePath(QStringLiteral("native-settings.ini"))));}
        EditorTestWindow restored(nullptr,profile.path());QCOMPARE(restored.canvas()->checkerSize,32);QVERIFY(!restored.canvas()->snappingEnabled);
    }
    void rasterizeAndMergeMenuUndo(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({320,240},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();view->tool=QStringLiteral("rect");const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({50,60}));QTest::mouseMove(view,screen({130,140}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({130,140}));auto document=view->document();const auto id=document->snapshot().activeId();window.findChild<QAction *>(QStringLiteral("rasterize"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().find(id)->type(),QStringLiteral("raster"),5000);QVERIFY(document->undo());window.refresh();QCOMPARE(document->snapshot().find(id)->type(),QStringLiteral("shape"));window.findChild<QAction *>(QStringLiteral("mergeDown"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().layers.size(),size_t(1),5000);QVERIFY(document->snapshot().find(document->snapshot().activeId()));QVERIFY(document->undo());window.refresh();QCOMPARE(document->snapshot().layers.size(),size_t(2));window.findChild<QAction *>(QStringLiteral("mergeVisible"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().layers.size(),size_t(1),5000);QVERIFY(document->undo());QCOMPARE(document->snapshot().find(id)->type(),QStringLiteral("shape"));
    }
    void shapeMaskUiStaysOnMaskAndUndo(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({320,240},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();auto document=view->document();window.findChild<QAction *>(QStringLiteral("addMask"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(!document->snapshot().layers[0].mask.isNull(),5000);const auto identity=document->snapshot().layers[0].mask.contentIdentity();view->maskTarget=true;view->tool=QStringLiteral("rect");view->color=Qt::black;view->setSelection(Selection(QRect(80,90,20,20)));const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({60,70}));QTest::mouseMove(view,screen({180,170}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({180,170}));QTRY_VERIFY_WITH_TIMEOUT(!view->selectionBusy(),5000);QCOMPARE(document->snapshot().layers.size(),size_t(1));QCOMPARE(document->snapshot().layers[0].mask.pixel(85,95),QColor(Qt::black));QCOMPARE(document->snapshot().layers[0].mask.pixel(70,80),QColor(Qt::white));QVERIFY(document->undo());QCOMPARE(document->snapshot().layers[0].mask.contentIdentity(),identity);
    }
    void curveConnectPreviewCancelAndApply(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({500,300},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();view->tool=QStringLiteral("penControl");const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};for(int n=0;n<2;++n){for(QPointF p:{QPointF(60+n*180,80),QPointF(100+n*180,160),QPointF(170+n*180,70)})QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen(p));QTest::keyClick(view,Qt::Key_Return);}auto document=view->document();QCOMPARE(document->snapshot().layers.size(),size_t(3));const auto original=document->snapshot();
        for(bool accept:{false,true}){window.findChild<QAction *>(QStringLiteral("curveConnect"))->trigger();auto *inspector=propertiesInspector(window);QVERIFY(inspector);auto *body=inspector->widget();auto *preview=body->findChild<QPushButton *>(QStringLiteral("curve-join-preview"));QVERIFY(preview);preview->click();auto *apply=body->findChild<QPushButton *>(QStringLiteral("curve-operation-apply-inline"));QVERIFY(apply&&apply->isEnabled());QVERIFY(document->inTransaction());if(accept)apply->click();else body->findChild<QPushButton *>(QStringLiteral("curve-operation-cancel-inline"))->click();QVERIFY(!document->inTransaction());QCOMPARE(document->snapshot().layers.size(),accept?size_t(2):size_t(3));}
        QVERIFY(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("bezierChain")).toBool());QVERIFY(document->undo());QCOMPARE(document->snapshot().layers.size(),original.layers.size());for(size_t i=0;i<original.layers.size();++i)QCOMPARE(document->snapshot().layers[i].properties,original.layers[i].properties);
    }
    void curveRebuildPreviewApplyAndUndo(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({400,300},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();view->tool=QStringLiteral("penInterpolate");const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};for(QPointF p:{QPointF(60,80),QPointF(140,160),QPointF(240,70),QPointF(300,150)})QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen(p));QTest::keyClick(view,Qt::Key_Return);auto document=view->document();const auto original=document->snapshot().find(document->snapshot().activeId())->properties;
        window.findChild<QAction *>(QStringLiteral("curveRebuild"))->trigger();auto *body=propertiesInspector(window)->widget();auto *preview=body->findChild<QPushButton *>(QStringLiteral("curve-rebuild-preview"));QVERIFY(preview);preview->click();auto *apply=body->findChild<QPushButton *>(QStringLiteral("curve-operation-apply-inline"));QVERIFY(apply&&apply->isEnabled());const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())window.grab().save(evidence+QStringLiteral("/properties-curve.png"));apply->click();QVERIFY(!document->inTransaction());const auto shape=document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("shape")).toObject();QCOMPARE(shape.value(QStringLiteral("mode")).toString(),QStringLiteral("control"));QCOMPARE(shape.value(QStringLiteral("points")).toArray().size(),8);QVERIFY(document->undo());QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties,original);
    }
    void curveDrawingNodesExtendAndCancel(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({400,300},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();auto document=view->document();const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};const auto click=[&](QPointF p){QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen(p));};window.findChild<QAction *>(QStringLiteral("tool-penInterpolate"))->trigger();click({60,80});click({140,160});click({240,70});QCOMPARE(document->snapshot().layers.size(),size_t(1));QTest::keyClick(view,Qt::Key_Return);QCOMPARE(document->snapshot().layers.size(),size_t(2));const auto id=document->snapshot().activeId();const auto shape=[&]{return document->snapshot().find(id)->properties.value(QStringLiteral("shape")).toObject();};QCOMPARE(shape().value(QStringLiteral("points")).toArray().size(),3);QCOMPARE(shape().value(QStringLiteral("mode")).toString(),QStringLiteral("interpolate"));QVERIFY(document->snapshot().find(id)->pixels.isNull());QTest::qWait(30);const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())QVERIFY(window.grab().save(QDir(evidence).filePath(QStringLiteral("native-curves.png"))));
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({140,160}));QTest::mouseMove(view,screen({150,180}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({150,180}));auto local=shape().value(QStringLiteral("points")).toArray()[1].toObject();auto world=layerTransform(document->snapshot().find(id)->properties).map(QPointF(local.value(QStringLiteral("x")).toDouble(),local.value(QStringLiteral("y")).toDouble()));QCOMPARE(world,QPointF(150,180));QVERIFY(document->undo());window.refresh();
        window.findChild<QAction *>(QStringLiteral("curveContinueEnd"))->trigger();click({300,130});window.findChild<QAction *>(QStringLiteral("curveFinish"))->trigger();QCOMPARE(document->snapshot().layers.size(),size_t(2));QCOMPARE(shape().value(QStringLiteral("points")).toArray().size(),4);QVERIFY(document->undo());window.refresh();QCOMPARE(shape().value(QStringLiteral("points")).toArray().size(),3);
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({140,160}));QTest::mouseMove(view,screen({155,190}));QTest::keyClick(view,Qt::Key_Escape);QVERIFY(!document->inTransaction());local=shape().value(QStringLiteral("points")).toArray()[1].toObject();world=layerTransform(document->snapshot().find(id)->properties).map(QPointF(local.value(QStringLiteral("x")).toDouble(),local.value(QStringLiteral("y")).toDouble()));QCOMPARE(world,QPointF(140,160));
        window.findChild<QAction *>(QStringLiteral("tool-penControl"))->trigger();click({80,220});click({200,240});QTest::keyClick(view,Qt::Key_Backspace);QTest::keyClick(view,Qt::Key_Escape);QCOMPARE(document->snapshot().layers.size(),size_t(2));
    }
    void drawShapesAndRadiusUndo(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({320,240},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();auto document=view->document();const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};
        for(const auto &kind:{QStringLiteral("rect"),QStringLiteral("ellipse"),QStringLiteral("triangle"),QStringLiteral("polygon"),QStringLiteral("line")}){window.findChild<QAction *>(QStringLiteral("tool-")+kind)->trigger();QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({60,70}));QTest::mouseMove(view,screen({180,170}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({180,170}));const auto *layer=document->snapshot().find(document->snapshot().activeId());QVERIFY(layer);QCOMPARE(layer->type(),QStringLiteral("shape"));QCOMPARE(layer->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("kind")).toString(),kind);QCOMPARE(layer->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("width")).toDouble(),120.);QVERIFY(layer->pixels.isNull());QVERIFY(document->undo());window.refresh();}
        view->tool=QStringLiteral("rect");QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({60,70}));QTest::mouseMove(view,screen({180,170}));QTest::keyClick(view,Qt::Key_Escape);QCOMPARE(document->snapshot().layers.size(),size_t(1));QVERIFY(!document->dirty());
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({60,70}));QTest::mouseMove(view,screen({180,170}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({180,170}));view->tool=QStringLiteral("move");QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({68.5,78.5}));QTest::mouseMove(view,screen({82,92}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({82,92}));const auto radii=document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("radii")).toArray();QVERIFY(radii[0].toDouble()>10);QCOMPARE(radii[0],radii[3]);QVERIFY(document->undo());QCOMPARE(document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("shape")).toObject().value(QStringLiteral("radii")).toArray()[0].toDouble(),0.);
    }
    void shapeInspectorIndependentCornersAndNoPaint(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({320,240},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();view->tool=QStringLiteral("polygon");const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({60,70}));QTest::mouseMove(view,screen({180,170}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({180,170}));
        auto *linked=propertiesInspector(window)->widget()->findChild<QCheckBox *>(QStringLiteral("property-shape.linked"));QVERIFY(linked);linked->setChecked(false);auto *radius=propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-shape.vertexRadii.2"));QVERIFY(radius);radius->setValue(12);QMetaObject::invokeMethod(radius,"editingFinished",Qt::DirectConnection);const auto shape=[&]{return view->document()->snapshot().find(view->document()->snapshot().activeId())->properties.value(QStringLiteral("shape")).toObject();};QCOMPARE(shape().value(QStringLiteral("vertexRadii")).toArray()[2].toDouble(),12.);QCOMPARE(shape().value(QStringLiteral("vertexRadii")).toArray()[0].toDouble(),0.);
        propertiesInspector(window)->widget()->findChild<QCheckBox *>(QStringLiteral("property-shape.noFill"))->setChecked(true);QCOMPARE(shape().value(QStringLiteral("fill")).toString(),QStringLiteral("none"));propertiesInspector(window)->widget()->findChild<QCheckBox *>(QStringLiteral("property-shape.noStroke"))->setChecked(false);QCOMPARE(shape().value(QStringLiteral("stroke")).toString(),QStringLiteral("#000000"));auto *sides=propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-shape.sides"));sides->setValue(9);QMetaObject::invokeMethod(sides,"editingFinished",Qt::DirectConnection);QCOMPARE(shape().value(QStringLiteral("vertexRadii")).toArray().size(),9);QVERIFY(propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-shape.vertexRadii.8")));
    }
    void transformControlCacheTracksSelectionUndoAndMask(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({600,400},pool);QImage red(80,60,QImage::Format_RGBA8888);red.fill(Qt::red);state.layers[0].pixels=TiledImage::fromImage(red,pool);state.layers[0].properties[QStringLiteral("x")]=50;state.layers[0].properties[QStringLiteral("y")]=60;QImage blue(160,90,QImage::Format_RGBA8888);blue.fill(Qt::blue);QImage white(60,40,QImage::Format_RGBA8888);white.fill(Qt::white);Layer layer{baseLayer(QStringLiteral("raster"),QStringLiteral("Second")),TiledImage::fromImage(blue,pool),TiledImage::fromImage(white,pool)};layer.properties[QStringLiteral("x")]=260;layer.properties[QStringLiteral("y")]=150;layer.properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),280},{QStringLiteral("y"),160},{QStringLiteral("scale"),1},{QStringLiteral("rotation"),0},{QStringLiteral("linked"),false},{QStringLiteral("enabled"),true},{QStringLiteral("density"),1},{QStringLiteral("feather"),0},{QStringLiteral("defaultColor"),255}};const auto id=layer.id();state.layers.push_back(layer);
        auto document=std::make_shared<Document>(state);CanvasView view(document);view.resize(800,600);view.show();view.actualSize();view.autoSelect=false;view.snappingEnabled=false;view.showTransform=true;(void)view.grab();document->selectLayer(id);
        const auto screen=[&](QPointF p){return ((p-view.documentPoint({}))*view.zoom()).toPoint();};const auto drag=[&](QPointF from,QPointF to){QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,screen(from));QTest::mouseMove(&view,screen(to));QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,screen(to));};drag({420,240},{500,285});QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("scale")).toDouble(),1.5);QVERIFY(document->undo());(void)view.grab();view.maskTarget=true;drag({340,200},{370,220});QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("scale")).toDouble(),1.5);QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("scale")).toDouble(),1.);QVERIFY(document->undo());
    }
    void freeTransformHandlesHistoryAndCancellation(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({320,240},pool);QImage pixels(80,60,QImage::Format_RGBA8888);pixels.fill(Qt::red);snapshot.layers[0].pixels=TiledImage::fromImage(pixels,pool);snapshot.layers[0].properties[QStringLiteral("x")]=50;snapshot.layers[0].properties[QStringLiteral("y")]=60;
        auto document=std::make_shared<Document>(snapshot);CanvasView view(document);view.resize(640,480);view.show();view.actualSize();const auto id=snapshot.activeId();const auto identity=snapshot.layers[0].pixels.contentIdentity();const auto screen=[&](QPointF p){return ((p-view.documentPoint(QPointF()))*view.zoom()).toPoint();};
        const auto drag=[&](QPointF from,QPointF to,Qt::KeyboardModifiers modifiers){QTest::mousePress(&view,Qt::LeftButton,modifiers,screen(from));QMouseEvent move(QEvent::MouseMove,screen(to),screen(to),Qt::NoButton,Qt::LeftButton,modifiers);QApplication::sendEvent(&view,&move);QTest::mouseRelease(&view,Qt::LeftButton,modifiers,screen(to));};
        drag({130,120},{170,150},Qt::NoModifier);const auto *layer=document->snapshot().find(id);QCOMPARE(layer->properties.value(QStringLiteral("scale")).toDouble(),1.5);QCOMPARE(layer->properties.value(QStringLiteral("scaleY")).toDouble(),1.5);QCOMPARE(layer->pixels.contentIdentity(),identity);QVERIFY(!document->inTransaction());QVERIFY(document->undo());QVERIFY(!document->dirty());
        drag({130,90},{150,90},Qt::AltModifier);layer=document->snapshot().find(id);QCOMPARE(layer->properties.value(QStringLiteral("scale")).toDouble(),1.5);QCOMPARE(layer->properties.value(QStringLiteral("x")).toDouble(),30.);QVERIFY(document->undo());
        QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,screen({130,120}));QTest::mouseMove(&view,screen({160,140}));QTest::keyClick(&view,Qt::Key_Escape);QVERIFY(!document->dirty());QVERIFY(!document->inTransaction());QCOMPARE(document->snapshot().find(id)->pixels.contentIdentity(),identity);
        drag({90,30},{150,90},Qt::ShiftModifier);QVERIFY(std::abs(document->snapshot().find(id)->properties.value(QStringLiteral("rotation")).toDouble()-90)<1e-8);QVERIFY(document->undo());
        document->edit(QStringLiteral("Lock"),[&](Snapshot &state){state.find(id)->properties[QStringLiteral("locked")]=true;});const auto revision=document->revision();drag({130,120},{160,140},Qt::NoModifier);QCOMPARE(document->revision(),revision);
    }
    void artboardExportsUseIndependentFilesAndPreserveDocument(){
        const bool nativeDisabled=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);const auto restore=qScopeGuard([&]{QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,nativeDisabled);});QTemporaryDir directory;EditorTestWindow window;window.show();auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({120,90},pool);snapshot.layers[0].pixels.setPixel(7,11,QColor(12,78,194,255));const auto board=createArtboard(snapshot,{0,0,80,60},QStringLiteral("transparent"));createArtboard(snapshot,{112,0,80,60},QStringLiteral("#ffffff"));snapshot.properties[QStringLiteral("activeId")]=board;snapshot.selectedLayers={board};window.addDocument(snapshot,false);auto document=window.canvas()->document();const auto revision=document->revision();const auto identity=document->snapshot().layers[0].pixels.contentIdentity();
        const auto choose=[&](const QString &path){QTimer::singleShot(0,&window,[path]{auto *dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->selectFile(path);static_cast<QDialog *>(dialog)->accept();});};const auto png=directory.filePath(QStringLiteral("画板.png"));choose(png);window.findChild<QAction *>(QStringLiteral("exportArtboardImage"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(png),5000);QImage image(png);QCOMPARE(image.size(),QSize(80,60));QCOMPARE(image.pixelColor(7,11),QColor(12,78,194,255));QCOMPARE(image.pixelColor(1,1).alpha(),0);
        const auto project=directory.filePath(QStringLiteral("画板.ccompx"));choose(project);window.findChild<QAction *>(QStringLiteral("exportArtboardProject"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(project),5000);const auto loaded=ProjectStore::load(project,pool);QCOMPARE(loaded.size(),QSize(80,60));QCOMPARE(loaded.layers.size(),size_t(2));QCOMPARE(loaded.layers[0].pixels.pixelHash(),document->snapshot().layers[0].pixels.pixelHash());QCOMPARE(document->snapshot().size(),QSize(192,60));QCOMPARE(document->revision(),revision);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);QVERIFY(!document->dirty());QVERIFY(document->path().isEmpty());
    }
    void artboardCreationHandlesCopyPropertiesAndUndo(){
        EditorTestWindow window;window.show();auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({120,90},pool);snapshot.layers[0].pixels.setPixel(7,11,Qt::green);const auto source=snapshot.layers[0].id();const auto identity=snapshot.layers[0].pixels.contentIdentity();window.addDocument(snapshot,false);auto *view=window.canvas();auto document=view->document();view->artboardDraft={80,60};window.findChild<QAction *>(QStringLiteral("tool-artboard"))->trigger();window.findChild<QAction *>(QStringLiteral("newArtboard"))->trigger();const auto first=document->snapshot().activeId();QVERIFY(isArtboard(*document->snapshot().find(first)));QCOMPARE(document->snapshot().size(),QSize(80,60));QCOMPARE(document->snapshot().find(source)->properties.value(QStringLiteral("parentId")).toString(),first);QCOMPARE(document->snapshot().find(source)->pixels.contentIdentity(),identity);view->fit();view->actualSize();
        const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({80,60}));QTest::mouseMove(view,screen({90,70}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({90,70}));QCOMPARE(document->snapshot().size(),QSize(90,70));QCOMPARE(document->snapshot().find(source)->properties.value(QStringLiteral("x")).toDouble(),0.);QCOMPARE(document->snapshot().find(source)->pixels.contentIdentity(),identity);QVERIFY(document->undo());window.refresh();QCOMPARE(document->snapshot().size(),QSize(80,60));
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({80,60}));QTest::mouseMove(view,screen({100,80}));QTest::keyClick(view,Qt::Key_Escape);QCOMPARE(document->snapshot().size(),QSize(80,60));QCOMPARE(document->snapshot().find(first)->properties.value(QStringLiteral("artboard")).toObject().value(QStringLiteral("width")).toInt(),80);QVERIFY(!document->inTransaction());
        window.findChild<QAction *>(QStringLiteral("copyArtboard"))->trigger();const auto second=document->snapshot().activeId();QCOMPARE(document->snapshot().layers.size(),size_t(4));QCOMPARE(document->snapshot().size(),QSize(192,60));QCOMPARE(document->snapshot().find(second)->properties.value(QStringLiteral("x")).toDouble(),112.);QString copied;for(const auto &layer:document->snapshot().layers)if(layer.properties.value(QStringLiteral("parentId"))==second)copied=layer.id();QVERIFY(!copied.isEmpty());QCOMPARE(document->snapshot().find(copied)->pixels.contentIdentity(),identity);QCOMPARE(document->snapshot().find(copied)->properties.value(QStringLiteral("x")).toDouble(),112.);
        auto *transparent=propertiesInspector(window)->widget()->findChild<QCheckBox *>(QStringLiteral("property-artboard.transparent"));QVERIFY(transparent);transparent->setChecked(true);QCOMPARE(document->snapshot().find(second)->properties.value(QStringLiteral("artboard")).toObject().value(QStringLiteral("background")).toString(),QStringLiteral("transparent"));QVERIFY(document->undo());window.refresh();auto *position=propertiesInspector(window)->widget()->findChild<QDoubleSpinBox *>(QStringLiteral("property-x"));QVERIFY(position);position->setValue(130);QMetaObject::invokeMethod(position,"editingFinished",Qt::DirectConnection);QCOMPARE(document->snapshot().find(copied)->properties.value(QStringLiteral("x")).toDouble(),130.);QCOMPARE(document->snapshot().size(),QSize(210,60));QVERIFY(document->undo());window.refresh();view->fit();QTest::qWait(30);const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())QVERIFY(window.grab().save(QDir(evidence).filePath(QStringLiteral("native-artboards.png"))));
        window.findChild<QAction *>(QStringLiteral("deleteArtboard"))->trigger();QCOMPARE(document->snapshot().layers.size(),size_t(2));QCOMPARE(document->snapshot().size(),QSize(80,60));QVERIFY(document->undo());QCOMPARE(document->snapshot().layers.size(),size_t(4));
    }
    void snappingControlBypassCopyAndCancelledGesture(){
        EditorTestWindow window;window.show();auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({320,240},pool);QImage pixels(20,20,QImage::Format_RGBA8888);pixels.fill(Qt::red);snapshot.layers[0].pixels=TiledImage::fromImage(pixels,pool);snapshot.layers[0].properties[QStringLiteral("x")]=10;snapshot.layers[0].properties[QStringLiteral("y")]=50;const auto first=snapshot.activeId();Layer target{baseLayer(QStringLiteral("raster"),QStringLiteral("Target")),TiledImage::fromImage(pixels,pool),{}};target.properties[QStringLiteral("x")]=100;target.properties[QStringLiteral("y")]=50;snapshot.layers.push_back(target);window.addDocument(snapshot,false);auto *view=window.canvas();view->actualSize();auto document=view->document();const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};
        const auto drag=[&](Qt::KeyboardModifiers modifiers){QTest::mousePress(view,Qt::LeftButton,modifiers,screen({20,60}));QMouseEvent move(QEvent::MouseMove,screen({89,60}),screen({89,60}),Qt::NoButton,Qt::LeftButton,modifiers);QApplication::sendEvent(view,&move);QTest::mouseRelease(view,Qt::LeftButton,modifiers,screen({89,60}));};drag(Qt::NoModifier);QCOMPARE(document->snapshot().find(first)->properties.value(QStringLiteral("x")).toDouble(),80.);QVERIFY(document->undo());drag(Qt::ControlModifier);QCOMPARE(document->snapshot().find(first)->properties.value(QStringLiteral("x")).toDouble(),79.);QVERIFY(document->undo());drag(Qt::AltModifier);QCOMPARE(document->snapshot().layers.size(),size_t(3));QCOMPARE(document->snapshot().find(first)->properties.value(QStringLiteral("x")).toDouble(),10.);const auto *copy=document->snapshot().find(document->snapshot().activeId());QVERIFY(copy->id()!=first);QCOMPARE(copy->properties.value(QStringLiteral("x")).toDouble(),80.);QCOMPARE(copy->pixels.contentIdentity(),document->snapshot().find(first)->pixels.contentIdentity());QVERIFY(document->undo());QCOMPARE(document->snapshot().layers.size(),size_t(2));QVERIFY(!document->dirty());
        QTest::mousePress(view,Qt::LeftButton,Qt::AltModifier,screen({20,60}));QTest::mouseMove(view,screen({89,60}));QTest::keyClick(view,Qt::Key_Escape);QCOMPARE(document->snapshot().layers.size(),size_t(2));QVERIFY(!document->dirty());QVERIFY(!document->inTransaction());window.findChild<QAction *>(QStringLiteral("snap"))->trigger();drag(Qt::NoModifier);QCOMPARE(document->snapshot().find(first)->properties.value(QStringLiteral("x")).toDouble(),79.);
    }
    void nativeRulerGuideGesturesHistoryAndLock(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({320,240},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->actualSize();auto document=view->document();const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};const auto guides=[&]{return document->snapshot().properties.value(QStringLiteral("guides")).toArray();};
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,{100,12});QTest::mouseMove(view,screen({30,37}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({30,37}));QCOMPARE(guides().size(),1);QCOMPARE(guides()[0].toObject().value(QStringLiteral("axis")).toString(),QStringLiteral("y"));QCOMPARE(guides()[0].toObject().value(QStringLiteral("position")).toDouble(),37.);QVERIFY(document->undo());QVERIFY(!document->dirty());QVERIFY(document->redo());
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({30,37}));QTest::mouseMove(view,screen({30,60}));QTest::keyClick(view,Qt::Key_Escape);QCOMPARE(guides()[0].toObject().value(QStringLiteral("position")).toDouble(),37.);QVERIFY(!document->inTransaction());
        window.findChild<QAction *>(QStringLiteral("lockGuides"))->trigger();const auto revision=document->revision();QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,{12,100});QTest::mouseMove(view,screen({55,20}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({55,20}));QCOMPARE(document->revision(),revision);QCOMPARE(guides().size(),1);QVERIFY(document->undo());window.refresh();
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,{12,12});QTest::mouseMove(view,screen({10,20}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({10,20}));QCOMPARE(rulerSettings(document->snapshot()).value(QStringLiteral("origin")).toObject().value(QStringLiteral("x")).toDouble(),10.);QVERIFY(document->undo());
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({30,37}));QMouseEvent outside(QEvent::MouseMove,QPointF(-10,-10),QPointF(-10,-10),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(view,&outside);QMouseEvent release(QEvent::MouseButtonRelease,QPointF(-10,-10),QPointF(-10,-10),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&release);QCOMPARE(guides().size(),0);QVERIFY(document->undo());QCOMPARE(guides().size(),1);window.findChild<QAction *>(QStringLiteral("toggleGuides"))->trigger();QVERIFY(!rulerSettings(document->snapshot()).value(QStringLiteral("guidesVisible")).toBool());window.findChild<QAction *>(QStringLiteral("toggleRulers"))->trigger();QVERIFY(!rulerSettings(document->snapshot()).value(QStringLiteral("visible")).toBool());
    }
    void nativeImageSizeUnitsPreviewUndoAndCancellation(){
        EditorTestWindow window;window.show();auto snapshot=blankDocument({64,48},std::make_shared<PagePool>());snapshot.layers[0].pixels.setPixel(27,19,Qt::green);window.addDocument(snapshot,false);auto document=window.canvas()->document();const auto identity=document->snapshot().layers[0].pixels.contentIdentity();
        QTimer::singleShot(0,&window,[]{auto *dialog=dynamic_cast<GeometryDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto *preview=dialog->findChild<QLabel *>(QStringLiteral("image-preview"));QTRY_VERIFY_WITH_TIMEOUT(!preview->pixmap().isNull(),5000);const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())QVERIFY(dialog->grab().save(QDir(evidence).filePath(QStringLiteral("native-image-size.png"))));auto *width=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("image-width")),*height=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("image-height"));width->setValue(32);QCOMPARE(height->value(),24.);auto *method=dialog->findChild<QComboBox *>(QStringLiteral("image-method"));method->setCurrentIndex(method->findData(QStringLiteral("nearest")));dialog->accept();QVERIFY(dialog->isVisible());QVERIFY(!dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled());});window.findChild<QAction *>(QStringLiteral("imageSize"))->trigger();QCOMPARE(document->snapshot().size(),QSize(32,24));QCOMPARE(document->snapshot().layers[0].pixels.size(),QSize(32,24));QVERIFY(document->undo());QVERIFY(!document->dirty());QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);
        QTimer::singleShot(0,&window,[]{auto *dialog=dynamic_cast<GeometryDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->findChild<QCheckBox *>(QStringLiteral("image-resample"))->setChecked(false);auto *unit=dialog->findChild<QComboBox *>(QStringLiteral("image-unit"));unit->setCurrentIndex(unit->findData(QStringLiteral("in")));dialog->findChild<QDoubleSpinBox *>(QStringLiteral("image-width"))->setValue(1);QCOMPARE(dialog->resolution(),64.);QCOMPARE(dialog->targetSize(),QSize(64,48));dialog->accept();});window.findChild<QAction *>(QStringLiteral("imageSize"))->trigger();QCOMPARE(document->snapshot().size(),QSize(64,48));QCOMPARE(document->snapshot().properties.value(QStringLiteral("resolution")).toDouble(),64.);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);QVERIFY(document->undo());QVERIFY(!document->dirty());
        QTimer::singleShot(0,&window,[]{auto *dialog=dynamic_cast<GeometryDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("image-width"))->setValue(3200);dialog->accept();dialog->reject();QVERIFY(dialog->isVisible());});window.findChild<QAction *>(QStringLiteral("imageSize"))->trigger();QCOMPARE(document->snapshot().size(),QSize(64,48));QVERIFY(!document->dirty());QVERIFY(!document->canUndo());QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);
    }
    void imageResizeRefusesStaleDocumentAndAllowsRetry(){
        EditorTestWindow window;window.show();window.addDocument(blankDocument({64,48},std::make_shared<PagePool>()),false);auto document=window.canvas()->document();bool refused=false;QTimer::singleShot(0,&window,[&]{auto *dialog=dynamic_cast<GeometryDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("image-width"))->setValue(32);dialog->accept();document->edit(QStringLiteral("Concurrent"),[](Snapshot &state){state.layers[0].properties[QStringLiteral("name")]=QStringLiteral("Changed");});auto *message=dialog->findChild<QLabel *>(QStringLiteral("image-message"));QTRY_VERIFY_WITH_TIMEOUT(message->text().contains(QStringLiteral("文档已更改")),5000);refused=true;QCOMPARE(document->snapshot().size(),QSize(64,48));dialog->accept();});window.findChild<QAction *>(QStringLiteral("imageSize"))->trigger();QVERIFY(refused);QCOMPARE(document->snapshot().size(),QSize(32,24));QCOMPARE(document->snapshot().layers[0].properties.value(QStringLiteral("name")).toString(),QStringLiteral("Changed"));QVERIFY(document->undo());QCOMPARE(document->snapshot().size(),QSize(64,48));QVERIFY(document->dirty());QVERIFY(document->undo());QVERIFY(!document->dirty());
    }
    void canvasKeyboardDeleteNudgeAndTemporaryHand(){
        EditorTestWindow window;window.show();auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({64,48},pool);QImage red(64,48,QImage::Format_RGBA8888);red.fill(Qt::red);snapshot.layers[0].pixels=TiledImage::fromImage(red,pool);window.addDocument(snapshot,false);auto *view=window.canvas();auto document=view->document();view->actualSize();view->setSelection(Selection(5,4,10,8));QTest::keyClick(view,Qt::Key_Delete);QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().layers[0].pixels.pixel(8,6).alpha(),0,5000);QCOMPARE(document->snapshot().layers.size(),size_t(1));QVERIFY(document->undo());view->setSelection({});QTest::keyClick(view,Qt::Key_Right,Qt::ShiftModifier);QCOMPARE(document->snapshot().layers[0].properties.value(QStringLiteral("x")).toDouble(),10.);QVERIFY(document->undo());QVERIFY(!document->dirty());
        view->tool=QStringLiteral("brush");view->diameter=9;QTest::keyClick(view,Qt::Key_BracketRight);QCOMPARE(view->diameter,10.);QTest::keyClick(view,Qt::Key_BracketRight);QCOMPARE(view->diameter,15.);const auto before=view->documentPoint({0,0});QTest::keyPress(view,Qt::Key_Space);QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,{100,100});QTest::mouseMove(view,{130,120});QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,{130,120});QTest::keyRelease(view,Qt::Key_Space);QCOMPARE(view->tool,QStringLiteral("brush"));QTRY_COMPARE_WITH_TIMEOUT(view->documentPoint({0,0}),before-QPointF(30,20),10000);QVERIFY(!document->dirty());QCOMPARE(window.findChild<QAction *>(QStringLiteral("pasteImage"))->shortcut(),QKeySequence(QStringLiteral("Ctrl+Shift+V")));
    }
    void mergedClipboardRejectsOversizedOutputAndCopiesSmallStyledSelection(){
        EditorTestWindow window;window.show();auto *scheduler=window.canvas()->scheduler.data();auto release=std::make_shared<std::atomic_bool>(false);const auto unblock=qScopeGuard([&]{release->store(true);});scheduler->submit(QStringLiteral("blocker"),QStringLiteral("Hold work"),512LL*1024*1024,[release](const Scheduler::Cancellation &cancel)->QVariant{while(!release->load()&&!cancel->load())QThread::msleep(1);return true;},{});
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({12000,8000},pool);snapshot.layers[0].pixels=TiledImage(12000,8000,pool);snapshot.layers[0].pixels.setPixel(6000,4000,QColor(21,67,133));QImage pixels(128,96,QImage::Format_RGBA8888);pixels.fill(QColor(190,70,40,180));Layer top{baseLayer(QStringLiteral("raster"),QStringLiteral("Styled small source")),TiledImage::fromImage(pixels,pool),{}};top.properties[QStringLiteral("x")]=16;top.properties[QStringLiteral("y")]=16;top.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("colorOverlay"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("color"),QStringLiteral("#276db9")},{QStringLiteral("opacity"),.6},{QStringLiteral("blend"),QStringLiteral("normal")}}}};snapshot.layers.push_back(top);snapshot.properties[QStringLiteral("activeId")]=top.id();snapshot.selectedLayers={top.id()};const auto metadata=ProjectStore::metadata(snapshot);const auto sourceIdentity=snapshot.layers[0].pixels.contentIdentity();const auto topIdentity=top.pixels.contentIdentity();window.addDocument(snapshot,false);auto *view=window.canvas();auto document=view->document();view->actualSize();document->begin(QStringLiteral("Invalidate preview camera"));document->preview([&](Snapshot &state){state.find(top.id())->properties[QStringLiteral("opacity")]=.8;});document->cancel();view->refreshPreview();
        QImage clipboard(3,2,QImage::Format_RGBA8888);clipboard.fill(QColor(31,67,129));const auto original=clipboard;int writes=0,reads=0;window.imageClipboard.write=[&](const QImage &image){clipboard=image;++writes;};window.imageClipboard.read=[&]{++reads;return QImage();};bool denied=false;QTimer::singleShot(0,&window,[&]{auto *warning=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());QVERIFY(warning);const auto close=qScopeGuard([&]{warning->accept();});QVERIFY(warning->text().contains(QStringLiteral("admission refused")));denied=true;});window.findChild<QAction *>(QStringLiteral("copyMerged"))->trigger();QVERIFY(denied);QCOMPARE(writes,0);QCOMPARE(clipboard,original);window.findChild<QAction *>(QStringLiteral("pasteImage"))->trigger();QCOMPARE(reads,1);QCOMPARE(document->revision(),quint64(0));QVERIFY(!document->canUndo());
        const QRect rectangle(64,64,48,32);view->setSelection(Selection(rectangle).combined(Selection(70,70,6,5),QStringLiteral("subtract"),snapshot.size(),pool));const auto selectedRevision=document->revision();const auto selectedHistory=document->historyPosition();window.findChild<QAction *>(QStringLiteral("copyMerged"))->trigger();release->store(true);QTRY_COMPARE_WITH_TIMEOUT(writes,1,15000);QTRY_COMPARE_WITH_TIMEOUT(scheduler->pending(),0,15000);QCOMPARE(scheduler->reserved(),qint64(0));QCOMPARE(clipboard.size(),rectangle.size());auto reference=snapshot;reference.properties[QStringLiteral("width")]=256;reference.properties[QStringLiteral("height")]=192;auto expected=render(reference,QRect({},reference.size()),1,false).copy(rectangle);{QPainter painter(&expected);painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);painter.drawImage(0,0,view->selection.region(rectangle));}const auto difference=fillUiDifference(clipboard,expected);QVERIFY2(difference.alpha<=1&&difference.color<=2,qPrintable(QStringLiteral("Clipboard alpha %1 RGB %2").arg(difference.alpha).arg(difference.color)));QCOMPARE(clipboard.pixelColor(6,6).alpha(),0);QCOMPARE(ProjectStore::metadata(document->snapshot()),metadata);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),sourceIdentity);QCOMPARE(document->snapshot().find(top.id())->pixels.contentIdentity(),topIdentity);QCOMPARE(document->revision(),selectedRevision);QVERIFY(!document->dirty());QCOMPARE(document->historyPosition(),selectedHistory);
    }
    void imageClipboardPendingCopyPasteAndQueuedImports(){
        EditorTestWindow window;window.show();auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({64,48},pool);QImage red(64,48,QImage::Format_RGBA8888);red.fill(Qt::red);snapshot.layers[0].pixels=TiledImage::fromImage(red,pool);window.addDocument(snapshot,false);auto *view=window.canvas();auto document=view->document();QImage clipboard;int writes=0;window.imageClipboard.read=[&]{return clipboard;};window.imageClipboard.write=[&](const QImage &image){clipboard=image;++writes;};view->setSelection(Selection(7,9,20,12).combined(Selection(11,13,5,4),QStringLiteral("subtract"),{64,48},pool));
        window.findChild<QAction *>(QStringLiteral("copyMerged"))->trigger();window.findChild<QAction *>(QStringLiteral("pasteImage"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().layers.size(),size_t(2),5000);QCOMPARE(writes,1);QCOMPARE(clipboard.size(),QSize(20,12));QCOMPARE(clipboard.pixelColor(0,0),QColor(Qt::red));QCOMPARE(clipboard.pixelColor(5,5).alpha(),0);QCOMPARE(clipboard.dotsPerMeterX(),11811);const auto *pasted=document->snapshot().find(document->snapshot().activeId());QCOMPARE(pasted->pixels.size(),QSize(20,12));QCOMPARE(pasted->properties.value(QStringLiteral("x")).toDouble(),22.);QCOMPARE(pasted->properties.value(QStringLiteral("y")).toDouble(),18.);QCOMPARE(pasted->pixels.pixel(5,5).alpha(),0);QVERIFY(document->undo());QVERIFY(!document->dirty());
        window.findChild<QAction *>(QStringLiteral("pasteImage"))->trigger();window.findChild<QAction *>(QStringLiteral("pasteImage"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().layers.size(),size_t(3),5000);QVERIFY(document->undo());QVERIFY(document->undo());QVERIFY(!document->dirty());
        window.imageClipboard.write=[](const QImage &){throw std::runtime_error("Clipboard test fault");};const auto revision=document->revision();window.findChild<QAction *>(QStringLiteral("copyMerged"))->trigger();window.findChild<QAction *>(QStringLiteral("pasteImage"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(window.statusBar()->currentMessage().contains(QStringLiteral("Clipboard test fault")),5000);QCOMPARE(document->revision(),revision);QCOMPARE(document->snapshot().layers.size(),size_t(1));
    }
    void localFileDropImportsAtomicallyWithoutChangingSources(){
        QTemporaryDir directory;const auto path=directory.filePath(QStringLiteral("透明图片.png"));QImage image(13,9,QImage::Format_RGBA8888);image.fill(QColor(31,87,129,101));QVERIFY(image.save(path,"PNG"));const auto digest=[&]{QFile file(path);file.open(QIODevice::ReadOnly);return QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256);};const auto hash=digest();EditorTestWindow window;window.show();auto snapshot=blankDocument({64,48},std::make_shared<PagePool>());window.addDocument(snapshot,false);auto document=window.canvas()->document();QMimeData mime;mime.setUrls({QUrl::fromLocalFile(path)});QDragEnterEvent enter({100,100},Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&window,&enter);QVERIFY(enter.isAccepted());QDropEvent drop({100,100},Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&window,&drop);QVERIFY(drop.isAccepted());QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().layers.size(),size_t(2),5000);const auto *imported=document->snapshot().find(document->snapshot().activeId());QCOMPARE(imported->pixels.pixel(5,5),image.pixelColor(5,5));QCOMPARE(imported->properties.value(QStringLiteral("x")).toDouble(),26.);QCOMPARE(imported->properties.value(QStringLiteral("y")).toDouble(),20.);QCOMPARE(digest(),hash);QVERIFY(document->undo());QVERIFY(!document->dirty());
    }
    void cropAndPhysicalCanvasSizeDialogs(){
        EditorTestWindow window;window.show();auto snapshot=blankDocument({64,48},std::make_shared<PagePool>());snapshot.layers[0].pixels.setPixel(27,19,Qt::green);window.addDocument(snapshot,false);auto *view=window.canvas();auto document=view->document();const auto source=document->snapshot().layers[0].pixels.contentIdentity();
        QTimer::singleShot(0,&window,[]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("canvas-width"))->setValue(101);dialog->reject();});window.findChild<QAction *>(QStringLiteral("canvasSize"))->trigger();QCOMPARE(document->snapshot().size(),QSize(64,48));QVERIFY(!document->canUndo());
        QTimer::singleShot(0,&window,[]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto *unit=dialog->findChild<QComboBox *>(QStringLiteral("canvas-unit"));unit->setCurrentIndex(unit->findData(QStringLiteral("in")));dialog->findChild<QDoubleSpinBox *>(QStringLiteral("canvas-width"))->setValue(1);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("canvas-height"))->setValue(.5);dialog->findChild<QComboBox *>(QStringLiteral("canvas-anchor"))->setCurrentIndex(0);dialog->accept();});window.findChild<QAction *>(QStringLiteral("canvasSize"))->trigger();QCOMPARE(document->snapshot().size(),QSize(300,150));QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),source);QVERIFY(document->undo());view->actualSize();window.findChild<QAction *>(QStringLiteral("tool-crop"))->trigger();const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({12,9}));QTest::mouseMove(view,screen({52,39}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({52,39}));QCOMPARE(view->cropRectangle,QRect(12,9,40,30));QTest::keyClick(view,Qt::Key_Return);QCOMPARE(document->snapshot().size(),QSize(40,30));QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),source);QVERIFY(view->cropRectangle.isEmpty());QVERIFY(document->undo());QCOMPARE(document->snapshot().size(),QSize(64,48));QCOMPARE(document->snapshot().layers[0].pixels.pixel(27,19),QColor(Qt::green));
    }
    void asynchronousFillMasksUndoAndCancelledDelivery(){
        EditorTestWindow window;window.show();auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({64,48},pool);const auto first=snapshot.layers[0].id();Layer second{baseLayer(QStringLiteral("raster"),QStringLiteral("Other")),TiledImage(64,48,pool),{}};const auto other=second.id();snapshot.layers.push_back(second);window.addDocument(snapshot,false);auto *view=window.canvas();auto document=view->document();view->setSelection(Selection(10,8,20,10));view->color=Qt::red;view->opacity=1;
        window.findChild<QAction *>(QStringLiteral("fillSelection"))->trigger();document->selectLayer(other);QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().find(first)->pixels.pixel(15,12),QColor(Qt::red),5000);QCOMPARE(document->snapshot().activeId(),other);QVERIFY(document->undo());QVERIFY(!document->dirty());QVERIFY(document->redo());document->selectLayer(first);
        window.findChild<QAction *>(QStringLiteral("addMask"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(!document->snapshot().find(first)->mask.isNull(),5000);QVERIFY(view->maskTarget);QCOMPARE(document->snapshot().find(first)->mask.pixel(15,12),QColor(Qt::white));QCOMPARE(document->snapshot().find(first)->mask.pixel(2,2),QColor(Qt::black));window.findChild<QAction *>(QStringLiteral("clearSelection"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(document->snapshot().find(first)->mask.pixel(15,12),QColor(Qt::black),5000);QVERIFY(document->undo());const auto before=render(document->snapshot(),{0,0,64,48});window.findChild<QAction *>(QStringLiteral("applyMask"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(document->snapshot().find(first)->mask.isNull(),5000);QVERIFY(!view->maskTarget);QCOMPARE(render(document->snapshot(),{0,0,64,48}),before);QVERIFY(document->undo());QVERIFY(!document->snapshot().find(first)->mask.isNull());
        view->maskTarget=false;const auto revision=document->revision();const auto hash=document->snapshot().find(first)->pixels.pixelHash();view->color=Qt::green;window.findChild<QAction *>(QStringLiteral("fillSelection"))->trigger();window.findChild<QAction *>(QStringLiteral("cancelPixelOperation"))->trigger();QTest::qWait(100);QCOMPARE(document->revision(),revision);QCOMPARE(document->snapshot().find(first)->pixels.pixelHash(),hash);
    }
    void selectionWidgetsCombinationAndAsyncGuards(){
        EditorTestWindow window;window.show();auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({64,48},pool);QImage pixels(64,48,QImage::Format_RGBA8888);pixels.fill(Qt::blue);{QPainter painter(&pixels);painter.fillRect(QRect(0,0,20,48),Qt::red);painter.fillRect(QRect(40,0,10,48),Qt::red);}snapshot.layers[0].pixels=TiledImage::fromImage(pixels,pool);window.addDocument(snapshot,false);auto *view=window.canvas();view->actualSize();auto document=view->document();const auto screen=[&](QPointF p){return ((p-view->documentPoint(QPointF()))*view->zoom()).toPoint();};
        window.findChild<QAction *>(QStringLiteral("tool-wand"))->trigger();window.findChild<QSpinBox *>(QStringLiteral("selection-tolerance"))->setValue(0);QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen({4,4}));QTRY_VERIFY_WITH_TIMEOUT(!view->selectionBusy(),5000);QCOMPARE(view->selection.bounds(),QRect(0,0,20,48));QVERIFY(!document->dirty());QCOMPARE(document->historyPosition(),1);QVERIFY(document->undo());QVERIFY(view->selection.isEmpty());QVERIFY(document->redo());QCOMPARE(view->selection.bounds(),QRect(0,0,20,48));
        window.findChild<QCheckBox *>(QStringLiteral("selection-contiguous"))->setChecked(false);QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen({4,4}));QTRY_VERIFY_WITH_TIMEOUT(!view->selectionBusy(),5000);QCOMPARE(view->selection.bounds(),QRect(0,0,50,48));QCOMPARE(view->selection.region({25,5,1,1}).pixelColor(0,0).alpha(),0);
        window.findChild<QAction *>(QStringLiteral("tool-select"))->trigger();view->setSelection(Selection(0,0,20,48));QTest::mousePress(view,Qt::LeftButton,Qt::AltModifier,screen({5,5}));QTest::mouseMove(view,screen({10,10}));QTest::mouseRelease(view,Qt::LeftButton,Qt::AltModifier,screen({10,10}));QVERIFY(!view->selection.path().contains({7,7}));QVERIFY(view->selection.path().contains({2,2}));const auto previous=view->selection.path();QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({30,5}));QTest::mouseMove(view,screen({40,20}));QTest::keyClick(view,Qt::Key_Escape);QCOMPARE(view->selection.path(),QPainterPath());
        window.findChild<QAction *>(QStringLiteral("tool-wand"))->trigger();QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen({4,4}));window.findChild<QAction *>(QStringLiteral("selectAll"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(!view->selectionBusy(),5000);QTest::qWait(50);QCOMPARE(view->selection.bounds(),QRect(0,0,64,48));
        QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen({4,4}));document->edit(QStringLiteral("Concurrent edit"),[](Snapshot &state){state.layers[0].properties[QStringLiteral("name")]=QStringLiteral("Changed");});QTRY_VERIFY_WITH_TIMEOUT(!view->selectionBusy(),5000);QCOMPARE(view->selection.bounds(),QRect(0,0,64,48));QVERIFY(document->undo());
        window.findChild<QAction *>(QStringLiteral("tool-quickSelect"))->trigger();window.findChild<QSpinBox *>(QStringLiteral("selection-size"))->setValue(1);QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,screen({4,4}));QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,screen({6,6}));QTRY_VERIFY_WITH_TIMEOUT(!view->selectionBusy(),5000);QCOMPARE(view->selection.bounds(),QRect(0,0,20,48));
    }
    void initTestCase(){
        QVERIFY(qtSettings_.isValid());QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,qtSettings_.filePath(QStringLiteral("user")));QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,qtSettings_.filePath(QStringLiteral("system")));
        translator_=installChineseQtTranslations();
#ifdef Q_OS_WIN
        QVERIFY(QFontDatabase::addApplicationFont(QStringLiteral("C:/Windows/Fonts/msyh.ttc"))>=0);QVERIFY(QFontDatabase::addApplicationFont(QStringLiteral("C:/Windows/Fonts/segoeui.ttf"))>=0);QApplication::setFont(QFont(QStringLiteral("Microsoft YaHei"),9));
#endif
    }
    void textParagraphsAndCachedAffineEditing(){
        auto properties=baseLayer(QStringLiteral("text"),QStringLiteral("文字"));properties[QStringLiteral("text")]=QStringLiteral("abc\n中文");properties[QStringLiteral("font")]=QStringLiteral("Microsoft YaHei");properties[QStringLiteral("fontSize")]=20;properties[QStringLiteral("color")]=QStringLiteral("#234567");properties[QStringLiteral("bold")]=false;properties[QStringLiteral("paragraph")]=QJsonObject{{QStringLiteral("leftIndent"),7},{QStringLiteral("firstIndent"),2},{QStringLiteral("spaceBefore"),3},{QStringLiteral("spaceAfter"),5},{QStringLiteral("list"),QStringLiteral("number")}};const auto laidOut=layoutText(properties);QCOMPARE(laidOut.lines.size(),size_t(2));QCOMPARE(laidOut.lines[0].text,QStringLiteral("1. abc"));QCOMPARE(laidOut.lines[1].text,QStringLiteral("2. 中文"));QCOMPARE(laidOut.lines[0].x,9.);QCOMPARE(laidOut.lines[0].y,3.);QCOMPARE(laidOut.lines[1].y,38.);QCOMPARE(laidOut.size.height(),70.);
        properties.remove(QStringLiteral("paragraph"));auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({128,96},pool);Layer text{properties,TiledImage(35,23,pool),{}};text.pixels.setPixel(5,7,Qt::red);text.properties[QStringLiteral("x")]=10;text.properties[QStringLiteral("y")]=15;text.properties[QStringLiteral("textRasterCache")]=true;text.properties[QStringLiteral("textGeometry")]=QJsonObject{{QStringLiteral("matrix"),QJsonArray{1,.3,.2,1,25,40}}};text.properties[QStringLiteral("textCacheOrigin")]=QJsonObject{{QStringLiteral("x"),10},{QStringLiteral("y"),15}};const auto id=text.id();snapshot.layers.push_back(text);snapshot.properties[QStringLiteral("activeId")]=id;EditorTestWindow window;window.show();window.addDocument(snapshot,false);auto document=window.canvas()->document();auto *view=window.canvas();QTest::qWait(30);view->fit();view->tool=QStringLiteral("text");const auto point=((QPointF(27,27)-view->documentPoint(QPointF()))*view->zoom()).toPoint();QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,point);auto *editor=view->textEditor();QVERIFY(editor);editor->setPlainText(QStringLiteral("首次编辑中文"));view->finishText(true);const auto *edited=document->snapshot().find(id);QVERIFY(edited->pixels.isNull());QVERIFY(!edited->properties.contains(QStringLiteral("textRasterCache")));QVERIFY(!edited->properties.contains(QStringLiteral("textGeometry")));const auto transform=layerTransform(edited->properties);QVERIFY(std::abs(transform.m11()-1)<1e-9);QVERIFY(std::abs(transform.m12()-.3)<1e-9);QVERIFY(std::abs(transform.m21()-.2)<1e-9);QVERIFY(std::abs(transform.m22()-1)<1e-9);const auto baseline=transform.map(QPointF(0,textBaseline(properties)));QVERIFY(QLineF(baseline,QPointF(25,40)).length()<1e-7);QVERIFY(document->undo());QVERIFY(!document->dirty());QCOMPARE(document->snapshot().find(id)->pixels.pixel(5,7),QColor(Qt::red));QVERIFY(document->snapshot().find(id)->properties.value(QStringLiteral("textRasterCache")).toBool());
    }
    void closeSavesAsynchronouslyAndKeepsFailedDocument(){
        QTemporaryDir directory;EditorTestWindow window;window.show();auto snapshot=blankDocument({29,17},std::make_shared<PagePool>());snapshot.layers[0].pixels.setPixel(4,6,Qt::green);const auto path=directory.filePath(QStringLiteral("saved.ccompx"));window.addDocument(snapshot,true,path);auto *tabs=window.findChild<QTabWidget *>(QStringLiteral("document-tabs"));QCOMPARE(tabs->count(),2);
        QTimer::singleShot(0,&window,[]{auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());if(box)box->button(QMessageBox::Save)->click();});window.findChild<QAction *>(QStringLiteral("closeDocument"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(tabs->count(),1,10000);QCOMPARE(ProjectStore::load(path,std::make_shared<PagePool>()).layers[0].pixels.pixel(4,6),QColor(Qt::green));
        const auto blocked=directory.filePath(QStringLiteral("is-directory.ccompx"));QVERIFY(QDir().mkdir(blocked));window.addDocument(snapshot,true,blocked);QTimer::singleShot(0,&window,[]{auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());if(box)box->button(QMessageBox::Save)->click();});window.findChild<QAction *>(QStringLiteral("closeDocument"))->trigger();QTRY_VERIFY_WITH_TIMEOUT(!window.canvas()->document()->isSaving(),10000);QCOMPARE(tabs->count(),2);QVERIFY(window.canvas()->document()->dirty());QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("保存失败")));
    }
    void brushPresetsOpacityAndParentGuard(){
        EditorTestWindow window;window.show();auto *library=dynamic_cast<BrushLibrary *>(window.findChild<QWidget *>(QStringLiteral("brush-library")));QVERIFY(library);library->selectBrush(QStringLiteral("round-soft"));QCOMPARE(window.canvas()->hardness,0.);library->selectBrush(QStringLiteral("round-hard"));QCOMPARE(window.canvas()->hardness,1.);auto *opacity=window.findChild<QDoubleSpinBox *>(QStringLiteral("brush-opacity"));QVERIFY(opacity);opacity->setValue(35);QCOMPARE(window.canvas()->opacity,.35);QVERIFY(!window.canvas()->document()->canUndo());
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({64,64},pool);Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Locked parent")),{}, {}};group.properties[QStringLiteral("locked")]=true;snapshot.layers[0].properties[QStringLiteral("parentId")]=group.id();snapshot.layers.push_back(group);auto document=std::make_shared<Document>(snapshot);CanvasView canvas(document);canvas.resize(240,180);canvas.show();canvas.tool=QStringLiteral("brush");QTest::mousePress(&canvas,Qt::LeftButton,Qt::NoModifier,{60,60});QTest::mouseRelease(&canvas,Qt::LeftButton,Qt::NoModifier,{60,60});QVERIFY(!document->dirty());QVERIFY(!document->inTransaction());
    }
    void psdUsesBackgroundOpenAndKeepsSource() {
        QTemporaryDir directory;const auto path=directory.filePath(QStringLiteral("source.psd"));auto snapshot=blankDocument({31,23},std::make_shared<PagePool>());snapshot.layers[0].pixels.setPixel(7,9,QColor(34,67,123,127));PsdStore::save(path,snapshot);QFile source(path);QVERIFY(source.open(QIODevice::ReadOnly));const auto bytes=source.readAll();source.close();EditorTestWindow window;window.show();auto *tabs=window.findChild<QTabWidget *>(QStringLiteral("document-tabs"));QCOMPARE(tabs->count(),1);window.openPath(path);QTRY_COMPARE_WITH_TIMEOUT(tabs->count(),2,15000);QVERIFY(window.canvas()->document()->dirty());QVERIFY(window.canvas()->document()->path().isEmpty());QCOMPARE(window.canvas()->document()->snapshot().layers[0].pixels.pixel(7,9),QColor(34,67,123,127));QVERIFY(source.open(QIODevice::ReadOnly));QCOMPARE(source.readAll(),bytes);QVERIFY(window.findChild<QAction *>(QStringLiteral("exportPsd")));
    }
    void nativeDocumentAndControls() {
        EditorTestWindow window; window.show(); QTest::qWait(80); QVERIFY(window.canvas());
        auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("layer-tree")); QVERIFY(tree); QCOMPARE(tree->topLevelItemCount(),1);
        auto *add = window.findChild<QAction *>(QStringLiteral("newLayer")); QVERIFY(add); add->trigger(); QCOMPARE(window.canvas()->document()->snapshot().layers.size(),size_t(2));
        window.findChild<QAction *>(QStringLiteral("undo"))->trigger(); QCOMPARE(window.canvas()->document()->snapshot().layers.size(),size_t(1));
        window.findChild<QAction *>(QStringLiteral("redo"))->trigger(); QCOMPARE(window.canvas()->document()->snapshot().layers.size(),size_t(2));
        const auto evidence = qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");
        window.findChild<PanelWorkspace *>()->showPanel(QStringLiteral("properties-dock"));QTest::qWait(30);QVERIFY(window.findChild<QWidget *>(QStringLiteral("layer-inspector"))->isVisible());QCOMPARE(propertiesInspector(window)->widget()->findChild<QLineEdit *>(QStringLiteral("property-name"))->text(),window.canvas()->document()->snapshot().find(window.canvas()->document()->snapshot().activeId())->properties.value(QStringLiteral("name")).toString());
        if (!evidence.isEmpty()) QVERIFY(window.grab().save(QDir(evidence).filePath(QStringLiteral("native-ui.png"))));
    }
    void multiSelectGroupingUndoAndCopy(){
        EditorTestWindow window;window.show();window.findChild<QAction *>(QStringLiteral("newLayer"))->trigger();auto document=window.canvas()->document();QSet<QString> ids;for(const auto &layer:document->snapshot().layers)ids.insert(layer.id());document->selectLayers(ids,document->snapshot().activeId());window.refresh();auto *tree=window.findChild<QTreeWidget *>(QStringLiteral("layer-tree"));QCOMPARE(tree->selectedItems().size(),2);window.findChild<QAction *>(QStringLiteral("group"))->trigger();QCOMPARE(document->snapshot().layers.size(),size_t(3));QCOMPARE(tree->topLevelItemCount(),1);QCOMPARE(tree->topLevelItem(0)->childCount(),2);window.findChild<QAction *>(QStringLiteral("duplicate"))->trigger();QCOMPARE(document->snapshot().layers.size(),size_t(6));window.findChild<QAction *>(QStringLiteral("undo"))->trigger();QCOMPARE(document->snapshot().layers.size(),size_t(3));window.findChild<QAction *>(QStringLiteral("ungroup"))->trigger();QCOMPARE(document->snapshot().layers.size(),size_t(2));QCOMPARE(tree->selectedItems().size(),2);
    }
    void gestureAndCancel() {
        auto pool = std::make_shared<PagePool>(); auto document = std::make_shared<Document>(blankDocument({64,64},pool));
        CanvasView view(document); view.resize(256,256); view.show(); view.tool = QStringLiteral("brush"); view.color = Qt::red; view.diameter = 10;
        QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,{50,50}); QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,{50,50});
        QVERIFY(document->dirty()); QVERIFY(document->snapshot().layers[0].pixels.pixel(10,10).alpha()>0); QVERIFY(document->undo()); QVERIFY(!document->dirty());
        QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,{60,60}); QTest::keyClick(&view,Qt::Key_Escape); QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,{60,60});
        QVERIFY(!document->dirty()); QVERIFY(!document->inTransaction()); QCOMPARE(document->snapshot().layers[0].pixels.pixel(20,20).alpha(),0);
    }
    void textInputConfirmAndCancel() {
        auto pool = std::make_shared<PagePool>(); auto document = std::make_shared<Document>(blankDocument({300,200},pool));
        CanvasView view(document); view.resize(640,400); view.show(); view.tool = QStringLiteral("text");
        QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,{80,80}); auto *editor = view.textEditor(); QVERIFY(editor);
        editor->setPlainText(QStringLiteral("中文输入测试")); QTest::keyClick(editor,Qt::Key_Return,Qt::ControlModifier); QCOMPARE(document->snapshot().layers.size(),size_t(2)); QVERIFY(document->canUndo());
        const auto image = render(document->snapshot(),QRect(0,0,300,200)); bool painted = false; for (int y=0;y<200;++y) for (int x=0;x<300;++x) if (qAlpha(image.pixel(x,y))) painted = true; QVERIFY(painted);
        QVERIFY(document->undo()); QCOMPARE(document->snapshot().layers.size(),size_t(1));
        QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,{80,80}); QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete); editor = view.textEditor(); QVERIFY(editor); editor->setPlainText(QStringLiteral("取消")); view.findChild<QPushButton *>(QStringLiteral("text-cancel"))->click();
        QCOMPARE(document->snapshot().layers.size(),size_t(1)); QVERIFY(!document->dirty());
    }
    void paragraphDragImeAndExistingEdit(){
        auto document=std::make_shared<Document>(blankDocument({400,260},std::make_shared<PagePool>()));CanvasView view(document);view.resize(640,400);view.show();view.tool=QStringLiteral("text");QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,{80,80});QTest::mouseMove(&view,{280,200});QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,{280,200});auto *editor=view.textEditor();QVERIFY(editor);const auto id=document->snapshot().activeId();const auto *layer=document->snapshot().find(id);QCOMPARE(layer->properties.value(QStringLiteral("textMode")).toString(),QStringLiteral("paragraph"));QCOMPARE(layer->properties.value(QStringLiteral("boxWidth")).toDouble(),200.);QCOMPARE(layer->properties.value(QStringLiteral("boxHeight")).toDouble(),120.);
        QInputMethodEvent preedit(QStringLiteral("zhong"),{});QCoreApplication::sendEvent(editor,&preedit);QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("text")).toString(),QString());QInputMethodEvent commit;commit.setCommitString(QStringLiteral("中文段落"));QCoreApplication::sendEvent(editor,&commit);QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("text")).toString(),QStringLiteral("中文段落"));view.findChild<QPushButton *>(QStringLiteral("text-commit"))->click();QVERIFY(!document->inTransaction());QCOMPARE(document->snapshot().layers.size(),size_t(2));QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,{100,100});QCOMPARE(document->snapshot().layers.size(),size_t(2));editor=view.textEditor();QVERIFY(editor);QCOMPARE(editor->toPlainText(),QStringLiteral("中文段落"));editor->setPlainText(QStringLiteral("修改后取消"));view.findChild<QPushButton *>(QStringLiteral("text-cancel"))->click();QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("text")).toString(),QStringLiteral("中文段落"));QVERIFY(document->undo());QCOMPARE(document->snapshot().layers.size(),size_t(1));QVERIFY(!document->dirty());
    }

    void filterStackMenuDetailsPresetsCancelAndFreshReopen(){
        QTemporaryDir directory;QVERIFY(directory.isValid());QImage source(QStringLiteral(COMPOSITOR_FIXTURES "/filter-viewport-input.png"));QVERIFY(!source.isNull());auto snapshot=blankDocument(source.size(),std::make_shared<PagePool>());snapshot.layers[0].pixels=TiledImage::fromImage(source,snapshot.layers[0].pixels.pool());const auto identity=snapshot.layers[0].pixels.contentIdentity(),hash=snapshot.layers[0].pixels.pixelHash();const auto original=ProjectStore::metadata(snapshot);EditorTestWindow window(nullptr,directory.filePath(QStringLiteral("profile")));window.show();window.addDocument(snapshot,false);auto document=window.canvas()->document();
        QFile references(QStringLiteral(COMPOSITOR_FIXTURES "/filter-viewport-unity-software-oracles.json"));QVERIFY(references.open(QIODevice::ReadOnly));QImage expected;for(const auto &entry:QJsonDocument::fromJson(references.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto value=entry.toObject();if(value.value(QStringLiteral("name"))==QStringLiteral("gaussian-1-canvas2d"))expected=QImage::fromData(QByteArray::fromBase64(value.value(QStringLiteral("png")).toString().toLatin1()),"PNG");}QVERIFY(!expected.isNull());bool compared=false;
        QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);const auto close=qScopeGuard([dialog]{dialog->reject();});dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-radius"))->setValue(2.7);auto *zoom=dialog->findChild<QComboBox *>(QStringLiteral("filter-zoom"));zoom->setCurrentIndex(zoom->findData(QStringLiteral("100")));dialog->findChild<QSpinBox *>(QStringLiteral("filter-x"))->setValue(127);dialog->findChild<QSpinBox *>(QStringLiteral("filter-y"))->setValue(113);auto *strength=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("filter-strength"));strength->setValue(35);strength->setValue(100);QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("previewPending").toBool(),10000);QVERIFY(dialog->findChild<QPushButton *>(QStringLiteral("filter-apply"))->isEnabled());auto *sample=dialog->findChild<QLabel *>(QStringLiteral("filter-preview"));QVERIFY(sample);const auto filtered=sample->pixmap().toImage();auto difference=fillUiDifference(filtered,expected.copy(127,113,480,318));QVERIFY2(difference.alpha<=1&&difference.color<=2,qPrintable(QStringLiteral("Real filter dialog alpha %1 RGB %2").arg(difference.alpha).arg(difference.color)));dialog->findChild<QCheckBox *>(QStringLiteral("filter-compare"))->setChecked(true);QVERIFY(sample->pixmap().toImage()!=filtered);dialog->findChild<QCheckBox *>(QStringLiteral("filter-compare"))->setChecked(false);QCOMPARE(sample->pixmap().toImage(),filtered);const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())QVERIFY(dialog->grab().save(evidence+QStringLiteral("/native-filter-stack.png")));compared=true;});window.findChild<QAction *>(QStringLiteral("filter:gaussian"))->trigger();QVERIFY(compared);QTRY_COMPARE_WITH_TIMEOUT(window.canvas()->scheduler->pending(),0,10000);QCOMPARE(ProjectStore::metadata(document->snapshot()),original);QVERIFY(!document->dirty());QVERIFY(!document->canUndo());
        bool committed=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto close=qScopeGuard([dialog]{dialog->reject();});dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-radius"))->setValue(2.7);auto *kinds=dialog->findChild<QComboBox *>(QStringLiteral("filter-add-kind"));kinds->setCurrentIndex(kinds->findData(QStringLiteral("usm")));dialog->findChild<QPushButton *>(QStringLiteral("filter-add"))->click();auto *preset=dialog->findChild<QComboBox *>(QStringLiteral("filter-preset"));preset->setCurrentIndex(preset->findData(QStringLiteral("soft")));QCOMPARE(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-radius"))->value(),.8);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("filter-strength"))->setValue(73);dialog->findChild<QLineEdit *>(QStringLiteral("filter-preset-name"))->setText(QStringLiteral("Saved sharpening"));dialog->findChild<QPushButton *>(QStringLiteral("filter-preset-save"))->click();dialog->findChild<QPushButton *>(QStringLiteral("filter-reset"))->click();QCOMPARE(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-radius"))->value(),1.);preset->setCurrentIndex(preset->findData(QStringLiteral("user:Saved sharpening")));QCOMPARE(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-radius"))->value(),.8);QCOMPARE(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("filter-strength"))->value(),73.);dialog->findChild<QPushButton *>(QStringLiteral("filter-up"))->click();QCOMPARE(document->snapshot().layers[0].properties.value(QStringLiteral("filters")).toArray()[0].toObject().value(QStringLiteral("kind")).toString(),QStringLiteral("usm"));dialog->findChild<QPushButton *>(QStringLiteral("filter-down"))->click();auto *enabled=dialog->findChild<QCheckBox *>(QStringLiteral("filter-enabled"));enabled->setChecked(false);enabled->setChecked(true);QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("previewPending").toBool(),10000);QVERIFY(dialog->findChild<QPushButton *>(QStringLiteral("filter-apply"))->isEnabled());dialog->findChild<QPushButton *>(QStringLiteral("filter-apply"))->click();committed=dialog->result()==QDialog::Accepted;if(committed)close.dismiss();});window.findChild<QAction *>(QStringLiteral("filter:gaussian"))->trigger();QVERIFY(committed);QTRY_COMPARE_WITH_TIMEOUT(window.canvas()->scheduler->pending(),0,10000);QVERIFY(document->dirty());const auto applied=ProjectStore::metadata(document->snapshot());QCOMPARE(document->snapshot().layers[0].properties.value(QStringLiteral("filters")).toArray().size(),2);QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);QCOMPARE(document->snapshot().layers[0].pixels.pixelHash(),hash);QVERIFY(document->undo());QVERIFY(!document->dirty());QVERIFY(!document->canUndo());QCOMPARE(ProjectStore::metadata(document->snapshot()),original);QVERIFY(document->redo());QCOMPARE(ProjectStore::metadata(document->snapshot()),applied);const auto saved=directory.filePath(QStringLiteral("filtered.ccompx"));ProjectStore::save(saved,document->snapshot());const auto reopened=ProjectStore::load(saved,std::make_shared<PagePool>());QCOMPARE(ProjectStore::metadata(reopened),applied);QCOMPARE(reopened.layers[0].pixels.pixelHash(),hash);const auto frame=render(reopened,QRect(127,113,480,318),1,false);QCOMPARE(frame,render(document->snapshot(),QRect(127,113,480,318),1,false));
        {EditorTestWindow fresh(nullptr,directory.filePath(QStringLiteral("profile")));fresh.show();fresh.openPath(saved);QTRY_COMPARE(fresh.canvas()->document()->snapshot().layers[0].properties.value(QStringLiteral("filters")).toArray().size(),2);bool persisted=false;QTimer::singleShot(0,&fresh,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);const auto close=qScopeGuard([dialog]{dialog->reject();});auto *preset=dialog->findChild<QComboBox *>(QStringLiteral("filter-preset"));QVERIFY(preset->findData(QStringLiteral("user:Saved sharpening"))>=0);QCOMPARE(dialog->findChild<QComboBox *>(QStringLiteral("filter-zoom"))->currentData().toString(),QStringLiteral("100"));QCOMPARE(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("filter-strength"))->value(),73.);persisted=true;});fresh.findChild<QAction *>(QStringLiteral("filterStack"))->trigger();QVERIFY(persisted);QTRY_COMPARE_WITH_TIMEOUT(fresh.canvas()->scheduler->pending(),0,10000);QVERIFY(!fresh.canvas()->document()->dirty());}
    }
    void filterStackRejectsForeignTransactionsOwnerDestructionAndLockedParent(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({520,530},pool);snapshot.layers[0].pixels.setPixel(10,10,Qt::red);Document document(snapshot);const auto identity=document.snapshot().layers[0].pixels.contentIdentity();Scheduler scheduler(nullptr,1);QSemaphore entered,release;const auto blocker=scheduler.submit(QStringLiteral("block"),QStringLiteral("hold"),512LL*1024*1024,[&](const auto &)->QVariant{entered.release();release.acquire();return true;},{});QVERIFY(entered.tryAcquire(1,10000));auto unblock=qScopeGuard([&]{release.release();scheduler.cancel(blocker);});QWidget parent;
        QTimer::singleShot(0,&parent,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);QVERIFY(dialog->property("previewPending").toBool());document.cancel();document.begin(QStringLiteral("foreign"));document.preview([](Snapshot &state){state.layers[0].properties[QStringLiteral("name")]=QStringLiteral("Foreign transaction");});dialog->accept();});editFilters(&parent,document,QStringLiteral("gaussian"),[]{},{},nullptr,&scheduler);QVERIFY(document.inTransaction());QCOMPARE(document.snapshot().layers[0].properties.value(QStringLiteral("name")).toString(),QStringLiteral("Foreign transaction"));document.cancel();QVERIFY(!document.dirty());
        auto *owner=new QWidget;QPointer<QWidget> guard=owner;QTimer::singleShot(0,owner,[&]{delete owner;});editFilters(owner,document,QStringLiteral("gaussian"),[]{},{},nullptr,&scheduler);QVERIFY(!guard);QVERIFY(!document.inTransaction());QVERIFY(!document.dirty());QCOMPARE(document.snapshot().layers[0].pixels.contentIdentity(),identity);release.release();unblock.dismiss();QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,10000);QCOMPARE(scheduler.reserved(),qint64(0));
        auto locked=snapshot;Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Locked group")),{},{}};group.properties[QStringLiteral("locked")]=true;locked.layers[0].properties[QStringLiteral("parentId")]=group.id();locked.layers.push_back(group);Document blocked(locked);QVERIFY_THROWS_EXCEPTION(std::runtime_error,editFilters(&parent,blocked,QStringLiteral("gaussian"),[]{}));QVERIFY(!blocked.inTransaction());
    }
    void filterDialogPreviewCancelAndCommit() {
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({32,32},pool);snapshot.layers[0].pixels.setPixel(10,10,Qt::red);Document document(snapshot);QWidget parent;bool previewed=false;
        QTimer::singleShot(0,[&]{auto *dialog=dynamic_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto *radius=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-radius"));QVERIFY(radius);radius->setValue(7.3);previewed=document.inTransaction()&&document.snapshot().layers[0].properties.value(QStringLiteral("filters")).toArray().size()==1;dialog->reject();});
        editFilters(&parent,document,QStringLiteral("gaussian"),[]{});QVERIFY(previewed);QVERIFY(!document.dirty());QVERIFY(!document.canUndo());QVERIFY(!document.snapshot().layers[0].properties.contains(QStringLiteral("filters")));
        QTimer::singleShot(0,[&]{auto *dialog=dynamic_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto *radius=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-radius"));QVERIFY(radius);radius->setValue(3.2);QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("previewPending").toBool(),10000);QVERIFY(dialog->findChild<QPushButton *>(QStringLiteral("filter-apply"))->isEnabled());dialog->accept();});
        editFilters(&parent,document,QStringLiteral("gaussian"),[]{});QVERIFY(document.dirty());QCOMPARE(document.snapshot().layers[0].properties.value(QStringLiteral("filters")).toArray()[0].toObject().value(QStringLiteral("values")).toObject().value(QStringLiteral("radius")).toDouble(),3.2);QVERIFY(document.undo());QVERIFY(!document.dirty());
    }
    void editableAdjustmentControlsPersistAndReopen_data(){
        QTest::addColumn<QString>("kind");for(const auto &kind:QStringList{QStringLiteral("photo"),QStringLiteral("gradientMap"),QStringLiteral("selective"),QStringLiteral("curves")})QTest::newRow(kind.toUtf8())<<kind;
    }
    void editableAdjustmentControlsPersistAndReopen(){
        QFETCH(QString,kind);QTemporaryDir profile,files;EditorTestWindow window(nullptr,profile.path());window.show();auto snapshot=blankDocument({64,48},std::make_shared<PagePool>());QImage source(snapshot.size(),QImage::Format_RGBA8888);for(int y=0;y<48;++y)for(int x=0;x<64;++x)source.setPixelColor(x,y,QColor((x*7+y)%256,(x+y*11)%256,(x*17+y*3)%256));snapshot.layers[0].pixels=TiledImage::fromImage(source,std::make_shared<PagePool>());window.addDocument(snapshot,false);auto document=window.canvas()->document();const auto before=render(snapshot,QRect({},snapshot.size()));bool seen=false;QJsonObject values;
        QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto dismiss=qScopeGuard([dialog]{dialog->reject();});if(kind==QStringLiteral("photo")||kind==QStringLiteral("gradientMap")){
            auto *color=dialog->findChild<QPushButton *>(QStringLiteral("parameter-color"));QVERIFY(color);const auto initial=color->text();QTimer::singleShot(0,dialog,[&]{auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(picker);picker->setCurrentColor(QColor(QStringLiteral("#ff0000")));picker->reject();});color->click();QCOMPARE(color->text(),initial);QTimer::singleShot(0,dialog,[&]{auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(picker);picker->setCurrentColor(QColor(QStringLiteral("#124ab9")));picker->accept();});color->click();QCOMPARE(color->text(),QStringLiteral("#124ab9"));if(kind==QStringLiteral("gradientMap")){auto *end=dialog->findChild<QPushButton *>(QStringLiteral("parameter-color2"));QVERIFY(end);QTimer::singleShot(0,dialog,[&]{auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(picker);picker->setCurrentColor(QColor(QStringLiteral("#e0ac17")));picker->accept();});end->click();}else dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-density"))->setValue(63);
        }else if(kind==QStringLiteral("selective")){auto *range=dialog->findChild<QComboBox *>(QStringLiteral("parameter-range"));QVERIFY(range);QCOMPARE(range->count(),4);range->setCurrentIndex(range->findData(QStringLiteral("blacks")));dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-cyan"))->setValue(32);
        }else{QVERIFY(!dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-amount")));auto *editor=dialog->findChild<QWidget *>(QStringLiteral("curves-editor"));auto *channel=dialog->findChild<QComboBox *>(QStringLiteral("parameter-channel"));QVERIFY(editor&&channel);channel->setCurrentIndex(channel->findData(QStringLiteral("green")));QTest::mouseClick(editor,Qt::LeftButton,Qt::NoModifier,{editor->width()/2,editor->height()/4});}
        values=document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("values")).toObject();const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);QVERIFY(dialog->grab().save(evidence+QStringLiteral("/adjustment-")+kind+QStringLiteral(".png")));}dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();seen=true;dismiss.dismiss();});window.findChild<QAction *>(QStringLiteral("adjustment:")+kind)->trigger();QVERIFY(seen);QVERIFY(document->dirty());const auto id=document->snapshot().activeId();if(kind==QStringLiteral("curves")){QCOMPARE(values.value(QStringLiteral("points")).toObject().value(QStringLiteral("rgb")).toArray(),QJsonArray({QJsonArray{0,0},QJsonArray{255,255}}));QVERIFY(values.value(QStringLiteral("points")).toObject().value(QStringLiteral("green")).toArray().size()>=3);}const auto after=render(document->snapshot(),QRect({},snapshot.size()));QVERIFY(after!=before);QVERIFY(document->undo());QVERIFY(!document->dirty());QVERIFY(!document->canUndo());QVERIFY(document->redo());const auto path=files.filePath(QStringLiteral("editable.ccompx"));ProjectStore::save(path,document->snapshot());auto reopened=ProjectStore::load(path,std::make_shared<PagePool>());QCOMPARE(render(reopened,QRect({},reopened.size())),after);window.addDocument(reopened,false,path);document=window.canvas()->document();window.refresh();auto *edit=propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("edit-adjustment"));QVERIFY(edit);const auto metadata=ProjectStore::metadata(document->snapshot());bool reopenedSeen=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto dismiss=qScopeGuard([dialog]{dialog->reject();});QCOMPARE(document->snapshot().activeId(),id);QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("values")).toObject(),values);if(kind==QStringLiteral("selective"))dialog->findChild<QComboBox *>(QStringLiteral("parameter-range"))->setCurrentIndex(0);else if(kind==QStringLiteral("curves")){auto *editor=dialog->findChild<QWidget *>(QStringLiteral("curves-editor"));QTest::mouseClick(editor,Qt::LeftButton,Qt::NoModifier,{editor->width()/3,editor->height()/4});}else{auto *button=dialog->findChild<QPushButton *>(QStringLiteral("parameter-color"));QTimer::singleShot(0,dialog,[&]{auto *picker=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(picker);picker->setCurrentColor(Qt::red);picker->accept();});button->click();}dialog->reject();reopenedSeen=true;dismiss.dismiss();});edit->click();QVERIFY(reopenedSeen);QCOMPARE(ProjectStore::metadata(document->snapshot()),metadata);QCOMPARE(render(document->snapshot(),QRect({},snapshot.size())),after);QVERIFY(!document->dirty());QVERIFY(!document->canUndo());QVERIFY(!document->inTransaction());
    }
    void reopenedAdjustmentCommitAndDialogOwnership(){
        auto snapshot=blankDocument({32,24},std::make_shared<PagePool>());snapshot.layers[0].pixels.setPixel(4,4,QColor(QStringLiteral("#123456")));Layer adjustment{baseLayer(QStringLiteral("adjustment"),QStringLiteral("Brightness")),{},{}};adjustment.properties[QStringLiteral("adjustment")]=QJsonObject{{QStringLiteral("kind"),QStringLiteral("brightness")},{QStringLiteral("values"),QJsonObject{{QStringLiteral("brightness"),21},{QStringLiteral("contrast"),0}}}};const auto id=adjustment.id();snapshot.layers.push_back(adjustment);snapshot.properties[QStringLiteral("activeId")]=id;EditorTestWindow window;window.show();window.addDocument(snapshot,false);const auto document=window.canvas()->document();const auto before=ProjectStore::metadata(snapshot);QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto *field=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-brightness"));QVERIFY(field);QCOMPARE(field->value(),21.);field->setValue(33);QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("values")).toObject().value(QStringLiteral("brightness")).toDouble(),33.);dialog->accept();});auto *button=propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("edit-adjustment"));QVERIFY(button);button->click();QVERIFY(document->dirty());QTemporaryDir files;const auto path=files.filePath(QStringLiteral("re-edited.ccompx"));ProjectStore::save(path,document->snapshot());QCOMPARE(ProjectStore::metadata(ProjectStore::load(path,std::make_shared<PagePool>())),ProjectStore::metadata(document->snapshot()));QVERIFY(document->undo());QVERIFY(!document->dirty());QVERIFY(!document->canUndo());QCOMPARE(ProjectStore::metadata(document->snapshot()),before);document->edit(QStringLiteral("Lock adjustment"),[&](Snapshot &state){state.find(id)->properties[QStringLiteral("locked")]=true;});window.refresh();QVERIFY(!propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("edit-adjustment"))->isEnabled());QVERIFY(document->undo());window.refresh();QVERIFY(propertiesInspector(window)->widget()->findChild<QPushButton *>(QStringLiteral("edit-adjustment"))->isEnabled());
        auto *owner=new QWidget;QPointer<QWidget> guard=owner;QTimer::singleShot(0,owner,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-brightness"))->setValue(47);delete owner;});QVERIFY(!editParameterLayer(owner,document,document->snapshot(),[]{}));QVERIFY(!guard);QVERIFY(!document->inTransaction());QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QWidget parent;QTimer::singleShot(0,&parent,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);document->cancel();document->begin(QStringLiteral("foreign"));document->preview([](Snapshot &state){state.layers[0].properties[QStringLiteral("name")]=QStringLiteral("Foreign transaction");});dialog->reject();});QVERIFY_THROWS_EXCEPTION(std::runtime_error,editParameterLayer(&parent,document,document->snapshot(),[]{}));QVERIFY(document->inTransaction());QCOMPARE(document->snapshot().layers[0].properties.value(QStringLiteral("name")).toString(),QStringLiteral("Foreign transaction"));document->cancel();QCOMPARE(ProjectStore::metadata(document->snapshot()),before);QVERIFY(!document->dirty());
    }
    void lookupLutControlRejectsBadCubeAndPersistsValidCube(){
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);QTemporaryDir directory;const auto bad=directory.filePath(QStringLiteral("bad.cube")),valid=directory.filePath(QStringLiteral("inversion.cube"));{QFile file(bad);QVERIFY(file.open(QIODevice::WriteOnly));file.write("LUT_3D_SIZE 2\n0 0 0\n");}{QFile file(valid);QVERIFY(file.open(QIODevice::WriteOnly));QByteArray bytes("TITLE \"Inversion\"\nLUT_3D_SIZE 2\n");for(int b=0;b<2;++b)for(int g=0;g<2;++g)for(int r=0;r<2;++r)bytes+=QByteArray::number(1-r)+' '+QByteArray::number(1-g)+' '+QByteArray::number(1-b)+'\n';file.write(bytes);}EditorTestWindow window;window.show();auto snapshot=blankDocument({32,24},std::make_shared<PagePool>());snapshot.layers[0].pixels.setPixel(4,4,QColor(QStringLiteral("#123456")));window.addDocument(snapshot,false);const auto document=window.canvas()->document();QJsonObject lut;bool seen=false;QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto dismiss=qScopeGuard([dialog]{dialog->reject();});auto *button=dialog->findChild<QPushButton *>(QStringLiteral("parameter-lut"));QVERIFY(button);for(const auto &path:{bad,valid}){QTimer::singleShot(0,dialog,[&,path]{auto *picker=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());QVERIFY(picker);picker->selectFile(path);QMetaObject::invokeMethod(picker,"accept",Qt::QueuedConnection);});button->click();auto *error=dialog->findChild<QLabel *>(QStringLiteral("parameter-lut-error"));QVERIFY(error);const auto values=document->snapshot().find(document->snapshot().activeId())->properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("values")).toObject();if(path==bad){QVERIFY(!error->text().isEmpty());QVERIFY(!values.contains(QStringLiteral("lut")));}else{QVERIFY(error->text().isEmpty());lut=values.value(QStringLiteral("lut")).toObject();QCOMPARE(lut.value(QStringLiteral("name")).toString(),QStringLiteral("Inversion"));QCOMPARE(lut.value(QStringLiteral("data")).toArray().size(),24);}}dialog->accept();seen=true;dismiss.dismiss();});window.findChild<QAction *>(QStringLiteral("adjustment:lookup"))->trigger();QVERIFY(seen);const auto id=document->snapshot().activeId(),path=directory.filePath(QStringLiteral("cube.ccompx"));ProjectStore::save(path,document->snapshot());const auto reopened=ProjectStore::load(path,std::make_shared<PagePool>());QCOMPARE(reopened.find(id)->properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("values")).toObject().value(QStringLiteral("lut")).toObject(),lut);QCOMPARE(render(reopened,QRect({},reopened.size())),render(document->snapshot(),QRect({},snapshot.size())));QVERIFY(document->undo());QVERIFY(!document->dirty());QVERIFY(!document->canUndo());
    }
    void expensiveAppearancePreviewsWaitForManagedBudget_data(){
        QTest::addColumn<QString>("kind");QTest::addColumn<bool>("managed");for(const auto &kind:QStringList{QStringLiteral("filter"),QStringLiteral("adjustment"),QStringLiteral("feather"),QStringLiteral("disabled-filter"),QStringLiteral("hidden-filter"),QStringLiteral("hidden-parent")})QTest::newRow(kind.toUtf8())<<kind<<(kind==QStringLiteral("filter")||kind==QStringLiteral("adjustment")||kind==QStringLiteral("feather"));
    }
    void expensiveAppearancePreviewsWaitForManagedBudget(){
        QFETCH(QString,kind);QFETCH(bool,managed);auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({600,400},pool);auto &layer=snapshot.layers[0];QImage pixels(180,140,QImage::Format_RGBA8888);for(int y=0;y<140;++y)for(int x=0;x<180;++x)pixels.setPixelColor(x,y,QColor((x*7+y)%256,(x+y*13)%256,(x*11+y*3)%256,64+(x+y)%4*63));layer.pixels=TiledImage::fromImage(pixels,pool);layer.properties[QStringLiteral("x")]=210;layer.properties[QStringLiteral("y")]=130;const auto sourceId=layer.id(),sourceHash=QString::fromLatin1(layer.pixels.pixelHash().toHex());if(kind.contains(QStringLiteral("filter"))||kind==QStringLiteral("hidden-parent"))layer.properties[QStringLiteral("filters")]=QJsonArray{QJsonObject{{QStringLiteral("id"),QStringLiteral("gaussian")},{QStringLiteral("kind"),QStringLiteral("gaussian")},{QStringLiteral("enabled"),kind!=QStringLiteral("disabled-filter")},{QStringLiteral("strength"),1},{QStringLiteral("values"),QJsonObject{{QStringLiteral("radius"),2.5}}}}};if(kind==QStringLiteral("hidden-filter"))layer.properties[QStringLiteral("visible")]=false;if(kind==QStringLiteral("hidden-parent")){Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Hidden parent")),{},{}};group.properties[QStringLiteral("visible")]=false;group.properties[QStringLiteral("collapsed")]=false;layer.properties[QStringLiteral("parentId")]=group.id();snapshot.layers.push_back(group);}if(kind==QStringLiteral("adjustment")){Layer adjustment{baseLayer(QStringLiteral("adjustment"),QStringLiteral("Brightness")),{},{}};adjustment.properties[QStringLiteral("adjustment")]=QJsonObject{{QStringLiteral("kind"),QStringLiteral("threshold")},{QStringLiteral("values"),QJsonObject{{QStringLiteral("level"),128}}}};snapshot.layers.push_back(adjustment);}if(kind==QStringLiteral("feather")){QImage mask(180,140,QImage::Format_RGBA8888);mask.fill(Qt::white);{QPainter painter(&mask);painter.fillRect(30,20,100,90,Qt::black);}layer.mask=TiledImage::fromImage(mask,pool);layer.properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),210},{QStringLiteral("y"),130},{QStringLiteral("scale"),1},{QStringLiteral("rotation"),0},{QStringLiteral("enabled"),true},{QStringLiteral("linked"),true},{QStringLiteral("density"),.8},{QStringLiteral("feather"),7},{QStringLiteral("defaultColor"),255}};}validateMetadata(ProjectStore::metadata(snapshot));const auto expected=render(snapshot,QRect({},snapshot.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);auto document=std::make_shared<Document>(snapshot);Scheduler scheduler(nullptr,1);QSemaphore entered,release;const auto blocker=scheduler.submit(QStringLiteral("block"),QStringLiteral("block"),512LL*1024*1024,[&](const auto &)->QVariant{entered.release();release.acquire();return true;},[](const auto &){});QVERIFY(entered.tryAcquire(1,10000));auto unblock=qScopeGuard([&]{release.release();scheduler.cancel(blocker);});CanvasView view(document);view.scheduler=&scheduler;view.resize(512,384);view.show();view.actualSize();view.refreshPreview();view.repaint();QApplication::processEvents();QImage actual;QString initialError;try{actual=view.contentPreview(QRect({},snapshot.size()));}catch(const std::exception &error){initialError=QString::fromUtf8(error.what());}if(managed){QCOMPARE(initialError,QStringLiteral("Image preview is being updated"));QVERIFY(actual.isNull());QCOMPARE(scheduler.pending(),2);}else{QVERIFY(initialError.isEmpty());QVERIFY(!actual.isNull());QCOMPARE(scheduler.pending(),1);}release.release();unblock.dismiss();const auto available=[&]{try{actual=view.contentPreview(QRect({},snapshot.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);return true;}catch(const std::exception &){return false;}};QTRY_VERIFY_WITH_TIMEOUT(available(),10000);QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,10000);QCOMPARE(actual.size(),expected.size());int alpha=0,color=0;for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width();++x){const auto a=actual.pixel(x,y),b=expected.pixel(x,y);alpha=std::max(alpha,std::abs(qAlpha(a)-qAlpha(b)));color=std::max({color,std::abs(qRed(a)-qRed(b)),std::abs(qGreen(a)-qGreen(b)),std::abs(qBlue(a)-qBlue(b))});}QVERIFY2(alpha<=1,qPrintable(QString::number(alpha)));QVERIFY2(color<=2,qPrintable(QString::number(color)));QImage reduced;const auto reducedReady=[&]{try{reduced=view.contentPreview(QRect({},snapshot.size()),.5).convertToFormat(QImage::Format_ARGB32_Premultiplied);return true;}catch(const std::exception &){return false;}};QTRY_VERIFY_WITH_TIMEOUT(reducedReady(),10000);const auto reducedReference=render(snapshot,QRect({},snapshot.size()),.5).convertToFormat(QImage::Format_ARGB32_Premultiplied);QCOMPARE(reduced,reducedReference);QCOMPARE(QString::fromLatin1(document->snapshot().find(sourceId)->pixels.pixelHash().toHex()),sourceHash);QVERIFY(!document->dirty());QVERIFY(!document->canUndo());QCOMPARE(scheduler.reserved(),qint64(0));
    }
    void effectsViewportCachePreservesOriginsPixelsAndCancelledPreviews(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({1920,1080},pool);snapshot.layers.clear();Layer background{baseLayer(QStringLiteral("fill"),QStringLiteral("Gradient background")),{},{}};background.properties[QStringLiteral("width")]=1920;background.properties[QStringLiteral("height")]=1080;background.properties[QStringLiteral("fill")]=QJsonObject{{QStringLiteral("kind"),QStringLiteral("gradient")},{QStringLiteral("color"),QStringLiteral("#123456")},{QStringLiteral("color2"),QStringLiteral("#ddeeff")},{QStringLiteral("angle"),37},{QStringLiteral("scale"),100},{QStringLiteral("pattern"),QStringLiteral("checker")},{QStringLiteral("alpha"),.7}};snapshot.layers.push_back(background);Layer target{baseLayer(QStringLiteral("raster"),QStringLiteral("Effect")),TiledImage(128,96,pool),{}};QImage pixels(128,96,QImage::Format_RGBA8888);for(int y=0;y<96;++y)for(int x=0;x<128;++x)pixels.setPixelColor(x,y,QColor((x*13+y)%256,(x+y*7)%256,(x*3+y*11)%256,(x+y)%3?255:64));target.pixels=TiledImage::fromImage(pixels,pool);target.properties[QStringLiteral("x")]=896;target.properties[QStringLiteral("y")]=492;target.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("dropShadow"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("color"),QStringLiteral("#113355")},{QStringLiteral("opacity"),.7},{QStringLiteral("size"),6},{QStringLiteral("distance"),7},{QStringLiteral("angle"),35}}},{QStringLiteral("gradientOverlay"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("opacity"),.25},{QStringLiteral("color"),QStringLiteral("#662244")},{QStringLiteral("color2"),QStringLiteral("#eeaa11")},{QStringLiteral("angle"),17}}}};const auto id=target.id();const auto sourceHash=target.pixels.pixelHash();snapshot.layers.push_back(target);snapshot.properties[QStringLiteral("activeId")]=id;validateMetadata(ProjectStore::metadata(snapshot));const auto expected=render(snapshot,QRect({},snapshot.size()));auto document=std::make_shared<Document>(snapshot);Scheduler scheduler(nullptr,1);CanvasView view(document);view.scheduler=&scheduler;view.resize(800,600);view.show();view.actualSize();const QPoint center(view.width()/2,view.height()/2);const auto delta=(view.documentPoint(center)-QPointF(960,540))*view.zoom();QTest::mousePress(&view,Qt::MiddleButton,Qt::NoModifier,center);QTest::mouseMove(&view,center+delta.toPoint());QTest::mouseRelease(&view,Qt::MiddleButton,Qt::NoModifier,center+delta.toPoint());QTRY_VERIFY_WITH_TIMEOUT(view.effectsReady(),10000);QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,10000);document->begin(QStringLiteral("Invalidate the initial camera preview"));document->preview([&](Snapshot &state){state.find(id)->properties[QStringLiteral("opacity")]=.9;});document->cancel();view.refreshPreview();QTRY_VERIFY_WITH_TIMEOUT(view.effectsReady(),10000);QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,10000);// Explicit region previews have their own job and are independent of the camera cache.
        const auto check=[&](QRect rectangle,double scale){QImage actual;const auto available=[&]{try{actual=view.contentPreview(rectangle,scale);return true;}catch(const std::exception &){return false;}};QTRY_VERIFY_WITH_TIMEOUT(available(),10000);Snapshot baseline;baseline.properties=snapshot.properties;baseline.properties[QStringLiteral("colorMode")]=QStringLiteral("RGB");baseline.layers={Layer{baseLayer(QStringLiteral("raster"),QStringLiteral("Full independent composition")),TiledImage::fromImage(expected,pool),{}}};const auto reference=render(baseline,rectangle,scale,false).convertToFormat(QImage::Format_ARGB32_Premultiplied);actual=actual.convertToFormat(QImage::Format_ARGB32_Premultiplied);QCOMPARE(actual.size(),reference.size());int alpha=0,color=0;for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width();++x){const auto a=actual.pixel(x,y),b=reference.pixel(x,y);alpha=std::max(alpha,std::abs(qAlpha(a)-qAlpha(b)));color=std::max({color,std::abs(qRed(a)-qRed(b)),std::abs(qGreen(a)-qGreen(b)),std::abs(qBlue(a)-qBlue(b))});}QVERIFY2(alpha<=1,qPrintable(QString::number(alpha)));QVERIFY2(color<=2,qPrintable(QString::number(color)));};check(QRect(840,440,230,190),1);check(QRect(650,340,500,360),.5);check(QRect(8,9,40,42),1);QTRY_VERIFY(view.effectsReady());QTRY_COMPARE(scheduler.pending(),0);
        QSemaphore entered,release;const auto blocker=scheduler.submit(QStringLiteral("block"),QStringLiteral("block"),512LL*1024*1024,[&](const auto &)->QVariant{entered.release();release.acquire();return true;},[](const auto &){});QVERIFY(entered.tryAcquire(1,10000));auto unblock=qScopeGuard([&]{release.release();scheduler.cancel(blocker);});document->begin(QStringLiteral("Style previews"));for(int distance:{17,23}){document->preview([&](Snapshot &state){auto styles=state.find(id)->properties.value(QStringLiteral("styles")).toObject();auto shadow=styles.value(QStringLiteral("dropShadow")).toObject();shadow[QStringLiteral("distance")]=distance;styles[QStringLiteral("dropShadow")]=shadow;state.find(id)->properties[QStringLiteral("styles")]=styles;});QVERIFY_THROWS_EXCEPTION(std::runtime_error,view.contentPreview(QRect(840,440,230,190)));}document->cancel();view.update();release.release();unblock.dismiss();QTRY_VERIFY_WITH_TIMEOUT(view.effectsReady(),10000);QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,10000);check(QRect(840,440,230,190),1);QVERIFY(!document->dirty());QVERIFY(!document->canUndo());QVERIFY(!document->inTransaction());QCOMPARE(document->snapshot().find(id)->pixels.pixelHash(),sourceHash);QCOMPARE(scheduler.reserved(),qint64(0));
    }
    void adjustmentLayerDialogCancelAndCommit() {
        EditorTestWindow window;window.show();window.addDocument(blankDocument({32,32},std::make_shared<PagePool>()),false);const auto document=window.canvas()->document();
        QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->reject();});window.findChild<QAction *>(QStringLiteral("adjustment:brightness"))->trigger();QCOMPARE(document->snapshot().layers.size(),size_t(1));QVERIFY(!document->dirty());
        QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto *value=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-brightness"));QVERIFY(value);value->setValue(21);dialog->accept();});window.findChild<QAction *>(QStringLiteral("adjustment:brightness"))->trigger();QCOMPARE(document->snapshot().layers.size(),size_t(2));QCOMPARE(document->snapshot().layers.back().properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("values")).toObject().value(QStringLiteral("brightness")).toInt(),21);QVERIFY(document->undo());QVERIFY(!document->dirty());
    }
    void rasterAdjustmentManagedSelectionCommitCancelAndSave(){
        EditorTestWindow window;window.show();auto source=blankDocument({1050,730},std::make_shared<PagePool>());QImage image(source.size(),QImage::Format_RGBA8888);for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)image.setPixelColor(x,y,QColor((x*13+y)%256,(x+y*17)%256,(x*7+y*3)%256,(x+y)%3?255:128));source.layers[0].pixels=TiledImage::fromImage(image,std::make_shared<PagePool>());window.addDocument(source,false);auto *view=window.canvas();const auto document=view->document();const auto identity=source.layers[0].pixels.contentIdentity(),hash=source.layers[0].pixels.pixelHash();const QRect selected(487,493,78,64);view->selection=Selection(selected);
        bool applied=false;QTimer poll;poll.setInterval(10);int phase=0;connect(&poll,&QTimer::timeout,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog)return;if(!phase){auto *field=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-brightness"));QVERIFY(field);field->setValue(21);QVERIFY(dialog->property("previewPending").toBool());QVERIFY(!dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled());phase=1;return;}if(dialog->property("previewPending").toBool())return;poll.stop();auto dismiss=qScopeGuard([dialog]{dialog->reject();});QVERIFY(document->inTransaction());const auto adjusted=document->snapshot().layers[0].pixels.region(QRect({},source.size()));int changed=0;for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){if(selected.contains(x,y))changed+=adjusted.pixelColor(x,y)!=image.pixelColor(x,y);else QCOMPARE(adjusted.pixelColor(x,y),image.pixelColor(x,y));}QVERIFY(changed>0);dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();applied=true;dismiss.dismiss();});poll.start();window.findChild<QAction *>(QStringLiteral("adjust:brightness"))->trigger();QVERIFY(applied);QTRY_COMPARE_WITH_TIMEOUT(view->scheduler->pending(),0,10000);QVERIFY(document->dirty());const auto edited=document->snapshot().layers[0].pixels.pixelHash();QVERIFY(document->undo());QVERIFY(!document->dirty());QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);QVERIFY(!document->canUndo());QVERIFY(document->redo());QCOMPARE(document->snapshot().layers[0].pixels.pixelHash(),edited);QTemporaryDir output;const auto path=output.filePath(QStringLiteral("selected-adjustment.ccompx"));ProjectStore::save(path,document->snapshot());QCOMPARE(ProjectStore::load(path,std::make_shared<PagePool>()).layers[0].pixels.pixelHash(),edited);QVERIFY(document->undo());
        QTimer::singleShot(0,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);auto *field=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-brightness"));QVERIFY(field);field->setValue(17);field->setValue(37);QVERIFY(dialog->property("previewPending").toBool());dialog->reject();});window.findChild<QAction *>(QStringLiteral("adjust:brightness"))->trigger();QTRY_COMPARE_WITH_TIMEOUT(view->scheduler->pending(),0,10000);QCOMPARE(document->snapshot().layers[0].pixels.pixelHash(),hash);QVERIFY(!document->dirty());QVERIFY(!document->inTransaction());QCOMPARE(view->scheduler->reserved(),qint64(0));
    }
    void rasterAdjustmentRejectsStaleTransactionAndDestroyedOwner(){
        Scheduler scheduler(nullptr,1);const auto definition=QJsonDocument::fromJson(CompositorParameterSchema).object().value(QStringLiteral("adjustments")).toObject().value(QStringLiteral("brightness")).toObject();auto document=std::make_shared<Document>(blankDocument({520,530},std::make_shared<PagePool>()));const auto identity=document->snapshot().layers[0].pixels.contentIdentity();QWidget parent;QSemaphore entered,release;const auto blocker=scheduler.submit(QStringLiteral("block"),QStringLiteral("block"),512LL*1024*1024,[&](const auto &)->QVariant{entered.release();release.acquire();return true;},[](const auto &){});QVERIFY(entered.tryAcquire(1,10000));auto unblock=qScopeGuard([&]{release.release();scheduler.cancel(blocker);});
        QTimer::singleShot(0,&parent,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-brightness"))->setValue(33);document->cancel();document->begin(QStringLiteral("foreign"));document->preview([](Snapshot &snapshot){snapshot.layers[0].properties[QStringLiteral("name")]=QStringLiteral("Foreign transaction");});dialog->accept();});QVERIFY(!editRasterAdjustment(&parent,document,{},scheduler,QStringLiteral("brightness"),definition,[]{}));QVERIFY(document->inTransaction());QCOMPARE(document->snapshot().layers[0].properties.value(QStringLiteral("name")).toString(),QStringLiteral("Foreign transaction"));document->cancel();QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);
        auto *owner=new QWidget;QPointer<QWidget> guard=owner;QTimer::singleShot(0,owner,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-brightness"))->setValue(45);delete owner;});QVERIFY(!editRasterAdjustment(owner,document,{},scheduler,QStringLiteral("brightness"),definition,[]{}));QVERIFY(!guard);QVERIFY(!document->inTransaction());QVERIFY(!document->dirty());release.release();unblock.dismiss();QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,10000);QCOMPARE(scheduler.reserved(),qint64(0));QCOMPARE(document->snapshot().layers[0].pixels.contentIdentity(),identity);
    }
    void closedDocumentBlocksLateAsyncAndDeformationReentry(){
        // 1. Closing a document while an async job is queued blocks late completion from mutating it.
        QTemporaryDir profile,files;MainWindow window(nullptr,profile.path());window.show();
        auto snapshot=blankDocument({128,96},std::make_shared<PagePool>());snapshot.layers[0].pixels.setPixel(4,4,Qt::red);
        window.addDocument(snapshot,false);auto *view=window.canvas();auto doc=view->document();auto scheduler=view->scheduler;QVERIFY(scheduler);
        QImage imported(32,32,QImage::Format_RGBA8888);imported.fill(Qt::green);const auto pngPath=files.filePath(QStringLiteral("late.png"));QVERIFY(imported.save(pngPath,"PNG"));
        QSemaphore entered,release;const auto blocker=scheduler->submit(QStringLiteral("block"),QStringLiteral("block"),512LL*1024*1024,[&](const auto &)->QVariant{entered.release();release.acquire();return true;},[](const auto &){});
        QVERIFY(entered.tryAcquire(1,10000));auto unblock=qScopeGuard([&]{release.release();scheduler->cancel(blocker);});
        window.importImagePaths({pngPath});QVERIFY(scheduler->pending()>=2);
        auto *closeAction=window.findChild<QAction *>(QStringLiteral("close"));QVERIFY(closeAction);closeAction->trigger();QCOMPARE(window.canvas(),nullptr);
        release.release();unblock.dismiss();QTRY_COMPARE_WITH_TIMEOUT(scheduler->pending(),0,10000);QCOMPARE(scheduler->reserved(),qint64(0));
        QCOMPARE(doc->snapshot().layers.size(),size_t(1));QVERIFY(!doc->dirty());QCOMPARE(window.canvas(),nullptr);
        // 2. Deformation commit reentrancy and cancel safety.
        auto deformPool=std::make_shared<PagePool>();auto deformSnapshot=blankDocument({720,480},deformPool);
        QImage hiRes(720,480,QImage::Format_RGBA8888);hiRes.fill(QColor(30,90,180,255));deformSnapshot.layers[0].pixels=TiledImage::fromImage(hiRes,deformPool);
        auto deformDoc=std::make_shared<Document>(deformSnapshot);
        const auto beforeHash=deformDoc->snapshot().layers[0].pixels.pixelHash();
        CanvasView deformView(deformDoc);deformView.resize(640,480);deformView.show();
        deformView.setTransformMode(QStringLiteral("distort"));QVERIFY(deformDoc->inTransaction());
        deformView.applyTransformValues(10,5,100,100,0);
        deformView.cancelGesture();QVERIFY(!deformDoc->inTransaction());QVERIFY(!deformDoc->dirty());QCOMPARE(deformDoc->snapshot().layers[0].pixels.pixelHash(),beforeHash);
        deformView.setTransformMode(QStringLiteral("distort"));deformView.applyTransformValues(12,8,100,100,0);
        deformView.finishTransformSession();QVERIFY(!deformDoc->inTransaction());QVERIFY(deformDoc->dirty());
        const auto committedSize=deformDoc->snapshot().layers[0].pixels.size();
        QVERIFY2(committedSize.width()>640,qPrintable(QStringLiteral("Deformation committed preview size %1x%2 instead of full resolution").arg(committedSize.width()).arg(committedSize.height())));
        const auto committedHash=deformDoc->snapshot().layers[0].pixels.pixelHash();
        deformView.finishTransformSession();deformView.cancelGesture();
        QCOMPARE(deformDoc->snapshot().layers[0].pixels.pixelHash(),committedHash);QVERIFY(deformDoc->undo());QCOMPARE(deformDoc->snapshot().layers[0].pixels.pixelHash(),beforeHash);
    }
    void moveToolbarAlignAndDistributeEnablement(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1280,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({400,300},pool);
        auto addLayer=[&](const QString &name,QRect r){
            Layer l{baseLayer(QStringLiteral("raster"),name),TiledImage(r.width(),r.height(),pool),{}};
            QImage img(r.size(),QImage::Format_RGBA8888);img.fill(Qt::blue);l.pixels=TiledImage::fromImage(img,pool);
            l.properties[QStringLiteral("x")]=double(r.x());l.properties[QStringLiteral("y")]=double(r.y());
            scene.layers.push_back(l);return l.id();
        };
        const auto a=addLayer(QStringLiteral("L1"),{10,20,20,20});
        const auto b=addLayer(QStringLiteral("L2"),{150,20,80,20});
        const auto c=addLayer(QStringLiteral("L3"),{290,20,20,20});
        scene.properties[QStringLiteral("activeId")]=a;scene.selectedLayers={a};
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        view->changeTool(QStringLiteral("move"));window.refresh();
        auto *alignLeft=window.findChild<QAction *>(QStringLiteral("align-0"));
        auto *alignCenter=window.findChild<QAction *>(QStringLiteral("align-1"));
        auto *distH=window.findChild<QAction *>(QStringLiteral("align-6"));
        QVERIFY(alignLeft&&alignCenter&&distH);
        // 1 unlocked layer: align enabled, distribute disabled.
        QVERIFY(alignLeft->isEnabled());QVERIFY(!distH->isEnabled());
        // Single layer aligns to active selection bounds.
        view->setSelection(Selection(100,50,100,100));window.refresh();
        alignCenter->trigger();
        QCOMPARE(doc->snapshot().find(a)->properties.value(QStringLiteral("x")).toDouble(),140.);
        QVERIFY(doc->undo());QCOMPARE(doc->snapshot().find(a)->properties.value(QStringLiteral("x")).toDouble(),10.);
        view->setSelection({});
        // 2 unlocked layers: align enabled, distribute disabled.
        doc->selectLayers({a,b},a);window.refresh();
        QVERIFY(alignLeft->isEnabled());QVERIFY(!distH->isEnabled());
        // 3 unlocked layers: distribute enabled -> equal spacing gap = (310 - 10 - 120) / 2 = 90 => b.x = 30+90 = 120.
        doc->selectLayers({a,b,c},a);window.refresh();
        QVERIFY(distH->isEnabled());
        distH->trigger();
        QCOMPARE(doc->snapshot().find(b)->properties.value(QStringLiteral("x")).toDouble(),120.);
        QVERIFY(doc->undo());QCOMPARE(doc->snapshot().find(b)->properties.value(QStringLiteral("x")).toDouble(),150.);
        // Locking one selected layer disables all alignment & distribution buttons.
        doc->edit(QStringLiteral("Lock"),[&](Snapshot &st){st.find(b)->properties[QStringLiteral("locked")]=true;});window.refresh();
        QVERIFY(!alignLeft->isEnabled());QVERIFY(!distH->isEnabled());
    }
    void psdExportIssuesDialogLocatesLayer(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({128,96},pool);
        const auto baseId=scene.layers.front().id();
        Layer filtered{baseLayer(QStringLiteral("raster"),QStringLiteral("待调整模糊层")),TiledImage(48,48,pool),{}};
        filtered.properties[QStringLiteral("filters")]=QJsonArray{QJsonObject{{QStringLiteral("id"),QStringLiteral("f1")},{QStringLiteral("kind"),QStringLiteral("gaussian")},{QStringLiteral("enabled"),true},{QStringLiteral("strength"),1.},{QStringLiteral("values"),QJsonObject{{QStringLiteral("radius"),2.5}}}}};
        const auto filteredId=filtered.id();scene.layers.push_back(filtered);
        scene.properties[QStringLiteral("activeId")]=baseId;scene.selectedLayers={baseId};
        window.addDocument(scene,false);auto doc=window.canvas()->document();
        QCOMPARE(doc->snapshot().activeId(),baseId);
        bool inspected=false;
        QTimer::singleShot(0,&window,[&]{
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog&&dialog->objectName()==QStringLiteral("psd-export-issues-dialog"));
            auto *table=dialog->findChild<QTableWidget *>(QStringLiteral("psd-export-issues-table"));
            auto *locate=dialog->findChild<QPushButton *>(QStringLiteral("psd-export-locate-layer"));
            QVERIFY(table&&locate);
            QCOMPARE(table->rowCount(),1);
            QCOMPARE(table->item(0,0)->text(),QStringLiteral("待调整模糊层"));
            QCOMPARE(table->item(0,1)->text(),QStringLiteral("滤镜栈"));
            QVERIFY(locate->isEnabled());
            inspected=true;
            locate->click();
        });
        window.findChild<QAction *>(QStringLiteral("exportPsd"))->trigger();
        QVERIFY(inspected);
        QCOMPARE(doc->snapshot().activeId(),filteredId);
    }
    void ctrlClickLayerThumbnailLoadsSelectionWithoutChangingActiveLayer(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({160,120},pool);
        QImage imgA(40,40,QImage::Format_RGBA8888);imgA.fill(QColor(220,40,40,255));
        Layer layerA{baseLayer(QStringLiteral("raster"),QStringLiteral("LayerA")),TiledImage::fromImage(imgA,pool),{}};
        layerA.properties[QStringLiteral("x")]=10;layerA.properties[QStringLiteral("y")]=10;
        const auto idA=layerA.id();scene.layers.push_back(std::move(layerA));
        QImage imgB(30,30,QImage::Format_RGBA8888);imgB.fill(QColor(40,120,220,255));
        Layer layerB{baseLayer(QStringLiteral("raster"),QStringLiteral("LayerB")),TiledImage::fromImage(imgB,pool),{}};
        layerB.properties[QStringLiteral("x")]=80;layerB.properties[QStringLiteral("y")]=20;
        QImage maskB(160,120,QImage::Format_RGBA8888);maskB.fill(Qt::black);
        for(int y=20;y<50;++y)for(int x=80;x<95;++x)maskB.setPixelColor(x,y,Qt::white);
        layerB.mask=TiledImage::fromImage(maskB,pool);
        layerB.properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),0},{QStringLiteral("y"),0},{QStringLiteral("scale"),1},{QStringLiteral("scaleY"),1},{QStringLiteral("rotation"),0},{QStringLiteral("skew"),0},{QStringLiteral("flipX"),false},{QStringLiteral("flipY"),false},{QStringLiteral("defaultColor"),0},{QStringLiteral("density"),1},{QStringLiteral("feather"),0},{QStringLiteral("enabled"),true},{QStringLiteral("linked"),true}};
        const auto idB=layerB.id();scene.layers.push_back(std::move(layerB));
        scene.properties[QStringLiteral("activeId")]=idA;scene.selectedLayers={idA};
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        auto *tree=window.findChild<QTreeWidget *>(QStringLiteral("layer-tree"));QVERIFY(tree);
        QTRY_VERIFY_WITH_TIMEOUT(view->property("firstFrameVisual").isValid(),10000);
        window.refresh();QTest::qWait(80);
        QTreeWidgetItem *itemA=nullptr,*itemB=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it){
            const auto id=(*it)->data(0,Qt::UserRole).toString();
            if(id==idA)itemA=*it;else if(id==idB)itemB=*it;
        }
        QVERIFY(itemA&&itemB);
        QTRY_VERIFY_WITH_TIMEOUT(!itemA->icon(0).isNull()&&!itemB->icon(0).isNull(),10000);
        auto clickThumb=[&](QTreeWidgetItem *item,int offsetX,Qt::KeyboardModifiers mods){
            const auto idx=tree->indexFromItem(item);
            QStyleOptionViewItem opt;opt.initFrom(tree);opt.rect=tree->visualRect(idx);opt.decorationSize=tree->iconSize();opt.features=QStyleOptionViewItem::HasCheckIndicator|QStyleOptionViewItem::HasDecoration|QStyleOptionViewItem::HasDisplay;opt.checkState=item->checkState(0);opt.icon=item->icon(0);opt.text=item->text(0);
            const auto deco=tree->style()->subElementRect(QStyle::SE_ItemViewItemDecoration,&opt,tree);
            QVERIFY(!deco.isEmpty());
            const QPoint pt(deco.x()+offsetX,deco.center().y());
            QTest::mouseClick(tree->viewport(),Qt::LeftButton,mods,pt);
        };
        // Ctrl+Click LayerB thumbnail -> loads LayerB bounds without changing active layer A.
        clickThumb(itemB,16,Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(view->selection.bounds(),QRect(80,20,30,30),10000);
        QCOMPARE(doc->snapshot().activeId(),idA);
        // Ctrl+Shift+Click LayerA thumbnail -> adds LayerA to selection.
        clickThumb(itemA,16,Qt::ControlModifier|Qt::ShiftModifier);
        QTRY_COMPARE_WITH_TIMEOUT(view->selection.bounds(),QRect(10,10,100,40),10000);
        // Ctrl+Click LayerB mask thumbnail (offsetX=52) -> replaces selection with LayerB's mask.
        clickThumb(itemB,52,Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(view->selection.bounds(),QRect(80,20,15,30),10000);
        QCOMPARE(doc->snapshot().activeId(),idA);
        // Select Invert shortcut action (Ctrl+Shift+I).
        auto *invertAction=window.findChild<QAction *>(QStringLiteral("selectInvert"));QVERIFY(invertAction);
        QCOMPARE(invertAction->shortcut(),QKeySequence(QStringLiteral("Ctrl+Shift+I")));
        invertAction->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(view->selection.bounds(),QRect(0,0,160,120),10000);
        QCOMPARE(view->selection.region(QRect(85,30,1,1)).pixelColor(0,0).alpha(),0);
    }
    void exportDialogSupportsScalingWebpAndSelectedLayerSlice(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({160,120},pool);
        QImage bg(160,120,QImage::Format_RGBA8888);bg.fill(QColor(10,20,30,255));scene.layers[0].pixels=TiledImage::fromImage(bg,pool);
        QImage fgImg(40,30,QImage::Format_RGBA8888);fgImg.fill(QColor(230,120,30,255));
        Layer fg{baseLayer(QStringLiteral("raster"),QStringLiteral("切图图标")),TiledImage::fromImage(fgImg,pool),{}};
        fg.properties[QStringLiteral("x")]=50;fg.properties[QStringLiteral("y")]=40;
        const auto fgId=fg.id();scene.layers.push_back(std::move(fg));
        scene.properties[QStringLiteral("activeId")]=fgId;scene.selectedLayers={fgId};
        window.addDocument(scene,false);
        const bool webp=supportsWebpExport();
        const QString outPath=profile.filePath(webp?QStringLiteral("slice.webp"):QStringLiteral("slice.png"));
        QString estimateText;
        QTimer::singleShot(0,&window,[&]{
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog&&dialog->objectName()==QStringLiteral("export-dialog"));
            auto *scope=dialog->findChild<QComboBox *>(QStringLiteral("export-scope"));
            auto *format=dialog->findChild<QComboBox *>(QStringLiteral("export-format"));
            auto *scale=dialog->findChild<QComboBox *>(QStringLiteral("export-scale"));
            auto *estimate=dialog->findChild<QLabel *>(QStringLiteral("export-estimate"));
            QVERIFY(scope&&format&&scale&&estimate);
            scope->setCurrentIndex(scope->findData(QStringLiteral("selected")));
            format->setCurrentIndex(format->findData(webp?QStringLiteral("webp"):QStringLiteral("png")));
            scale->setCurrentIndex(scale->findData(0.5));
            estimateText=estimate->text();
            QTimer::singleShot(0,&window,[outPath]{
                auto *picker=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
                QVERIFY(picker);
                picker->setOption(QFileDialog::DontConfirmOverwrite,true);
                picker->selectFile(outPath);
                static_cast<QDialog *>(picker)->accept();
            });
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("export"))->trigger();
        QVERIFY(estimateText.contains(QStringLiteral("20 × 15 px")));
        QVERIFY(estimateText.contains(QStringLiteral("预估体积")));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(outPath),15000);
        const QImage exported(outPath);
        QVERIFY(!exported.isNull());
        QCOMPARE(exported.size(),QSize(20,15));
        const QColor c=exported.pixelColor(10,7);
        QVERIFY(std::abs(c.red()-230)<=8&&std::abs(c.green()-120)<=8&&std::abs(c.blue()-30)<=8);
    }
    void layerManagementStampStyleFilterAndColorTag(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1280,820);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({120,90},pool);
        QImage fgImg(40,30,QImage::Format_RGBA8888);fgImg.fill(QColor(210,70,50,255));
        Layer styledLayer{baseLayer(QStringLiteral("raster"),QStringLiteral("StyledHero")),TiledImage::fromImage(fgImg,pool),{}};
        styledLayer.properties[QStringLiteral("stylesEnabled")]=true;
        styledLayer.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("colorOverlay"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("color"),QStringLiteral("#33aa66")},{QStringLiteral("opacity"),0.8}}}};
        const auto styledId=styledLayer.id();scene.layers.push_back(std::move(styledLayer));
        Layer plainLayer{baseLayer(QStringLiteral("raster"),QStringLiteral("PlainTarget")),TiledImage::fromImage(fgImg,pool),{}};
        const auto plainId=plainLayer.id();scene.layers.push_back(std::move(plainLayer));
        scene.properties[QStringLiteral("activeId")]=styledId;scene.selectedLayers={styledId};
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        // 1. Copy & Paste Layer Style via actions.
        auto *copyStyle=window.findChild<QAction *>(QStringLiteral("copyLayerStyle"));
        auto *pasteStyle=window.findChild<QAction *>(QStringLiteral("pasteLayerStyle"));
        QVERIFY(copyStyle&&pasteStyle&&copyStyle->isEnabled()&&!pasteStyle->isEnabled());
        copyStyle->trigger();
        QVERIFY(pasteStyle->isEnabled());
        doc->selectLayer(plainId);window.refresh();
        pasteStyle->trigger();
        QVERIFY(doc->snapshot().find(plainId)->properties.value(QStringLiteral("styles")).toObject().contains(QStringLiteral("colorOverlay")));
        QVERIFY(doc->undo());
        QVERIFY(!doc->snapshot().find(plainId)->properties.contains(QStringLiteral("styles")));
        // 2. Stamp Visible (Ctrl+Alt+Shift+E) preserves original 3 layers and adds stamped layer on top.
        auto *stamp=window.findChild<QAction *>(QStringLiteral("stampVisible"));
        QVERIFY(stamp);QCOMPARE(stamp->shortcut(),QKeySequence(QStringLiteral("Ctrl+Alt+Shift+E")));
        stamp->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(doc->snapshot().layers.size(),size_t(4),10000);
        QCOMPARE(doc->snapshot().layers.back().properties.value(QStringLiteral("name")).toString(),QStringLiteral("盖印可见图层"));
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().layers.size(),size_t(3));
        // 3. Color tag + search by color tag + styled filter button.
        QVERIFY(setLayerLabelColor(*doc,{plainId},QStringLiteral("red")));
        window.refresh();
        auto *tree=window.findChild<QTreeWidget *>(QStringLiteral("layer-tree"));
        auto *search=window.findChild<QLineEdit *>(QStringLiteral("layer-search"));
        auto *styledFilter=window.findChild<QToolButton *>(QStringLiteral("layer-filter-styled"));
        QVERIFY(tree&&search&&styledFilter);
        auto visibleIds=[&]{QSet<QString> ids;for(QTreeWidgetItemIterator it(tree);*it;++it)if(!(*it)->isHidden())ids.insert((*it)->data(0,Qt::UserRole).toString());return ids;};
        search->setText(QStringLiteral("红色"));
        QCOMPARE(visibleIds(),QSet<QString>{plainId});
        search->clear();
        styledFilter->click();
        QCOMPARE(visibleIds(),QSet<QString>{styledId});
        styledFilter->click();
        QCOMPARE(visibleIds().size(),3);
    }
    void histogramPanelComputesStatsAndClipWarnings(){
        // 1. Pure computeHistogram exact math (ignoring transparent pixels).
        QImage testImg(10,10,QImage::Format_RGBA8888);testImg.fill(Qt::transparent);
        for(int y=0;y<5;++y)for(int x=0;x<10;++x)testImg.setPixelColor(x,y,QColor(0,0,0,255)); // 50 black
        for(int y=5;y<8;++y)for(int x=0;x<10;++x)testImg.setPixelColor(x,y,QColor(255,255,255,255)); // 30 white
        for(int y=8;y<10;++y)for(int x=0;x<10;++x)testImg.setPixelColor(x,y,QColor(128,128,128,0)); // 20 transparent (ignored)
        const auto hist=computeHistogram(testImg);
        QCOMPARE(hist.sampledPixels,quint64(80));
        QCOMPARE(hist.lum[0],quint32(50));QCOMPARE(hist.lum[255],quint32(30));
        QVERIFY(std::abs(hist.shadowClipPercent(QStringLiteral("lum"))-62.5)<0.01);
        QVERIFY(std::abs(hist.highlightClipPercent(QStringLiteral("lum"))-37.5)<0.01);
        QCOMPARE(hist.median(QStringLiteral("lum")),0);
        // 2. Live panel updates asynchronously in PanelWorkspace and flags clipping.
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1280,820);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({80,60},pool);
        QImage mid(80,60,QImage::Format_RGBA8888);mid.fill(QColor(120,130,140,255));
        scene.layers[0].pixels=TiledImage::fromImage(mid,pool);
        window.addDocument(scene,false);auto doc=window.canvas()->document();
        auto *workspace=window.findChild<PanelWorkspace *>();QVERIFY(workspace);
        workspace->showPanel(QStringLiteral("histogram-dock"));
        auto *panel=window.findChild<HistogramPanel *>(QStringLiteral("histogram-panel"));
        auto *clip=window.findChild<QLabel *>(QStringLiteral("histogram-clip-warning"));
        auto *stats=window.findChild<QLabel *>(QStringLiteral("histogram-stats"));
        auto *channel=window.findChild<QComboBox *>(QStringLiteral("histogram-channel"));
        QVERIFY(panel&&clip&&stats&&channel);
        QTRY_VERIFY_WITH_TIMEOUT(panel->data().sampledPixels>0,10000);
        QVERIFY(clip->text().contains(QStringLiteral("曝光正常")));
        QVERIFY(stats->text().contains(QStringLiteral("均值")));
        // Switch to red channel and verify stats reflect red (120).
        channel->setCurrentIndex(channel->findData(QStringLiteral("red")));
        QVERIFY(stats->text().contains(QStringLiteral("120.0")));
        // Paint pure white over half the canvas -> triggers highlight clip warning.
        doc->edit(QStringLiteral("Blowout"),[&](Snapshot &st){
            QImage blown(80,60,QImage::Format_RGBA8888);blown.fill(QColor(120,130,140,255));
            for(int y=0;y<30;++y)for(int x=0;x<80;++x)blown.setPixelColor(x,y,QColor(255,255,255,255));
            st.layers[0].pixels=TiledImage::fromImage(blown,pool);
        });
        window.refresh();
        QTRY_VERIFY_WITH_TIMEOUT(clip->text().contains(QStringLiteral("高光溢出")),10000);
        QVERIFY(panel->property("histogramHighlightClip").toDouble()>45.);
    }
    void nonDestructiveViewFlipAndRotation(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({160,120},pool);
        QImage img(160,120,QImage::Format_RGBA8888);img.fill(QColor(30,40,50,255));
        // Red block on the LEFT side (x=10..50), blue block on the RIGHT side (x=110..150).
        for(int y=20;y<100;++y){
            for(int x=10;x<50;++x)img.setPixelColor(x,y,QColor(230,40,40,255));
            for(int x=110;x<150;++x)img.setPixelColor(x,y,QColor(40,80,230,255));
        }
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        QTRY_VERIFY_WITH_TIMEOUT(view->property("firstFrameVisual").isValid(),10000);
        const auto origHash=doc->snapshot().layers[0].pixels.pixelHash();
        const auto origRev=doc->revision();
        const QPointF center(view->width()/2.,view->height()/2.);
        const QPointF docCenterBefore=view->documentPoint(center);
        // 1. Horizontal flip mirrors display pixels and documentPoint() without modifying the document.
        auto *flipAct=window.findChild<QAction *>(QStringLiteral("flipViewHorizontal"));
        auto *cwAct=window.findChild<QAction *>(QStringLiteral("rotateViewCW"));
        auto *resetAct=window.findChild<QAction *>(QStringLiteral("resetViewOrientation"));
        QVERIFY(flipAct&&cwAct&&resetAct&&!resetAct->isEnabled());
        flipAct->trigger();
        QVERIFY(view->viewFlipped()&&flipAct->isChecked()&&resetAct->isEnabled());
        QCOMPARE(doc->revision(),origRev);QVERIFY(!doc->dirty());
        QCOMPARE(doc->snapshot().layers[0].pixels.pixelHash(),origHash);
        // Center stays fixed; symmetric left/right screen points swap document X.
        const QPointF pLeft=view->documentPoint(center-QPointF(40,0));
        const QPointF pRight=view->documentPoint(center+QPointF(40,0));
        QVERIFY(pLeft.x()>docCenterBefore.x()&&pRight.x()<docCenterBefore.x());
        // Verify rendered display actually shows blue on the left and red on the right!
        const QImage flippedFrame=view->grab().toImage();
        const double dpr=view->devicePixelRatioF();
        const QPoint probeLeft(qRound((center.x()-50*view->zoom())*dpr),qRound(center.y()*dpr));
        const QPoint probeRight(qRound((center.x()+50*view->zoom())*dpr),qRound(center.y()*dpr));
        QVERIFY(flippedFrame.pixelColor(probeLeft).blue()>180 && flippedFrame.pixelColor(probeLeft).red()<100);
        QVERIFY(flippedFrame.pixelColor(probeRight).red()>180 && flippedFrame.pixelColor(probeRight).blue()<100);
        // 2. Rotate view +15 deg via action, then interactive R + Shift drag, then Esc reset.
        cwAct->trigger();
        QVERIFY(std::abs(view->viewRotation()-15.)<1e-4);
        QCOMPARE(doc->revision(),origRev);QVERIFY(!doc->dirty());
        // Zoom stays anchored under pointer even while rotated + flipped.
        const QPointF anchor(center.x()+35,center.y()-20);
        const QPointF beforeZoomDoc=view->documentPoint(anchor);
        view->setZoom(view->zoom()*1.5,anchor);
        const QPointF afterZoomDoc=view->documentPoint(anchor);
        QVERIFY(QLineF(beforeZoomDoc,afterZoomDoc).length()<0.01);
        // Interactive R-key + Shift drag snaps to 15° steps.
        QTest::keyPress(view,Qt::Key_R);
        const QPoint dragStart(qRound(center.x()+80),qRound(center.y()));
        const QPoint dragEnd(qRound(center.x()),qRound(center.y()+80)); // +90 deg clockwise
        QMouseEvent press(QEvent::MouseButtonPress,dragStart,view->mapToGlobal(dragStart),Qt::LeftButton,Qt::LeftButton,Qt::ShiftModifier);
        QMouseEvent move(QEvent::MouseMove,dragEnd,view->mapToGlobal(dragEnd),Qt::NoButton,Qt::LeftButton,Qt::ShiftModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,dragEnd,view->mapToGlobal(dragEnd),Qt::LeftButton,Qt::NoButton,Qt::ShiftModifier);
        QApplication::sendEvent(view,&press);QApplication::sendEvent(view,&move);QApplication::sendEvent(view,&release);
        QTest::keyRelease(view,Qt::Key_R);
        QVERIFY(std::abs(view->viewRotation()-105.)<1e-4);
        // Esc resets both rotation and flip cleanly without altering document state.
        QTest::keyClick(view,Qt::Key_Escape);
        QVERIFY(!view->viewTransformed()&&!flipAct->isChecked()&&!resetAct->isEnabled());
        QCOMPARE(doc->revision(),origRev);QVERIFY(!doc->dirty());
        QCOMPARE(doc->snapshot().layers[0].pixels.pixelHash(),origHash);
    }
    void dodgeBurnSpongeStrokeUndoAndShortcuts(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({120,100},pool);
        QImage img(120,100,QImage::Format_RGBA8888);img.fill(QColor(140,100,90,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        view->actualSize();view->diameter=30;view->hardness=1.;view->toneExposure=1.;
        const auto origHash=doc->snapshot().layers[0].pixels.pixelHash();
        // K activates dodge; Shift+K cycles to burn -> sponge.
        QTest::keyClick(view,Qt::Key_K);QCOMPARE(view->tool,QStringLiteral("dodge"));
        QTest::keyClick(view,Qt::Key_K,Qt::ShiftModifier);QCOMPARE(view->tool,QStringLiteral("burn"));
        QTest::keyClick(view,Qt::Key_K,Qt::ShiftModifier);QCOMPARE(view->tool,QStringLiteral("sponge"));
        view->changeTool(QStringLiteral("dodge"));window.refresh();
        const auto toScreen=[&](QPointF d){return ((d-view->documentPoint({}))*view->zoom()).toPoint();};
        const QPoint p1=toScreen({40,50}),p2=toScreen({70,50});
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,p1);
        QMouseEvent move(QEvent::MouseMove,p2,view->mapToGlobal(p2),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(view,&move);
        QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,p2);
        QVERIFY(doc->snapshot().layers[0].pixels.pixel(55,50).red()>150);
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().layers[0].pixels.pixelHash(),origHash);
    }
    void smudgeToolStrokeUndoAndModeSwitch(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({120,100},pool);
        QImage img(120,100,QImage::Format_RGBA8888);
        for(int y=0;y<100;++y)for(int x=0;x<120;++x)img.setPixelColor(x,y,x<60?QColor(220,40,40,255):QColor(40,60,220,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        view->actualSize();view->diameter=28;view->hardness=0.8;view->smudgeStrength=0.85;
        const auto origHash=doc->snapshot().layers[0].pixels.pixelHash();
        // N activates smudge; options bar shows smudge-mode & smudge-strength.
        QTest::keyClick(view,Qt::Key_N);QCOMPARE(view->tool,QStringLiteral("smudge"));
        window.refresh();
        auto *modeBox=window.findChild<QComboBox *>(QStringLiteral("smudge-mode"));
        QVERIFY(modeBox);
        const auto toScreen=[&](QPointF d){return ((d-view->documentPoint({}))*view->zoom()).toPoint();};
        const QPoint p1=toScreen({48,50}),p2=toScreen({72,50});
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,p1);
        QMouseEvent move(QEvent::MouseMove,p2,view->mapToGlobal(p2),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(view,&move);
        QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,p2);
        QVERIFY(doc->snapshot().layers[0].pixels.pixel(64,50).red()>100);
        // Single undo restores exact original pixels.
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().layers[0].pixels.pixelHash(),origHash);
        // Switch mode to local blur via combo and verify seam softens with single undo.
        modeBox->setCurrentIndex(modeBox->findData(QStringLiteral("blur")));
        QMetaObject::invokeMethod(modeBox,"activated",Qt::DirectConnection,Q_ARG(int,modeBox->currentIndex()));
        QCOMPARE(view->smudgeMode,QStringLiteral("blur"));
        const QPoint seam=toScreen({60,50});
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,seam);
        QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,seam);
        QVERIFY(doc->snapshot().layers[0].pixels.pixel(60,50).red()>70);
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().layers[0].pixels.pixelHash(),origHash);
    }
    void colorRangeDialogGeneratesSelection(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({80,60},pool);
        QImage img(80,60,QImage::Format_RGBA8888);
        for(int y=0;y<60;++y)for(int x=0;x<80;++x)img.setPixelColor(x,y,x<40?QColor(220,30,30,255):QColor(30,70,235,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();
        auto *act=window.findChild<QAction *>(QStringLiteral("selectColorRange"));
        QVERIFY(act);
        bool ran=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("color-range-dialog"));
            QVERIFY(dialog);
            auto *preset=dialog->findChild<QComboBox *>(QStringLiteral("color-range-preset"));
            auto *fuzz=dialog->findChild<QSpinBox *>(QStringLiteral("color-range-fuzziness"));
            QVERIFY(preset&&fuzz);
            preset->setCurrentIndex(preset->findData(QStringLiteral("blues")));
            fuzz->setValue(60);
            ran=true;
            dialog->accept();
        });
        act->trigger();
        QVERIFY(ran);
        QTRY_VERIFY_WITH_TIMEOUT(!view->selection.isEmpty(),5000);
        const QImage sel=view->selection.region(QRect(0,0,80,60));
        QVERIFY(sel.pixelColor(60,30).alpha()>220);
        QCOMPARE(sel.pixelColor(20,30).alpha(),0);
    }
    void batchExportDialogExportsMultiScaleLayers(){
        QTemporaryDir profile,outDir;
        MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({64,64},pool);
        scene.layers[0].properties[QStringLiteral("name")]=QStringLiteral("Badge");
        QImage img(64,64,QImage::Format_RGBA8888);img.fill(Qt::transparent);
        for(int y=16;y<48;++y)for(int x=16;x<48;++x)img.setPixelColor(x,y,QColor(30,190,110,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);
        auto *act=window.findChild<QAction *>(QStringLiteral("batchExport"));
        QVERIFY(act);
        bool ran=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("batch-export-dialog"));
            QVERIFY(dialog);
            auto *s2=dialog->findChild<QCheckBox *>(QStringLiteral("batch-export-scale-2"));
            auto *prefix=dialog->findChild<QLineEdit *>(QStringLiteral("batch-export-prefix"));
            auto *dirEdit=dialog->findChild<QLineEdit *>(QStringLiteral("batch-export-dir"));
            QVERIFY(s2&&prefix&&dirEdit);
            s2->setChecked(true);
            prefix->setText(QStringLiteral("ui_"));
            dirEdit->setText(outDir.path());
            ran=true;
            dialog->accept();
        });
        act->trigger();
        QVERIFY(ran);
        const QString f1=outDir.filePath(QStringLiteral("ui_Badge@1x.png"));
        const QString f2=outDir.filePath(QStringLiteral("ui_Badge@2x.png"));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(f1)&&QFileInfo::exists(f2),10000);
        QCOMPARE(QImage(f1).size(),QSize(32,32));
        QCOMPARE(QImage(f2).size(),QSize(64,64));
    }
    void liquifyDialogWarpsAndSupportsSingleUndo(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({100,100},pool);
        QImage img(100,100,QImage::Format_RGBA8888);
        for(int y=0;y<100;++y)for(int x=0;x<100;++x)img.setPixelColor(x,y,x<50?QColor(220,35,35,255):QColor(35,60,220,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        const auto origHash=doc->snapshot().layers[0].pixels.pixelHash();
        auto *act=window.findChild<QAction *>(QStringLiteral("filterLiquify"));
        QVERIFY(act);
        view->selection=Selection(QRect(20,20,65,65));
        bool dragged=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("liquify-dialog"));
            QVERIFY(dialog);
            auto *canvas=dialog->findChild<QWidget *>(QStringLiteral("liquify-canvas"));
            auto *radius=dialog->findChild<QSpinBox *>(QStringLiteral("liquify-radius"));
            auto *pressure=dialog->findChild<QSpinBox *>(QStringLiteral("liquify-pressure"));
            QVERIFY(canvas&&radius&&pressure);
            radius->setValue(40);pressure->setValue(95);
            const QPoint c=canvas->rect().center();
            const QPoint p1(c.x()-40,c.y()),p2(c.x()+70,c.y());
            QTest::mousePress(canvas,Qt::LeftButton,Qt::NoModifier,p1);
            QMouseEvent move(QEvent::MouseMove,p2,canvas->mapToGlobal(p2),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(canvas,&move);
            QTest::mouseRelease(canvas,Qt::LeftButton,Qt::NoModifier,p2);
            dragged=true;
            dialog->accept();
        });
        act->trigger();
        QVERIFY(dragged);
        QTRY_VERIFY_WITH_TIMEOUT(doc->snapshot().layers[0].pixels.pixelHash()!=origHash,5000);
        QVERIFY(doc->snapshot().layers[0].pixels.pixel(54,50).red()>120);
        auto path=profile.filePath(QStringLiteral("liquify.ccompx"));
        ProjectStore::save(path,doc->snapshot());
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().layers[0].pixels.pixelHash(),origHash);
        auto restored=ProjectStore::load(path,pool);
        QVERIFY(restored.layers[0].properties.contains(QStringLiteral("liveLiquify")));
        QVERIFY(restored.layers[0].attachments.contains(QStringLiteral("liquifySelection")));
        window.addDocument(restored,false);doc=window.canvas()->document();
        bool reset=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("liquify-dialog"));
            if(!dialog){if(auto *unexpected=qobject_cast<QDialog*>(QApplication::activeModalWidget()))unexpected->reject();QFAIL("Liquify did not reopen");}
            auto *button=dialog->findChild<QPushButton*>(QStringLiteral("liquify-reset"));
            QVERIFY(button);button->click();reset=true;dialog->accept();
        });
        act->trigger();QVERIFY(reset);
        QTRY_COMPARE_WITH_TIMEOUT(doc->snapshot().layers[0].pixels.pixelHash(),origHash,5000);
        QVERIFY(!doc->snapshot().layers[0].properties.contains(QStringLiteral("liveLiquify")));
    }
    void symmetryBrushDrawsMirroredStrokeWithSingleUndo(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({100,100},pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        view->actualSize();view->changeTool(QStringLiteral("brush"));
        view->color=QColor(220,40,40);view->diameter=14;view->hardness=1.;view->opacity=1.;
        window.refresh();
        const auto origHash=doc->snapshot().layers[0].pixels.pixelHash();
        auto *symCombo=window.findChild<QComboBox *>(QStringLiteral("brush-symmetry-mode"));
        QVERIFY(symCombo);
        symCombo->setCurrentIndex(symCombo->findData(QStringLiteral("dual")));
        QMetaObject::invokeMethod(symCombo,"activated",Qt::DirectConnection,Q_ARG(int,symCombo->currentIndex()));
        QCOMPARE(view->symmetryMode,QStringLiteral("dual"));
        const auto toScreen=[&](QPointF d){return ((d-view->documentPoint({}))*view->zoom()).toPoint();};
        const QPoint p1=toScreen({20,25}),p2=toScreen({28,25});
        QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,p1);
        QMouseEvent move(QEvent::MouseMove,p2,view->mapToGlobal(p2),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(view,&move);
        QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,p2);
        const auto &px=doc->snapshot().layers[0].pixels;
        QVERIFY(px.pixel(24,25).red()>180&&px.pixel(76,25).red()>180&&px.pixel(24,75).red()>180&&px.pixel(76,75).red()>180);
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().layers[0].pixels.pixelHash(),origHash);
    }
    void noiseVignetteFiltersAndGradientMapPresets(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({80,80},pool);
        QImage img(80,80,QImage::Format_RGBA8888);img.fill(QColor(128,128,128,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        // 1. Open filter:vignette via action, verify preview ready & commit.
        auto *vigAct=window.findChild<QAction *>(QStringLiteral("filter:vignette"));
        auto *noiseAct=window.findChild<QAction *>(QStringLiteral("filter:noise"));
        QVERIFY(vigAct&&noiseAct);
        bool committed=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto close=qScopeGuard([dialog]{dialog->reject();});
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("previewPending").toBool(),10000);
            dialog->findChild<QPushButton *>(QStringLiteral("filter-apply"))->click();
            committed=dialog->result()==QDialog::Accepted;
            if(committed)close.dismiss();
        });
        vigAct->trigger();
        QVERIFY(committed);
        QCOMPARE(doc->snapshot().layers[0].properties.value(QStringLiteral("filters")).toArray().size(),1);
        QCOMPARE(doc->snapshot().layers[0].properties.value(QStringLiteral("filters")).toArray()[0].toObject().value(QStringLiteral("kind")).toString(),QStringLiteral("vignette"));
        // 2. Create gradientMap adjustment layer via preset combo and verify midColor persists.
        bool presetApplied=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto *preset=dialog->findChild<QComboBox *>(QStringLiteral("parameter-gradientMap-preset"));
            QVERIFY(preset&&preset->count()>=5);
            preset->setCurrentIndex(1);
            QMetaObject::invokeMethod(preset,"activated",Qt::DirectConnection,Q_ARG(int,1));
            presetApplied=true;
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("adjustment:gradientMap"))->trigger();
        QVERIFY(presetApplied);
        const auto adj=doc->snapshot().layers.back().properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("values")).toObject();
        QCOMPARE(adj.value(QStringLiteral("midColor")).toString(),QStringLiteral("#c67b35"));
    }
    void navigatorPanelGuideLayoutAndGridToggle(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({800,600},pool);
        QImage img(800,600,QImage::Format_RGBA8888);img.fill(QColor(50,120,200,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        auto *ws=window.findChild<PanelWorkspace *>();QVERIFY(ws);
        ws->showPanel(QStringLiteral("navigator-dock"));
        auto *nav=window.findChild<NavigatorPanel *>(QStringLiteral("navigator-panel"));
        auto *slider=window.findChild<QSlider *>(QStringLiteral("navigator-zoom-slider"));
        QVERIFY(nav&&slider);
        QTRY_VERIFY_WITH_TIMEOUT(!nav->thumbnail().isNull(),10000);
        // Zoom slider updates canvas zoom; centerDocumentPoint pans cleanly.
        slider->setValue(750);
        QVERIFY(view->zoom()>1.5);
        view->centerDocumentPoint({100,100});
        const QPointF visCenter=view->visibleDocumentRectF().center();
        QVERIFY(QLineF(visCenter,QPointF(100,100)).length()<2.0);
        // Guide layout dialog generates guides in a single undo step.
        bool ranLayout=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("guide-layout-dialog"));
            QVERIFY(dialog);
            dialog->findChild<QSpinBox *>(QStringLiteral("guide-layout-cols"))->setValue(2);
            dialog->findChild<QSpinBox *>(QStringLiteral("guide-layout-rows"))->setValue(2);
            ranLayout=true;
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("guideLayout"))->trigger();
        QVERIFY(ranLayout);
        QVERIFY(doc->snapshot().properties.value(QStringLiteral("guides")).toArray().size()>=4);
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().properties.value(QStringLiteral("guides")).toArray().size(),0);
        // Grid toggle turns gridVisible on and off cleanly.
        auto *gridAct=window.findChild<QAction *>(QStringLiteral("toggleGrid"));
        QVERIFY(gridAct&&!view->gridVisible);
        gridAct->trigger();QVERIFY(view->gridVisible&&gridAct->isChecked());
        gridAct->trigger();QVERIFY(!view->gridVisible&&!gridAct->isChecked());
    }
    void selectAndMaskDialogRefinesAndOutputsMaskedLayer(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({160,160},pool);
        QImage img(160,160,QImage::Format_RGBA8888);img.fill(QColor(30,200,40,255));
        for(int y=40;y<120;++y)for(int x=40;x<120;++x)img.setPixelColor(x,y,QColor(220,40,40,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        view->selection=Selection(QRect(40,40,80,80));
        bool ranDialog=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("select-mask-dialog"));
            QVERIFY(dialog);
            dialog->findChild<QSlider *>(QStringLiteral("select-mask-feather"))->setValue(4);
            dialog->findChild<QCheckBox *>(QStringLiteral("select-mask-decontaminate"))->setChecked(true);
            QCOMPARE(dialog->findChild<QComboBox *>(QStringLiteral("select-mask-output"))->currentData().toString(),QStringLiteral("newLayer"));
            ranDialog=true;
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("selectRefineEdge"))->trigger();
        QVERIFY(ranDialog);
        QTRY_COMPARE_WITH_TIMEOUT(int(doc->snapshot().layers.size()),2,10000);
        QVERIFY(!doc->snapshot().layers.back().mask.isNull());
        QVERIFY(!doc->snapshot().layers.front().properties.value(QStringLiteral("visible")).toBool(true));
        QVERIFY(view->selection.isEmpty());
        QVERIFY(doc->undo());
        QCOMPARE(int(doc->snapshot().layers.size()),1);
        QVERIFY(doc->snapshot().layers.front().properties.value(QStringLiteral("visible")).toBool(true));
    }
    void contentAwareFillActionFillsSelectionWithSingleUndo(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({128,128},pool);
        QImage img(128,128,QImage::Format_RGBA8888);img.fill(QColor(70,140,200,255));
        for(int y=54;y<74;++y)for(int x=54;x<74;++x)img.setPixelColor(x,y,QColor(220,25,25,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        view->selection=Selection(QRect(54,54,20,20));
        window.findChild<QAction *>(QStringLiteral("contentAwareFill"))->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(doc->snapshot().layers[0].pixels.pixel(64,64).red()<120,10000);
        const QColor filledMid=doc->snapshot().layers[0].pixels.pixel(64,64);
        QVERIFY(filledMid.blue()>170);
        // Single undo restores the original red square cleanly.
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().layers[0].pixels.pixel(64,64),QColor(220,25,25,255));
    }
    void hslMixerAdjustmentLayerModifiesTargetBandOnly(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({100,100},pool);
        QImage img(100,100,QImage::Format_RGBA8888);
        for(int y=0;y<100;++y)for(int x=0;x<100;++x)img.setPixelColor(x,y,x<50?QColor(220,35,35,255):QColor(35,85,220,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto doc=window.canvas()->document();
        bool ran=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("adjustment-dialog"));
            QVERIFY(dialog);
            auto *band=dialog->findChild<QComboBox *>(QStringLiteral("parameter-hslMixer-band"));
            auto *sat=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-hslMixer-sat"));
            QVERIFY(band&&sat);
            band->setCurrentIndex(band->findData(QStringLiteral("red")));
            sat->setValue(-100);
            ran=true;
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("adjustment:hslMixer"))->trigger();
        QVERIFY(ran);
        QCOMPARE(int(doc->snapshot().layers.size()),2);
        const QImage rendered=compositor::render(doc->snapshot(),QRect(0,0,100,100));
        // Red half desaturated to gray; blue half stays vividly blue.
        const QColor leftC=rendered.pixelColor(25,50),rightC=rendered.pixelColor(75,50);
        QVERIFY(std::abs(leftC.red()-leftC.green())<=3&&std::abs(leftC.green()-leftC.blue())<=3);
        QVERIFY(rightC.blue()>200&&rightC.red()<60);
    }
    void cropStraightenAndPerspectiveToolSingleUndo(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({200,120},pool);
        QImage img(200,120,QImage::Format_RGBA8888);img.fill(QColor(80,140,200,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        window.findChild<QAction *>(QStringLiteral("tool-crop"))->trigger();
        auto *cropBar=window.findChild<QToolBar *>(QStringLiteral("crop-options"));
        auto *modeCombo=window.findChild<QComboBox *>(QStringLiteral("crop-mode"));
        QVERIFY(cropBar&&cropBar->isVisible()&&modeCombo);
        // Straighten mode + single undo.
        modeCombo->setCurrentIndex(modeCombo->findData(QStringLiteral("straighten")));
        QCOMPARE(view->cropMode,QStringLiteral("straighten"));
        view->straightenRequested(-5.0);
        QVERIFY(doc->snapshot().size()!=QSize(200,120));
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().size(),QSize(200,120));
        // Perspective crop mode + apply button + single undo.
        modeCombo->setCurrentIndex(modeCombo->findData(QStringLiteral("perspective")));
        QVERIFY(view->perspectiveActive);
        window.findChild<QPushButton *>(QStringLiteral("crop-apply"))->click();
        QVERIFY(doc->snapshot().size()!=QSize(200,120));
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().size(),QSize(200,120));
    }
    void frequencySeparationCreatesEditableGroupWithSingleUndo(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({100,100},pool);
        QImage img(100,100,QImage::Format_RGBA8888);img.fill(QColor(190,150,130,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto doc=window.canvas()->document();
        bool ran=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("frequency-separation-dialog"));
            QVERIFY(dialog);
            dialog->findChild<QDoubleSpinBox *>(QStringLiteral("freq-sep-radius"))->setValue(3.5);
            ran=true;
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("frequencySeparation"))->trigger();
        QVERIFY(ran);
        QTRY_COMPARE_WITH_TIMEOUT(int(doc->snapshot().layers.size()),4,10000);
        QCOMPARE(doc->snapshot().find(doc->snapshot().activeId())->properties.value(QStringLiteral("blend")).toString(),QStringLiteral("linear-light"));
        QVERIFY(doc->undo());
        QCOMPARE(int(doc->snapshot().layers.size()),1);
        QVERIFY(doc->snapshot().layers[0].properties.value(QStringLiteral("visible")).toBool(true));
    }
    void autoToneContrastAndWhiteBalanceCreateAdjustmentLayers(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({80,80},pool);
        QImage img(80,80,QImage::Format_RGBA8888);
        for(int y=0;y<80;++y)for(int x=0;x<80;++x){const int v=70+x;img.setPixelColor(x,y,QColor(v-15,v,v+25,255));}
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto doc=window.canvas()->document();
        window.findChild<QAction *>(QStringLiteral("autoContrast"))->trigger();
        QCOMPARE(int(doc->snapshot().layers.size()),2);
        QCOMPARE(doc->snapshot().layers.back().properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("kind")).toString(),QStringLiteral("levels"));
        QVERIFY(doc->undo());
        window.findChild<QAction *>(QStringLiteral("autoLevels"))->trigger();
        QCOMPARE(doc->snapshot().layers.back().properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("kind")).toString(),QStringLiteral("curves"));
        QVERIFY(doc->undo());
        window.findChild<QAction *>(QStringLiteral("autoWhiteBalance"))->trigger();
        QCOMPARE(doc->snapshot().layers.back().properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("kind")).toString(),QStringLiteral("whiteBalance"));
        QVERIFY(doc->undo());
        QCOMPARE(int(doc->snapshot().layers.size()),1);
    }
    void colorGradingAdjustmentLayerTintsShadowsAndHighlights(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({80,80},pool);
        QImage img(80,80,QImage::Format_RGBA8888);
        for(int y=0;y<80;++y)for(int x=0;x<80;++x)img.setPixelColor(x,y,x<40?QColor(45,45,45,255):QColor(215,215,215,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto doc=window.canvas()->document();
        bool ran=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("adjustment-dialog"));
            QVERIFY(dialog);
            auto *zone=dialog->findChild<QComboBox *>(QStringLiteral("parameter-colorGrading-zone"));
            auto *hue=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-colorGrading-hue"));
            auto *sat=dialog->findChild<QDoubleSpinBox *>(QStringLiteral("parameter-colorGrading-sat"));
            QVERIFY(zone&&hue&&sat&&dialog->findChild<QWidget *>(QStringLiteral("parameter-colorGrading-wheel")));
            zone->setCurrentIndex(zone->findData(QStringLiteral("shadows")));
            hue->setValue(210);sat->setValue(85);
            ran=true;
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("adjustment:colorGrading"))->trigger();
        QVERIFY(ran);
        QCOMPARE(int(doc->snapshot().layers.size()),2);
        const QImage rendered=compositor::render(doc->snapshot(),QRect(0,0,80,80));
        QVERIFY(rendered.pixelColor(20,40).blue()>rendered.pixelColor(20,40).red()+10);
    }
    void textWarpInspectorControlsDeformTextEditable(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({300,180},pool);
        Layer txt{baseLayer(QStringLiteral("text"),QStringLiteral("文字")),{},{}};
        txt.properties[QStringLiteral("text")]=QStringLiteral("HELLO");
        txt.properties[QStringLiteral("font")]=QStringLiteral("Microsoft YaHei");
        txt.properties[QStringLiteral("bold")]=false;
        txt.properties[QStringLiteral("fontSize")]=44;
        txt.properties[QStringLiteral("color")]=QStringLiteral("#ffffff");
        txt.properties[QStringLiteral("x")]=30;txt.properties[QStringLiteral("y")]=60;
        const QString tid=txt.id();
        scene.layers.push_back(txt);scene.properties[QStringLiteral("activeId")]=tid;scene.selectedLayers={tid};
        window.addDocument(scene,false);auto doc=window.canvas()->document();
        const QImage flat=compositor::render(doc->snapshot(),QRect(0,0,300,180));
        auto *styleCombo=window.findChild<QComboBox *>(QStringLiteral("property-textWarp.style"));
        QVERIFY(styleCombo);
        styleCombo->setCurrentIndex(styleCombo->findData(QStringLiteral("flag")));
        QCOMPARE(doc->snapshot().find(tid)->properties.value(QStringLiteral("textWarp")).toObject().value(QStringLiteral("style")).toString(),QStringLiteral("flag"));
        QCOMPARE(doc->snapshot().find(tid)->properties.value(QStringLiteral("text")).toString(),QStringLiteral("HELLO"));
        const QImage warped=compositor::render(doc->snapshot(),QRect(0,0,300,180));
        QVERIFY(warped!=flat);
        QVERIFY(doc->undo());
        QVERIFY(!doc->snapshot().find(tid)->properties.contains(QStringLiteral("textWarp")));
    }
    void saveLoadAndDeleteNamedSelectionDialog(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({160,160},pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        view->setSelection(Selection(QRect(20,20,40,40)));
        bool savedOk=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("save-selection-dialog"));
            QVERIFY(dialog);
            dialog->findChild<QLineEdit *>(QStringLiteral("save-selection-name"))->setText(QStringLiteral("头部"));
            savedOk=true;
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("saveSelection"))->trigger();
        QVERIFY(savedOk);
        QCOMPARE(doc->snapshot().properties.value(QStringLiteral("savedSelections")).toArray().size(),1);
        // Clear selection, then load it back in "add" mode combined with another rect.
        view->setSelection(Selection(QRect(80,80,30,30)));
        bool loadedOk=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("load-selection-dialog"));
            QVERIFY(dialog);
            auto *mode=dialog->findChild<QComboBox *>(QStringLiteral("load-selection-mode"));
            mode->setCurrentIndex(mode->findData(QStringLiteral("add")));
            loadedOk=true;
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("loadSelection"))->trigger();
        QVERIFY(loadedOk);
        QVERIFY(view->selection.bounds().contains(QPoint(35,35)));
        QVERIFY(view->selection.bounds().contains(QPoint(95,95)));
        // Delete saved selection cleanly.
        bool deletedOk=false;
        QTimer::singleShot(40,&window,[&]{
            auto *dialog=window.findChild<QDialog *>(QStringLiteral("load-selection-dialog"));
            QVERIFY(dialog);
            deletedOk=true;
            dialog->findChild<QPushButton *>(QStringLiteral("load-selection-delete"))->click();
        });
        window.findChild<QAction *>(QStringLiteral("loadSelection"))->trigger();
        QVERIFY(deletedOk);
        QCOMPARE(doc->snapshot().properties.value(QStringLiteral("savedSelections")).toArray().size(),0);
    }
    void viewportPersistence(){
        QTemporaryDir dir;auto pool=std::make_shared<PagePool>();auto snap=blankDocument({3000,2200},pool);
        snap.layers.front().pixels.setPixel(500,500,Qt::red);
        const auto path=dir.filePath(QStringLiteral("test.ccompx"));ProjectStore::save(path,snap);
        for(int pass=0;pass<3;++pass){
            if(pass==2){snap.layers.front().pixels.setPixel(1,2,Qt::blue);ProjectStore::save(path,snap);}
            MainWindow window(nullptr,dir.path());window.resize(1440,920);window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));window.openPath(path);
            QTRY_VERIFY_WITH_TIMEOUT(window.canvas()&&window.canvas()->property("firstFrameVisual").isValid(),30000);
            auto *view=window.canvas();
            QTRY_COMPARE_WITH_TIMEOUT(view->scheduler->pending(),0,30000);
            QVERIFY(view->property("persistentViewportHit").isValid());
            QCOMPARE(view->property("persistentViewportHit").toBool(),pass==1);
        }
    }
    void snapshotRecoveryAndFilterCopy(){
        const auto s=[](const char *name){return QString::fromLatin1(name);};
        QTemporaryDir dir;MainWindow window(nullptr,dir.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto snap=blankDocument({140,120},pool);
        auto &first=snap.layers.front();first.pixels.setPixel(4,5,Qt::green);
        first.properties[s("filters")]=QJsonArray{QJsonObject{{s("id"),s("example")},{s("kind"),s("gaussian")},
            {s("enabled"),true},{s("strength"),1},{s("values"),QJsonObject{{s("radius"),2}}}}};
        snap.layers.push_back({baseLayer(s("raster"),s("target")),TiledImage(140,120,pool),{}});
        snap.selectedLayers={snap.layers.front().id(),snap.layers.back().id()};
        window.addDocument(snap,true);auto doc=window.canvas()->document();
        auto *copy=window.findChild<QAction *>(s("copyFilters"));QVERIFY(copy);
        QTimer::singleShot(0,&window,[]{if(auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))box->button(QMessageBox::Yes)->click();});
        copy->trigger();
        QCOMPARE(doc->snapshot().layers.back().properties.value(s("filters")),snap.layers.front().properties.value(s("filters")));
        QVERIFY(doc->undo());QVERIFY(!doc->snapshot().layers.back().properties.contains(s("filters")));
        auto *action=window.findChild<QAction *>(s("snapshots"));QVERIFY(action);
        auto choose=[&](int index){
            QTimer::singleShot(0,&window,[index]{if(auto *box=qobject_cast<QInputDialog *>(QApplication::activeModalWidget())){
                if(auto *combo=box->findChild<QComboBox *>())combo->setCurrentIndex(index);
                box->accept();
            }});
            action->trigger();
        };
        choose(0);
        QTRY_COMPARE_WITH_TIMEOUT(window.canvas()->scheduler->pending(),0,10000);
        QCOMPARE(QDir(dir.filePath(s("Snapshots"))).entryList({s("*.ccompx")},QDir::Files).size(),1);
        doc->edit(s("update"),[](Snapshot &state){state.layers.front().pixels.setPixel(4,5,Qt::red);});
        choose(1);
        QTRY_VERIFY_WITH_TIMEOUT(window.canvas()->document()!=doc,10000);
        const auto recovered=window.canvas()->document();
        QVERIFY(recovered->dirty()&&recovered->path().isEmpty());
        QCOMPARE(recovered->snapshot().layers.front().pixels.pixel(4,5),QColor(Qt::green));
        QCOMPARE(doc->snapshot().layers.front().pixels.pixel(4,5),QColor(Qt::red));
    }
    void localQueueScale(){
        QImage test(83,63,QImage::Format_RGBA8888);
        for(int y=0;y<test.height();++y)for(int x=0;x<test.width();++x)
            test.setPixelColor(x,y,(x+y)%11<5?Qt::white:Qt::black);
        test.setPixelColor(1,1,Qt::transparent);
        auto enhanced=adaptiveUpscale(test,100,{}),plain=adaptiveUpscale(test,0,{});
        QVERIFY(enhanced!=plain);QCOMPARE(enhanced.size(),test.size()*2);
        for(int y=0;y<plain.height();++y)for(int x=0;x<plain.width();++x)
            QCOMPARE(qAlpha(enhanced.pixel(x,y)),qAlpha(plain.pixel(x,y)));
        QVERIFY(adaptiveUpscale(test,100,[]{return true;}).isNull());
        QTemporaryDir dir;MainWindow window(nullptr,dir.path());window.show();
        auto pool=std::make_shared<PagePool>();auto snap=blankDocument({64,48},pool);
        snap.layers.front().pixels.setPixel(24,18,Qt::black);
        window.addDocument(snap,true);
        window.findChild<QAction *>(QStringLiteral("aiQueue"))->trigger();
        auto *dialog=window.findChild<QDialog *>(QStringLiteral("studio-ai-queue"));QVERIFY(dialog);
        auto *mode=dialog->findChild<QComboBox*>(QStringLiteral("queue-mode"));QVERIFY(mode);mode->setCurrentIndex(4);
        for(auto *b:dialog->findChildren<QPushButton*>())if(b->text()==QStringLiteral("加入队列"))b->click();
        auto doc=window.canvas()->document();
        QTRY_COMPARE_WITH_TIMEOUT(doc->snapshot().layers.size(),size_t(2),8000);
        QCOMPARE(doc->snapshot().layers.back().pixels.size(),QSize(128,96));
        QCOMPARE(doc->snapshot().layers.front().pixels.pixelHash(),snap.layers.front().pixels.pixelHash());
        QVERIFY(doc->undo());QCOMPARE(doc->snapshot().layers.size(),size_t(1));
    }
    void localQueueHistory(){
        if(!qEnvironmentVariableIsSet("PRISM_QUEUE_INFERENCE"))return;
        QTemporaryDir dir;MainWindow window(nullptr,dir.path());window.show();
        auto pool=std::make_shared<PagePool>();auto snap=blankDocument({160,160},pool);
        QImage image(160,160,QImage::Format_RGBA8888);image.fill(Qt::white);
        {QPainter p(&image);p.setBrush(Qt::blue);p.drawEllipse(40,40,80,80);}
        snap.layers.front().pixels=TiledImage::fromImage(image,pool);
        window.addDocument(snap,true);
        auto *action=window.findChild<QAction *>(QStringLiteral("aiQueue"));QVERIFY(action);action->trigger();
        auto *panel=window.findChild<QDialog *>(QStringLiteral("studio-ai-queue"));QVERIFY(panel);
        auto *mode=panel->findChild<QComboBox *>(QStringLiteral("queue-mode"));QVERIFY(mode);mode->setCurrentIndex(2);
        auto *tasks=panel->findChild<QListWidget *>(QStringLiteral("queue-tasks"));QVERIFY(tasks);
        auto *history=panel->findChild<QListWidget *>(QStringLiteral("queue-history"));QVERIFY(history);
        for(auto *b:panel->findChildren<QPushButton *>())if(b->text()==QStringLiteral("加入队列")){b->click();b->click();}
        QCOMPARE(tasks->count(),2);
        for(auto *b:panel->findChildren<QPushButton *>())if(b->text()==QStringLiteral("取消所选任务"))b->click();
        panel->close();action->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(tasks->item(0)->text().contains(QStringLiteral("完成"))||tasks->item(0)->text().contains(QStringLiteral("失败")),45000);
        QVERIFY2(history->count()==1,qPrintable(tasks->item(0)->text()));
        QTRY_VERIFY(tasks->item(1)->text().contains(QStringLiteral("已取消")));
        QVERIFY(!QImage(history->item(0)->data(Qt::UserRole).toString()+QStringLiteral(".png")).isNull());
        QTRY_COMPARE_WITH_TIMEOUT(window.canvas()->document()->revision(),quint64(1),5000);
        QCOMPARE(window.canvas()->document()->snapshot().layers.size(),size_t(2));
        QCOMPARE(window.canvas()->document()->snapshot().layers.front().pixels.pixelHash(),snap.layers.front().pixels.pixelHash());
    }
    void studioFilterRegion(){
        auto s=[](const char *v){return QString::fromLatin1(v);};
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({64,64},pool);
        QImage sample(64,64,QImage::Format_RGBA8888);sample.fill(Qt::white);
        for(int y=0;y<64;++y)for(int x=32;x<64;++x)sample.setPixelColor(x,y,Qt::black);
        auto &l=state.layers.front();l.pixels=TiledImage::fromImage(sample,pool);
        l.properties[s("filters")]=QJsonArray{QJsonObject{{s("kind"),s("gaussian")},{s("enabled"),true},
            {s("strength"),1},{s("values"),QJsonObject{{s("radius"),3}}}}};
        QPainterPath region;region.addRect(0,0,64,32);l.properties[s("filterRegion")]=encodePath(region);
        auto rendered=render(state,{0,0,64,64});
        QVERIFY(rendered.pixelColor(32,16).red()>5);QCOMPARE(rendered.pixelColor(32,48),QColor(Qt::black));
        QCOMPARE(rendered.pixelColor(31,48),QColor(Qt::white));
        l.properties.remove(s("filterRegion"));l.properties[s("filterAlpha")]=true;
        QImage gray(64,64,QImage::Format_Grayscale8);gray.fill(QColor(128,128,128));
        QBuffer buffer;QVERIFY(buffer.open(QIODevice::WriteOnly));QVERIFY(gray.save(&buffer,"PNG"));
        setLayerAttachment(l,s("filterAlpha"),buffer.data());
        auto half=render(state,{0,0,64,64});QVERIFY(std::abs(2*half.pixelColor(32,16).red()-rendered.pixelColor(32,16).red())<=2);
    }
    void studioEditableFeatures(){try{
        QPainterPath left,right;left.addRect(0,0,20,20);right.addRect(10,0,20,20);
        auto pieces=shapeRegions({left,right});QCOMPARE(pieces.size(),3);
        for(int x:{5,15,25})QCOMPARE(std::count_if(pieces.begin(),pieces.end(),[&](const auto &part){
            return part.contains(QPointF(x,10));}),1);
        auto s=[](const char *v){return QString::fromLatin1(v);};
        QTemporaryDir dir;auto pool=std::make_shared<PagePool>();auto state=blankDocument({200,160},pool);
        Layer layer{baseLayer(s("shape"),s("curve"))};
        auto shape=shapeSettings(s("ellipse"),{104,72},s("#ff0000"));
        auto &p=layer.properties;p[s("x")]=13;p[s("y")]=18;p[s("shape")]=shape;
        state.layers.push_back(layer);state.properties[s("activeId")]=layer.id();
        auto psd=dir.filePath(s("solid.psd"));PsdStore::save(psd,state);
        auto restored=PsdStore::load(psd,pool).snapshot;
        auto &item=restored.layers.back();QCOMPARE(item.type(),s("shape"));
        QCOMPARE(render(restored,{0,0,200,160}).pixelColor(60,40),QColor(Qt::red));
        QCOMPARE(render(restored,{0,0,200,160}).pixelColor(12,18).alpha(),0);
        auto shaded=state;
        importSvgShapes(shaded,QByteArrayLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"120\" height=\"80\"><defs><linearGradient id=\"a\"><stop offset=\"0\" stop-color=\"red\"/><stop offset=\"1\" stop-color=\"blue\"/></linearGradient></defs><rect width=\"120\" height=\"80\" fill=\"url(#a)\"/></svg>"),{});
        auto gradient=shaded.layers.back().properties.value(s("shape")).toObject().value(s("paint")).toObject();
        QCOMPARE(gradient.value(s("kind")),s("gradient"));
        auto colorsPreview=render(shaded,{0,0,120,80});
        QVERIFY(colorsPreview.pixelColor(6,8).red()>200);
        QVERIFY(colorsPreview.pixelColor(114,8).blue()>200);
        auto compound=state;
        QPainterPath frame;frame.addRect(0,0,104,72);frame.addEllipse(30,20,44,32);
        auto ring=shape;ring[s("geometry")]=encodePath(frame);
        compound.layers.back().properties[s("shape")]=ring;
        PsdStore::save(psd,compound);
        auto reopened=PsdStore::load(psd,pool).snapshot;
        QCOMPARE(reopened.layers.back().type(),s("shape"));
        auto preview=render(reopened,{0,0,200,160});
        QCOMPARE(preview.pixelColor(15,25),QColor(Qt::red));
        QCOMPARE(preview.pixelColor(65,54).alpha(),0);
        shape[s("meshColors")]=QJsonArray{s("#000000"),s("#000000"),s("#000000"),s("#000000"),s("#ff0000"),s("#000000"),s("#000000"),s("#000000"),s("#000000")};
        shape[s("meshX")]=QJsonArray{0,.35,1};shape[s("meshY")]=QJsonArray{0,.5,1};
        state.layers.back().properties[s("shape")]=shape;
        auto path=dir.filePath(s("mesh.ccompx"));ProjectStore::save(path,state);
        QFile savedMesh(path);QVERIFY(savedMesh.open(QIODevice::ReadOnly));QCOMPARE(savedMesh.read(8),QByteArrayLiteral("CCOMP23\n"));savedMesh.close();
        auto mesh=ProjectStore::load(path,pool);
        QVERIFY(render(mesh,{0,0,200,160}).pixelColor(49,54).red()>230);
        auto op=QJsonObject{{s("op"),s("renameMany")},{s("pattern"),s("proof-{n}")}};
        applyStudioStep(mesh,op);QCOMPARE(mesh.layers.back().properties.value(s("name")).toString(),s("proof-002"));
        QVERIFY_THROWS_EXCEPTION(std::exception,applyStudioStep(mesh,{{s("op"),s("open")}}));
        auto text=baseLayer(s("text"),s("caption"));
        text[s("text")]=s("office fi");text[s("font")]=s("Arial");text[s("fontSize")]=28;
        text[s("bold")]=false;text[s("color")]=s("#000000");text[s("textMode")]=s("paragraph");text[s("boxWidth")]=200;text[s("boxHeight")]=90;text[s("align")]=s("right");
        styleRange(text,7,2,{{s("color"),s("#ff0000")}});
        auto paper=blankDocument({600,450},pool);paper.properties[s("resolution")]=300;
        Layer title{baseLayer(s("text"),s("Headline"))};
        for(auto it=text.begin();it!=text.end();++it)title.properties[it.key()]=it.value();
        title.properties[s("x")]=50;title.properties[s("y")]=50;paper.layers.push_back(title);
        QVERIFY(!printWarnings(paper,0,true).join(u' ').contains(s("trim safety")));
        QVERIFY(printWarnings(paper,3,true).join(u' ').contains(s("trim safety")));
        auto ink=shapedOutlines(text);QVERIFY(ink.size()>=2);QCOMPARE(ink.back().color,QColor(Qt::red));QVERIFY(ink.front().path.boundingRect().left()>40);
        QFile file(qEnvironmentVariable("PRISM_TEST_ICC"));
        if(!file.fileName().isEmpty()){
            QVERIFY(file.open(QIODevice::ReadOnly));auto profile=ColorProfile::create(file.readAll());
            QImage colors(2,1,QImage::Format_RGB32);colors.setPixelColor(0,0,Qt::green);colors.setPixelColor(1,0,Qt::gray);
            auto alarm=profile->gamutWarning(colors);QCOMPARE(alarm.pixelColor(0,0),QColor(Qt::magenta));QVERIFY(alarm.pixelColor(1,0)!=QColor(Qt::magenta));
        }
    }catch(const std::exception &e){QFAIL(e.what());}}
    void studioCacheAndUpdates(){
        auto s=[](const char *v){return QString::fromLatin1(v);};
        QTemporaryDir dir;auto pool=std::make_shared<PagePool>();
        auto counter=std::make_shared<std::atomic_int>(0);DecodeCache cache(dir.path(),counter);
        QImage image(1000,800,QImage::Format_RGBA8888);image.fill(QColor(18,83,192,140));
        QBuffer encoded;QVERIFY(encoded.open(QIODevice::ReadWrite));QVERIFY(image.save(&encoded,"PNG"));
        auto entry=DecodeCache::entry(QString(64,u'a'),image.size());
        auto load=[&]{return entry.decode(encoded,encoded.size(),image.size(),pool,[]{return false;});};
        QCOMPARE(load().region(image.rect()),image);QCOMPARE(load().region(image.rect()),image);QCOMPARE(counter->load(),1);
        QFile damaged(entry.path);QVERIFY(damaged.open(QIODevice::ReadWrite));QVERIFY(damaged.seek(500));QCOMPARE(damaged.write("xxx"),3);damaged.close();
        QCOMPARE(load().region(image.rect()),image);QCOMPARE(counter->load(),1);
        const auto name=s("PrismPhotoStudio-0.27.0-x64-Native-Setup.exe");
        QJsonObject asset{{s("name"),name},{s("digest"),s("sha256:")+QString(64,u'f')},{s("browser_download_url"),s("https://github.com/zwy1718812922-max/Compositor/releases/download/windows-v0.27.0/")+name}};
        QJsonObject release{{s("tag_name"),s("windows-v0.27.0")},{s("assets"),QJsonArray{asset}}};
        QCOMPARE(studioRelease(release).version,QVersionNumber(0,27,0));
        asset[s("browser_download_url")]=s("file:///other.exe");release[s("assets")]=QJsonArray{asset};QVERIFY(studioRelease(release).version.isNull());
    }
    void studioTaskCenter(){
        Scheduler scheduler;auto progress=std::make_shared<std::atomic_int>(28);
        auto id=scheduler.submit(QStringLiteral("test"),QStringLiteral("task"),1,[](auto)->QVariant{
            throw std::runtime_error("Expected test failure");
        },[](auto &){});
        scheduler.track(id,QStringLiteral("batchImages"),progress);
        QCOMPARE(scheduler.tasks().front().progress,28);
        QTRY_COMPARE(scheduler.pending(),0);QCOMPARE(scheduler.tasks().size(),size_t(1));
        QCOMPARE(scheduler.tasks().front().retryCommand,QStringLiteral("batchImages"));
        scheduler.dismiss(id);QVERIFY(scheduler.tasks().empty());
    }
    void studioLanguageAndMaster(){
        auto s=[](const char *v){return QString::fromLatin1(v);};
        QTemporaryDir profile;MainWindow host(nullptr,profile.path());host.show();
        auto *welcome=host.findChild<QPushButton*>(s("welcome-preferences"));QVERIFY(welcome);
        QComboBox choices(&host);choices.setObjectName(s("queue-mode"));choices.addItem(QStringLiteral("本地抠图"));
        installStudioLanguage(&host,true);QCOMPARE(welcome->text(),s("Preferences"));
        auto *delegate=qobject_cast<QStyledItemDelegate*>(choices.itemDelegate());QVERIFY(delegate);
        QCOMPARE(delegate->displayText(choices.currentText(),QLocale()),s("Local cutout"));
        QCOMPARE(choices.currentText(),QStringLiteral("本地抠图"));
        QCOMPARE(studioLabel(&choices,QStringLiteral("间距 %1 px")).arg(17),s("Gap 17 px"));
        QCOMPARE(host.menuBar()->actions().front()->text(),s("&File"));
        installStudioLanguage(&host,false);QCOMPARE(welcome->text(),QStringLiteral("首选项"));
        auto state=blankDocument({400,300},std::make_shared<PagePool>());state.layers.clear();
        auto a=createArtboard(state,{0,0,170,200},s("#ffffff"));
        auto b=createArtboard(state,{180,0,170,200},s("#ffffff"));
        QStringList ids;
        for(auto parent:{a,b}){
            auto p=baseLayer(s("text"),s("Title"));ids<<p.value(s("id")).toString();
            p[s("text")]=s("A");p[s("font")]=s("Arial");p[s("fontSize")]=20;p[s("color")]=s("#000000");p[s("bold")]=false;
            p[s("parentId")]=parent;p[s("pageMaster")]=true;p[s("masterRole")]=s("header");
            state.layers.push_back(Layer{p});
        }
        for(auto id:{a,b})state.find(id)->properties[s("sharedBackground")]=true;
        canonicalizeLayers(state);Document doc(state);doc.selectLayer(ids.first());
        doc.edit(s("title"),[&](Snapshot &snap){snap.find(ids.first())->properties[s("text")]=s("Shared");});
        QCOMPARE(doc.snapshot().find(ids.last())->properties.value(s("text")).toString(),s("Shared"));
        QVERIFY(doc.undo());QCOMPARE(doc.snapshot().find(ids.last())->properties.value(s("text")).toString(),s("A"));
        doc.selectLayer(a);
        doc.edit(s("bg"),[&](Snapshot &snap){
            auto &p=snap.find(a)->properties;auto spec=p.value(s("artboard")).toObject();
            spec[s("background")]=s("#123456");p[s("artboard")]=spec;
        });
        auto next=doc.snapshot();
        QCOMPARE(next.find(b)->properties.value(s("artboard")).toObject().value(s("background")),s("#123456"));
        auto third=createArtboard(next,{360,0,170,200},s("#ffffff"));
        QCOMPARE(next.find(third)->properties.value(s("artboard")).toObject().value(s("background")),s("#123456"));
        QCOMPARE(std::count_if(next.layers.begin(),next.layers.end(),[&](const auto &l){
            return l.properties.value(s("parentId"))==third&&l.properties.value(s("masterRole"))==s("header");
        }),1);
    }
    void studioWorkspace(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.show();
        auto s=[](const char *v){return QString::fromLatin1(v);};
        auto state=blankDocument({320,240},std::make_shared<PagePool>());
        Layer l{baseLayer(s("text"),s("sample"))};
        auto &p=l.properties;p[s("text")]=QStringLiteral("中文ABC");p[s("font")]=s("Arial");p[s("fontSize")]=20;
        p[s("bold")]=false;p[s("color")]=s("#ff0000");p[s("align")]=s("left");p[s("textMode")]=s("point");
        state.layers.push_back(l);state.properties[s("activeId")]=l.id();state.selectedLayers={l.id()};window.addDocument(state);
        auto *file=window.menuBar()->actions().front()->menu();QVERIFY(file);
        QMenu *delivery=nullptr;
        for(auto *item:file->actions())if(item->menu()&&item->text()==QStringLiteral("制作与交付"))delivery=item->menu();
        QVERIFY(delivery);
        auto *cjk=window.findChild<QAction*>(s("cjk"));QVERIFY(cjk);
        bool reachable=false;for(auto *a:delivery->actions())if(a->menu()&&a->menu()->actions().contains(cjk))reachable=true;
        QVERIFY(reachable);
        for(auto key:{"studioBar","commandPalette","shortcuts","tasks","watchLinks","mesh","batchImages","csvDesign","checkPrint","aiQueue"})
            QVERIFY(window.findChild<QObject*>(s(key)));
        cjk->trigger();
        auto doc=window.canvas()->document();QCOMPARE(doc->snapshot().layers.back().properties.value(s("text")).toString(),QStringLiteral("中文\u2009ABC"));
        window.findChild<QAction*>(s("outline"))->trigger();
        QCOMPARE(doc->snapshot().layers.back().type(),s("shape"));
        QVERIFY(doc->undo());QCOMPARE(doc->snapshot().layers.back().type(),s("text"));
    }
    void studioRoundtrip(){try{
        QTemporaryDir dir;const auto s=[](const char *v){return QString::fromLatin1(v);};
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({320,270},pool);
        state.layers.front().pixels.setPixel(4,3,Qt::red);
        QPainterPath c;c.moveTo(0,50);c.cubicTo(60,0,170,100,200,40);
        QCOMPARE(decodePath(encodePath(c)),c);
        QVERIFY(decodePath(QJsonArray{0,QJsonArray{2,10,5}}).isEmpty());
        Layer text{baseLayer(s("text"),s("Flow"))};
        auto &p=text.properties;p[s("font")]=s("Arial");p[s("fontSize")]=24;p[s("text")]=s("ABC DE");
        p[s("bold")]=false;p[s("textMode")]=s("point");p[s("align")]=s("left");p[s("color")]=s("#0000ff");p[s("flowPath")]=QJsonObject{{s("curve"),encodePath(c)}};
        styleRange(p,4,2,{{s("fontSize"),28}});
        replaceTypeText(text,s("ABC"),s("A"));
        QCOMPARE(p.value(s("textRuns")).toArray().last().toObject().value(s("start")).toInt(),2);
        QVERIFY(!typeOutline(p).isEmpty());QVERIFY(!typeOverflow(p));
        auto box=p;box.remove(s("flowPath"));box[s("textMode")]=s("paragraph");
        box[s("text")]=s("W");box.remove(s("textRuns"));box[s("boxWidth")]=2;box[s("boxHeight")]=90;
        QVERIFY(typeOverflow(box));box[s("boxWidth")]=150;QVERIFY(!typeOverflow(box));
        auto vertical=p;vertical[s("flowPath")]=QJsonObject{{s("vertical"),true}};
        QVERIFY(layoutText(vertical).size.height()>50);
        state.layers.push_back(text);
        importSvgShapes(state,QByteArrayLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"30\" height=\"20\"><path fill=\"red\" d=\"M2 2 L25 2 L25 15 Z\"/></svg>"),{});
        QVERIFY(state.layers.back().properties.value(s("shape")).toObject().contains(s("geometry")));
        QCOMPARE(render(state,QRect({},state.size())).pixelColor(18,5),QColor(Qt::red));
        LiquifyField field({320,270});field.stroke(LiquifyTool::Push,{30,30},{40,30},35,.8);
        LiquifyField copy({320,270});copy.restore(field.serialize());QCOMPARE(copy.serialize(),field.serialize());
        QVERIFY_THROWS_EXCEPTION(std::exception,copy.restore(QByteArrayLiteral("bad")));
        setLayerAttachment(state.layers.front(),s("liquifyGrid"),field.serialize());
        auto path=dir.filePath(s("design.ccompx"));ProjectStore::save(path,state);
        QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.read(8),QByteArrayLiteral("CCOMP22\n"));file.close();
        auto loaded=ProjectStore::load(path,pool);QCOMPARE(loaded.layers.size(),state.layers.size());
        QCOMPARE(loaded.layers.front().attachments.value(s("liquifyGrid")),field.serialize());
        QCOMPARE(render(loaded,QRect({},state.size())),render(state,QRect({},state.size())));
        ProjectStore::save(path,state);state.layers.front().pixels.setPixel(4,3,Qt::green);ProjectStore::save(path,state);
        QCOMPARE(ProjectStore::load(path,pool).layers.front().pixels.region(QRect(4,3,1,1)).pixelColor(0,0),QColor(Qt::green));
        auto rows=designRows(s("Title,Notes\r\n\"hello, world\",\"one\nline\"\r\n"));QCOMPARE(rows.size(),2);
        QCOMPARE(rows[1][0],s("hello, world"));QCOMPARE(rows[1][1],s("one\nline"));
        QVERIFY_THROWS_EXCEPTION(std::exception,designRows(s("A,A\n1,2")));
    }catch(const std::exception &e){QFAIL(e.what());}}
    void publishingTools(){
        QTemporaryDir dir;
        const auto s=[](const char *x){return QString::fromLatin1(x);};
        auto pool=std::make_shared<PagePool>();auto snap=blankDocument({600,450},pool);
        snap.layers.clear();
        for(int i=0;i<3;++i){
            Layer l{baseLayer(s("raster"),QString::number(i)),TiledImage(100,80,pool),{}};
            l.pixels.setPixel(0,0,Qt::red);l.pixels.setPixel(99,79,Qt::red);snap.layers.push_back(l);snap.selectedLayers.insert(l.id());
        }
        snap.properties[s("activeId")]=snap.layers[0].id();
        Document doc(snap);QVERIFY(doc.edit(s("grid"),[](Snapshot &state){arrangeBoard(state,2,10,10,false);}));
        auto a=layerTransform(doc.snapshot().layers[0].properties).mapRect(QRectF(0,0,100,80));
        auto b=layerTransform(doc.snapshot().layers[1].properties).mapRect(QRectF(0,0,100,80));
        QVERIFY(a.right()<b.left());QVERIFY(doc.undo());
        arrangeBoard(snap,2,10,10,true);
        QVERIFY(layerTransform(snap.layers[0].properties).dy()<layerTransform(snap.layers[1].properties).dy());
        auto config=defaultCloudAiConfig(s("openai"));config.model=s("gpt-image-2.6-sunburst");
        CloudAiRequest request;request.prompt=s("test");request.size={1024,1024};request.quality=s("max");request.background=s("auto");request.automaticSize=true;
        const auto payload=cloudAiPayload(config,request);QCOMPARE(payload.body.value(s("size")).toString(),s("auto"));
        QCOMPARE(payload.body.value(s("quality")).toString(),s("max"));QVERIFY(!payload.body.contains(s("complexity")));
        request.png="sample";request.inputSize={128,128};QCOMPARE(cloudAiPayload(config,request).path,s("/images/edits"));
        MainWindow window(nullptr,dir.path());window.show();window.addDocument(snap,true);
        auto *action=window.findChild<QAction *>(s("aiQueue"));QVERIFY(action);action->trigger();
        auto *panel=window.findChild<QDialog *>(s("studio-ai-queue"));QVERIFY(panel&&panel->isVisible());panel->close();
    }
    void linkedRoundtrip(){try{
        QTemporaryDir dir;auto pool=std::make_shared<PagePool>();auto snap=blankDocument({128,96},pool);
        const auto file=dir.filePath(QStringLiteral("source.png")),project=dir.filePath(QStringLiteral("linked.ccompx"));
        QImage pic(128,96,QImage::Format_RGB32);pic.fill(Qt::blue);QVERIFY(pic.save(file));
        const auto id=snap.activeId();
        auto stop=std::make_shared<std::atomic_bool>(false);
        updateLinkedLayers(snap,{id},{file},pool,stop);
        QCOMPARE(snap.layers[0].pixels.pixel(60,40),QColor(Qt::blue));
        ProjectStore::save(project,snap);
        QFile saved(project);QVERIFY(saved.open(QIODevice::ReadOnly));QCOMPARE(saved.read(8),QByteArray("CCOMP21\n"));saved.close();
        auto loaded=ProjectStore::load(project,pool);
        QCOMPARE(loaded.layers[0].properties.value(QStringLiteral("smartObject")).toObject().value(QStringLiteral("linkedFile")).toString(),file);
        pic.fill(Qt::red);QVERIFY(pic.save(file));
        updateLinkedLayers(loaded,{id},{file},pool,stop);QCOMPARE(loaded.layers[0].pixels.pixel(60,40),QColor(Qt::red));
        QVERIFY(QFile::remove(file));QVERIFY_THROWS_EXCEPTION(std::exception,updateLinkedLayers(loaded,{id},{file},pool,stop));
        QCOMPARE(ProjectStore::load(project,pool).layers[0].pixels.pixel(60,40),QColor(Qt::blue));
    }catch(const std::exception &e){QFAIL(e.what());}}
    void mixedTypeRoundtrip(){
        QTemporaryDir dir;const auto s=[](const char *x){return QString::fromLatin1(x);};
        auto pool=std::make_shared<PagePool>();auto snap=blankDocument({600,450},pool);
        Layer l{baseLayer(s("text"),s("Editable")),{},{}};
        auto &p=l.properties;p[s("text")]=QStringLiteral("Hello 世界");p[s("font")]=s("Arial");p[s("fontSize")]=22;p[s("bold")]=false;
        p[s("color")]=s("#111111");p[s("textMode")]=s("point");p[s("lineHeight")]=1.3;p[s("align")]=s("left");
        const auto width=layoutText(p).size.width();
        styleRange(p,0,5,{{s("font"),s("Arial")},{s("fontSize"),48},{s("color"),s("#ff0000")}});
        QVERIFY(layoutText(p).size.width()>width);
        snap.layers.push_back(l);snap.properties[s("activeId")]=l.id();
        auto path=dir.filePath(s("sample.ccompx"));ProjectStore::save(path,snap);
        auto loaded=ProjectStore::load(path,pool);QCOMPARE(loaded.layers.back().properties.value(s("textRuns")),p.value(s("textRuns")));
        path=dir.filePath(s("sample.psd"));PsdStore::save(path,loaded);
        auto imported=PsdStore::load(path,pool);
        const auto &last=imported.snapshot.layers.back();QCOMPARE(last.type(),s("text"));
        auto runs=last.properties.value(s("textRuns")).toArray();QVERIFY(runs.size()>=2);
        QCOMPARE(runs.first().toObject().value(s("length")).toInt(),5);
        QCOMPARE(runs.first().toObject().value(s("color")).toString(),s("#ff0000"));
        QCOMPARE(runs[1].toObject().value(s("fontSize")).toInt(),22);
    }
    void printOutputIntent(){try{
        const auto iccFile=qEnvironmentVariable("PRISM_TEST_ICC");
        QTemporaryDir dir;const auto dest=dir.filePath(QStringLiteral("test.pdf"));
        auto snap=blankDocument({600,450},std::make_shared<PagePool>());
        snap.layers.front().pixels.setPixel(32,50,Qt::red);
        QVERIFY_THROWS_EXCEPTION(std::exception,writePrintPdf(snap,{},dest,{}));
        QVERIFY(!QFileInfo::exists(dest));
        if(iccFile.isEmpty())return;
        QFile file(iccFile);QVERIFY(file.open(QIODevice::ReadOnly));const auto icc=file.readAll();
        writePrintPdf(snap,icc,dest,[]{return false;});
        QFile pdf(dest);QVERIFY(pdf.open(QIODevice::ReadOnly));const auto bytes=pdf.readAll();
        auto pages=snap;pages.layers.clear();
        createArtboard(pages,{0,0,300,300},QStringLiteral("#ffffff"));
        createArtboard(pages,{330,0,200,400},QStringLiteral("#ffffff"));
        QFile multi(dir.filePath(QStringLiteral("boards.pdf")));
        writePrintPages(pages,icc,multi.fileName(),{},true,5);
        QVERIFY(multi.open(QIODevice::ReadOnly));auto printed=multi.readAll();
        QVERIFY(!printed.contains("/CSp /DeviceRGB"));QVERIFY(!bytes.contains("/CSp /DeviceRGB"));
        QCOMPARE(printed.count("/CSp /DeviceCMYK"),2);QCOMPARE(bytes.count("/CSp /DeviceCMYK"),1);
        QCOMPARE(printed.count("/TrimBox"),2);QCOMPARE(printed.count("/BleedBox"),2);
        QCOMPARE(printed.count("/TrimBox [1.200000 1.200000 "),2);QVERIFY(printed.contains("/GTS_PDFX"));
        if(auto folder=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");!folder.isEmpty())QFile::copy(multi.fileName(),folder+QStringLiteral("/boards.pdf"));
        QVERIFY(bytes.contains("/GTS_PDFX"));QVERIFY(bytes.contains("PDF/X-4"));QVERIFY(bytes.contains("/TrimBox"));
        QVERIFY(bytes.contains("/DeviceCMYK"));QVERIFY(bytes.contains("/DestOutputProfile"));
        const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");
        if(!evidence.isEmpty())QFile::copy(dest,evidence+QStringLiteral("/print.pdf"));
    }catch(const std::exception &e){QFAIL(e.what());}}
    void cacheManagerPreservesEdits(){
        QTemporaryDir dir;MainWindow window(nullptr,dir.path());window.show();
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({128,128},pool);
        state.layers.front().pixels.setPixel(3,4,Qt::red);window.addDocument(state,false);
        auto doc=window.canvas()->document();
        doc->edit(QStringLiteral("test"),[](Snapshot &s){s.layers.front().pixels.setPixel(3,4,Qt::green);});
        const auto rev=doc->revision();
        auto *action=window.findChild<QAction *>(QStringLiteral("cacheManager"));QVERIFY(action);action->trigger();
        auto *panel=window.findChild<QDialog *>(QStringLiteral("cache-manager"));QVERIFY(panel&&panel->isVisible());
        for(const auto &key:{QStringLiteral("gpu"),QStringLiteral("memory"),QStringLiteral("disk")}){
            auto *label=panel->findChild<QLabel *>(key+QStringLiteral("-usage"));QVERIFY(label&&label->text().contains(QStringLiteral("MiB")));
            auto *button=panel->findChild<QPushButton *>(key+QStringLiteral("-clear"));QVERIFY(button);
            if(key!=QStringLiteral("gpu"))QVERIFY(button->isEnabled());
            button->click();QTRY_VERIFY_WITH_TIMEOUT(window.canvas()->scheduler->pending()==0,10000);
        }
        QCOMPARE(doc->revision(),rev);QVERIFY(doc->dirty());QCOMPARE(doc->snapshot().layers.front().pixels.pixel(3,4),QColor(Qt::green));
        QVERIFY(doc->undo());QCOMPARE(doc->snapshot().layers.front().pixels.pixel(3,4),QColor(Qt::red));
        panel->close();
    }
    void repeatedOpenSharesOneTabAndCropUndoesOnce(){
        QTemporaryDir dir;QVERIFY(dir.isValid());MainWindow window(nullptr,dir.path());window.resize(900,700);window.show();
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({120,80},pool);
        const auto path=dir.filePath(QStringLiteral("same.ccompx"));ProjectStore::save(path,state);
        window.openPath(path);QTRY_VERIFY_WITH_TIMEOUT(window.canvas()&&!window.findChild<QDialog *>(QStringLiteral("file-open-progress")),5000);
        auto *view=window.canvas();const auto doc=view->document();
        view->setSelection(Selection(20,10,50,40));const int steps=doc->historyPosition();
        window.findChild<QAction *>(QStringLiteral("cropSelection"))->trigger();
        QCOMPARE(doc->historyPosition(),steps+1);QCOMPARE(doc->snapshot().size(),QSize(50,40));
        window.openPath(path);QCOMPARE(window.canvas(),view);
        QCOMPARE(window.findChild<QTabWidget *>(QStringLiteral("document-tabs"))->count(),1);
        QVERIFY(doc->undo());QCOMPARE(doc->snapshot().size(),QSize(120,80));
        QCOMPARE(view->selection.bounds(),QRect(20,10,50,40));
    }
    void measureRulerToolAndPinnedColorSamplersUpdateInfoDock(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1200,800);window.show();
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({200,120},pool);
        QImage img(200,120,QImage::Format_RGBA8888);
        for(int y=0;y<120;++y)for(int x=0;x<200;++x)img.setPixelColor(x,y,x<100?QColor(210,40,40,255):QColor(40,180,90,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        window.addDocument(scene,false);auto *view=window.canvas();auto doc=view->document();
        // Pin 2 color samplers and verify Info dock displays live RGB/HSL for both.
        QVERIFY(view->addColorSampler({30,60}));
        QVERIFY(view->addColorSampler({150,60}));
        QCOMPARE(view->colorSamplers.size(),2);
        auto *infoLabel=window.findChild<QLabel *>(QStringLiteral("document-information"));
        QVERIFY(infoLabel);
        window.findChild<PanelWorkspace *>()->showPanel(QStringLiteral("information-dock"));
        QTRY_VERIFY_WITH_TIMEOUT(infoLabel->text().contains(QStringLiteral("210,40,40")),5000);
        QVERIFY(infoLabel->text().contains(QStringLiteral("#1")));
        QVERIFY(infoLabel->text().contains(QStringLiteral("210,40,40")));
        QVERIFY(infoLabel->text().contains(QStringLiteral("#2")));
        QVERIFY(infoLabel->text().contains(QStringLiteral("40,180,90")));
        // Switch to Measure tool, set a tilted measurement, verify readout and one-click straighten.
        window.findChild<QAction *>(QStringLiteral("tool-measure"))->trigger();
        auto *measureBar=window.findChild<QToolBar *>(QStringLiteral("measure-options"));
        QVERIFY(measureBar&&measureBar->isVisible());
        view->measureStart={20,50};view->measureEnd={180,64};view->measureActive=true;
        window.refresh();
        auto *readout=window.findChild<QLabel *>(QStringLiteral("measure-readout"));
        QVERIFY(readout&&readout->text().contains(QStringLiteral("D:")));
        window.findChild<QPushButton *>(QStringLiteral("measure-straighten"))->click();
        QVERIFY(doc->snapshot().size()!=QSize(200,120));
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().size(),QSize(200,120));
        // Clear samplers cleanly.
        view->clearColorSamplers();
        QCOMPARE(view->colorSamplers.size(),0);
    }
};
QTEST_MAIN(GuiTests)
#include "gui-tests.moc"
