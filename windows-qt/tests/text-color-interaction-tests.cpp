#include "ui/main-window.h"
#include "ui/fill-dialog.h"
#include "domain/layer-commands.h"
#include "domain/affine.h"
#include "render/text-layout.h"
#include "render/cancellation.h"
#include "raster/deformation.h"
#include "raster/spot-heal.h"
#include "persistence/project-store.h"
#include <QPainter>
#include <QContextMenuEvent>
#include <QMenu>
#include <QComboBox>
#include <QAction>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFontDatabase>
#include <QJsonArray>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QJsonDocument>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>
using namespace compositor;
static QString s(const char *value){return QString::fromLatin1(value);}
static QPoint screen(CanvasView &view,QPointF point){return ((point-view.documentPoint({}))*view.zoom()).toPoint();}
static Snapshot textFixture(){
    auto snapshot=blankDocument({600,400},std::make_shared<PagePool>());Layer text{baseLayer(s("text"),s("Text")),{},{}};
    for(const auto &[key,value]:QJsonObject{{s("text"),s("Hello world")},{s("font"),s("Arial")},{s("fontSize"),24},{s("bold"),false},{s("color"),s("#234567")},{s("textMode"),s("paragraph")},{s("boxWidth"),240},{s("boxHeight"),140},{s("x"),150},{s("y"),100},{s("rotation"),20},{s("scale"),1.2},{s("scaleY"),.8}}.asKeyValueRange())text.properties[key.toString()]=value;
    snapshot.layers.push_back(text);return snapshot;
}
class TextColorInteractionTests:public QObject {
    Q_OBJECT
private slots:
    void spotHealingTextureAndScratchQuality(){
        const auto output=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");
        for(int kind=0;kind<3;++kind){
            QImage clean(480,320,QImage::Format_ARGB32);
            for(int y=0;y<clean.height();++y){auto *row=reinterpret_cast<QRgb *>(clean.scanLine(y));for(int x=0;x<clean.width();++x){const double texture=kind==1?18*std::sin(x*6.283185307/16)+12*std::cos(y*6.283185307/16):0;const int base=kind==2?(y<160?80:200):110+x/8+y/12;row[x]=qRgb(std::clamp(qRound(base+texture),0,255),std::clamp(qRound(base+texture+12),0,255),std::clamp(qRound(base+texture-8),0,255));}}
            auto damaged=clean.copy();{QPainter painter(&damaged);painter.setPen(QPen(Qt::black,5));painter.drawLine(QPoint(170,160),QPoint(290,160));}
            SpotHealStroke stroke;stroke.add({165,160},{295,160},24,24,1,clean.rect());QElapsedTimer timer;timer.start();auto repair=stroke.render([&](QRect area){return damaged.copy(area);},clean.rect());const double ms=timer.nsecsElapsed()/1e6;QVERIFY(!repair.pixels.isNull());
            auto restored=damaged.copy();{QPainter painter(&restored);painter.drawImage(repair.bounds.topLeft(),repair.pixels);}
            double before=0,after=0;int count=0;for(int y=155;y<=165;++y)for(int x=170;x<=290;++x){const auto target=clean.pixelColor(x,y),bad=damaged.pixelColor(x,y),good=restored.pixelColor(x,y);before+=std::abs(target.red()-bad.red());after+=std::abs(target.red()-good.red());++count;}
            qInfo()<<"SPOT_QUALITY"<<kind<<"beforeMAE"<<before/count<<"afterMAE"<<after/count<<"ms"<<ms<<"patches"<<repair.matched;
            if(!output.isEmpty()){clean.save(output+QStringLiteral("/quality-%1-clean.png").arg(kind));damaged.save(output+QStringLiteral("/quality-%1-before.png").arg(kind));restored.save(output+QStringLiteral("/quality-%1-after.png").arg(kind));}
            QVERIFY2(after<before*.15,qPrintable(QStringLiteral("case %1: before %2 after %3").arg(kind).arg(before/count).arg(after/count)));
            QCOMPARE(restored.pixel(20,20),clean.pixel(20,20));
            stroke.add({165,160},{295,160},24,24,1,clean.rect());QVERIFY(stroke.render([&](QRect area){return damaged.copy(area);},clean.rect()).bounds.isEmpty());
        }
    }
    void spotHealingLargeBrushQualityAndDeterminism(){
        QImage clean(1280,960,QImage::Format_ARGB32);
        for(int y=0;y<clean.height();++y){
            auto *row=reinterpret_cast<QRgb *>(clean.scanLine(y));
            for(int x=0;x<clean.width();++x){
                const double tex=14*std::sin(x*6.283185307/32)+10*std::cos(y*6.283185307/32);
                const int base=115+x/24+y/24;
                row[x]=qRgb(std::clamp(qRound(base+tex),0,255),std::clamp(qRound(base+tex+8),0,255),std::clamp(qRound(base+tex-10),0,255));
            }
        }
        auto damaged=clean.copy();{QPainter painter(&damaged);painter.setPen(Qt::NoPen);painter.setBrush(QColor(15,15,15));painter.drawEllipse(QPoint(640,480),90,90);}
        const auto runStroke=[&]{
            SpotHealStroke stroke;stroke.add({620,480},{660,480},256,256,1,clean.rect());
            return stroke.render([&](QRect area){return damaged.copy(area);},clean.rect());
        };
        QElapsedTimer timer;timer.start();
        const auto first=runStroke();
        const double ms=timer.nsecsElapsed()/1e6;
        const auto second=runStroke();
        QVERIFY(!first.pixels.isNull());
        QCOMPARE(first.bounds,second.bounds);
        QCOMPARE(first.pixels,second.pixels);
        auto restored=damaged.copy();{QPainter painter(&restored);painter.drawImage(first.bounds.topLeft(),first.pixels);}
        double before=0,after=0;int count=0;
        for(int y=410;y<=550;++y)for(int x=570;x<=710;++x){
            const auto target=clean.pixelColor(x,y),bad=damaged.pixelColor(x,y),good=restored.pixelColor(x,y);
            before+=std::abs(target.red()-bad.red());after+=std::abs(target.red()-good.red());++count;
        }
        qInfo()<<"SPOT_LARGE_256 beforeMAE"<<before/count<<"afterMAE"<<after/count<<"ms"<<ms<<"patches"<<first.matched;
        QVERIFY2(after<before*.25,qPrintable(QStringLiteral("256px before %1 after %2").arg(before/count).arg(after/count)));
        // Verify cancellation inside large-brush render throws promptly.
        SpotHealStroke cancelledStroke;cancelledStroke.add({620,480},{660,480},256,256,1,clean.rect());
        int checks=0;RenderCancellationScope scope([&]{return ++checks>2;});
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,cancelledStroke.render([&](QRect area){return damaged.copy(area);},clean.rect()));
    }
    void retouchBracketSizeShortcuts(){
        auto document=std::make_shared<Document>(blankDocument({240,180},std::make_shared<PagePool>()));CanvasView view(document);view.resize(500,400);view.show();view.setFocus();
        for(const auto &kind:{s("spotHeal"),s("heal"),s("clone"),s("brush"),s("eraser")}){view.changeTool(kind);view.diameter=50;QTest::keyClick(&view,Qt::Key_BracketLeft);QCOMPARE(view.diameter,45.);QTest::keyClick(&view,Qt::Key_BracketRight);QCOMPARE(view.diameter,50.);QKeyEvent left(QEvent::KeyPress,0,Qt::NoModifier,QStringLiteral("【"));QCoreApplication::sendEvent(&view,&left);QCOMPARE(view.diameter,45.);QKeyEvent right(QEvent::KeyPress,0,Qt::NoModifier,QStringLiteral("】"));QCoreApplication::sendEvent(&view,&right);QCOMPARE(view.diameter,50.);}
        view.changeTool(s("spotHeal"));view.diameter=512;QTest::keyClick(&view,Qt::Key_BracketRight);QCOMPARE(view.diameter,512.);view.diameter=1;QTest::keyClick(&view,Qt::Key_BracketLeft);QCOMPARE(view.diameter,1.);QVERIFY(!document->canUndo());
    }
    void spotHealingIncrementalCoverageAndAlpha(){
        QImage clean(360,240,QImage::Format_ARGB32);clean.fill(qRgba(150,170,190,128));auto source=clean.copy();{QPainter painter(&source);painter.setCompositionMode(QPainter::CompositionMode_Source);painter.fillRect(100,118,135,4,QColor(10,10,10,128));}
        SpotHealStroke stroke;QImage repaired=source.copy();for(int x=100;x<=240;x+=7){stroke.add({double(std::max(100,x-7)),120},{double(x),120},20,20,1,source.rect());const auto result=stroke.render([&](QRect area){return source.copy(area);},source.rect());if(result.bounds.isEmpty())continue;QPainter painter(&repaired);painter.setCompositionMode(QPainter::CompositionMode_Source);painter.drawImage(result.bounds.topLeft(),source.copy(result.bounds));painter.setCompositionMode(QPainter::CompositionMode_SourceOver);painter.drawImage(result.bounds.topLeft(),result.pixels);}
        // The repair layer carries the source alpha, rather than turning a
        // transparent source opaque or introducing transparent black donors.
        double residual=0;for(int x=100;x<235;++x){const auto c=repaired.pixelColor(x,120);residual+=std::abs(150-c.red());QVERIFY(c.alpha()<255);}qInfo()<<"INCREMENTAL_ALPHA_RESIDUAL"<<residual/135;QVERIFY(residual/135<65);QCOMPARE(repaired.pixel(20,20),clean.pixel(20,20));
    }
    void largeRetouchEndToEndLatency(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({4096,3072},pool);QImage image(source.size(),QImage::Format_RGBA8888);for(int y=0;y<image.height();++y){auto *row=image.scanLine(y);for(int x=0;x<image.width();++x){row[x*4]=uchar((x*7+y*3)%180+40);row[x*4+1]=uchar((x+y*11)%160+50);row[x*4+2]=uchar((x*5+y)%170+60);row[x*4+3]=255;}}source.layers.front().pixels=TiledImage::fromImage(image,pool);image={};
        source.layers.front().properties[s("styles")]=QJsonObject{{s("dropShadow"),QJsonObject{{s("enabled"),true},{s("size"),12},{s("distance"),8},{s("color"),s("#000000")},{s("opacity"),.5}}}};
        if(qEnvironmentVariableIsSet("COMPOSITOR_RETOUCH_PARTIAL_SCOPE")){QImage overlay(128,128,QImage::Format_RGBA8888);overlay.fill(Qt::blue);source.layers.push_back(Layer{baseLayer(s("raster"),s("Excluded above")),TiledImage::fromImage(overlay,pool),{}});}auto document=std::make_shared<Document>(source);Scheduler jobs;CanvasView view(document);view.scheduler=&jobs;view.resize(1000,720);view.show();view.fit();view.changeTool(s("spotHeal"));view.diameter=qEnvironmentVariableIntValue("COMPOSITOR_RETOUCH_LARGE_BRUSH")?512:256;QTRY_VERIFY_WITH_TIMEOUT(view.effectsReady()&&jobs.pending()==0,30000);QString failure;view.error=[&](const QString &message){failure=message;};QElapsedTimer elapsed;elapsed.start();double maximumInput=0,firstPublish=-1;view.retouchPress({1600,1400},{});
        for(int i=1;i<=60;++i){QElapsedTimer input;input.start();view.retouchTo({1600.+i*6,1400.+(i%7)*2});maximumInput=std::max(maximumInput,input.nsecsElapsed()/1e6);if(!qEnvironmentVariableIsSet("COMPOSITOR_RETOUCH_BURST"))QTest::qWait(8);if(firstPublish<0&&view.property("retouchPublished").toInt()>0)firstPublish=elapsed.nsecsElapsed()/1e6;}
        const double releaseMs=elapsed.nsecsElapsed()/1e6;view.finishRetouch();QTRY_VERIFY_WITH_TIMEOUT(!document->inTransaction(),30000);const double finishMs=elapsed.nsecsElapsed()/1e6;QTRY_VERIFY_WITH_TIMEOUT(view.effectsReady()&&jobs.pending()==0,30000);const double displayedMs=elapsed.nsecsElapsed()/1e6;QVERIFY2(failure.isEmpty(),qPrintable(failure));
        QJsonObject result{{s("firstPublishMs"),firstPublish},{s("releaseMs"),releaseMs},{s("finishMs"),finishMs},{s("displayedMs"),displayedMs},{s("maximumInputMs"),maximumInput},{s("peakQueue"),view.property("retouchPeakQueue").toInt()},{s("peakQueueMs"),view.property("retouchPeakQueueMs").toDouble()},{s("peakWorkMs"),view.property("retouchPeakWorkMs").toDouble()},{s("published"),view.property("retouchPublished").toInt()},{s("sourceReused"),view.property("retouchReusedSource").toBool()},{s("sourceTotalMs"),view.property("sourceTotalMs").toDouble()},{s("sourcePublishMs"),view.property("sourcePublishMs").toDouble()},{s("pixels"),QString::fromLatin1(document->snapshot().find(document->snapshot().activeId())->pixels.pixelHash().toHex())}};qInfo().noquote()<<QJsonDocument(result).toJson(QJsonDocument::Compact);const auto path=qEnvironmentVariable("COMPOSITOR_RETOUCH_OUTPUT");if(!path.isEmpty()){QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(result).toJson());}QVERIFY(document->undo());QVERIFY(!document->canUndo());
    }
    void retouchStrokePixelOracle(){
        const auto output=qEnvironmentVariable("COMPOSITOR_RETOUCH_OUTPUT"),baseline=qEnvironmentVariable("COMPOSITOR_RETOUCH_BASELINE");QJsonObject expected;if(!baseline.isEmpty()){QFile file(baseline);QVERIFY(file.open(QIODevice::ReadOnly));expected=QJsonDocument::fromJson(file.readAll()).object();}QJsonObject report;
        for(const auto &kind:{s("spotHeal"),s("heal"),s("clone")}){
            auto pool=std::make_shared<PagePool>();auto source=blankDocument({1200,900},pool);QImage image(1200,900,QImage::Format_RGBA8888);for(int y=0;y<image.height();++y){auto *row=image.scanLine(y);for(int x=0;x<image.width();++x){row[x*4]=uchar((x*13+y*7)%160+50);row[x*4+1]=uchar((x*3+y*11)%150+60);row[x*4+2]=uchar((x*5+y*2)%140+70);row[x*4+3]=uchar(160+(x+y)%96);}}
            Layer layer{baseLayer(s("raster"),s("Synthetic retouch")),TiledImage::fromImage(image,pool),{}};layer.properties[s("x")]=.25;layer.properties[s("y")]=.5;layer.properties[s("rotation")]=3;source.layers.push_back(layer);source.properties[s("activeId")]=layer.id();source.selectedLayers={layer.id()};auto document=std::make_shared<Document>(source);CanvasView view(document);view.tool=kind;view.diameter=kind==s("spotHeal")?384:128;view.hardness=.6;view.opacity=.8;view.brushProfile.flow=.75;view.selection=Selection(300,220,600,500);view.retouchSource_={250,240};QString failure;view.error=[&](const QString &message){failure=message;};
            QElapsedTimer clock;clock.start();QVERIFY(view.retouchPress({480,420},{}));for(int i=1;i<=18;++i)view.retouchTo({480.+i*8,420.+(i%5)*3});view.finishRetouch();const double elapsed=clock.nsecsElapsed()/1e6;QVERIFY2(failure.isEmpty(),qPrintable(failure));QVERIFY(!document->inTransaction());const auto *result=document->snapshot().find(document->snapshot().activeId());QVERIFY(result);const auto hash=QString::fromLatin1(result->pixels.pixelHash().toHex());report[kind]=QJsonObject{{s("milliseconds"),elapsed},{s("hash"),hash},{s("sourceTiles"),view.property("retouchSourceTiles").toInt()}};qInfo().noquote()<<kind<<elapsed<<hash;if(expected.contains(kind))QCOMPARE(hash,expected.value(kind).toObject().value(s("hash")).toString());QVERIFY(document->snapshot().find(layer.id())->pixels.sameContent(layer.pixels));QVERIFY(document->undo());QCOMPARE(document->snapshot().layers.size(),source.layers.size());
        }
        if(!output.isEmpty()){QFile file(output);QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(report).toJson());}
    }
    void spotHealingCursorAndCancellationStayResponsive(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({320,240},pool);QImage image(320,240,QImage::Format_RGBA8888);image.fill(QColor(180,180,180));QPainter painter(&image);painter.fillRect(98,88,4,4,Qt::black);painter.end();source.layers.front().pixels=TiledImage::fromImage(image,pool);auto document=std::make_shared<Document>(source);Scheduler jobs(nullptr,1);CanvasView view(document);view.scheduler=&jobs;view.resize(600,400);view.show();view.actualSize();view.changeTool(s("spotHeal"));view.diameter=20;QTRY_VERIFY_WITH_TIMEOUT(view.effectsReady()&&jobs.pending()==0,5000);auto *surface=view.findChild<QWidget *>(s("native-gpu-surface"));QVERIFY(surface);
        auto release=std::make_shared<std::atomic_bool>(false);jobs.submit(s("test-blocker"),s("test-blocker"),0,[release](const Scheduler::Cancellation &cancel)->QVariant{while(!release->load()&&!cancel->load())QThread::msleep(1);return true;},[](const Scheduler::Result &){},Scheduler::Priority::Interactive);
        QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,screen(view,{100,90}));QTest::qWait(50);const auto frames=surface->property("presentedFrames").toULongLong();QMouseEvent move(QEvent::MouseMove,screen(view,{120,100}),view.mapToGlobal(screen(view,{120,100})),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QElapsedTimer clock;clock.start();QCoreApplication::sendEvent(&view,&move);const auto inputMs=clock.nsecsElapsed()/1e6;QTest::qWait(40);QVERIFY(surface->property("presentedFrames").toULongLong()>frames);QVERIFY(document->inTransaction());QVERIFY(inputMs<50);qInfo()<<"RETOUCH_INPUT_MS"<<inputMs;
        QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,screen(view,{120,100}));release->store(true);QTRY_VERIFY_WITH_TIMEOUT(!document->inTransaction()&&jobs.pending()==0,5000);QVERIFY(view.effectsReady());QVERIFY(document->canUndo());QVERIFY(document->undo());QVERIFY(!document->canUndo());QCOMPARE(document->snapshot().layers.size(),source.layers.size());QVERIFY(document->snapshot().layers.front().pixels.sameContent(source.layers.front().pixels));
        release->store(false);jobs.submit(s("test-blocker"),s("test-blocker"),0,[release](const Scheduler::Cancellation &cancel)->QVariant{while(!release->load()&&!cancel->load())QThread::msleep(1);return true;},[](const Scheduler::Result &){},Scheduler::Priority::Interactive);QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,screen(view,{100,90}));view.cancelGesture();release->store(true);QTRY_COMPARE_WITH_TIMEOUT(jobs.pending(),0,5000);QVERIFY(!document->inTransaction());QVERIFY(!document->canUndo());QCOMPARE(document->snapshot().layers.size(),source.layers.size());QVERIFY(document->snapshot().layers.front().pixels.sameContent(source.layers.front().pixels));
    }
    void initTestCase(){QFontDatabase::addApplicationFont(QDir(qEnvironmentVariable("WINDIR")).filePath(s("Fonts/arial.ttf")));}
    void deformationCommitCancelAndReload(){
        auto state=blankDocument({180,140},std::make_shared<PagePool>());QImage pixels(40,32,QImage::Format_RGBA8888);pixels.fill(Qt::red);state.layers[0].pixels=TiledImage::fromImage(pixels,std::make_shared<PagePool>());state.layers[0].properties[s("x")]=30;state.layers[0].properties[s("y")]=25;const auto id=state.activeId();auto document=std::make_shared<Document>(state);CanvasView view(document);view.resize(500,400);view.show();view.actualSize();
        view.beginTransformSession();view.setTransformMode(s("perspective"));QCOMPARE(view.deformationControls_.size(),4);view.deformationControls_[0]+=QPointF(6,0);view.previewDeformation();QTest::keyClick(&view,Qt::Key_Escape);QCOMPARE(document->snapshot().find(id)->pixels.pixelHash(),state.layers[0].pixels.pixelHash());QVERIFY(!document->canUndo());
        view.beginTransformSession();view.setTransformMode(s("warp"));QCOMPARE(view.deformationControls_.size(),9);const auto center=view.deformationControls_[4];QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,screen(view,center));QTest::mouseMove(&view,screen(view,center+QPointF(6,-3)));QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,screen(view,center+QPointF(6,-3)));QCOMPARE(view.deformationControls_[4],center+QPointF(6,-3));view.finishTransformSession();QVERIFY(!document->inTransaction());QVERIFY(document->canUndo());QTemporaryDir directory;const auto path=directory.filePath(s("deformed.comp"));ProjectStore::save(path,document->snapshot());const auto loaded=ProjectStore::load(path,std::make_shared<PagePool>());QCOMPARE(loaded.find(id)->pixels.pixelHash(),document->snapshot().find(id)->pixels.pixelHash());QVERIFY(document->undo());QCOMPARE(document->snapshot().find(id)->pixels.pixelHash(),state.layers[0].pixels.pixelHash());QVERIFY(!document->canUndo());
        view.setSelection(Selection(35,30,20,16));const auto selected=view.selection.bounds();view.beginSelectionTransform();view.applyTransformValues(10,5,100,100,0);view.finishTransformSession();QCOMPARE(view.selection.bounds().topLeft(),selected.topLeft()+QPoint(10,5));QVERIFY(document->undo());QCOMPARE(view.selection.bounds(),selected);QCOMPARE(document->snapshot().find(id)->pixels.pixelHash(),state.layers[0].pixels.pixelHash());
    }
    void selectionHistoryAndQuickMask(){
        auto document=std::make_shared<Document>(blankDocument({160,120},std::make_shared<PagePool>()));CanvasView view(document);view.resize(500,400);view.show();view.actualSize();view.setSelection(Selection(20,20,60,40));QVERIFY(!document->dirty());view.modifySelection(s("invert"));QVERIFY(document->undo());QCOMPARE(view.selection.bounds(),QRect(20,20,60,40));QVERIFY(document->redo());QCOMPARE(view.selection.region({40,40,1,1}).pixelColor(0,0).alpha(),0);QVERIFY(document->undo());view.toggleQuickMask();QVERIFY(view.quickMask);view.color=Qt::black;view.selectionHardness=1;QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen(view,{40,40}));QCOMPARE(view.selection.region({40,40,1,1}).pixelColor(0,0).alpha(),0);view.toggleQuickMask();QVERIFY(!view.quickMask);QVERIFY(document->undo());QVERIFY(view.selection.region({40,40,1,1}).pixelColor(0,0).alpha()>200);QVERIFY(!document->dirty());
    }
    void transformMenuCommitsAndCancels(){
        auto source=textFixture();const auto id=source.layers.back().id();source.properties[s("activeId")]=id;source.selectedLayers={id};auto document=std::make_shared<Document>(source);CanvasView view(document);view.resize(850,600);view.show();view.actualSize();
        auto rotate=[&]{bool opened=false;QTimer::singleShot(0,&view,[&]{auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());if(!menu)return;opened=true;for(auto *action:menu->actions())if(action->data()==s("cw")){menu->setActiveAction(action);QTest::keyClick(menu,Qt::Key_Return);return;}menu->close();});QContextMenuEvent event(QContextMenuEvent::Mouse,{300,250},view.mapToGlobal(QPoint(300,250)));QCoreApplication::sendEvent(&view,&event);QVERIFY(opened);};
        view.beginTransformSession();QVERIFY(document->inTransaction());rotate();QVERIFY(document->inTransaction());QCOMPARE(document->snapshot().find(id)->properties.value(s("rotation")).toDouble(),110.);QTest::keyClick(&view,Qt::Key_Escape);QCOMPARE(document->snapshot().find(id)->properties,source.layers.back().properties);QVERIFY(!document->canUndo());
        view.beginTransformSession();rotate();QTest::keyClick(&view,Qt::Key_Return);QVERIFY(!document->inTransaction());QVERIFY(document->undo());QCOMPARE(document->snapshot().find(id)->properties,source.layers.back().properties);
    }
    void manualSelectionToolsAndCancel(){
        auto document=std::make_shared<Document>(blankDocument({240,180},std::make_shared<PagePool>()));CanvasView view(document);view.resize(600,400);view.show();view.actualSize();
        view.changeTool(s("ellipseSelect"));QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,screen(view,{20,20}));QTest::mouseMove(&view,screen(view,{100,80}));QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,screen(view,{100,80}));
        QVERIFY(!view.selection.isEmpty());QVERIFY(view.selection.region({50,40,1,1}).pixelColor(0,0).alpha()>200);QCOMPARE(view.selection.region({20,20,1,1}).pixelColor(0,0).alpha(),0);
        const auto bounds=view.selection.bounds();QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,screen(view,{130,100}));QTest::mouseMove(&view,screen(view,{160,140}));QTest::keyClick(&view,Qt::Key_Escape);QCOMPARE(view.selection.bounds(),bounds);
        view.changeTool(s("polygonLasso"));for(QPointF p:{QPointF(20,20),QPointF(100,20),QPointF(60,90)})QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen(view,p));QTest::keyClick(&view,Qt::Key_Return);QVERIFY(!view.polygonSelecting_);QVERIFY(view.selection.region({60,40,1,1}).pixelColor(0,0).alpha()>200);
        view.modifySelection(s("invert"));QCOMPARE(view.selection.region({60,40,1,1}).pixelColor(0,0).alpha(),0);
    }
    void clonePreservesSourceAndUndo(){
        auto source=blankDocument({240,180},std::make_shared<PagePool>());QImage image(240,180,QImage::Format_RGBA8888);image.fill(Qt::white);QPainter painter(&image);painter.fillRect(20,20,40,40,Qt::red);painter.end();Layer layer{baseLayer(s("raster"),s("Source")),TiledImage::fromImage(image,std::make_shared<PagePool>()),{}};const auto id=layer.id();source.layers.push_back(layer);source.properties[s("activeId")]=id;source.selectedLayers={id};
        auto document=std::make_shared<Document>(source);CanvasView view(document);view.resize(600,400);view.show();view.actualSize();view.changeTool(s("clone"));view.diameter=20;view.hardness=1;view.opacity=1;
        QTest::mouseClick(&view,Qt::LeftButton,Qt::AltModifier,screen(view,{40,40}));QVERIFY(view.retouchSource_);QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen(view,{140,100}));
        QVERIFY(!document->inTransaction());QCOMPARE(document->snapshot().layers.size(),source.layers.size()+1);const auto *result=document->snapshot().find(document->snapshot().activeId());QVERIFY(result);QCOMPARE(result->pixels.pixel(140,100),QColor(Qt::red));QCOMPARE(document->snapshot().find(id)->pixels.pixelHash(),layer.pixels.pixelHash());QVERIFY(document->undo());QCOMPARE(document->snapshot().layers.size(),source.layers.size());
    }
    void spotHealingAndSelectionBoundary(){
        auto source=blankDocument({240,180},std::make_shared<PagePool>());QImage image(240,180,QImage::Format_RGBA8888);image.fill(QColor(180,180,180));QPainter painter(&image);painter.fillRect(98,88,4,4,Qt::black);painter.end();Layer layer{baseLayer(s("raster"),s("Dust")),TiledImage::fromImage(image,std::make_shared<PagePool>()),{}};const auto id=layer.id();source.layers.push_back(layer);source.properties[s("activeId")]=id;source.selectedLayers={id};
        auto document=std::make_shared<Document>(source);CanvasView view(document);view.resize(600,400);view.show();view.actualSize();view.changeTool(s("spotHeal"));view.diameter=20;view.selection=Selection(100,80,20,20);
        QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,screen(view,{100,90}));QVERIFY(!document->inTransaction());const auto *result=document->snapshot().find(document->snapshot().activeId());QVERIFY(result);QVERIFY(result->pixels.pixel(100,90).red()>150);QCOMPARE(result->pixels.pixel(99,90).alpha(),0);QCOMPARE(document->snapshot().find(id)->pixels.pixelHash(),layer.pixels.pixelHash());QVERIFY(document->undo());QCOMPARE(document->snapshot().layers.size(),source.layers.size());
    }
    void textEditorDrawsOneCaret(){
        auto source=textFixture();auto &properties=source.layers.back().properties;
        properties[s("text")]=QStringLiteral("物、建筑\n节奏、红色\n。");properties[s("fontSize")]=32;properties[s("lineHeight")]=1.6;properties[s("color")]=s("#000000");
        properties[s("rotation")]=0;properties[s("scale")]=1;properties[s("scaleY")]=1;
        auto document=std::make_shared<Document>(source);CanvasView view(document);view.resize(850,600);view.show();view.actualSize();view.showTransform=false;
        QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,screen(view,layerTransform(properties).map(QPointF(30,30))));
        auto *editor=view.textEditor();QVERIFY(editor);QTRY_VERIFY(editor->hasFocus());
        for(int position:{1,7,12}){
            auto cursor=editor->textCursor();cursor.setPosition(position);editor->setTextCursor(cursor);
            const double scale=textFontScale(properties);auto caret=textCursorGeometry(properties).at(position);caret=QRectF(caret.topLeft()/scale,caret.size()/scale);caret.setWidth(1);const auto expected=caret.adjusted(-2,-2,2,2);
            QImage image(editor->viewport()->size(),QImage::Format_ARGB32_Premultiplied);image.fill(Qt::white);QPainter painter(&image);editor->viewport()->render(&painter,QPoint(),QRegion(),QWidget::DrawChildren);painter.end();
            int inside=0,outside=0;for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){if(qGray(image.pixel(x,y))<180){if(expected.contains(QPointF(x,y)))++inside;else ++outside;}}
            const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())image.save(QDir(evidence).filePath(s("caret-")+QString::number(position)+s(".png")));
            QVERIFY(inside>5);QCOMPARE(outside,0);
        }
        view.finishText(false);
    }
    void textFrameMoveDoubleClickAndCommit(){
        auto original=textFixture();const auto text=original.layers.back();const auto id=text.id();auto document=std::make_shared<Document>(original);CanvasView view(document);view.resize(850,600);view.show();view.actualSize();view.autoSelect=true;view.showTransform=false;view.snappingEnabled=false;QString movementError;view.error=[&](const QString &message){movementError=message;};
        const auto blank=screen(view,layerTransform(text.properties).map(QPointF(190,100)));
        QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,blank);QCOMPARE(document->snapshot().activeId(),id);QVERIFY(!document->canUndo());
        QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,blank);QTest::mouseMove(&view,blank+QPoint(24,16));QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,blank+QPoint(24,16));
        QVERIFY2(movementError.isEmpty(),qPrintable(movementError));QCOMPARE(document->snapshot().find(id)->properties.value(s("x")).toDouble(),174.);QVERIFY(document->undo());QVERIFY(!document->canUndo());
        QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,blank);QTest::mouseMove(&view,blank+QPoint(1,1));QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,blank+QPoint(1,1));QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,blank);
        auto *editor=view.textEditor();QVERIFY(editor);QCOMPARE(view.tool,s("text"));QVERIFY(!editor->textCursor().hasSelection());QCOMPARE(document->snapshot().find(id)->properties.value(s("x")),text.properties.value(s("x")));
        const auto foreground=view.color,background=view.backgroundColor;QTest::keyClicks(editor,s("xd"));QCOMPARE(view.color,foreground);QCOMPARE(view.backgroundColor,background);QTest::keyClick(editor,Qt::Key_Escape);
        QVERIFY(!view.textEditor());QVERIFY(document->snapshot().find(id)->properties.value(s("text")).toString().endsWith(s("xd")));QCOMPARE(document->snapshot().layers.size(),size_t(2));QVERIFY(document->undo());QCOMPARE(document->snapshot().find(id)->properties,text.properties);
        view.changeTool(s("move"));QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,blank);QVERIFY(view.textEditor());view.textEditor()->setPlainText(s("cancel me"));view.findChild<QPushButton *>(s("text-cancel"))->click();QCOMPARE(document->snapshot().find(id)->properties,text.properties);
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);view.changeTool(s("move"));QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,blank);QVERIFY(view.textEditor());view.textEditor()->setPlainText(s("commit on tool switch"));view.changeTool(s("brush"));QVERIFY(!view.textEditor());QCOMPARE(document->snapshot().find(id)->properties.value(s("text")).toString(),s("commit on tool switch"));QVERIFY(document->undo());QVERIFY(!document->canUndo());
    }
    void overlappingAndLockedText(){
        auto source=textFixture();const auto textId=source.layers.back().id();const auto point=layerTransform(source.layers.back().properties).map(QPointF(180,90));QImage pixels(40,40,QImage::Format_ARGB32_Premultiplied);pixels.fill(Qt::red);Layer cover{baseLayer(s("raster"),s("Cover")),TiledImage::fromImage(pixels,std::make_shared<PagePool>()),{}};cover.properties[s("x")]=point.x()-20;cover.properties[s("y")]=point.y()-20;source.layers.push_back(cover);
        auto document=std::make_shared<Document>(source);CanvasView view(document);view.resize(850,600);view.show();view.actualSize();view.autoSelect=true;view.showTransform=false;const auto position=screen(view,point);
        QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,position);QCOMPARE(document->snapshot().activeId(),cover.id());QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,position);QVERIFY(!view.textEditor());
        document->edit(s("Lock text"),[&](Snapshot &state){state.find(cover.id())->properties[s("visible")]=false;state.find(textId)->properties[s("locked")]=true;});QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,position);QVERIFY(!view.textEditor());QVERIFY(!document->inTransaction());
        document->edit(s("Unlock text"),[&](Snapshot &state){state.find(textId)->properties[s("locked")]=false;});view.autoSelect=false;document->selectLayer(source.layers.front().id());QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,position);QCOMPARE(document->snapshot().activeId(),source.layers.front().id());QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,position);QVERIFY(view.textEditor());QCOMPARE(document->snapshot().activeId(),textId);view.finishText(false);
    }
    void swatchHitTestingCancelAndShortcuts(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.show();window.addDocument(blankDocument({300,200},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->setToolColors(QColor(s("#123456")),QColor(s("#abcdef")));auto *swatches=window.findChild<QWidget *>(s("tool-color-squares"));QVERIFY(swatches);
        const auto pick=[&](QPoint point,const QString &title,QColor color,bool accept){bool opened=false;QString actual;QTimer::singleShot(0,&window,[&]{if(auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){opened=true;actual=dialog->windowTitle();dialog->setCurrentColor(color);if(accept)dialog->accept();else dialog->reject();}});QTest::mouseClick(swatches,Qt::LeftButton,Qt::NoModifier,point);QCoreApplication::processEvents();QVERIFY(opened);QCOMPARE(actual,title);};
        pick({26,26},QStringLiteral("前景色"),Qt::red,true);QCOMPARE(view->color,QColor(Qt::red));QCOMPARE(view->backgroundColor,QColor(s("#abcdef")));
        pick({36,38},QStringLiteral("背景色"),Qt::green,true);QCOMPARE(view->color,QColor(Qt::red));QCOMPARE(view->backgroundColor,QColor(Qt::green));
        pick({26,26},QStringLiteral("前景色"),Qt::blue,false);QCOMPARE(view->color,QColor(Qt::red));QCOMPARE(view->backgroundColor,QColor(Qt::green));
        bool unexpected=false;QTimer::singleShot(0,&window,[&]{if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())){unexpected=true;dialog->reject();}});QTest::mouseClick(swatches,Qt::LeftButton,Qt::NoModifier,{42,46});QCoreApplication::processEvents();QVERIFY(!unexpected);
        window.findChild<QToolButton *>(s("tool-colors-swap"))->click();QCOMPARE(view->color,QColor(Qt::green));QCOMPARE(view->backgroundColor,QColor(Qt::red));window.findChild<QToolButton *>(s("tool-colors-default"))->click();QCOMPARE(view->color,QColor(Qt::black));QCOMPARE(view->backgroundColor,QColor(Qt::white));
        auto *field=window.findChild<QLineEdit *>(s("workspace-zoom"));QVERIFY(field);field->setFocus();QTest::keyClicks(field,s("xd"));QCOMPARE(view->color,QColor(Qt::black));QCOMPARE(view->backgroundColor,QColor(Qt::white));
        window.addDocument(blankDocument({200,150},std::make_shared<PagePool>()),false);window.canvas()->setToolColors(Qt::cyan,Qt::yellow);QCOMPARE(view->color,QColor(Qt::cyan));QCOMPARE(view->backgroundColor,QColor(Qt::yellow));
        const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())QVERIFY(swatches->grab().save(QDir(evidence).filePath(s("tool-colors.png"))));
    }
    void foregroundTextAndGradientSources(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.show();window.addDocument(blankDocument({300,200},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->setToolColors(Qt::red,Qt::green);window.rememberChosenColor(Qt::blue,s("text"));view->changeTool(s("text"));QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen(*view,{30,30}));QVERIFY(view->textEditor());QCOMPARE(view->document()->snapshot().layers.back().properties.value(s("color")).toString(),QColor(Qt::red).name());view->textEditor()->setPlainText(s("Text"));view->finishText(true);const auto id=view->document()->snapshot().activeId();view->setToolColors(Qt::yellow,Qt::cyan);QCOMPARE(view->document()->snapshot().find(id)->properties.value(s("color")).toString(),QColor(Qt::red).name());
        auto gradient=view->currentGradient();gradient[s("start")]=QJsonObject{{s("x"),0},{s("y"),0}};gradient[s("end")]=QJsonObject{{s("x"),200},{s("y"),0}};view->applyGradientSettings(gradient,.7);const auto fixed=view->gradientDefaults;view->setToolColors(Qt::blue,Qt::red);QCOMPARE(view->currentGradient(),fixed);
        QString source=s("custom");QTimer::singleShot(0,&window,[]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->findChild<QToolButton *>(s("gradient-preset-1"))->click();dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();});
        const auto result=editFill(&window,{{s("kind"),s("gradient")},{s("gradient"),gradient}},QSizeF(300,200),false,{},Qt::yellow,true,&source);QVERIFY(result);QCOMPARE(result->value(s("gradient")).toObject().value(s("stops")).toArray().first().toObject().value(s("color")).toString(),QColor(Qt::blue).name());QCOMPARE(source,s("foreground-background"));QCOMPARE(result->value(s("gradient")).toObject().value(s("stops")).toArray().last().toObject().value(s("color")).toString(),QColor(Qt::red).name());
        view->applyGradientSettings(result->value(s("gradient")).toObject(),1);view->gradientColorSource=source;view->setToolColors(Qt::magenta,Qt::cyan);auto stops=view->currentGradient().value(s("stops")).toArray();QCOMPARE(stops.first().toObject().value(s("color")).toString(),QColor(Qt::magenta).name());QCOMPARE(stops.last().toObject().value(s("color")).toString(),QColor(Qt::cyan).name());
        window.findChild<QAction *>(s("addMask"))->trigger();QTRY_VERIFY(view->maskTarget);stops=view->currentGradient().value(s("stops")).toArray();QCOMPARE(stops.first().toObject().value(s("color")).toString(),s("#000000"));view->setToolColors(Qt::white,Qt::black);view->setMaskTarget(false);QCOMPARE(view->color,QColor(Qt::magenta));QCOMPARE(view->backgroundColor,QColor(Qt::cyan));
    }
    void gradientToolbarAndPersistence(){
        QTemporaryDir profile;
        {
            MainWindow window(nullptr,profile.path());window.show();window.addDocument(blankDocument({160,120},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->setToolColors(Qt::red,Qt::blue);view->changeTool(s("gradient"));
            auto *preset=window.findChild<QComboBox *>(s("tool-gradient-preset"));QVERIFY(preset);QVERIFY(QMetaObject::invokeMethod(preset,"activated",Q_ARG(int,1)));QCOMPARE(view->gradientColorSource,s("foreground-background"));
            view->setToolColors(Qt::yellow,Qt::cyan);auto stops=view->currentGradient().value(s("stops")).toArray();QCOMPARE(stops.last().toObject().value(s("color")).toString(),QColor(Qt::cyan).name());
            auto *type=window.findChild<QComboBox *>(s("tool-gradient-type"));QVERIFY(type);type->setCurrentIndex(1);QVERIFY(QMetaObject::invokeMethod(type,"activated",Q_ARG(int,1)));QCOMPARE(view->gradientColorSource,s("foreground-background"));
            QVERIFY(QMetaObject::invokeMethod(preset,"activated",Q_ARG(int,2)));view->setToolColors(Qt::green,Qt::red);stops=view->currentGradient().value(s("stops")).toArray();QCOMPARE(stops.last().toObject().value(s("color")).toString(),QColor(Qt::green).name());QCOMPARE(stops.last().toObject().value(s("opacity")).toInt(),0);
            QVERIFY(window.close());
        }
        MainWindow restored(nullptr,profile.path());restored.addDocument(blankDocument({160,120},std::make_shared<PagePool>()),false);auto *view=restored.canvas();QCOMPARE(view->gradientColorSource,s("foreground-transparent"));QCOMPARE(view->color,QColor(Qt::green));view->setToolColors(Qt::magenta,Qt::blue);const auto stops=view->currentGradient().value(s("stops")).toArray();QCOMPARE(stops.first().toObject().value(s("color")).toString(),QColor(Qt::magenta).name());QCOMPARE(stops.last().toObject().value(s("opacity")).toInt(),0);
    }
};
QTEST_MAIN(TextColorInteractionTests)
#include "text-color-interaction-tests.moc"
