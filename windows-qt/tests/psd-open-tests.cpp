#include "interop/psd-store.h"
#include "render/compositor.h"
#include "render/cancellation.h"
#include "domain/shapes.h"
#include "render/effects.h"
#include "ui/main-window.h"
#include <QElapsedTimer>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDir>
#include <QtTest>
#include <QLineEdit>
#include <QTreeWidget>
#include <QScrollArea>
#include <QAction>
#include <QtConcurrent>
#include "persistence/project-store.h"
using namespace compositor;
static QString s(const char *v){return QString::fromLatin1(v);}
class PsdOpenTests:public QObject {
    Q_OBJECT
private slots:
    void fallbackAndCancellation(){
        auto snapshot=blankDocument({64,64},std::make_shared<PagePool>());auto properties=baseLayer(s("shape"),s("vector"));properties[s("shape")]=shapeSettings(s("ellipse"),{40,30},s("#cb4721"));properties[s("x")]=12;properties[s("y")]=9;snapshot.layers.push_back({properties,{},{}});SourcePresentationStats stats;const auto actual=renderPresentationSource(snapshot,std::make_shared<PagePool>(),{},&stats);const auto expected=renderTiled(snapshot,QRect({},snapshot.size()),std::make_shared<PagePool>());QVERIFY(!stats.reused);QCOMPARE(actual.region(QRect({},snapshot.size())),expected.region(QRect({},snapshot.size())));QVERIFY_EXCEPTION_THROWN(renderPresentationSource(snapshot,std::make_shared<PagePool>(),[]{return true;}),std::runtime_error);
    }
    void globalLayerFallback(){
        auto before=blankDocument({80,70},std::make_shared<PagePool>());auto p=baseLayer(s("fill"),s("Fill"));p[s("width")]=80;p[s("height")]=70;p[s("fill")]=QJsonObject{{s("kind"),s("solid")},{s("color"),s("#bb2211")},{s("alpha"),1}};before.layers.push_back({p,{},{}});const auto pixels=renderPresentationSource(before,std::make_shared<PagePool>());auto after=before;after.layers.back().properties[s("visible")]=false;SourcePresentationStats stats;const auto actual=renderPresentationSource(after,std::make_shared<PagePool>(),{},&stats,&before,&pixels);QVERIFY(!stats.incremental);QCOMPARE(actual.region(QRect({},after.size())),renderTiled(after,QRect({},after.size()),std::make_shared<PagePool>()).region(QRect({},after.size())));
    }
    void concurrentPages(){
        auto pool=std::make_shared<PagePool>(2LL*1024*1024,64LL*1024*1024);std::vector<TiledImage> images;std::vector<QByteArray> hashes;
        for(int i=0;i<4;++i){QImage image(768,512,QImage::Format_RGBA8888);image.fill(QColor(20+i*40,70,170,180));images.push_back(TiledImage::fromImage(image,pool));hashes.push_back(images.back().pixelHash());}
        std::vector<QFuture<bool>> workers;for(int i=0;i<4;++i)workers.push_back(QtConcurrent::run([&,i]{for(int j=0;j<12;++j){if(images[i].pixelHash()!=hashes[i])return false;auto copy=images[i];copy.setPixel(j,j,Qt::red);if(images[i].pixelHash()!=hashes[i])return false;}return true;}));for(auto &worker:workers)QVERIFY(worker.result());QVERIFY(pool->stats().resident<=2LL*1024*1024);
    }
    void propertyFlow(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1440,920);window.show();auto snapshot=blankDocument({3508,4961},std::make_shared<PagePool>());
        for(int i=0;i<80;++i){auto p=baseLayer(s("raster"),QString::number(i));p[s("x")]=50+i*20;p[s("y")]=200;QImage ink(64,64,QImage::Format_RGBA8888);ink.fill(QColor(170,60,30));snapshot.layers.push_back({p,TiledImage::fromImage(ink,std::make_shared<PagePool>()),{}});}snapshot.properties[s("activeId")]=snapshot.layers.back().id();window.addDocument(snapshot,false);auto *view=window.canvas();QVERIFY(view);QTRY_VERIFY_WITH_TIMEOUT(view->effectsReady(),60000);QTRY_COMPARE_WITH_TIMEOUT(view->scheduler->pending(),0,60000);
        // Compare at native scale so the initial viewport and the post-undo
        // full source do not use different fractional downsampling filters.
        view->setZoom(1.,view->rect().center());view->centerDocumentPoint({1630,232});
        QTRY_COMPARE_WITH_TIMEOUT(view->scheduler->pending(),0,60000);
        const int builds=window.property("layerTreeBuilds").toInt();for(int i=0;i<15;++i)window.refresh();QCOMPARE(window.property("layerTreeBuilds").toInt(),builds);
        auto *inspector=window.findChild<QScrollArea *>(s("layer-inspector"));QVERIFY(inspector&&inspector->widget());auto *field=inspector->widget()->findChild<QDoubleSpinBox *>(s("property-opacity"));QVERIFY(field&&field->isVisible());auto *input=field->findChild<QLineEdit *>();QVERIFY(input);const auto before=ProjectStore::metadata(view->document()->snapshot());QTRY_VERIFY_WITH_TIMEOUT(!view->interacting(),5000);
        QTRY_COMPARE_WITH_TIMEOUT(view->property("displayedContentVisual").toULongLong(),view->document()->visualRevision(),10000);
        const auto beforePixels=view->grab().toImage();const auto start=QPointF(input->width()/2.,input->height()/2.);double worst=0,total=0;int shownUpdates=0;quint64 lastShown=view->property("displayedContentVisual").toULongLong();
        const auto send=[&](QEvent::Type type,QPointF at,Qt::MouseButtons buttons){QMouseEvent e(type,at,input->mapToGlobal(at.toPoint()),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,buttons,Qt::NoModifier);QElapsedTimer timer;timer.start();QApplication::sendEvent(input,&e);const auto ms=timer.nsecsElapsed()/1e6;worst=std::max(worst,ms);total+=ms;};
        send(QEvent::MouseButtonPress,start,Qt::LeftButton);for(int i=1;i<=40;++i){send(QEvent::MouseMove,start-QPointF(i,0),Qt::LeftButton);QTest::qWait(10);view->repaint();const auto shown=view->property("displayedContentVisual").toULongLong();if(shown!=lastShown)++shownUpdates;lastShown=shown;}QVERIFY(view->document()->inTransaction());QCOMPARE(window.property("layerTreeBuilds").toInt(),builds);QElapsedTimer finalPresentation;finalPresentation.start();send(QEvent::MouseButtonRelease,start-QPointF(40,0),Qt::NoButton);QVERIFY(!view->document()->inTransaction());QCOMPARE(view->document()->snapshot().layers.back().properties.value(s("opacity")).toDouble(),.6);QTRY_VERIFY_WITH_TIMEOUT(view->effectsReady(),5000);view->repaint();QTRY_COMPARE_WITH_TIMEOUT(view->property("displayedContentVisual").toULongLong(),view->document()->visualRevision(),5000);const auto finalPresentationMs=finalPresentation.nsecsElapsed()/1e6;
        QVERIFY(view->document()->undo());window.refresh();QTRY_VERIFY_WITH_TIMEOUT(view->effectsReady()&&!view->interacting(),60000);QCOMPARE(ProjectStore::metadata(view->document()->snapshot()),before);QTRY_COMPARE_WITH_TIMEOUT(view->property("displayedContentVisual").toULongLong(),view->document()->visualRevision(),10000);
        QTRY_COMPARE_WITH_TIMEOUT(view->grab().toImage(),beforePixels,5000);QCOMPARE(window.property("layerTreeBuilds").toInt(),builds);
        // Escape must restore one continuous property transaction.
        send(QEvent::MouseButtonPress,start,Qt::LeftButton);send(QEvent::MouseMove,start-QPointF(15,0),Qt::LeftButton);QTest::keyClick(input,Qt::Key_Escape);QVERIFY(!view->document()->inTransaction());QCOMPARE(ProjectStore::metadata(view->document()->snapshot()),before);
        const auto output=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!output.isEmpty()){QVERIFY(QDir().mkpath(output));window.grab().save(output+s("/property-flow.png"));QFile file(output+s("/property-flow.json"));QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(QJsonObject{{s("maxInputMs"),worst},{s("meanInputMs"),total/42},{s("finalPresentationMs"),finalPresentationMs},{s("layers"),81},{s("previewUpdates"),shownUpdates},{s("inputSamples"),40},{s("treeRebuilt"),window.property("layerTreeBuilds").toInt()!=builds}}).toJson());}QVERIFY(worst<100);QVERIFY(shownUpdates>=20);QVERIFY(finalPresentationMs<1000);
    }
    void firstViewStages(){
        const auto path=qEnvironmentVariable("COMPOSITOR_ZOOM_PSD"),directory=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(path.isEmpty()||directory.isEmpty())QSKIP("Optional real-file benchmark: set COMPOSITOR_ZOOM_PSD and COMPOSITOR_TEST_EVIDENCE");QVERIFY(QDir().mkpath(directory));
        const auto stats=[](const PagePool::Stats &value){return QJsonObject{{s("residentBytes"),double(value.resident)},{s("diskBytes"),double(value.disk)},{s("pages"),value.pages},{s("pendingDeletes"),value.pendingDeletes}};};
        QJsonObject report;const auto save=[&]{QFile file(directory+s("/first-view-stages.json"));return file.open(QIODevice::WriteOnly)&&file.write(QJsonDocument(report).toJson())>0;};
        auto pool=std::make_shared<PagePool>();QElapsedTimer timer;QJsonArray progress;timer.start();
        const auto imported=PsdStore::load(path,pool,{},{},[&](int percent){progress.append(QJsonObject{{s("percent"),percent},{s("elapsedMs"),timer.nsecsElapsed()/1e6}});},false,false,false);
        report[s("loadMs")]=timer.nsecsElapsed()/1e6;report[s("importProgress")]=progress;report[s("poolAfterLoad")]=stats(pool->stats());report[s("globalPoolAfterLoad")]=stats(PagePool::globalStats());
        const auto &snapshot=imported.snapshot;const double density=.178875;report[s("density")]=density;report[s("canvasWidth")]=snapshot.size().width();report[s("canvasHeight")]=snapshot.size().height();report[s("layers")]=int(snapshot.layers.size());QVERIFY(save());
        QJsonArray rows;double nativeSum=0;QElapsedTimer nativeTotal;nativeTotal.start();
        for(size_t index=0;index<snapshot.layers.size();++index){const auto &layer=snapshot.layers[index];if(!layerIsRendered(snapshot,layer))continue;
            auto local=layer.properties;local[s("x")]=0;local[s("y")]=0;const int padding=effectPadding(local)+4;const auto bounds=layerTransform(local).mapRect(QRectF({},layerSize(layer))).toAlignedRect().adjusted(-padding,-padding,padding,padding);
            timer.restart();const auto ink=nativeLayerSurface(layer,density);const double elapsed=timer.nsecsElapsed()/1e6;nativeSum+=elapsed;
            rows.append(QJsonObject{{s("index"),int(index)},{s("type"),layer.type()},{s("ms"),elapsed},{s("area"),double(qint64(bounds.width())*bounds.height())},{s("hasPixels"),!layer.pixels.isNull()},{s("hasMask"),!layer.mask.isNull()},{s("maskEnabled"),!layer.mask.isNull()&&layer.properties.value(s("mask")).toObject().value(s("enabled")).toBool(true)},{s("gamma"),layer.properties.value(s("textBlendGamma")).toDouble()},{s("surfaceWidth"),ink.pixels.width()},{s("surfaceHeight"),ink.pixels.height()},{s("surfaceBytes"),double(ink.pixels.sizeInBytes())}});
        }
        report[s("nativeTotalMs")]=nativeTotal.nsecsElapsed()/1e6;report[s("nativeSumMs")]=nativeSum;report[s("nativeLayers")]=rows;report[s("poolAfterNative")]=stats(pool->stats());report[s("globalPoolAfterNative")]=stats(PagePool::globalStats());QVERIFY(save());
        timer.restart();const auto pixels=render(snapshot,QRect({},snapshot.size()),density,true,false,true);report[s("warmRenderMs")]=timer.nsecsElapsed()/1e6;QVERIFY(!pixels.isNull());
        report[s("outputWidth")]=pixels.width();report[s("outputHeight")]=pixels.height();report[s("outputHash")]=QString::fromLatin1(QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(pixels.constBits()),pixels.sizeInBytes()),QCryptographicHash::Sha256).toHex());report[s("poolAfterRender")]=stats(pool->stats());report[s("globalPoolAfterRender")]=stats(PagePool::globalStats());QVERIFY(save());
        qInfo("First view: load %.2f ms, native %.2f ms, warm render %.2f ms",report[s("loadMs")].toDouble(),nativeSum,report[s("warmRenderMs")].toDouble());
    }
    void stages(){
        const auto path=qEnvironmentVariable("COMPOSITOR_ZOOM_PSD"),output=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(path.isEmpty()||output.isEmpty())QSKIP("Optional real-file benchmark: set COMPOSITOR_ZOOM_PSD and COMPOSITOR_TEST_EVIDENCE");QVERIFY(QDir().mkpath(output));QJsonArray rows;QElapsedTimer timer;const auto record=[&](const char *stage){const double ms=timer.nsecsElapsed()/1e6;rows.append(QJsonObject{{s("stage"),s(stage)},{s("ms"),ms}});QFile f(output+s("/stages.json"));QVERIFY(f.open(QIODevice::WriteOnly));f.write(QJsonDocument(rows).toJson());qInfo("%s %.2f ms",stage,ms);};
        timer.start();const auto imported=PsdStore::load(path,std::make_shared<PagePool>());record("decode");const auto &snapshot=imported.snapshot;const auto full=QRect({},snapshot.size());QJsonArray layers;for(const auto &layer:snapshot.layers){auto props=layer.properties;const auto x=props.value(s("x")),y=props.value(s("y"));props[s("x")]=0;props[s("y")]=0;const int padding=effectPadding(props)+4;const auto bounds=layerTransform(props).mapRect(QRectF({},layerSize(layer))).toAlignedRect().adjusted(-padding,-padding,padding,padding);layers.append(QJsonObject{{s("name"),props.value(s("name"))},{s("type"),layer.type()},{s("x"),x},{s("y"),y},{s("area"),double(qint64(bounds.width())*bounds.height())},{s("pixels"),!layer.pixels.isNull()},{s("rendered"),layerIsRendered(snapshot,layer)},{s("effects"),effectsEnabled(props)}});}QFile details(output+s("/layers.json"));QVERIFY(details.open(QIODevice::WriteOnly));details.write(QJsonDocument(layers).toJson());details.close();if(qEnvironmentVariableIsSet("COMPOSITOR_INSPECT_ONLY"))return;SourcePresentationStats stats;timer.restart();const auto candidate=renderPresentationSource(snapshot,std::make_shared<PagePool>(),{},&stats);record("optimized-source");rows.append(QJsonObject{{s("reused"),stats.reused},{s("warmMs"),stats.warmMs},{s("composeMs"),stats.composeMs}});timer.restart();const auto reference=renderTiled(snapshot,full,std::make_shared<PagePool>());record("reference-source");double difference=0;int maximum=0;quint64 samples=0;for(int y=0;y<full.height();y+=256){QRect strip(0,y,full.width(),std::min(256,full.height()-y));const auto a=reference.region(strip).convertToFormat(QImage::Format_RGBA8888),b=candidate.region(strip).convertToFormat(QImage::Format_RGBA8888);for(int j=0;j<a.height();++j){const auto *p=a.constScanLine(j),*q=b.constScanLine(j);for(int i=0;i<a.width()*4;++i){const int d=std::abs(int(p[i])-int(q[i]));difference+=d;maximum=std::max(maximum,d);++samples;}}}rows.append(QJsonObject{{s("meanError"),difference/std::max(quint64(1),samples)},{s("maxError"),maximum},{s("layers"),int(snapshot.layers.size())}});QFile f(output+s("/stages.json"));QVERIFY(f.open(QIODevice::WriteOnly));f.write(QJsonDocument(rows).toJson());QCOMPARE(maximum,0);QVERIFY(stats.reused);
        auto edited=snapshot;auto *moving=edited.find(edited.activeId());QVERIFY(moving);moving->properties[s("x")]=moving->properties.value(s("x")).toDouble()+31.375;moving->properties[s("y")]=moving->properties.value(s("y")).toDouble()+17.625;moving->properties[s("opacity")]=.73;
        SourcePresentationStats incremental;timer.restart();const auto updated=renderPresentationSource(edited,std::make_shared<PagePool>(),{},&incremental,&snapshot,&candidate);record("fractional-local-update");QVERIFY(incremental.incremental);timer.restart();const auto fullEdited=renderTiled(edited,full,std::make_shared<PagePool>());record("fractional-reference");
        int editMax=0;for(int y=0;y<full.height();y+=256){const QRect strip(0,y,full.width(),std::min(256,full.height()-y));const auto a=updated.region(strip),b=fullEdited.region(strip);for(int j=0;j<a.height();++j)for(int i=0;i<a.width()*4;++i)editMax=std::max(editMax,std::abs(int(a.constScanLine(j)[i])-int(b.constScanLine(j)[i])));}QCOMPARE(editMax,0);rows.append(QJsonObject{{s("fractionalMaxError"),editMax},{s("incremental"),incremental.incremental}});f.close();QVERIFY(f.open(QIODevice::WriteOnly));f.write(QJsonDocument(rows).toJson());

    }
};
QTEST_MAIN(PsdOpenTests)
#include "psd-open-tests.moc"
