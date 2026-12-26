#include "render/canvas-rgba.h"
#include "render/color-sampler.h"
#include "domain/color-values.h"
#include "fill-ui-reference.h"
#include "render/cancellation.h"
#include "domain/layer-defaults.h"
#include "domain/document.h"
#include "domain/ai-commands.h"
#include "platform/ai-process.h"
#include "platform/ai-installation.h"
#include "persistence/project-store.h"
#include "interop/psd-store.h"
#include "interop/smart-object.h"
#include "interop/smart-warp.h"
#include "render/tone-curve.h"
#include <QTemporaryFile>
#include <QDirIterator>
#include "interop/psd-binary.h"
#include "render/canvas-blur.h"
#include "render/effects.h"
#include "render/gpu-compositor.h"
#include "render/viewport-render.h"
#include "render/text-layout.h"
#include "raster/brush-stroke.h"
#include "raster/tone-brush.h"
#include "raster/liquify.h"
#include "raster/spot-heal.h"
#include "raster/pixel-read-scope.h"
#include "domain/layer-commands.h"
#include "domain/layer-flatten.h"
#include "domain/affine.h"
#include "domain/pixel-commands.h"
#include "domain/quick-adjust.h"
#include "domain/document-geometry.h"
#include "domain/image-resize.h"
#include "domain/guides.h"
#include "domain/snapping.h"
#include "domain/artboards.h"
#include "domain/free-transform.h"
#include "domain/shapes.h"
#include "raster/resample.h"
#include "interop/image-import.h"
#include "interop/png-stream.h"
#include "interop/jpeg-stream.h"
#include "interop/image-export.h"
#include <QSaveFile>
#include "render/filters.h"
#include "render/filtered-raster.h"
#include "render/compositor.h"
#include "render/fills.h"
#include "domain/curves.h"
#include "persistence/recovery-store.h"
#include "jobs/scheduler.h"
#include <QBuffer>
#include <QColorSpace>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QProcess>
#include <QtTest>
#include <thread>
#include <QScopeGuard>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef small
#endif

using namespace compositor;
class CoreTests : public QObject {
    Q_OBJECT
private slots:
    void nativeColorValuesAndLayerSampling(){
        const auto red=pickerLab(QColor(Qt::red));QVERIFY(std::abs(red[0]-54.2917)<.001);QVERIFY(std::abs(red[1]-80.8125)<.001);QVERIFY(std::abs(red[2]-69.8851)<.001);
        for(const auto color:{QColor(Qt::black),QColor(Qt::white),QColor(Qt::red),QColor(31,89,173)}){QCOMPARE(pickerFromLab(pickerLab(color)),color);QCOMPARE(pickerFromCmyk(pickerCmyk(color)),color);}
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({8,8},pool);scene.layers[0].pixels=TiledImage(8,8,pool);scene.layers[0].pixels.setPixel(2,2,QColor(255,0,0));scene.layers[0].pixels.setPixel(3,2,QColor(0,0,255,128));const auto base=scene.activeId();
        const auto average=sampleDocumentColor(scene,{2.9,2.9},3,QStringLiteral("visible"),false);QCOMPARE(average.point,QPoint(2,2));QCOMPARE(average.color,QColor(170,0,85,43));QVERIFY(!sampleDocumentColor(scene,{-0.1,2},1,QStringLiteral("visible"),false).color.isValid());
        auto top=scene.layers[0];top.properties[QStringLiteral("id")]=QStringLiteral("top");top.pixels=TiledImage(8,8,pool);top.pixels.setPixel(2,2,Qt::green);scene.layers.push_back(top);scene.properties[QStringLiteral("activeId")]=base;
        QCOMPARE(sampleDocumentColor(scene,{2,2},1,QStringLiteral("visible"),false).color,QColor(Qt::green));QCOMPARE(sampleDocumentColor(scene,{2,2},1,QStringLiteral("current"),false).color,QColor(Qt::red));QCOMPARE(sampleDocumentColor(scene,{2,2},1,QStringLiteral("below"),false).color,QColor(Qt::red));
        scene.layers[0].mask=TiledImage(8,8,pool);scene.layers[0].mask.setPixel(2,2,QColor(91,91,91));scene.layers[0].properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("enabled"),false}};QCOMPARE(sampleDocumentColor(scene,{2,2},1,QStringLiteral("current"),true).color,QColor(91,91,91));
        scene.layers[0].properties[QStringLiteral("visible")]=false;QVERIFY(!sampleDocumentColor(scene,{2,2},1,QStringLiteral("current"),false).color.isValid());
    }
    void aiPreparationPublicationRollsBackWithoutTouchingModels_data(){QTest::addColumn<bool>("cancel");QTest::newRow("publish-failure")<<false;QTest::newRow("cancel-after-runtime-publish")<<true;}
    void aiPreparationPublicationRollsBackWithoutTouchingModels(){
        QFETCH(bool,cancel);QTemporaryDir root;const auto runtime=root.filePath(QStringLiteral("runtime")),models=root.filePath(QStringLiteral("models"));QVERIFY(QDir().mkpath(runtime));const auto write=[](const QString &path,const QByteArray &bytes){QFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size())throw std::runtime_error("Cannot write isolated fixture");};write(runtime+QStringLiteral("/existing.txt"),QByteArray("Keep previous runtime"));if(cancel){QVERIFY(QDir().mkpath(models+QStringLiteral("/beauty-v1")));write(models+QStringLiteral("/beauty-v1/existing.txt"),QByteArray("Keep previous model"));}else write(models,QByteArray("Keep blocking user file"));
        const auto execute=[&](const AiConfiguration &stage,QJsonObject){if(!QDir().mkpath(QDir(stage.root).filePath(QStringLiteral("models/beauty-v1"))))throw std::runtime_error("Cannot create isolated model fixture");write(QDir(stage.root).filePath(QStringLiteral("runtime/new.txt")),QByteArray("Prepared runtime"));write(QDir(stage.root).filePath(QStringLiteral("models/beauty-v1/new.txt")),QByteArray("Prepared model"));return QJsonObject{{QStringLiteral("installed"),true}};};
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,prepareAiInstallation({root.path(),{},{}},{{QStringLiteral("task"),QStringLiteral("beautyInstall")}},[&]{return cancel&&QFileInfo::exists(runtime+QStringLiteral("/new.txt"));},{},execute));QFile previous(runtime+QStringLiteral("/existing.txt"));QVERIFY(previous.open(QIODevice::ReadOnly));QCOMPARE(previous.readAll(),QByteArray("Keep previous runtime"));QVERIFY(!QFileInfo::exists(runtime+QStringLiteral("/new.txt")));QFile model(cancel?models+QStringLiteral("/beauty-v1/existing.txt"):models);QVERIFY(model.open(QIODevice::ReadOnly));QCOMPARE(model.readAll(),cancel?QByteArray("Keep previous model"):QByteArray("Keep blocking user file"));QCOMPARE(QDir(root.path()).entryList({QStringLiteral(".prepare-*"),QStringLiteral("ai-backup-*")},QDir::Dirs|QDir::Hidden|QDir::NoDotAndDotDot).size(),0);
    }
    void schedulerReleasesJobCapturesBeforeReportingIdle_data(){
        QTest::addColumn<QString>("mode");for(const auto *mode:{"success","cancelled","failure"})QTest::newRow(mode)<<QString::fromLatin1(mode);
    }
    void schedulerReleasesJobCapturesBeforeReportingIdle(){
        QFETCH(QString,mode);Scheduler scheduler;auto work=std::make_shared<int>(42),completion=std::make_shared<int>(43);const std::weak_ptr<int> weakWork=work,weakCompletion=completion;bool observed=false,released=false,delivered=false;
        scheduler.changed=[&]{if(!scheduler.pending()){observed=true;released=weakWork.expired()&&weakCompletion.expired();}};
        const auto id=scheduler.submit(QStringLiteral("owner"),QStringLiteral("Capture lifetime"),1,[work,mode](const Scheduler::Cancellation &)->QVariant{if(mode==QStringLiteral("failure"))throw std::runtime_error("Injected failure");return *work;},[completion,&delivered](const Scheduler::Result &){QCOMPARE(*completion,43);delivered=true;});work.reset();completion.reset();
        if(mode==QStringLiteral("cancelled")){const auto watchers=scheduler.findChildren<QFutureWatcherBase *>();QCOMPARE(watchers.size(),1);QElapsedTimer timeout;timeout.start();while(!watchers[0]->isFinished()&&timeout.elapsed()<5000)QThread::msleep(1);QVERIFY(watchers[0]->isFinished());scheduler.cancel(id);}
        QTRY_VERIFY_WITH_TIMEOUT(observed,5000);QVERIFY(delivered);QVERIFY2(released,"Idle scheduler retained work/completion captures until watcher deferred deletion");QCOMPARE(scheduler.reserved(),qint64(0));
    }
    void filterWorkspaceRejectsHaloBeforeAllocatingAndPreservesSource(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({64,48},pool);snapshot.layers[0].pixels.setPixel(1,1,QColor(31,67,129,190));const auto identity=snapshot.layers[0].pixels.contentIdentity(),hash=snapshot.layers[0].pixels.pixelHash();const auto pages=pool->stats().pages;
        const QJsonObject gaussian{{QStringLiteral("kind"),QStringLiteral("gaussian")},{QStringLiteral("values"),QJsonObject{{QStringLiteral("radius"),250}}}};QJsonArray stack{gaussian,gaussian};snapshot.layers[0].properties[QStringLiteral("filters")]=stack;QVERIFY(renderReservation(snapshot)>512LL*1024*1024);
        QVERIFY_EXCEPTION_THROWN(filteredRenderRegion(snapshot.layers[0].pixels,QRect(0,0,256,256),stack),std::runtime_error);QVERIFY_EXCEPTION_THROWN(render(snapshot,QRect(0,0,64,48)),std::runtime_error);QCOMPARE(snapshot.layers[0].pixels.contentIdentity(),identity);QCOMPARE(snapshot.layers[0].pixels.pixelHash(),hash);QCOMPARE(pool->stats().pages,pages);
        QVERIFY(renderReservation(snapshot,{2048,2048},{128,128})<128LL*1024*1024);const auto overview=render(snapshot,QRect(0,0,2048,2048),1./16,false);QCOMPARE(overview.size(),QSize(128,128));QCOMPARE(snapshot.layers[0].pixels.contentIdentity(),identity);
        auto disabled=gaussian;disabled[QStringLiteral("enabled")]=false;stack=QJsonArray{disabled};QCOMPARE(filterWorkspaceReservation(stack),qint64(0));disabled[QStringLiteral("enabled")]=true;disabled[QStringLiteral("strength")]=0;QCOMPARE(filterWorkspaceReservation(QJsonArray{disabled}),qint64(0));
        snapshot.layers[0].properties[QStringLiteral("filters")]=QJsonArray{QJsonObject{{QStringLiteral("kind"),QStringLiteral("gaussian")},{QStringLiteral("values"),QJsonObject{{QStringLiteral("radius"),2}}}}};QVERIFY(renderReservation(snapshot,{2048,2048},{256,256})<96LL*1024*1024);
        int polls=0;{RenderCancellationScope cancellation([&]{return ++polls>12;});QVERIFY_EXCEPTION_THROWN(render(snapshot,QRect(0,0,64,48)),std::runtime_error);}QVERIFY(polls>12);QCOMPARE(snapshot.layers[0].pixels.contentIdentity(),identity);QCOMPARE(snapshot.layers[0].pixels.pixelHash(),hash);QCOMPARE(pool->stats().pages,pages);
    }

    void filterExportSessionReusesMeansAndRejectsChangedSource(){
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({768,640},pool);QImage input(scene.size(),QImage::Format_RGBA8888);for(int y=0;y<input.height();++y)for(int x=0;x<input.width();++x)input.setPixelColor(x,y,QColor((x*17+y*13)%256,(x*3+y*11)%256,(x*19+y*7)%256,128+(x+y)%128));scene.layers[0].pixels=TiledImage::fromImage(input,pool);scene.layers[0].properties[QStringLiteral("filters")]=QJsonArray{QJsonObject{{QStringLiteral("kind"),QStringLiteral("average")}}};const auto original=scene.layers[0].pixels.contentIdentity();const auto expected=render(scene,QRect({},scene.size()),1,false);
        int initial=0,cached=0;{
            const FilterRenderSession session;
            {RenderCancellationScope count([&]{++initial;return false;});QCOMPARE(render(scene,QRect(0,0,768,64),1,false),expected.copy(0,0,768,64));}
            {RenderCancellationScope count([&]{++cached;return false;});QCOMPARE(render(scene,QRect(0,64,768,64),1,false),expected.copy(0,64,768,64));}
            QVERIFY2(cached<initial/2,qPrintable(QStringLiteral("Mean reuse checks %1 versus %2").arg(cached).arg(initial)));
            QImage red(scene.size(),QImage::Format_RGBA8888);red.fill(Qt::red);scene.layers[0].pixels=TiledImage::fromImage(red,pool);QVERIFY(scene.layers[0].pixels.contentIdentity()!=original);const auto changed=render(scene,QRect(0,0,768,64),1,false);QCOMPARE(changed.pixelColor(100,30),QColor(Qt::red));
        }
        scene.layers[0].pixels=TiledImage::fromImage(input,pool);QBuffer png;QVERIFY(png.open(QIODevice::WriteOnly));writeRenderedImage(png,scene,QStringLiteral("png"),92,false);QCOMPARE(QImage::fromData(png.data(),"PNG").convertToFormat(expected.format()),expected);
        const auto identity=scene.layers[0].pixels.contentIdentity();{
            const FilterRenderSession session;int polls=0;{RenderCancellationScope cancel([&]{return ++polls>100;});QVERIFY_THROWS_EXCEPTION(std::runtime_error,render(scene,QRect(0,0,768,64),1,false));}QCOMPARE(render(scene,QRect(0,0,768,64),1,false),expected.copy(0,0,768,64));
        }QCOMPARE(scene.layers[0].pixels.contentIdentity(),identity);
        scene.layers[0].properties[QStringLiteral("filters")]=QJsonArray{QJsonObject{{QStringLiteral("kind"),QStringLiteral("gaussian")},{QStringLiteral("values"),QJsonObject{{QStringLiteral("radius"),2.7}}}}};const auto gaussian=render(scene,QRect({},scene.size()),1,false);initial=cached=0;{
            const FilterRenderSession session;{RenderCancellationScope count([&]{++initial;return false;});QCOMPARE(render(scene,QRect(0,0,768,64),1,false),gaussian.copy(0,0,768,64));}{RenderCancellationScope count([&]{++cached;return false;});QCOMPARE(render(scene,QRect(0,64,768,64),1,false),gaussian.copy(0,64,768,64));}QVERIFY(cached<initial/2);
        }QCOMPARE(scene.layers[0].pixels.contentIdentity(),identity);
    }

    void filterViewportMatchesOldSoftwareTileStore_data(){
        QTest::addColumn<QJsonObject>("reference");for(const auto *name:{"/filter-viewport-software-oracles.json","/filter-viewport-unity-software-oracles.json","/filter-viewport-extended-software-oracles.json","/filter-viewport-affine-software-oracles.json","/beauty-viewport-software-oracles.json"}){QFile file(QStringLiteral(COMPOSITOR_FIXTURES)+QString::fromLatin1(name));QVERIFY(file.open(QIODevice::ReadOnly));const auto root=QJsonDocument::fromJson(file.readAll()).object();QVERIFY(root.value(QStringLiteral("software")).toBool());QCOMPARE(root.value(QStringLiteral("gpu")).toObject().value(QStringLiteral("gpu")).toObject().value(QStringLiteral("featureStatus")).toObject().value(QStringLiteral("rasterization")).toString(),QStringLiteral("disabled_software"));for(const auto &value:root.value(QStringLiteral("cases")).toArray()){auto reference=value.toObject();if(reference.contains(QStringLiteral("stackName")))reference[QStringLiteral("stack")]=root.value(QStringLiteral("stacks")).toObject().value(reference.value(QStringLiteral("stackName")).toString());if(reference.value(QStringLiteral("backend"))==QStringLiteral("canvas2d"))QTest::newRow(reference.value(QStringLiteral("name")).toString().toUtf8())<<reference;}}
    }
    void filterViewportMatchesOldSoftwareTileStore(){
        QFETCH(QJsonObject,reference);QImage source(QStringLiteral(COMPOSITOR_FIXTURES "/")+reference.value(QStringLiteral("inputFile")).toString(QStringLiteral("filter-viewport-input.png")));QVERIFY(!source.isNull());auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument(source.size(),pool);snapshot.layers[0].pixels=TiledImage::fromImage(source,pool);snapshot.layers[0].properties[QStringLiteral("filters")]=reference.value(QStringLiteral("stack"));const auto geometry=reference.value(QStringLiteral("geometry")).toObject();for(auto it=geometry.begin();it!=geometry.end();++it)snapshot.layers[0].properties[it.key()]=it.value();const auto identity=snapshot.layers[0].pixels.contentIdentity(),hash=snapshot.layers[0].pixels.pixelHash();if(reference.value(QStringLiteral("name"))==QStringLiteral("usm-1-canvas2d")){const auto directory=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!directory.isEmpty()){const auto stage=canvasRgba(snapshot.layers[0].pixels.region(QRect(-6,-6,268,268)));const auto write=[&](const QString &name,const QImage &image){QFile file(directory+QStringLiteral("/native-stage-")+name+QStringLiteral(".rgba"));if(file.open(QIODevice::WriteOnly))file.write(reinterpret_cast<const char *>(image.constBits()),image.sizeInBytes());};write(QStringLiteral("input"),stage);write(QStringLiteral("gaussian"),filterImage(stage,{{QStringLiteral("kind"),QStringLiteral("gaussian")},{QStringLiteral("values"),QJsonObject{{QStringLiteral("radius"),2.7}}}}));write(QStringLiteral("usm"),filterImage(stage,reference.value(QStringLiteral("stack")).toArray()[0].toObject()));}}const auto expected=QImage::fromData(QByteArray::fromBase64(reference.value(QStringLiteral("png")).toString().toLatin1()),"PNG");const auto region=reference.value(QStringLiteral("region")).toObject();const auto actual=render(snapshot,QRect(region.value(QStringLiteral("x")).toInt(),region.value(QStringLiteral("y")).toInt(),region.value(QStringLiteral("width")).toInt(),region.value(QStringLiteral("height")).toInt()),reference.value(QStringLiteral("scale")).toDouble(),false);const auto difference=fillUiDifference(actual,expected);if(difference.alpha>1||difference.color>2){const auto directory=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!directory.isEmpty()){const auto name=QString::fromLatin1(QTest::currentDataTag());actual.save(directory+QStringLiteral("/filter-viewport-")+name+QStringLiteral("-actual.png"));expected.save(directory+QStringLiteral("/filter-viewport-")+name+QStringLiteral("-expected.png"));}}QVERIFY2(difference.alpha<=1&&difference.color<=2,qPrintable(QStringLiteral("Filter viewport alpha %1 RGB %2").arg(difference.alpha).arg(difference.color)));QCOMPARE(snapshot.layers[0].pixels.contentIdentity(),identity);QCOMPARE(snapshot.layers[0].pixels.pixelHash(),hash);
    }
    void filteredProjectPngAndPsdExportsPreserveEditableSources(){
        QTemporaryDir temporary;const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");const auto directory=evidence.isEmpty()?temporary.path():evidence+QStringLiteral("/filter-exports");QVERIFY(QDir().mkpath(directory));
        const std::array<std::pair<const char*,const char*>,7> cases{{{"filter-viewport-affine-software-oracles.json","affine-gaussian-rotate"},{"filter-viewport-affine-software-oracles.json","affine-usm-mirror"},{"filter-viewport-extended-software-oracles.json","gaussian-usm-1-canvas2d-origin"},{"filter-viewport-extended-software-oracles.json","average-1-canvas2d-edge"},{"beauty-viewport-software-oracles.json","beauty-overlap-origin"},{"beauty-viewport-software-oracles.json","beauty-prefix-rotate"},{"beauty-viewport-software-oracles.json","beauty-local-half"}}};QJsonArray results;
        for(const auto &[fixtureName,caseName]:cases){
            const auto fixturePath=QStringLiteral(COMPOSITOR_FIXTURES "/")+QString::fromLatin1(fixtureName);QFile file(fixturePath);QVERIFY(file.open(QIODevice::ReadOnly));const auto bytes=file.readAll();const auto fixture=QJsonDocument::fromJson(bytes).object();QJsonObject reference;for(const auto &value:fixture.value(QStringLiteral("cases")).toArray())if(value.toObject().value(QStringLiteral("name"))==QString::fromLatin1(caseName))reference=value.toObject();QVERIFY(!reference.isEmpty());const auto stack=reference.contains(QStringLiteral("stackName"))?fixture.value(QStringLiteral("stacks")).toObject().value(reference.value(QStringLiteral("stackName")).toString()).toArray():reference.value(QStringLiteral("stack")).toArray();
            const QImage source(QStringLiteral(COMPOSITOR_FIXTURES "/")+reference.value(QStringLiteral("inputFile")).toString(QStringLiteral("filter-viewport-input.png")));QVERIFY(!source.isNull());const auto expected=QImage::fromData(QByteArray::fromBase64(reference.value(QStringLiteral("png")).toString().toLatin1()),"PNG");QVERIFY(!expected.isNull());auto pool=std::make_shared<PagePool>();auto scene=blankDocument(expected.size(),pool);auto &layer=scene.layers[0];layer.pixels=TiledImage::fromImage(source,pool);const auto geometry=reference.value(QStringLiteral("geometry")).toObject();for(auto it=geometry.begin();it!=geometry.end();++it)layer.properties[it.key()]=it.value();layer.properties[QStringLiteral("filters")]=stack;
            const auto region=reference.value(QStringLiteral("region")).toObject();const double scale=reference.value(QStringLiteral("scale")).toDouble(1),layerScale=layer.properties.value(QStringLiteral("scale")).toDouble(1),scaleY=layer.properties.value(QStringLiteral("scaleY")).toDouble(layerScale);layer.properties[QStringLiteral("x")]=(layer.properties.value(QStringLiteral("x")).toDouble()-region.value(QStringLiteral("x")).toDouble())*scale;layer.properties[QStringLiteral("y")]=(layer.properties.value(QStringLiteral("y")).toDouble()-region.value(QStringLiteral("y")).toDouble())*scale;layer.properties[QStringLiteral("scale")]=layerScale*scale;layer.properties[QStringLiteral("scaleY")]=scaleY*scale;
            const auto hash=layer.pixels.pixelHash(),identity=layer.pixels.contentIdentity();const auto metadata=ProjectStore::metadata(scene);const auto prefix=directory+QLatin1Char('/')+QString::fromLatin1(caseName);const auto project=prefix+QStringLiteral(".ccompx"),png=prefix+QStringLiteral(".png"),psd=prefix+QStringLiteral(".psd");ProjectStore::save(project,scene);const auto reopened=ProjectStore::load(project,std::make_shared<PagePool>());QCOMPARE(ProjectStore::metadata(reopened),metadata);QCOMPARE(reopened.layers[0].pixels.pixelHash(),hash);const auto actual=render(reopened,QRect({},reopened.size()),1,false);const auto difference=fillUiDifference(actual,expected);QVERIFY2(difference.alpha<=1&&difference.color<=2,caseName);
            {QSaveFile output(png);QVERIFY(output.open(QIODevice::WriteOnly));writeRenderedImage(output,reopened,QStringLiteral("png"),92,false);QVERIFY(output.commit());}QFile exportFixture(QStringLiteral(COMPOSITOR_FIXTURES "/filter-export-software-oracles.json"));QVERIFY(exportFixture.open(QIODevice::ReadOnly));QImage exportExpected;for(const auto &value:QJsonDocument::fromJson(exportFixture.readAll()).object().value(QStringLiteral("cases")).toArray())if(value.toObject().value(QStringLiteral("name"))==QString::fromLatin1(caseName))exportExpected=QImage::fromData(QByteArray::fromBase64(value.toObject().value(QStringLiteral("png")).toString().toLatin1()),"PNG");QVERIFY(!exportExpected.isNull());const auto exportedDifference=fillUiDifference(QImage(png),exportExpected);QVERIFY2(exportedDifference.alpha<=1&&exportedDifference.color<=2,qPrintable(QString::fromLatin1(caseName)+QStringLiteral(" export alpha %1 RGB %2").arg(exportedDifference.alpha).arg(exportedDifference.color)));const auto warnings=PsdStore::save(psd,reopened);QCOMPARE(layer.pixels.contentIdentity(),identity);QCOMPARE(layer.pixels.pixelHash(),hash);QCOMPARE(ProjectStore::metadata(scene),metadata);results.append(QJsonObject{{QStringLiteral("name"),QString::fromLatin1(caseName)},{QStringLiteral("fixture"),fixturePath},{QStringLiteral("fixtureSHA256"),QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())},{QStringLiteral("png"),png},{QStringLiteral("psd"),psd},{QStringLiteral("project"),project},{QStringLiteral("sourceSHA256"),QString::fromLatin1(hash.toHex())},{QStringLiteral("psdWarnings"),QJsonArray::fromStringList(warnings)}});
        }QFile manifest(directory+QStringLiteral("/manifest.json"));QVERIFY(manifest.open(QIODevice::WriteOnly));manifest.write(QJsonDocument(results).toJson());
    }
    void pagedRasterAffineSamplingMatchesWholeImagePainter_data(){
        QTest::addColumn<QJsonObject>("geometry");QTest::addColumn<double>("scale");QTest::addColumn<QRect>("rectangle");const auto add=[](const char *name,QJsonObject geometry,double scale=1,QRect rectangle=QRect(0,0,800,600)){QTest::newRow(name)<<geometry<<scale<<rectangle;};
        add("axis",{{QStringLiteral("x"),-200},{QStringLiteral("y"),-100},{QStringLiteral("scale"),.8}});add("rotated",{{QStringLiteral("x"),-200},{QStringLiteral("y"),-200},{QStringLiteral("rotation"),17}});add("almost-quarter",{{QStringLiteral("x"),300},{QStringLiteral("y"),-100},{QStringLiteral("rotation"),89.9}});add("mirror",{{QStringLiteral("x"),700},{QStringLiteral("y"),-100},{QStringLiteral("scale"),.6},{QStringLiteral("flipX"),true}});add("skew",{{QStringLiteral("x"),-200},{QStringLiteral("y"),100},{QStringLiteral("scale"),.2},{QStringLiteral("skew"),3}});add("small-rotated",{{QStringLiteral("x"),200},{QStringLiteral("y"),150},{QStringLiteral("scale"),.02},{QStringLiteral("rotation"),37},{QStringLiteral("skew"),.4}});add("overview",{{QStringLiteral("x"),200},{QStringLiteral("y"),150},{QStringLiteral("scale"),.1}},.1);add("anisotropic",{{QStringLiteral("x"),100},{QStringLiteral("y"),-200},{QStringLiteral("scale"),.03},{QStringLiteral("scaleY"),.7},{QStringLiteral("rotation"),27}});add("viewport-origin",{{QStringLiteral("x"),40.3},{QStringLiteral("y"),35.7},{QStringLiteral("rotation"),-13},{QStringLiteral("skew"),.2}},1,QRect(127,113,640,400));
    }
    void pagedRasterAffineSamplingMatchesWholeImagePainter(){
        QFETCH(QJsonObject,geometry);QFETCH(double,scale);QFETCH(QRect,rectangle);QImage source(1371,1033,QImage::Format_RGBA8888);quint32 seed=0x913e257b;for(int y=0;y<source.height();++y){auto *row=source.scanLine(y);for(int x=0;x<source.width();++x){for(int c=0;c<3;++c){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;row[x*4+c]=uchar(seed);}row[x*4+3]=uchar(128+(x*7+y*11)%128);}}auto snapshot=blankDocument({1200,900},std::make_shared<PagePool>());auto &layer=snapshot.layers[0];layer.pixels=TiledImage::fromImage(source,layer.pixels.pool()?layer.pixels.pool():std::make_shared<PagePool>());for(auto i=geometry.begin();i!=geometry.end();++i)layer.properties[i.key()]=i.value();const auto identity=layer.pixels.contentIdentity(),hash=layer.pixels.pixelHash();QImage expected(QSize(qRound(rectangle.width()*scale),qRound(rectangle.height()*scale)),QImage::Format_ARGB32_Premultiplied);expected.fill(Qt::transparent);{QPainter painter(&expected);painter.setRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.scale(scale,scale);painter.translate(-rectangle.x(),-rectangle.y());painter.setWorldTransform(layerTransform(layer.properties),true);painter.drawImage(QPointF(),source);}const auto actual=render(snapshot,rectangle,scale,false);const auto difference=fillUiDifference(actual,expected);if(difference.alpha>1||difference.color>2){const auto directory=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!directory.isEmpty()){const auto tag=QString::fromLatin1(QTest::currentDataTag());actual.save(directory+QStringLiteral("/affine-raster-")+tag+QStringLiteral("-actual.png"));expected.save(directory+QStringLiteral("/affine-raster-")+tag+QStringLiteral("-expected.png"));}}QVERIFY2(difference.alpha<=1&&difference.color<=2,qPrintable(QStringLiteral("Raster alpha %1 RGB %2").arg(difference.alpha).arg(difference.color)));QCOMPARE(layer.pixels.contentIdentity(),identity);QCOMPARE(layer.pixels.pixelHash(),hash);
    }
    void renderCancellationScopesOwnCallbacksRestoreAndIsolateThreads(){
        int calls=0;bool cancel=false;{
            const RenderCancellationScope outer([&]{++calls;return cancel;});checkRenderCancellation();QCOMPARE(calls,1);
            {const RenderCancellationScope inherited;cancel=true;QVERIFY_THROWS_EXCEPTION(std::runtime_error,checkRenderCancellation());}
            {const RenderCancellationScope overrideParent([]{return false;});checkRenderCancellation();}
            QVERIFY_THROWS_EXCEPTION(std::runtime_error,checkRenderCancellation());
            bool isolated=false;std::thread worker([&]{try{checkRenderCancellation();const RenderCancellationScope local([]{return true;});try{checkRenderCancellation();}catch(const std::runtime_error &){isolated=true;}}catch(...){}});worker.join();QVERIFY(isolated);QVERIFY_THROWS_EXCEPTION(std::runtime_error,checkRenderCancellation());
        }
        const auto previous=calls;checkRenderCancellation();QCOMPARE(calls,previous);QVERIFY(renderCancellation==nullptr);
    }
    void filterKernelsCancelInsideTheirWork_data(){
        QTest::addColumn<QString>("kind");for(const auto *kind:{"gaussian","box","surface","median","motion","radial","average","usm","highpass","curves"})QTest::newRow(kind)<<QString::fromLatin1(kind);
    }
    void filterKernelsCancelInsideTheirWork(){
        QFETCH(QString,kind);QImage image(128,96,QImage::Format_RGBA8888);for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)image.setPixelColor(x,y,QColor((x*13+y)%256,(x+y*7)%256,(x*3+y*11)%256,128+(x+y)%128));const auto original=image.copy();int checks=0;
        {const RenderCancellationScope scope([&]{return ++checks>=8;});QVERIFY_THROWS_EXCEPTION(std::runtime_error,filterImage(image,{{QStringLiteral("kind"),kind},{QStringLiteral("strength"),.65},{QStringLiteral("values"),QJsonObject{{QStringLiteral("radius"),3},{QStringLiteral("amount"),20}}}}));}QCOMPARE(checks,8);QCOMPARE(image,original);QVERIFY(renderCancellation==nullptr);
    }
    void partialPagedRenderAndPixelCopiesCancelWithoutRetainingCandidates(){
        auto pool=std::make_shared<PagePool>(2LL*1024*1024,32LL*1024*1024);auto scene=blankDocument({1031,741},pool);QImage source(scene.size(),QImage::Format_RGBA8888);source.fill(QColor(31,67,129,190));scene.layers[0].pixels=TiledImage::fromImage(source,pool);const auto identity=scene.layers[0].pixels.contentIdentity(),hash=scene.layers[0].pixels.pixelHash();const auto pages=pool->stats().pages;bool partial=false;
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,renderTiled(scene,QRect({},scene.size()),pool,false,[&]{partial|=pool->stats().pages>pages;return partial;}));QVERIFY(partial);QCOMPARE(pool->stats().pages,pages);QCOMPARE(scene.layers[0].pixels.contentIdentity(),identity);QCOMPARE(scene.layers[0].pixels.pixelHash(),hash);
        auto target=scene.layers[0].pixels;source.fill(QColor(190,40,90));partial=false;QVERIFY_THROWS_EXCEPTION(std::runtime_error,target.replaceRegion({},source,[&]{partial|=pool->stats().pages>pages;return partial;}));QVERIFY(partial);QCOMPARE(target.contentIdentity(),identity);QCOMPARE(target.pixelHash(),hash);QCOMPARE(pool->stats().pages,pages);
        partial=false;QVERIFY_THROWS_EXCEPTION(std::runtime_error,TiledImage::fromImage(source,pool,[&]{partial|=pool->stats().pages>pages;return partial;}));QVERIFY(partial);QCOMPARE(pool->stats().pages,pages);QVERIFY(renderCancellation==nullptr);
    }
    void canceledFilterExportPreservesExistingDestination(){
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath(QStringLiteral("existing.png"));{QFile original(path);QVERIFY(original.open(QIODevice::WriteOnly));QCOMPARE(original.write("untouched"),qint64(9));}
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({128,96},pool);QImage image(scene.size(),QImage::Format_RGBA8888);image.fill(QColor(31,67,129));scene.layers[0].pixels=TiledImage::fromImage(image,pool);scene.layers[0].properties[QStringLiteral("filters")]=QJsonArray{QJsonObject{{QStringLiteral("kind"),QStringLiteral("median")},{QStringLiteral("values"),QJsonObject{{QStringLiteral("radius"),5}}}}};const auto hash=scene.layers[0].pixels.pixelHash();int checks=0;{QSaveFile destination(path);QVERIFY(destination.open(QIODevice::WriteOnly));QVERIFY_THROWS_EXCEPTION(std::runtime_error,writeRenderedImage(destination,scene,QStringLiteral("png"),92,false,[&]{return ++checks>=16;}));destination.cancelWriting();}QCOMPARE(checks,16);QFile original(path);QVERIFY(original.open(QIODevice::ReadOnly));QCOMPARE(original.readAll(),QByteArray("untouched"));QCOMPARE(scene.layers[0].pixels.pixelHash(),hash);QCOMPARE(QDir(directory.path()).entryList(QDir::Files),QStringList{QStringLiteral("existing.png")});QVERIFY(renderCancellation==nullptr);
    }
    void layerDefaultsPreservePlacementGeometryCategoriesAndMaskOwnership(){
        LayerDefaults defaults;auto rectangle=baseLayer(QStringLiteral("shape"),QStringLiteral("Remembered"));auto shape=shapeSettings(QStringLiteral("rect"),{400,300},QStringLiteral("#27659f"));shape[QStringLiteral("radii")]=QJsonArray{20,30,40,50};shape[QStringLiteral("strokeWidth")]=2.75;rectangle[QStringLiteral("shape")]=shape;rectangle[QStringLiteral("opacity")]=.4;rectangle[QStringLiteral("fillOpacity")]=.7;rectangle[QStringLiteral("x")]=999;rectangle[QStringLiteral("scale")]=2;QVERIFY(defaults.remember(rectangle));
        auto created=baseLayer(QStringLiteral("shape"),QStringLiteral("New"));created[QStringLiteral("x")]=77;created[QStringLiteral("y")]=88;created[QStringLiteral("shape")]=shapeSettings(QStringLiteral("rect"),{20,10},QStringLiteral("#ff0000"));const auto original=created;created=defaults.apply(created);QCOMPARE(created.value(QStringLiteral("id")),original.value(QStringLiteral("id")));QCOMPARE(created.value(QStringLiteral("name")),original.value(QStringLiteral("name")));QCOMPARE(created.value(QStringLiteral("x")).toDouble(),77.);QCOMPARE(created.value(QStringLiteral("y")).toDouble(),88.);QCOMPARE(created.value(QStringLiteral("scale")).toDouble(),1.);QCOMPARE(created.value(QStringLiteral("opacity")).toDouble(),.4);const auto actual=created.value(QStringLiteral("shape")).toObject();QCOMPARE(actual.value(QStringLiteral("width")).toDouble(),20.);QCOMPARE(actual.value(QStringLiteral("height")).toDouble(),10.);QCOMPARE(actual.value(QStringLiteral("radii")).toArray(),QJsonArray({5,5,5,5}));QCOMPARE(actual.value(QStringLiteral("strokeWidth")).toDouble(),2.75);
        auto ellipse=original;ellipse[QStringLiteral("shape")]=shapeSettings(QStringLiteral("ellipse"),{20,10},QStringLiteral("#ff0000"));QCOMPARE(defaults.apply(ellipse),ellipse);
        auto text=baseLayer(QStringLiteral("text"),QStringLiteral("Old text"));text[QStringLiteral("font")]=QStringLiteral("Microsoft YaHei");text[QStringLiteral("fontSize")]=18.4;text[QStringLiteral("text")]=QStringLiteral("Old content");text[QStringLiteral("color")]=QStringLiteral("#123456");text[QStringLiteral("bold")]=true;text[QStringLiteral("boxWidth")]=800;QVERIFY(defaults.remember(text));auto next=text;next[QStringLiteral("id")]=QStringLiteral("new-id");next[QStringLiteral("text")]=QStringLiteral("New content");next[QStringLiteral("boxWidth")]=90;next[QStringLiteral("fontSize")]=64;const auto result=defaults.apply(next);QCOMPARE(result.value(QStringLiteral("fontSize")).toDouble(),18.4);QCOMPARE(result.value(QStringLiteral("text")).toString(),QStringLiteral("New content"));QCOMPARE(result.value(QStringLiteral("boxWidth")).toInt(),90);
        text[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("density"),.35},{QStringLiteral("feather"),7},{QStringLiteral("x"),999},{QStringLiteral("linked"),false}};defaults.remember(text);const QJsonObject mask{{QStringLiteral("density"),1},{QStringLiteral("feather"),0},{QStringLiteral("x"),12},{QStringLiteral("linked"),true},{QStringLiteral("defaultColor"),255}};const auto updated=defaults.applyMask(mask);QCOMPARE(updated.value(QStringLiteral("density")).toDouble(),.35);QCOMPARE(updated.value(QStringLiteral("feather")).toDouble(),7.);QCOMPARE(updated.value(QStringLiteral("x")).toInt(),12);QVERIFY(updated.value(QStringLiteral("linked")).toBool());QCOMPARE(updated.value(QStringLiteral("defaultColor")).toInt(),255);
        auto curve=curveSettings(QStringLiteral("control"),{{0,0},{10,20}});curve[QStringLiteral("strokeWidth")]=4.25;curve[QStringLiteral("dashGap")]=13;auto path=baseLayer(QStringLiteral("shape"),QStringLiteral("Curve"));path[QStringLiteral("shape")]=curve;defaults.remember(path);const auto newCurve=defaults.applyCurve(curveSettings(QStringLiteral("interpolate"),{}));QCOMPARE(newCurve.value(QStringLiteral("mode")).toString(),QStringLiteral("interpolate"));QVERIFY(newCurve.value(QStringLiteral("points")).toArray().isEmpty());QCOMPARE(newCurve.value(QStringLiteral("strokeWidth")).toDouble(),4.25);QCOMPARE(newCurve.value(QStringLiteral("dashGap")).toDouble(),13.);
        auto corrupt=defaults.values();auto stored=corrupt.value(QStringLiteral("shape-rect")).toObject();stored[QStringLiteral("opacity")]=999;corrupt[QStringLiteral("shape-rect")]=stored;QCOMPARE(LayerDefaults(corrupt).apply(original),original);const LayerDefaults reloaded(QJsonDocument::fromJson(QJsonDocument(defaults.values()).toJson()).object());QCOMPARE(reloaded.apply(original),defaults.apply(original));defaults.clear();QCOMPARE(defaults.apply(original),original);QCOMPARE(defaults.applyMask(mask),mask);
    }
    void transactionSerialDistinguishesCancelledAndNoOpEdits(){
        Document document(blankDocument({16,12},std::make_shared<PagePool>()));document.begin(QStringLiteral("First"));const auto first=document.transactionSerial();QVERIFY(first>0);QVERIFY(!document.commit());document.begin(QStringLiteral("Second"));const auto second=document.transactionSerial();QVERIFY(second>first);document.cancel();document.begin(QStringLiteral("Third"));QVERIFY(document.transactionSerial()>second);document.cancel();QCOMPARE(document.revision(),quint64(0));QVERIFY(!document.dirty());QVERIFY(!document.canUndo());
    }
    void quickAdjustmentCancellationHistoryAndAdmission(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({1100,760},pool);QImage image(source.size(),QImage::Format_RGBA8888);for(int y=0;y<image.height();++y){auto *row=image.scanLine(y);for(int x=0;x<image.width();++x){row[x*4]=uchar(x*13+y);row[x*4+1]=uchar(x+y*11);row[x*4+2]=uchar(x*7+y*3);row[x*4+3]=uchar((x+y)%3?255:128);}}source.layers[0].pixels=TiledImage::fromImage(image,pool);const auto identity=source.layers[0].pixels.contentIdentity(),hash=source.layers[0].pixels.pixelHash();const Selection selection(480,490,80,70);auto values=quickAdjustmentDefaults();values[QStringLiteral("brightness")]=137;values[QStringLiteral("contrast")]=166;values[QStringLiteral("hue")]=67;values[QStringLiteral("blur")]=2.5;Document document(source);QVERIFY(document.edit(QStringLiteral("Adjust"),[&](Snapshot &state){state=quickAdjustedSnapshot(state,selection,values);}));QVERIFY(document.dirty());const auto edited=document.snapshot().layers[0].pixels.pixelHash();QVERIFY(edited!=hash);QCOMPARE(document.snapshot().layers[0].pixels.pixel(600,600),source.layers[0].pixels.pixel(600,600));QVERIFY(document.undo());QVERIFY(!document.dirty());QCOMPARE(document.snapshot().layers[0].pixels.contentIdentity(),identity);QVERIFY(document.redo());QCOMPARE(document.snapshot().layers[0].pixels.pixelHash(),edited);QVERIFY(document.undo());const auto retained=pool->stats().pages;int checks=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,document.edit(QStringLiteral("Cancel adjustment"),[&](Snapshot &state){state=quickAdjustedSnapshot(state,selection,values,[&]{return ++checks>700;});}));QVERIFY(checks>700);QVERIFY(!document.inTransaction());QVERIFY(!document.dirty());QCOMPARE(document.snapshot().layers[0].pixels.contentIdentity(),identity);QCOMPARE(source.layers[0].pixels.pixelHash(),hash);QCOMPARE(pool->stats().pages,retained);
        auto invalid=values;invalid[QStringLiteral("blur")]=30.1;QVERIFY_THROWS_EXCEPTION(std::runtime_error,quickAdjustedSnapshot(source,selection,invalid));invalid=values;invalid[QStringLiteral("unknown")]=1;QVERIFY_THROWS_EXCEPTION(std::runtime_error,quickAdjustedSnapshot(source,selection,invalid));auto locked=source;locked.layers[0].properties[QStringLiteral("locked")]=true;QVERIFY_THROWS_EXCEPTION(std::runtime_error,quickAdjustedSnapshot(locked,selection,values));
        Layer large{baseLayer(QStringLiteral("raster"),QStringLiteral("Large")),TiledImage(12000,8000,pool),{}};QVERIFY(quickAdjustmentReservation(large,Selection(0,0,12000,8000),values)<512LL*1024*1024);TiledImage sampled(2000,2000,pool);sampled.setPixel(0,0,Qt::white);sampled.setPixel(1999,1999,Qt::white);const auto mask=Selection::fromAlpha(sampled);large.properties[QStringLiteral("scale")]=100;QVERIFY(quickAdjustmentReservation(large,mask,values)>512LL*1024*1024);
    }
    void parameterAdjustmentCancellationAndSelectionAcrossPages(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({1031,741},pool);QImage image(snapshot.size(),QImage::Format_RGBA8888);for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)image.setPixelColor(x,y,QColor((x*7+y)%256,(x+y*11)%256,(x*17+y*3)%256,(x+y)%3?255:128));snapshot.layers[0].pixels=TiledImage::fromImage(image,pool);const auto identity=snapshot.layers[0].pixels.contentIdentity(),hash=snapshot.layers[0].pixels.pixelHash();const QRect selected(487,493,78,64);const QJsonObject values{{QStringLiteral("brightness"),21},{QStringLiteral("contrast"),7}};const auto adjusted=parameterAdjustedSnapshot(snapshot,Selection(selected),QStringLiteral("brightness"),values);const auto actual=adjusted.layers[0].pixels.region(QRect({},snapshot.size())),expected=adjustImage(image,QStringLiteral("brightness"),values);for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)QCOMPARE(actual.pixelColor(x,y),selected.contains(x,y)?expected.pixelColor(x,y):image.pixelColor(x,y));const auto pages=pool->stats().pages;int calls=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,parameterAdjustedSnapshot(snapshot,{},QStringLiteral("brightness"),values,[&]{return ++calls>600;}));QVERIFY(calls>600);QCOMPARE(pool->stats().pages,pages);QCOMPARE(snapshot.layers[0].pixels.contentIdentity(),identity);QCOMPARE(snapshot.layers[0].pixels.pixelHash(),hash);auto locked=snapshot;Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Locked parent")),{},{}};group.properties[QStringLiteral("locked")]=true;locked.layers[0].properties[QStringLiteral("parentId")]=group.id();locked.layers.push_back(group);QVERIFY_THROWS_EXCEPTION(std::runtime_error,parameterAdjustedSnapshot(locked,{},QStringLiteral("brightness"),values));
    }
    void quickAdjustmentMatchesPreviousWorker_data(){
        QTest::addColumn<QJsonObject>("reference");QTest::addColumn<QByteArray>("input");
        QFile fullFile(QStringLiteral(COMPOSITOR_FIXTURES "/quick-adjust-oracles.json"));QVERIFY(fullFile.open(QIODevice::ReadOnly));const auto full=QJsonDocument::fromJson(fullFile.readAll()).object();QHash<QByteArray,QString> fullOutputs;
        for(const auto &value:full.value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();if(entry.value(QStringLiteral("selection")).isNull())fullOutputs.insert(QJsonDocument(entry.value(QStringLiteral("settings")).toObject()).toJson(QJsonDocument::Compact),entry.value(QStringLiteral("png")).toString());}
        for(const auto *name:{"quick-adjust-oracles.json","quick-adjust-affine-oracles.json","quick-adjust-tiled-oracles.json","quick-adjust-sampled-oracles.json"}){
            QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/")+QString::fromLatin1(name));QVERIFY(file.open(QIODevice::ReadOnly));const auto root=QJsonDocument::fromJson(file.readAll()).object();const auto bytes=QByteArray::fromBase64(root.value(QStringLiteral("input")).toString().toLatin1());
            for(const auto &value:root.value(QStringLiteral("cases")).toArray()){auto entry=value.toObject();if(entry.contains(QStringLiteral("selectionMask"))){QCOMPARE(root.value(QStringLiteral("input")),full.value(QStringLiteral("input")));const auto key=QJsonDocument(entry.value(QStringLiteral("settings")).toObject()).toJson(QJsonDocument::Compact);QVERIFY(fullOutputs.contains(key));entry[QStringLiteral("unselectedPng")]=fullOutputs.value(key);}QTest::newRow((QString::fromLatin1(name)+QStringLiteral("/")+entry.value(QStringLiteral("name")).toString()).toUtf8().constData())<<entry<<bytes;}
        }
    }
    void quickAdjustmentMatchesPreviousWorker(){
        QFETCH(QJsonObject,reference);QFETCH(QByteArray,input);auto pool=std::make_shared<PagePool>();const auto source=QImage::fromData(input,"PNG").convertToFormat(QImage::Format_RGBA8888);QVERIFY(!source.isNull());Layer layer{reference.value(QStringLiteral("layer")).toObject(),TiledImage::fromImage(source,pool),{}};const auto identity=layer.pixels.contentIdentity();const auto bounds=reference.value(QStringLiteral("selection")).toObject();const QPoint origin(bounds.value(QStringLiteral("x")).toInt(),bounds.value(QStringLiteral("y")).toInt());auto selection=Selection(origin.x(),origin.y(),bounds.value(QStringLiteral("width")).toInt(),bounds.value(QStringLiteral("height")).toInt());
        auto expected=QImage::fromData(QByteArray::fromBase64(reference.value(QStringLiteral("png")).toString().toLatin1()),"PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if(reference.contains(QStringLiteral("selectionMask"))){
            const auto mask=QImage::fromData(QByteArray::fromBase64(reference.value(QStringLiteral("selectionMask")).toString().toLatin1()),"PNG");QVERIFY(!mask.isNull());selection=Selection::fromAlpha(TiledImage::fromImage(mask,pool),origin);
            // The old selected worker thresholded alpha. Keep its frozen full
            // adjustment and independently mix it through the original soft mask.
            const auto adjusted=QImage::fromData(QByteArray::fromBase64(reference.value(QStringLiteral("unselectedPng")).toString().toLatin1()),"PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);QCOMPARE(adjusted.size(),source.size());
            QImage coverage(source.size(),QImage::Format_ARGB32_Premultiplied);coverage.fill(Qt::transparent);const auto transform=layerTransform(layer.properties);
            // Dense whole-mask bilinear reference, independent of the paged sampler.
            for(int y=0;y<source.height();++y)for(int x=0;x<source.width();++x){const auto point=transform.map(QPointF(x+.5,y+.5))-QPointF(origin)-QPointF(.5,.5);const int left=int(std::floor(point.x())),top=int(std::floor(point.y()));double alpha=0;for(int j=top;j<=top+1;++j)for(int i=left;i<=left+1;++i)if(mask.rect().contains(i,j))alpha+=mask.pixelColor(i,j).alpha()*(1-std::abs(point.x()-i))*(1-std::abs(point.y()-j));coverage.setPixel(x,y,qRgba(0,0,0,qRound(alpha)));}
            expected=source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            for(int y=0;y<expected.height();++y)for(int x=0;x<expected.width();++x){const auto before=expected.pixel(x,y),after=adjusted.pixel(x,y);const double weight=qAlpha(coverage.pixel(x,y))/255.;const auto blend=[&](int a,int b){return qRound(a*(1-weight)+b*weight);};expected.setPixel(x,y,qRgba(blend(qRed(before),qRed(after)),blend(qGreen(before),qGreen(after)),blend(qBlue(before),qBlue(after)),blend(qAlpha(before),qAlpha(after))));}
        }
        const auto result=quickAdjustedRaster(layer,selection,reference.value(QStringLiteral("settings")).toObject()).region(QRect({},source.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);QCOMPARE(result.size(),expected.size());int alpha=0,color=0;for(int y=0;y<result.height();++y)for(int x=0;x<result.width();++x){const auto a=result.pixel(x,y),e=expected.pixel(x,y);alpha=std::max(alpha,std::abs(qAlpha(a)-qAlpha(e)));color=std::max({color,std::abs(qRed(a)-qRed(e)),std::abs(qGreen(a)-qGreen(e)),std::abs(qBlue(a)-qBlue(e))});}const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()&&(alpha>1||color>2)){const auto name=QString::fromLatin1(QTest::currentDataTag()).replace(QRegularExpression(QStringLiteral("[^a-zA-Z0-9._-]")),QStringLiteral("_"));result.save(evidence+QStringLiteral("/")+name+QStringLiteral("-actual.png"));expected.save(evidence+QStringLiteral("/")+name+QStringLiteral("-expected.png"));}QVERIFY2(alpha<=1,qPrintable(QStringLiteral("Alpha maximum %1; RGB %2").arg(alpha).arg(color)));QVERIFY2(color<=2,qPrintable(QStringLiteral("Premultiplied RGB maximum %1").arg(color)));QCOMPARE(layer.pixels.contentIdentity(),identity);
    }
    void invisibleStyledSubtreesDoNotConsumeRenderBudget_data(){
        QTest::addColumn<int>("mode");QTest::newRow("hidden-layer")<<0;QTest::newRow("zero-opacity-layer")<<1;QTest::newRow("hidden-parent")<<2;QTest::newRow("zero-opacity-parent")<<3;
    }
    void invisibleStyledSubtreesDoNotConsumeRenderBudget(){
        QFETCH(int,mode);auto pool=std::make_shared<PagePool>(1024*1024,4*1024*1024);auto base=blankDocument({64,48},pool);base.layers[0].pixels.setPixel(9,7,QColor(31,67,129));auto scene=base;Layer hidden{baseLayer(QStringLiteral("raster"),QStringLiteral("Invisible large styled source")),TiledImage(12000,8000,pool),TiledImage(12000,8000,pool)};hidden.pixels.setPixel(0,0,Qt::blue);hidden.mask.setPixel(0,0,Qt::white);hidden.properties[QStringLiteral("scale")]=.01;hidden.properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("feather"),40},{QStringLiteral("density"),1},{QStringLiteral("scale"),.01},{QStringLiteral("defaultColor"),255}};hidden.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("colorOverlay"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("opacity"),.5},{QStringLiteral("color"),QStringLiteral("#2367ab")}}}};
        if(mode<2)hidden.properties[mode==0?QStringLiteral("visible"):QStringLiteral("opacity")]=mode==0?QJsonValue(false):QJsonValue(0.);else{Layer parent{baseLayer(QStringLiteral("group"),QStringLiteral("Invisible parent")),{}, {}};parent.properties[mode==2?QStringLiteral("visible"):QStringLiteral("opacity")]=mode==2?QJsonValue(false):QJsonValue(0.);hidden.properties[QStringLiteral("parentId")]=parent.id();scene.layers.push_back(parent);}scene.layers.push_back(hidden);const auto pixels=hidden.pixels.contentIdentity(),mask=hidden.mask.contentIdentity();
        QCOMPARE(renderReservation(scene),renderReservation(base));QVERIFY(!hasLayerEffects(scene));const auto expected=render(base,QRect({},base.size()));QCOMPARE(render(scene,QRect({},scene.size())),expected);int checks=0;const auto tiled=renderTiled(scene,QRect({},scene.size()),pool,false,[&]{return ++checks>10;});QCOMPARE(tiled.region(QRect({},scene.size())).convertToFormat(expected.format()),expected);QVERIFY(checks<=10);QCOMPARE(hidden.pixels.contentIdentity(),pixels);QCOMPARE(hidden.mask.contentIdentity(),mask);
    }
    void failedPageDeletionKeepsPhysicalQuotaAndRetries(){
#ifdef Q_OS_WIN
        auto pool=std::make_shared<PagePool>();auto page=pool->create(QByteArray(512*512*4,'p'));pool->trim();const auto backing=page->backing;const auto physical=QFileInfo(backing).size();QVERIFY(physical>0);HANDLE held=CreateFileW(reinterpret_cast<LPCWSTR>(backing.utf16()),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(held!=INVALID_HANDLE_VALUE);const auto release=qScopeGuard([&]{if(held!=INVALID_HANDLE_VALUE)CloseHandle(held);});page.reset();QVERIFY(QFileInfo::exists(backing));QCOMPARE(pool->stats().pages,0);QCOMPARE(pool->stats().disk,physical);pool.reset();QCOMPARE(PagePool::globalStats().disk,physical);CloseHandle(held);held=INVALID_HANDLE_VALUE;auto next=std::make_shared<PagePool>();next->trim();QVERIFY(!QFileInfo::exists(backing));QCOMPARE(PagePool::globalStats().disk,qint64(0));
#endif
    }
    void productionPoolsShareProcessBudgetAndKeepOwnership(){
        constexpr qint64 limit=192LL*1024*1024;auto first=std::make_shared<PagePool>(),second=std::make_shared<PagePool>();std::vector<std::shared_ptr<Page>> a,b;std::vector<QByteArray> ah,bh;
        for(int i=0;i<128;++i){QByteArray bytes(512*512*4,char(i));ah.push_back(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256));a.push_back(first->create(bytes));}
        for(int i=0;i<128;++i){QByteArray bytes(512*512*4,char(i+128));bh.push_back(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256));b.push_back(second->create(bytes));}
        const auto initial=PagePool::globalStats();QCOMPARE(initial.pages,256);QVERIFY(initial.resident<=limit);QCOMPARE(initial.disk,qint64(0));QVERIFY(std::any_of(a.begin(),a.end(),[](const auto &page){return page->compressedResident;}));QCOMPARE(first->stats().pages,128);QCOMPARE(second->stats().pages,128);QCOMPARE(first->stats().resident+second->stats().resident,initial.resident);const auto retained=second->stats().resident;first->trim();QCOMPARE(first->stats().resident,qint64(0));QVERIFY(first->stats().disk>0);QCOMPARE(second->stats().resident,retained);
        std::atomic_bool intact=true;const auto read=[&](const std::shared_ptr<PagePool> &pool,const auto &pages,const auto &hashes){for(size_t i=0;i<pages.size();++i){if(QCryptographicHash::hash(pool->read(pages[i]),QCryptographicHash::Sha256)!=hashes[i]||PagePool::globalStats().resident>limit)intact.store(false);}};std::thread left([&]{read(first,a,ah);}),right([&]{read(second,b,bh);});left.join();right.join();QVERIFY(intact.load());QVERIFY(PagePool::globalStats().resident<=limit);
        first.reset();QCOMPARE(QCryptographicHash::hash(second->read(a[64]),QCryptographicHash::Sha256),ah[64]);a.clear();QCOMPARE(PagePool::globalStats().pages,128);QCOMPARE(second->stats().pages,128);b.clear();second->trim();QCOMPARE(second->stats().pages,0);QCOMPARE(PagePool::globalStats().pages,0);QCOMPARE(PagePool::globalStats().resident,qint64(0));QCOMPARE(PagePool::globalStats().disk,qint64(0));
        auto isolated=std::make_shared<PagePool>(1024*1024,4*1024*1024);const auto foreign=isolated->create(QByteArray(512*512*4,'x'));QVERIFY_THROWS_EXCEPTION(std::runtime_error,second->read(foreign));QCOMPARE(isolated->read(foreign),QByteArray(512*512*4,'x'));QCOMPARE(PagePool::globalStats().pages,0);
    }
    void pendingDeletionConsumesQuotaWithoutBlockingExistingReads(){
#ifdef Q_OS_WIN
        const auto noise=[](quint32 seed){QByteArray bytes(512*512*4,0);for(auto &value:bytes){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;value=char(seed);}return bytes;};
        auto pool=std::make_shared<PagePool>(1024*1024,4*1024*1024);auto orphan=pool->create(noise(17));pool->trim();const auto backing=orphan->backing;const auto physical=QFileInfo(backing).size();HANDLE held=CreateFileW(reinterpret_cast<LPCWSTR>(backing.utf16()),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(held!=INVALID_HANDLE_VALUE);const auto release=qScopeGuard([&]{if(held!=INVALID_HANDLE_VALUE)CloseHandle(held);});orphan.reset();QCOMPARE(pool->stats().pendingDeletes,1);QCOMPARE(pool->stats().disk,physical);
        const auto aBytes=noise(31),bBytes=noise(47),cBytes=noise(61);auto a=pool->create(aBytes),b=pool->create(bBytes);QVERIFY_THROWS_EXCEPTION(std::runtime_error,pool->create(cBytes));QCOMPARE(pool->stats().pages,2);QCOMPARE(pool->read(a),aBytes);QCOMPARE(pool->read(b),bBytes);QCOMPARE(pool->stats().pendingDeletes,1);QVERIFY(pool->stats().disk<=4*1024*1024);
        CloseHandle(held);held=INVALID_HANDLE_VALUE;pool->trim();QVERIFY(!QFileInfo::exists(backing));QCOMPARE(pool->stats().pendingDeletes,0);auto c=pool->create(cBytes);QCOMPARE(pool->read(a),aBytes);QCOMPARE(pool->read(b),bBytes);QCOMPARE(pool->read(c),cBytes);a.reset();b.reset();c.reset();pool->trim();const auto final=pool->stats();QCOMPARE(final.pages,0);QCOMPARE(final.resident,qint64(0));QCOMPARE(final.disk,qint64(0));QCOMPARE(final.pendingDeletes,0);
#endif
    }
    void maskDensityRoundingMatchesPreviousMaskSurface(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/mask-density-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto reference=QJsonDocument::fromJson(file.readAll()).object();auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({256,1},pool);auto &layer=snapshot.layers[0];QImage mask(256,1,QImage::Format_RGBA8888);for(int gray=0;gray<256;++gray)mask.setPixelColor(gray,0,QColor(gray,gray,gray));layer.mask=TiledImage::fromImage(mask,pool);const auto identity=layer.mask.contentIdentity();
        for(const auto &entry:reference.value(QStringLiteral("cases")).toArray()){const auto item=entry.toObject();layer.properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),0},{QStringLiteral("y"),0},{QStringLiteral("scale"),1},{QStringLiteral("density"),item.value(QStringLiteral("density"))},{QStringLiteral("feather"),0},{QStringLiteral("enabled"),true},{QStringLiteral("defaultColor"),255}};const auto actual=renderMask(layer,QRect(0,0,256,1));const auto alpha=item.value(QStringLiteral("alpha")).toArray();QCOMPARE(alpha.size(),256);for(int gray=0;gray<256;++gray)QCOMPARE(qAlpha(actual.pixel(gray,0)),alpha[gray].toInt());}
        QCOMPARE(layer.mask.contentIdentity(),identity);
    }
    void maskAndMergeAdmissionUsesBoundedSourceFootprints(){
        auto source=blankDocument({12000,8000},std::make_shared<PagePool>());auto &layer=source.layers[0];layer.properties[QStringLiteral("rotation")]=27;layer.properties[QStringLiteral("scaleY")]=.8;layer.properties[QStringLiteral("skew")]=.2;layer.mask=TiledImage(12000,8000,layer.pixels.pool());layer.properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),0},{QStringLiteral("y"),0},{QStringLiteral("scale"),1},{QStringLiteral("rotation"),37},{QStringLiteral("density"),.75},{QStringLiteral("feather"),2},{QStringLiteral("enabled"),true},{QStringLiteral("linked"),false},{QStringLiteral("defaultColor"),255}};layer.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("colorOverlay"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("color"),QStringLiteral("#27659f")},{QStringLiteral("opacity"),.25}}}};
        const qint64 budget=512LL*1024*1024;QVERIFY(pixelCommandReservation(source,QStringLiteral("applyMask"))<budget);QVERIFY(pixelCommandReservation(source,QStringLiteral("copySelection"))<budget);QVERIFY(pixelCommandReservation(source,QStringLiteral("expandMask"),true)<budget);QVERIFY(flattenReservation(source,QStringLiteral("mergeVisible"))<budget);layer.properties[QStringLiteral("scale")]=.01;layer.properties[QStringLiteral("scaleY")]=.01;QVERIFY(pixelCommandReservation(source,QStringLiteral("applyMask"))>budget);
    }
    void styledMaskApplicationIsPagedAndPreservesUndoCancellation(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({1100,760},pool);QImage raw(source.size(),QImage::Format_RGBA8888);raw.fill(QColor(140,60,30,180));{QPainter painter(&raw);painter.fillRect(480,490,90,95,QColor(40,130,220));painter.setCompositionMode(QPainter::CompositionMode_Clear);painter.fillRect(505,510,13,17,Qt::transparent);}source.layers[0].pixels=TiledImage::fromImage(raw,pool);source=pixelCommand(source,QStringLiteral("addMask"),{},Qt::black,1,false,pool);source.layers[0].properties[QStringLiteral("opacity")]=.7;auto mask=source.layers[0].properties.value(QStringLiteral("mask")).toObject();mask[QStringLiteral("density")]=.75;mask[QStringLiteral("feather")]=2;source.layers[0].properties[QStringLiteral("mask")]=mask;source.layers[0].mask.setPixel(511,512,Qt::black);source.layers[0].properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("gradientOverlay"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("color"),QStringLiteral("#ed5577")},{QStringLiteral("color2"),QStringLiteral("#3399dd")},{QStringLiteral("angle"),37},{QStringLiteral("opacity"),.6}}},{QStringLiteral("dropShadow"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("size"),7},{QStringLiteral("distance"),5},{QStringLiteral("opacity"),.5}}}};const auto pixels=source.layers[0].pixels.contentIdentity(),maskIdentity=source.layers[0].mask.contentIdentity();const auto expected=render(source,QRect({},source.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);Document document(source);QVERIFY(document.edit(QStringLiteral("Apply mask"),[&](Snapshot &state){state=pixelCommand(state,QStringLiteral("applyMask"),{},Qt::black,1,false,pool);}));QVERIFY(document.snapshot().layers[0].mask.isNull());QVERIFY(!document.snapshot().layers[0].properties.contains(QStringLiteral("styles")));const auto actual=render(document.snapshot(),QRect({},source.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);int maximum=0;for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width()*4;++x)maximum=std::max(maximum,std::abs(int(actual.constScanLine(y)[x])-int(expected.constScanLine(y)[x])));QVERIFY2(maximum<=1,qPrintable(QString::number(maximum)));QVERIFY(document.undo());QVERIFY(!document.dirty());QCOMPARE(document.snapshot().layers[0].properties,source.layers[0].properties);QCOMPARE(document.snapshot().layers[0].pixels.contentIdentity(),pixels);QCOMPARE(document.snapshot().layers[0].mask.contentIdentity(),maskIdentity);int checks=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,document.edit(QStringLiteral("Cancel mask"),[&](Snapshot &state){state=pixelCommand(state,QStringLiteral("applyMask"),{},Qt::black,1,false,pool,[&]{return ++checks>4;});}));QVERIFY(!document.inTransaction());QVERIFY(!document.dirty());QCOMPARE(document.snapshot().layers[0].pixels.contentIdentity(),pixels);QCOMPARE(document.snapshot().layers[0].mask.contentIdentity(),maskIdentity);
    }
    void gradientMaskRespectsPartialAndZeroOpacity(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({600,140},pool);source=pixelCommand(source,QStringLiteral("hideMask"),{},Qt::black,1,false,pool);const auto original=source.layers[0].mask.contentIdentity();const auto point=[](double x){return QJsonObject{{QStringLiteral("x"),x},{QStringLiteral("y"),70}};};QJsonObject gradient{{QStringLiteral("type"),QStringLiteral("linear")},{QStringLiteral("start"),point(0)},{QStringLiteral("end"),point(600)},{QStringLiteral("stops"),QJsonArray{QJsonObject{{QStringLiteral("position"),0},{QStringLiteral("color"),QStringLiteral("#ffffff")},{QStringLiteral("opacity"),1}},QJsonObject{{QStringLiteral("position"),1},{QStringLiteral("color"),QStringLiteral("#ffffff")},{QStringLiteral("opacity"),1}}}}};const auto quarter=gradientMask(source,gradient,{},.25,pool);for(QPoint point:{QPoint(20,20),QPoint(511,70),QPoint(512,70),QPoint(590,120)})QVERIFY(std::abs(quarter.layers[0].mask.pixel(point.x(),point.y()).red()-64)<=1);const auto zero=gradientMask(source,gradient,{},0,pool);QCOMPARE(zero.layers[0].mask.contentIdentity(),original);QCOMPARE(source.layers[0].mask.contentIdentity(),original);
    }
    void jpegBackgroundDoesNotCreateClippingAnchor(){
        auto source=blankDocument({40,30},std::make_shared<PagePool>());QImage red(source.size(),QImage::Format_RGBA8888);red.fill(Qt::red);source.layers[0].pixels=TiledImage::fromImage(red,source.layers[0].pixels.pool());source.layers[0].properties[QStringLiteral("clipping")]=true;QBuffer output;QVERIFY(output.open(QIODevice::WriteOnly));writeRenderedImage(output,source,QStringLiteral("jpeg"));const auto image=QImage::fromData(output.data(),"JPEG");QCOMPARE(image.pixelColor(20,15),QColor(Qt::white));QVERIFY(source.layers[0].properties.value(QStringLiteral("clipping")).toBool());QCOMPARE(source.layers.size(),size_t(1));
    }
    void jpegWhiteBackgroundParticipatesInLayerBlending(){
        auto source=blankDocument({40,30},std::make_shared<PagePool>());source.layers[0].pixels.setPixel(4,5,Qt::red);source.layers[0].properties[QStringLiteral("blend")]=QStringLiteral("screen");const auto identity=source.layers[0].pixels.contentIdentity();QBuffer jpeg;QVERIFY(jpeg.open(QIODevice::WriteOnly));writeRenderedImage(jpeg,source,QStringLiteral("jpeg"));const auto white=QImage::fromData(jpeg.data(),"JPEG");QVERIFY(!white.isNull());for(int y=0;y<white.height();++y)for(int x=0;x<white.width();++x)QCOMPARE(white.pixelColor(x,y),QColor(Qt::white));QCOMPARE(source.layers.size(),size_t(1));QCOMPARE(source.layers[0].pixels.contentIdentity(),identity);QBuffer png;QVERIFY(png.open(QIODevice::WriteOnly));writeRenderedImage(png,source,QStringLiteral("png"));const auto transparent=QImage::fromData(png.data(),"PNG");QCOMPARE(transparent.pixelColor(4,5),QColor(Qt::red));QCOMPARE(transparent.pixelColor(0,0).alpha(),0);
    }
    void jpegMatchesPreviousExport_data(){
        QTest::addColumn<QJsonObject>("reference");QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/jpeg-export-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));for(const auto &value:QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();QTest::newRow(entry.value(QStringLiteral("name")).toString().toUtf8().constData())<<entry;}
    }
    void jpegMatchesPreviousExport(){
        QFETCH(QJsonObject,reference);const int width=reference.value(QStringLiteral("width")).toInt(),height=reference.value(QStringLiteral("height")).toInt();const auto bytes=QByteArray::fromBase64(reference.value(QStringLiteral("input")).toString().toLatin1());const QImage input(reinterpret_cast<const uchar *>(bytes.constData()),width,height,QImage::Format_RGBA8888);QBuffer output;QVERIFY(output.open(QIODevice::WriteOnly));writeJpeg(output,input.size(),[&](int row){return input.copy(0,row,width,1);},reference.value(QStringLiteral("quality")).toInt(),300);const auto actual=QImage::fromData(output.data(),"JPEG").convertToFormat(QImage::Format_RGB888);const auto expected=QImage::fromData(QByteArray::fromBase64(reference.value(QStringLiteral("jpeg")).toString().toLatin1()),"JPEG").convertToFormat(QImage::Format_RGB888);QCOMPARE(actual.size(),expected.size());int maximum=0;for(int y=0;y<height;++y)for(int x=0;x<width*3;++x)maximum=std::max(maximum,std::abs(int(actual.constScanLine(y)[x])-int(expected.constScanLine(y)[x])));if(maximum){const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){const auto name=reference.value(QStringLiteral("name")).toString();QFile file(QDir(evidence).filePath(name+QStringLiteral("-actual.jpg")));QVERIFY(file.open(QIODevice::WriteOnly));file.write(output.data());actual.save(QDir(evidence).filePath(name+QStringLiteral("-actual.png")));expected.save(QDir(evidence).filePath(name+QStringLiteral("-expected.png")));}}QCOMPARE(maximum,0);
    }
    void jpegMetadataCancellationAndWriteFailure(){
        QImage input(521,97,QImage::Format_RGBA8888);input.fill(QColor(60,130,210,130));const auto profile=QColorSpace(QColorSpace::SRgb).iccProfile();QVERIFY(!profile.isEmpty());QBuffer output;QVERIFY(output.open(QIODevice::WriteOnly));writeJpeg(output,input.size(),[&](int y){return input.copy(0,y,input.width(),1);},92,300,profile);const auto encoded=output.data();const auto decoded=QImage::fromData(encoded,"JPEG");QCOMPARE(decoded.size(),input.size());QCOMPARE(qRound(decoded.dotsPerMeterX()*.0254),300);QCOMPARE(qRound(decoded.dotsPerMeterY()*.0254),300);QCOMPARE(decoded.colorSpace().iccProfile(),profile);
        QTemporaryDir directory;const auto path=directory.filePath(QStringLiteral("protected.jpg"));{QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));QCOMPARE(file.write(encoded),encoded.size());}int checks=0;{QSaveFile target(path);QVERIFY(target.open(QIODevice::WriteOnly));QVERIFY_THROWS_EXCEPTION(std::runtime_error,writeJpeg(target,input.size(),[&](int y){return input.copy(0,y,input.width(),1);},92,300,profile,[&]{return ++checks>8;}));}QFile unchanged(path);QVERIFY(unchanged.open(QIODevice::ReadOnly));QCOMPARE(unchanged.readAll(),encoded);QVERIFY(checks>8);
        class ThrowingOutput final:public QIODevice{qint64 readData(char *,qint64)override{return -1;}qint64 writeData(const char *,qint64)override{throw std::runtime_error("injected destination failure");}} failure;QVERIFY(failure.open(QIODevice::WriteOnly));QVERIFY_THROWS_EXCEPTION(std::runtime_error,writeJpeg(failure,input.size(),[&](int y){return input.copy(0,y,input.width(),1);}));QVERIFY_THROWS_EXCEPTION(std::runtime_error,writeJpeg(output,input.size(),[&](int){return QImage();}));QVERIFY_THROWS_EXCEPTION(std::runtime_error,writeJpeg(output,input.size(),[&](int y){return input.copy(0,y,input.width(),1);},0));
    }
    void pagedPixelHashMatchesIndependentRgbaAcrossPartialTiles(){
        QImage image(1031,1025,QImage::Format_RGBA8888);quint32 value=0x59cf731b;
        for(qsizetype index=0;index<image.sizeInBytes();++index){value^=value<<13;value^=value>>17;value^=value<<5;image.bits()[index]=uchar(value);}
        const auto expected=QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(image.constBits()),image.sizeInBytes()),QCryptographicHash::Sha256);
        auto pool=std::make_shared<PagePool>(1024*1024,16*1024*1024);const auto pixels=TiledImage::fromImage(image,pool);pool->trim();QCOMPARE(pixels.pixelHash(),expected);QVERIFY(pool->stats().resident<=1024*1024);auto copy=pixels;copy.setPixel(1029,1023,Qt::red);QVERIFY(copy.pixelHash()!=expected);QCOMPARE(pixels.pixelHash(),expected);
    }
    void pageQuotaRefusalKeepsEveryExistingSourceReadable(){
        auto pool=std::make_shared<PagePool>(1024*1024,4LL*1024*1024);std::vector<std::shared_ptr<Page>> pages;std::vector<QByteArray> hashes;quint32 random=0x589a739d;bool refused=false;
        for(int attempt=0;attempt<8;++attempt){QByteArray bytes(512*512*4,0);for(auto &value:bytes){random^=random<<13;random^=random>>17;random^=random<<5;value=char(random);}const auto hash=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);try{pages.push_back(pool->create(bytes));hashes.push_back(hash);}catch(const std::runtime_error &){refused=true;break;}}
        QVERIFY(refused);QVERIFY(!pages.empty());for(size_t i=0;i<pages.size();++i)QCOMPARE(QCryptographicHash::hash(pool->read(pages[i]),QCryptographicHash::Sha256),hashes[i]);const auto stats=pool->stats();QVERIFY(stats.resident<=1024*1024);QVERIFY(stats.disk<=4LL*1024*1024);pages.clear();pool->trim();QCOMPARE(pool->stats().pages,0);QCOMPARE(pool->stats().disk,qint64(0));
    }
    void highResolutionPsdEffectDimensionsAreNotScaledTwice(){
        using namespace compositor::psd;
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({64,64},pool);
        const QJsonObject shadow{{s("_classID"),s("DrSh")},{s("enab"),true},{s("blur"),unit(13)},{s("Dstn"),unit(8)},{s("Opct"),unit(40,"#Prc")}};
        const auto bytes=packBlock([&](Writer &w){w.u32(0);versionDescriptor(w,QJsonObject{{s("_classID"),s("null")},{s("Scl "),unit(416.6666667,"#Prc")},{s("DrSh"),shadow}});});
        QStringList warnings;bool confirmation=false;importMetadata(scene.layers[0],Blocks{{"lfx2",bytes}},scene.size(),300,warnings,confirmation);
        const auto effect=scene.layers[0].properties.value(s("styles")).toObject().value(s("dropShadow")).toObject();QCOMPARE(effect.value(s("size")).toDouble(),13.);QCOMPARE(effect.value(s("distance")).toDouble(),8.);
    }
    void mappedAttachmentOwnsItsLifetime(){
        QString path;QByteArray data(4*1024*1024,'A');data.back()='Z';{
            Layer first;setLayerAttachment(first,QStringLiteral("source"),data);QVERIFY(first.attachmentStorage.contains(QStringLiteral("source")));path=first.attachmentStorage.value(QStringLiteral("source"))->fileName();Layer copy=first;first={};QVERIFY(QFileInfo::exists(path));QCOMPARE(copy.attachments.value(QStringLiteral("source")).front(),'A');QCOMPARE(copy.attachments.value(QStringLiteral("source")).back(),'Z');
        }QVERIFY(!QFileInfo::exists(path));
    }
    void photoshopTextGammaBlend(){
        QImage target(1,1,QImage::Format_RGBA8888),source(1,1,QImage::Format_RGBA8888);target.fill(QColor(245,225,196));source.fill(QColor(25,59,73,165));blendTextGamma(target,source,1,1.45);const auto actual=target.pixelColor(0,0);QVERIFY(qAbs(actual.red()-131)<=1);QVERIFY(qAbs(actual.green()-132)<=1);QVERIFY(qAbs(actual.blue()-125)<=1);QCOMPARE(actual.alpha(),255);
        target.fill(Qt::transparent);blendTextGamma(target,source,1,1.45);QCOMPARE(target.pixelColor(0,0).alpha(),165);QVERIFY(qAbs(target.pixelColor(0,0).red()-25)<=1);
    }
    void embeddedSmartObjectContentAndNativeRoundtrip(){
        using namespace compositor::psd;
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({64,64},pool);QImage image(32,32,QImage::Format_RGBA8888);image.fill(QColor(QStringLiteral("#cb7135")));QByteArray png;QBuffer buffer(&png);QVERIFY(buffer.open(QIODevice::WriteOnly));QVERIFY(image.save(&buffer,"PNG"));
        auto &layer=scene.layers[0];layer.pixels=TiledImage::fromImage(image,pool);layer.properties[s("x")]=4;layer.properties[s("y")]=7;
        const auto id=QStringLiteral("embedded-example");const QJsonArray points{4,7,36,7,36,39,4,39};const QJsonObject descriptor{{s("_classID"),s("null")},{s("Idnt"),id},{s("Trnf"),points},{s("nonAffineTransform"),points},{s("Sz  "),QJsonObject{{s("_classID"),s("Pnt ")},{s("Wdth"),32},{s("Hght"),32}}}};
        QStringList warnings;const auto data=packBlock([&](Writer &w){w.bytes("soLD");w.u32(4);versionDescriptor(w,descriptor);});importSmartObject(layer,Blocks{{"SoLd",data}},EmbeddedSources{{id,{s("source.png"),png}}},warnings);QVERIFY(warnings.isEmpty());QCOMPARE(openSmartObject(layer,pool).layers[0].pixels.pixelHash(),layer.pixels.pixelHash());
        Document document(scene);auto content=openSmartObject(layer,pool);image.fill(QColor(QStringLiteral("#298fab")));content.layers[0].pixels=TiledImage::fromImage(image,pool);QVERIFY(document.edit(QStringLiteral("Edit content"),[&](Snapshot &state){replaceSmartObject(state,layer.id(),content,pool);}));QVERIFY(document.snapshot().layers[0].attachments!=layer.attachments);QVERIFY(document.undo());QCOMPARE(document.snapshot().layers[0].attachments,layer.attachments);QVERIFY(document.redo());
        QTemporaryDir dir;const auto native=dir.filePath(s("smart.ccompx"));ProjectStore::save(native,document.snapshot());const auto reopened=ProjectStore::load(native,pool);QCOMPARE(reopened.layers[0].attachments,document.snapshot().layers[0].attachments);QCOMPARE(reopened.layers[0].pixels.pixelHash(),document.snapshot().layers[0].pixels.pixelHash());QVERIFY_THROWS_EXCEPTION(std::runtime_error,ProjectStore::save(dir.filePath(s("old.ccomp")),reopened,true));
        const auto psd=dir.filePath(s("smart.psd"));PsdStore::save(psd,reopened);const auto returned=PsdStore::load(psd,pool);QCOMPARE(returned.snapshot.layers[0].attachments,reopened.layers[0].attachments);QCOMPARE(returned.snapshot.layers[0].pixels.pixelHash(),reopened.layers[0].pixels.pixelHash());QCOMPARE(openSmartObject(returned.snapshot.layers[0],pool).layers[0].pixels.pixelHash(),content.layers[0].pixels.pixelHash());
    }
    void preservedPsdEffectsMatchOriginalAdapter_data(){
        QTest::addColumn<QJsonObject>("entry");QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/psd-effects-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto cases=QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray();QCOMPARE(cases.size(),14);for(const auto &value:cases){const auto entry=value.toObject();QTest::newRow(qPrintable(entry.value(QStringLiteral("name")).toString()))<<entry;}
    }
    void preservedPsdEffectsMatchOriginalAdapter(){
        QFETCH(QJsonObject,entry);QTemporaryDir directory;QFile file(directory.filePath(QStringLiteral("input.psd")));QVERIFY(file.open(QIODevice::WriteOnly));const auto input=QByteArray::fromBase64(entry.value(QStringLiteral("input")).toString().toLatin1());QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(input,QCryptographicHash::Sha256).toHex()),entry.value(QStringLiteral("inputSHA256")).toString());file.write(input);file.close();auto pool=std::make_shared<PagePool>();const auto imported=PsdStore::load(file.fileName(),pool);QCOMPARE(imported.snapshot.layers.size(),size_t(1));QCOMPARE(imported.snapshot.layers[0].properties.value(QStringLiteral("psdEffects")),entry.value(QStringLiteral("effects")));const auto id=imported.snapshot.layers[0].id();const auto identity=imported.snapshot.layers[0].pixels.contentIdentity();const auto path=directory.filePath(QStringLiteral("effects.ccompx"));ProjectStore::save(path,imported.snapshot);const auto reopened=ProjectStore::load(path,pool);QCOMPARE(reopened.find(id)->properties.value(QStringLiteral("psdEffects")),entry.value(QStringLiteral("effects")));QCOMPARE(imported.snapshot.layers[0].pixels.contentIdentity(),identity);
    }
    void maskedShadowIntermediateReference(){
        QFile fixture(QStringLiteral(COMPOSITOR_FIXTURES "/masked-shadow-stage-oracles.json"));QVERIFY(fixture.open(QIODevice::ReadOnly));QJsonArray results;
        for(const auto &item:QJsonDocument::fromJson(fixture.readAll()).object().value(QStringLiteral("cases")).toArray()){
            const auto entry=item.toObject();QTemporaryDir directory;QFile file(directory.filePath(QStringLiteral("input.ccomp")));QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(entry.value(QStringLiteral("project")).toObject()).toJson());file.close();auto pool=std::make_shared<PagePool>();auto source=ProjectStore::load(file.fileName(),pool);const auto owner=source.layers[0];const auto box=entry.value(QStringLiteral("box")).toObject();const QRect area(box.value(QStringLiteral("x")).toInt(),box.value(QStringLiteral("y")).toInt(),box.value(QStringLiteral("width")).toInt(),box.value(QStringLiteral("height")).toInt());
            const auto decode=[&](const char *key){return QImage::fromData(QByteArray::fromBase64(entry.value(QString::fromLatin1(key)).toString().toLatin1()),"PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);};const auto expectedRaw=decode("raw"),expectedMask=decode("mask"),expected=decode("output");source.layers[0].properties[QStringLiteral("stylesEnabled")]=false;const auto actualRaw=render(source,area,1,false).convertToFormat(QImage::Format_ARGB32_Premultiplied),actualMask=renderMask(owner,area).convertToFormat(QImage::Format_ARGB32_Premultiplied);const auto actual=applyEffectsTiled(TiledImage::fromImage(expectedRaw,pool),owner.properties,pool,area.topLeft()).region(QRect({},area.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);
            int raw=0,mask=0,alpha=0,color=0;for(int y=0;y<area.height();++y)for(int x=0;x<area.width();++x){raw=std::max(raw,std::abs(qAlpha(actualRaw.pixel(x,y))-qAlpha(expectedRaw.pixel(x,y))));mask=std::max(mask,std::abs(qAlpha(actualMask.pixel(x,y))-qAlpha(expectedMask.pixel(x,y))));alpha=std::max(alpha,std::abs(qAlpha(actual.pixel(x,y))-qAlpha(expected.pixel(x,y))));for(int c=0;c<4;++c)color=std::max(color,std::abs(int(actual.constScanLine(y)[x*4+c])-int(expected.constScanLine(y)[x*4+c])));}
            results.append(QJsonObject{{QStringLiteral("name"),entry.value(QStringLiteral("name"))},{QStringLiteral("rawAlpha"),raw},{QStringLiteral("maskAlpha"),mask},{QStringLiteral("effectAlpha"),alpha},{QStringLiteral("effectPremul"),color}});
            const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QFile report(evidence+QStringLiteral("/masked-shadow-stages.json"));QVERIFY(report.open(QIODevice::WriteOnly));report.write(QJsonDocument(results).toJson());actualRaw.save(evidence+QStringLiteral("/shadow-raw-native.png"));expectedRaw.save(evidence+QStringLiteral("/shadow-raw-previous.png"));actualMask.save(evidence+QStringLiteral("/shadow-mask-native.png"));expectedMask.save(evidence+QStringLiteral("/shadow-mask-previous.png"));}
            QVERIFY(raw<=1);QVERIFY(mask<=1);QVERIFY2(alpha<=1&&color<=2,qPrintable(QStringLiteral("Same input: alpha %1 premul %2").arg(alpha).arg(color)));
        }
    }
    void pagedCompositionPreviousPixels_data(){baselineComposition_data();}
    void pagedCompositionPreviousPixels(){
        QFETCH(QJsonObject,reference);QTemporaryDir directory;QFile file(directory.filePath(QStringLiteral("reference.ccomp")));QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(reference.value(QStringLiteral("project")).toObject()).toJson());file.close();auto pool=std::make_shared<PagePool>();const auto source=ProjectStore::load(file.fileName(),pool);const auto result=renderTiled(source,QRect({},source.size()),pool);const auto image=result.region(QRect({},source.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);const auto expected=QByteArray::fromBase64(reference.value(QStringLiteral("output")).toString().toLatin1());int color=0,alpha=0;
        for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){const int offset=(y*image.width()+x)*4,a=uchar(expected[offset+3]);const auto pixel=image.pixel(x,y);alpha=std::max(alpha,std::abs(qAlpha(pixel)-a));for(int c=0;c<3;++c){const int actual=c==0?qRed(pixel):c==1?qGreen(pixel):qBlue(pixel);color=std::max(color,std::abs(actual-qRound(uchar(expected[offset+c])*a/255.)));}}
        QVERIFY2(alpha<=reference.value(QStringLiteral("maxAlphaDifference")).toInt(),qPrintable(QStringLiteral("alpha %1").arg(alpha)));QVERIFY2(color<=reference.value(QStringLiteral("maxPremultipliedDifference")).toInt(),qPrintable(QStringLiteral("color %1").arg(color)));
    }
    void passThroughMixMatchesIndependentPixelOracle_data(){
        QTest::addColumn<bool>("masked");QTest::addColumn<bool>("boarded");
        QTest::newRow("opacity")<<false<<false;QTest::newRow("opacity-mask")<<true<<false;QTest::newRow("opacity-artboard")<<false<<true;QTest::newRow("opacity-mask-artboard")<<true<<true;
    }
    void passThroughMixMatchesIndependentPixelOracle(){
        QFETCH(bool,masked);QFETCH(bool,boarded);const auto s=[](const char *value){return QString::fromLatin1(value);};const QSize size(32,24);auto pool=std::make_shared<PagePool>();auto state=blankDocument(size,pool);
        QImage background(size,QImage::Format_RGBA8888),foreground(size,QImage::Format_RGBA8888),maskPixels(size,QImage::Format_RGBA8888);
        for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x){background.setPixelColor(x,y,(x+y)%3?QColor(37,83,129):QColor(Qt::transparent));foreground.setPixelColor(x,y,QColor(171,x*7%256,y*11%256,65+(x+y)%3*72));const int gray=(x*29+y*17)%256;maskPixels.setPixelColor(x,y,QColor(gray,gray,gray));}
        state.layers[0].pixels=TiledImage::fromImage(background,pool);Layer group{baseLayer(s("group"),s("Pass-through oracle")),{},{}},child{baseLayer(s("raster"),s("Child")),TiledImage::fromImage(foreground,pool),{}};const double opacity=.63,density=.73,left=4.375,top=3.625,right=left+19,bottom=top+15;
        group.properties[s("blend")]=s("pass-through");group.properties[s("opacity")]=opacity;child.properties[s("parentId")]=group.id();
        if(boarded){group.properties[s("x")]=left;group.properties[s("y")]=top;group.properties[s("artboard")]=QJsonObject{{s("width"),19},{s("height"),15},{s("background"),s("transparent")}};}
        if(masked){group.mask=TiledImage::fromImage(maskPixels,pool);group.properties[s("mask")]=QJsonObject{{s("x"),0},{s("y"),0},{s("scale"),1},{s("rotation"),0},{s("enabled"),true},{s("defaultColor"),255},{s("density"),density},{s("feather"),0}};}
        state.layers.push_back(child);state.layers.push_back(group);
        // Independent reference: paint ordinary layers, then use the original
        // pixel/setPixel blend formula rather than either renderer cache path.
        QImage before(size,QImage::Format_ARGB32_Premultiplied);before.fill(Qt::transparent);{QPainter painter(&before);painter.drawImage(0,0,background);}QImage ink(size,QImage::Format_ARGB32_Premultiplied);ink.fill(Qt::transparent);{QPainter painter(&ink);painter.drawImage(0,0,foreground);}QImage after=before.copy();{QPainter painter(&after);painter.drawImage(0,0,ink);}QImage expected(size,QImage::Format_ARGB32_Premultiplied);
        for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x){const int gray=(x*29+y*17)%256;const int alpha=masked?qRound(255*(1-density)+(gray*.2126+gray*.7152+gray*.0722)*density):255;const double coverage=boarded?std::max(0.,std::min(x+1.,right)-std::max(double(x),left))*std::max(0.,std::min(y+1.,bottom)-std::max(double(y),top)):1.;const double weight=opacity*alpha/255.*coverage;const auto a=before.pixel(x,y),b=after.pixel(x,y);expected.setPixel(x,y,qRgba(qRound(qRed(a)*(1-weight)+qRed(b)*weight),qRound(qGreen(a)*(1-weight)+qGreen(b)*weight),qRound(qBlue(a)*(1-weight)+qBlue(b)*weight),qRound(qAlpha(a)*(1-weight)+qAlpha(b)*weight)));}
        QCOMPARE(render(state,QRect({},size),1,false),expected);
    }
    void preparedSourceSurfacesMatchNormalCache(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({96,80},pool);QImage background(96,80,QImage::Format_RGBA8888);background.fill(QColor(49,83,127,181));state.layers[0].pixels=TiledImage::fromImage(background,pool);const auto backgroundId=state.layers[0].id();
        Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Isolated group")),{},{} };group.properties[QStringLiteral("blend")]=QStringLiteral("source-over");group.properties[QStringLiteral("opacity")]=.73;
        QImage pixels(32,28,QImage::Format_RGBA8888),mask(32,28,QImage::Format_RGBA8888);for(int y=0;y<28;++y)for(int x=0;x<32;++x){pixels.setPixelColor(x,y,QColor(x*7,y*9,(x+y)*4,61+(x*13+y*17)%195));mask.setPixelColor(x,y,QColor(x*255/31,x*255/31,x*255/31));}
        Layer raster{baseLayer(QStringLiteral("raster"),QStringLiteral("Masked base")),TiledImage::fromImage(pixels,pool),TiledImage::fromImage(mask,pool)};raster.properties[QStringLiteral("parentId")]=group.id();raster.properties[QStringLiteral("x")]=18;raster.properties[QStringLiteral("y")]=14;raster.properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),18},{QStringLiteral("y"),14},{QStringLiteral("scale"),1},{QStringLiteral("rotation"),0},{QStringLiteral("enabled"),true},{QStringLiteral("density"),.75},{QStringLiteral("feather"),1.25},{QStringLiteral("defaultColor"),0}};
        Layer clipped{baseLayer(QStringLiteral("raster"),QStringLiteral("Clipped tint")),TiledImage::fromImage(pixels.mirrored(true,false),pool),{}};clipped.properties[QStringLiteral("parentId")]=group.id();clipped.properties[QStringLiteral("x")]=12;clipped.properties[QStringLiteral("y")]=19;clipped.properties[QStringLiteral("clipping")]=true;clipped.properties[QStringLiteral("blend")]=QStringLiteral("multiply");clipped.properties[QStringLiteral("opacity")]=.6;
        Layer text{baseLayer(QStringLiteral("text"),QStringLiteral("Cached gamma text")),TiledImage::fromImage(pixels,pool),{}};text.properties[QStringLiteral("parentId")]=group.id();text.properties[QStringLiteral("x")]=45.5;text.properties[QStringLiteral("y")]=11.25;text.properties[QStringLiteral("rotation")]=13;text.properties[QStringLiteral("textRasterCache")]=true;text.properties[QStringLiteral("textBlendGamma")]=1.45;text.properties[QStringLiteral("blend")]=QStringLiteral("source-over");text.properties[QStringLiteral("opacity")]=.67;
        state.layers.insert(state.layers.end(),{raster,clipped,text,group});QHash<QString,NativeLayerSurface> prepared;for(const auto &layer:state.layers)prepared.insert(layer.id(),nativeLayerSurface(layer,1));QVERIFY(!prepared.value(text.id()).pixels.isNull());
        for(const auto &rectangle:{QRect(0,0,96,80),QRect(9,11,50,40),QRect(-4,-3,81,63)})QCOMPARE(render(state,rectangle,1,true,false,true,{},true,&prepared),render(state,rectangle,1,true,false,true));
        auto partial=prepared;partial.remove(text.id());QCOMPARE(render(state,{0,0,96,80},1,true,false,true,{},true,&partial),render(state,{0,0,96,80},1,true,false,true));
        auto invalid=prepared;QImage poison(96,80,QImage::Format_ARGB32_Premultiplied);poison.fill(Qt::magenta);invalid[backgroundId]={poison,QRect(0,0,96,80)};QVERIFY(render(state,{0,0,96,80},1,true,false,true,{},true,&invalid)!=render(state,{0,0,96,80},1,true,false,true));
        for(double scale:{.63,1.25})QCOMPARE(render(state,{0,0,96,80},scale,true,false,true,{},true,&invalid),render(state,{0,0,96,80},scale,true,false,true));
    }
    void parallelSourcePreparationIsExactAndCancellationReleasesPages(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({8192,2048},pool);QImage patch(512,512,QImage::Format_RGBA8888);patch.fill(QColor(30,80,170,137));state.layers[0].pixels.replaceRegion({0,0},patch);Layer top{baseLayer(QStringLiteral("raster"),QStringLiteral("Other edge")),TiledImage::fromImage(patch,pool),{}};top.properties[QStringLiteral("x")]=7680;top.properties[QStringLiteral("y")]=1536;state.layers.push_back(top);
        QVERIFY(2*renderReservation(state,{516,516},{516,516})+8LL*1024*1024<=renderReservation(state)+qint64(state.size().width())*state.size().height()*6);
        {const auto actual=renderPresentationSource(state,pool);const auto reference=renderTiled(state,QRect({},state.size()),pool);QCOMPARE(actual.pixelHash(),reference.pixelHash());}
        const auto pages=pool->stats().pages;int calls=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,renderPresentationSource(state,pool,[&]{return ++calls>100;}));QCOMPARE(pool->stats().pages,pages);
    }
    void sharpPresentationPruningKeepsClippingBasesAndExactPixels(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({1100,760},pool);QImage image(state.size(),QImage::Format_RGBA8888);image.fill(QColor(70,120,180,137));state.layers[0].pixels=TiledImage::fromImage(image,pool);
        const auto direct=renderPresentationSource(state,pool);QVERIFY(direct.sameContent(state.layers[0].pixels));QCOMPARE(direct.region({0,0,30,30}).convertToFormat(QImage::Format_ARGB32_Premultiplied),render(state,{0,0,30,30},1,false));
        Layer empty{baseLayer(QStringLiteral("group"),QStringLiteral("Empty clipping base")),{},{}},clipped{baseLayer(QStringLiteral("raster"),QStringLiteral("Clipped")),state.layers[0].pixels,{}},distant{baseLayer(QStringLiteral("raster"),QStringLiteral("Outside")),state.layers[0].pixels,{}};clipped.properties[QStringLiteral("clipping")]=true;distant.properties[QStringLiteral("x")]=2000;state.layers.push_back(empty);state.layers.push_back(clipped);state.layers.push_back(distant);
        for(double x:{0.,.375}){state.layers[0].properties[QStringLiteral("x")]=x;const auto reference=renderTiled(state,QRect({},state.size()),pool);const auto actual=renderPresentationSource(state,pool);QCOMPARE(actual.pixelHash(),reference.pixelHash());}
        int calls=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,renderPresentationSource(state,pool,[&]{return ++calls>3;}));
    }
    void globalViewportCacheTracksContentAndReleasesPages(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({160,120},pool);QImage image(160,120,QImage::Format_RGBA8888);image.fill(Qt::red);state.layers[0].pixels=TiledImage::fromImage(image,pool);Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Styled group")),{}, {}};group.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("gradientOverlay"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("color"),QStringLiteral("#ed5577")},{QStringLiteral("color2"),QStringLiteral("#3399dd")},{QStringLiteral("opacity"),.5}}}};state.layers[0].properties[QStringLiteral("parentId")]=group.id();state.layers.push_back(group);
        ViewportRenderCache cache;const QRect area(10,10,90,70);QCOMPARE(renderViewport(state,area,.7,{},&cache),renderViewport(state,area,.7));QVERIFY(!cache.pixels.isNull());const auto identity=cache.pixels.contentIdentity();const QRect moved(20,15,90,70);QCOMPARE(renderViewport(state,moved,.8,{},&cache),renderViewport(state,moved,.8));QCOMPARE(cache.pixels.contentIdentity(),identity);
        auto changed=state;changed.layers[0].pixels.setPixel(30,30,Qt::transparent);QCOMPARE(renderViewport(changed,moved,.8,{},&cache),renderViewport(changed,moved,.8));QVERIFY(cache.pixels.contentIdentity()!=identity);const auto latest=cache.pixels.contentIdentity();QVERIFY_THROWS_EXCEPTION(std::runtime_error,renderViewport(state,area,.7,[]{return true;},&cache));QCOMPARE(cache.pixels.contentIdentity(),latest);cache={};QVERIFY(cache.pixels.isNull());QVERIFY(cache.snapshot.layers.empty());
    }
    void uniformRasterBytesKeepSamplingAndInvalidate(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({4202,4002},pool);QImage image(state.size(),QImage::Format_RGBA8888);image.fill(QColor(231,223,242));state.layers[0].pixels=TiledImage::fromImage(image,pool);state.layers[0].properties[QStringLiteral("opacity")]=.73;auto reference=state;reference.layers[0].pixels.setPixel(4201,4001,Qt::red);const auto original=state;
        for(double scale:{.137,.37,.67,1.,1.19})for(bool native:{false,true}){const QRect region(100,120,1200,900);const auto a=render(state,region,scale,true,false,true,{},native),b=render(reference,region,scale,true,false,true,{},native);if(a!=b){int count=0,maximum=0;QRect bounds;for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x)if(a.pixel(x,y)!=b.pixel(x,y)){++count;bounds=bounds.united(QRect(x,y,1,1));const auto ac=a.pixelColor(x,y),bc=b.pixelColor(x,y);maximum=std::max({maximum,std::abs(ac.red()-bc.red()),std::abs(ac.green()-bc.green()),std::abs(ac.blue()-bc.blue()),std::abs(ac.alpha()-bc.alpha())});}qInfo()<<"Uniform sample"<<scale<<native<<count<<maximum<<bounds<<a.pixelColor(bounds.topLeft())<<b.pixelColor(bounds.topLeft());}QCOMPARE(a,b);}
        state.layers[0].pixels.setPixel(350,400,Qt::red);reference.layers[0].pixels.setPixel(350,400,Qt::red);const QRect region(100,120,900,700);QCOMPARE(render(state,region,.67,true,false,true),render(reference,region,.67,true,false,true));QVERIFY(render(state,region,.67,true,false,true)!=render(original,region,.67,true,false,true));
    }
    void nativeViewportCropsMatchFullTransparentIntermediates(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({800,600},pool);QImage background(800,600,QImage::Format_ARGB32_Premultiplied);background.fill(QColor(31,67,93,153));state.layers[0].pixels=TiledImage::fromImage(background,pool);
        QImage pattern(89,71,QImage::Format_RGBA8888);for(int y=0;y<pattern.height();++y)for(int x=0;x<pattern.width();++x)pattern.setPixelColor(x,y,QColor(x*17%256,y*23%256,(x*7+y*11)%256,(x*13+y*19)%256));
        for(int i=0;i<4;++i){Layer layer{baseLayer(QStringLiteral("raster"),QStringLiteral("Crop")),TiledImage::fromImage(pattern,pool),{}};layer.properties[QStringLiteral("x")]=-12.25+i*83.125;layer.properties[QStringLiteral("y")]=7.75+i*41.33;layer.properties[QStringLiteral("rotation")]=i*7.5;layer.properties[QStringLiteral("opacity")]=.73;layer.properties[QStringLiteral("blend")]=i%2?QStringLiteral("multiply"):QStringLiteral("source-over");state.layers.push_back(layer);}
        Layer text{baseLayer(QStringLiteral("text"),QStringLiteral("Gamma")),TiledImage::fromImage(pattern,pool),{}};text.properties[QStringLiteral("text")]=QStringLiteral("Sharp fractional text");text.properties[QStringLiteral("font")]=QStringLiteral("Segoe UI");text.properties[QStringLiteral("fontSize")]=17.25;text.properties[QStringLiteral("color")]=QStringLiteral("#e74a21");text.properties[QStringLiteral("textBlendGamma")]=1.45;text.properties[QStringLiteral("x")]=83.25;text.properties[QStringLiteral("y")]=61.75;text.properties[QStringLiteral("opacity")]=.63;state.layers.push_back(text);
        for(double scale:{.137,.37,.93,1.,1.19,2.4})for(const QRect clip:{QRect(),QRect(13,17,211,107)}){
            const QRect requested(-15,-23,530,409);const QSize size=clip.isNull()?QSize(qRound(requested.width()*scale),qRound(requested.height()*scale)):clip.size();const QRectF rectangle=clip.isNull()?QRectF(requested):QRectF(QPointF(requested.topLeft())+QPointF(clip.topLeft())/scale,QSizeF(size)/scale);QImage expected(size,QImage::Format_ARGB32_Premultiplied);expected.fill(Qt::transparent);
            for(const auto &layer:state.layers){const auto ink=nativeLayerSurface(layer,scale);QVERIFY(!ink.pixels.isNull());QImage full(size,QImage::Format_ARGB32_Premultiplied);full.fill(Qt::transparent);const QPointF position(layer.properties.value(QStringLiteral("x")).toDouble(),layer.properties.value(QStringLiteral("y")).toDouble());const QRectF destination((position+QPointF(ink.rectangle.topLeft())-rectangle.topLeft())*scale,QSizeF(ink.rectangle.size())*scale);{QPainter painter(&full);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.drawImage(destination,ink.pixels);}
                if(layer.type()==QStringLiteral("text"))blendTextGamma(expected,full,layer.properties.value(QStringLiteral("opacity")).toDouble(),1.45);else{QPainter painter(&expected);painter.setOpacity(layer.properties.value(QStringLiteral("opacity")).toDouble(1));painter.setCompositionMode(blendMode(layer.properties.value(QStringLiteral("blend")).toString()));painter.drawImage(0,0,full);}
            }
            const auto actual=render(state,requested,scale,false,false,true,clip);QCOMPARE(actual,expected);
        }
    }
    void viewportPixelsPreserveFractionalClipsGlobalGradientAndCancellation(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({1100,760},pool);
        QImage raw(1100,760,QImage::Format_RGBA8888);raw.fill(Qt::transparent);
        {QPainter painter(&raw);for(int x=31;x<1040;x+=17)painter.fillRect(x,23,11,690,QColor(x%255,87,173,180));}
        snapshot.layers[0].pixels=TiledImage::fromImage(raw,pool);const auto identity=snapshot.layers[0].pixels.contentIdentity();
        const QRect rectangle(13,17,1051,701);const double scale=.371;
        const QSize size(qRound(rectangle.width()*scale),qRound(rectangle.height()*scale));
        const auto expected=render(snapshot,rectangle,scale,true,false,true,QRect({},size),false);
        QImage joined(size,QImage::Format_ARGB32_Premultiplied);joined.fill(Qt::transparent);
        {QPainter painter(&joined);for(int y=0;y<size.height();y+=61)for(int x=0;x<size.width();x+=79){const auto tile=QRect(x,y,79,61).intersected(joined.rect());painter.drawImage(tile.topLeft(),render(snapshot,rectangle,scale,true,false,true,tile,false));}}
        const auto maximumDifference=[](const QImage &a,const QImage &b){int maximum=0;for(int y=0;y<a.height();++y)for(int x=0;x<a.width()*4;++x)maximum=std::max(maximum,std::abs(int(a.constScanLine(y)[x])-int(b.constScanLine(y)[x])));return maximum;};
        QVERIFY2(maximumDifference(joined,expected)<=2,qPrintable(QString::number(maximumDifference(joined,expected))));
        const auto viewport=renderViewport(snapshot,rectangle,scale);QCOMPARE(viewport.size(),size);QVERIFY2(maximumDifference(viewport,expected)<=2,qPrintable(QString::number(maximumDifference(viewport,expected))));
        auto grouped=snapshot;Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Pass-through")),{},{}},background{baseLayer(QStringLiteral("raster"),QStringLiteral("Underlay")),{},{} };group.properties[QStringLiteral("blend")]=QStringLiteral("pass-through");
        QImage under(raw.size(),QImage::Format_RGBA8888);under.fill(QColor(23,51,79,180));background.pixels=TiledImage::fromImage(under,pool);
        grouped.layers[0].properties[QStringLiteral("parentId")]=group.id();grouped.layers.insert(grouped.layers.begin(),background);grouped.layers.push_back(group);
        auto ungrouped=grouped;ungrouped.layers.pop_back();ungrouped.layers[1].properties.remove(QStringLiteral("parentId"));
        QCOMPARE(renderViewport(grouped,rectangle,scale),renderViewport(ungrouped,rectangle,scale));
        // Keep both mask storage formats byte-identical to the QColor reference.
        Layer maskLayer{baseLayer(QStringLiteral("raster"),QStringLiteral("Mask reference")),{},{} };QImage maskPixels(7,5,QImage::Format_RGBA8888);
        for(int y=0;y<maskPixels.height();++y)for(int x=0;x<maskPixels.width();++x)maskPixels.setPixelColor(x,y,QColor(x*31,y*47,(x*53+y*29)%256,(x*43+y*67)%256));maskLayer.mask=TiledImage::fromImage(maskPixels,pool);
        const QRect maskRectangle(-3,-2,13,11);const double maskDensity=.73;
        for(double feather:{0.,2.5}){
            maskLayer.properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("defaultColor"),128},{QStringLiteral("density"),maskDensity},{QStringLiteral("feather"),feather}};
            const int pad=qCeil(feather*3);QImage reference(maskRectangle.size()+QSize(pad*2,pad*2),QImage::Format_ARGB32_Premultiplied);reference.fill(QColor(128,128,128));
            {QPainter painter(&reference);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.translate(pad-maskRectangle.x(),pad-maskRectangle.y());painter.setClipRect(maskPixels.rect());painter.drawImage(0,0,maskPixels);}
            if(feather>0)reference=canvasBlur(reference,feather);const auto actual=renderMask(maskLayer,maskRectangle);
            for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width();++x){const auto color=reference.pixelColor(x+pad,y+pad);const double gray=color.red()*.2126+color.green()*.7152+color.blue()*.0722;QCOMPARE(qAlpha(actual.pixel(x,y)),qRound(255*(1-maskDensity)+gray*maskDensity));}
        }
        QImage nativePixels(73,51,QImage::Format_RGBA8888);for(int y=0;y<nativePixels.height();++y)for(int x=0;x<nativePixels.width();++x)nativePixels.setPixelColor(x,y,QColor(x*3%256,y*5%256,(x+y)*7%256,(x*29+y*31)%256));
        for(const auto type:{QStringLiteral("raster"),QStringLiteral("text")})for(bool masked:{false,true}){
            Layer layer{baseLayer(type,QStringLiteral("Native copy reference")),TiledImage::fromImage(nativePixels,pool),{}};layer.properties[QStringLiteral("x")]=57.125;layer.properties[QStringLiteral("y")]=-32.875;layer.properties[QStringLiteral("filters")]=QJsonArray{QJsonObject{{QStringLiteral("kind"),QStringLiteral("gaussian")},{QStringLiteral("enabled"),false}}};
            if(masked){layer.mask=maskLayer.mask;auto mask=maskLayer.properties.value(QStringLiteral("mask")).toObject();mask[QStringLiteral("x")]=60.25;mask[QStringLiteral("y")]=-30.25;layer.properties[QStringLiteral("mask")]=mask;layer.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("dropShadow"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("size"),2},{QStringLiteral("distance"),3},{QStringLiteral("color"),QStringLiteral("#345678")},{QStringLiteral("opacity"),.4}}}};}
            auto local=layer;local.properties[QStringLiteral("x")]=0;local.properties[QStringLiteral("y")]=0;auto mask=local.properties.value(QStringLiteral("mask")).toObject();if(!mask.isEmpty()){mask[QStringLiteral("x")]=mask.value(QStringLiteral("x")).toDouble()-57.125;mask[QStringLiteral("y")]=mask.value(QStringLiteral("y")).toDouble()+32.875;local.properties[QStringLiteral("mask")]=mask;}
            const auto native=nativeLayerSurface(layer,.178875);QVERIFY(!native.pixels.isNull());auto reference=renderLayerContent(local,native.rectangle);
            if(masked){QPainter painter(&reference);painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);painter.drawImage(0,0,renderMask(local,native.rectangle));}
            reference=applyEffects(reference,local.properties,1,QPointF(native.rectangle.topLeft()),local.attachments);QCOMPARE(native.pixels,reference);
        }
        // A native layer above the single-copy limit keeps exact pixels across
        // 511-row bands and source page boundaries, including transparent padding.
        QImage largeNativePixels(4100,1031,QImage::Format_RGBA8888);largeNativePixels.fill(QColor(53,109,171,93));largeNativePixels.setPixelColor(512,511,Qt::transparent);largeNativePixels.setPixelColor(513,512,QColor(201,37,91,177));largeNativePixels.setPixelColor(4099,1030,QColor(11,251,47,23));
        Layer largeNative{baseLayer(QStringLiteral("raster"),QStringLiteral("Native band reference")),TiledImage::fromImage(largeNativePixels,pool),{}};const auto largeInk=nativeLayerSurface(largeNative,.178875);QVERIFY(qint64(largeInk.rectangle.width())*largeInk.rectangle.height()>4LL*1024*1024);QCOMPARE(largeInk.pixels,renderLayerContent(largeNative,largeInk.rectangle));
        // Restricting native text coverage must match full-frame gamma blending,
        // including translucent pixels, fractional placement, rotation and clipping.
        QImage glyphs(61,37,QImage::Format_RGBA8888);for(int y=0;y<glyphs.height();++y)for(int x=0;x<glyphs.width();++x)glyphs.setPixelColor(x,y,QColor(31,99,173,(x*13+y*19)%256));
        for(const auto pose:{QPointF(31.125,29.875),QPointF(-17.625,13.25),QPointF(177.875,119.375)}){
            auto gammaState=blankDocument({240,180},pool);QImage bottom(gammaState.size(),QImage::Format_RGBA8888);bottom.fill(QColor(79,103,141,127));gammaState.layers[0].pixels=TiledImage::fromImage(bottom,pool);
            Layer text{baseLayer(QStringLiteral("text"),QStringLiteral("Cached text")),TiledImage::fromImage(glyphs,pool),{}};text.properties[QStringLiteral("x")]=pose.x();text.properties[QStringLiteral("y")]=pose.y();text.properties[QStringLiteral("rotation")]=23.125;text.properties[QStringLiteral("opacity")]=.67;text.properties[QStringLiteral("textBlendGamma")]=1.45;gammaState.layers.push_back(text);
            auto base=gammaState,top=gammaState;base.layers.pop_back();top.layers.erase(top.layers.begin());top.layers[0].properties[QStringLiteral("textBlendGamma")]=0;top.layers[0].properties[QStringLiteral("opacity")]=1;
            const QRect view(7,5,223,161);const double density=.73;auto reference=render(base,view,density,true,false,true);const auto ink=render(top,view,density,true,false,true);blendTextGamma(reference,ink,.67,1.45);
            QCOMPARE(render(gammaState,view,density,true,false,true),reference);
        }
        snapshot.layers[0].properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("gradientOverlay"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("color"),QStringLiteral("#ec3923")},{QStringLiteral("color2"),QStringLiteral("#2858e1")},{QStringLiteral("angle"),23}}}};
        const auto gradientExpected=render(snapshot,rectangle,scale,true,false,true);
        const auto gradientActual=renderViewport(snapshot,rectangle,scale);
        QVERIFY2(maximumDifference(gradientActual,gradientExpected)<=2,qPrintable(QString::number(maximumDifference(gradientActual,gradientExpected))));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,renderViewport(snapshot,rectangle,scale,[]{return true;}));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,renderViewport(snapshot,QRect(0,0,10000,10000),1));
        QCOMPARE(snapshot.layers[0].pixels.contentIdentity(),identity);
    }
    void tiledEffectsKeepGlobalGradientTextureAndCancel(){
        auto pool=std::make_shared<PagePool>();QImage raw(1100,760,QImage::Format_RGBA8888);raw.fill(Qt::transparent);{QPainter painter(&raw);painter.fillRect(30,21,1000,700,QColor(179,84,41,166));painter.fillRect(450,320,230,190,QColor(39,132,203));painter.setCompositionMode(QPainter::CompositionMode_Clear);painter.fillRect(490,490,70,60,Qt::transparent);}
        const auto pages=TiledImage::fromImage(raw,pool);const auto identity=pages.contentIdentity();
        for(const auto &kind:{QStringLiteral("gradientOverlay"),QStringLiteral("bevel"),QStringLiteral("dropShadow"),QStringLiteral("patternOverlay")}){
            auto properties=baseLayer(QStringLiteral("raster"),QStringLiteral("Tiled effects"));QJsonObject effect{{QStringLiteral("enabled"),true},{QStringLiteral("size"),11},{QStringLiteral("distance"),7},{QStringLiteral("angle"),19},{QStringLiteral("opacity"),.63},{QStringLiteral("texture"),true},{QStringLiteral("contour"),QStringLiteral("ring")},{QStringLiteral("direction"),QStringLiteral("down")},{QStringLiteral("depth"),175}};properties[QStringLiteral("styles")]=QJsonObject{{kind,effect}};properties[QStringLiteral("fillOpacity")]=.35;
            const auto expected=applyEffects(raw,properties).convertToFormat(QImage::Format_ARGB32_Premultiplied);const auto output=applyEffectsTiled(pages,properties,pool);const auto actual=output.region(QRect({},raw.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied);int maximum=0;for(int y=0;y<raw.height();++y)for(int x=0;x<raw.width()*4;++x)maximum=std::max(maximum,std::abs(int(actual.constScanLine(y)[x])-int(expected.constScanLine(y)[x])));QVERIFY2(maximum<=1,qPrintable(kind+QString::number(maximum)));
            QVERIFY_THROWS_EXCEPTION(std::runtime_error,applyEffectsTiled(pages,properties,pool,{},[]{return true;}));QCOMPARE(pages.contentIdentity(),identity);
        }
    }
    void fractionalStyledSourcePreparesExactlyAndCancelsInWorker(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({2048,1536},pool);QImage card(137,145,QImage::Format_RGBA8888);for(int y=0;y<card.height();++y)for(int x=0;x<card.width();++x)card.setPixelColor(x,y,QColor(x%255,y%255,(x+y)%255,91+(x+y)%165));
        Layer layer{baseLayer(QStringLiteral("raster"),QStringLiteral("Fractional shadow")),TiledImage::fromImage(card,pool),{}};layer.properties[QStringLiteral("x")]=128.25;layer.properties[QStringLiteral("y")]=145.75;layer.properties[QStringLiteral("scale")]=.421;layer.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("dropShadow"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("size"),12},{QStringLiteral("spread"),0},{QStringLiteral("distance"),8},{QStringLiteral("angle"),90},{QStringLiteral("opacity"),.18},{QStringLiteral("color"),QStringLiteral("#845747")},{QStringLiteral("blend"),QStringLiteral("multiply")}}}};state.layers.push_back(layer);
        {SourcePresentationStats stats;const auto actual=renderPresentationSource(state,pool,{},&stats);QVERIFY(!stats.reused);const auto reference=renderTiled(state,QRect({},state.size()),pool);QCOMPARE(actual.pixelHash(),reference.pixelHash());}
        const auto pages=pool->stats().pages;const auto caller=QThread::currentThreadId();std::atomic_bool workerCanceled=false;QVERIFY_THROWS_EXCEPTION(std::runtime_error,renderPresentationSource(state,pool,[&]{if(QThread::currentThreadId()!=caller)workerCanceled.store(true);return workerCanceled.load();}));QVERIFY(workerCanceled.load());QCOMPARE(pool->stats().pages,pages);
    }
    void zeroSpreadShadowAndGlowMatchOldDistanceGrowth(){
        const auto roundByte=[](double value){value=std::clamp(value,0.,255.);const double low=std::floor(value),fraction=value-low;return int(low+(fraction>.5||(fraction==.5&&(int(low)&1))?1:0));};
        const auto oldReference=[&](const QImage &raw,const QJsonObject &properties,const QString &kind){
            const auto effect=properties.value(QStringLiteral("styles")).toObject().value(kind).toObject();const int pad=effectPadding(properties);
            QImage expanded(raw.size()+QSize(2*pad,2*pad),QImage::Format_ARGB32_Premultiplied);expanded.fill(Qt::transparent);{QPainter painter(&expanded);painter.drawImage(pad,pad,raw);}const auto input=expanded.convertToFormat(QImage::Format_RGBA8888);QRect ink;
            for(int y=0;y<input.height();++y)for(int x=0;x<input.width();++x)if(input.constScanLine(y)[x*4+3])ink=ink.united(QRect(x,y,1,1));
            if(ink.isEmpty())return expanded.copy(pad,pad,raw.width(),raw.height());
            const auto bounds=ink.adjusted(-pad,-pad,pad,pad).intersected(input.rect());const auto inside=input.copy(bounds);const int width=inside.width(),height=inside.height();std::vector<float> alpha(size_t(width)*height),grown(alpha.size());std::vector<QPoint> foreground;
            for(int y=0;y<height;++y)for(int x=0;x<width;++x){const auto index=size_t(y)*width+x;alpha[index]=float(inside.constScanLine(y)[x*4+3]/255.);if(alpha[index]>=.5f)foreground.emplace_back(x,y);}
            // Independent naive Euclidean oracle for the previous spread=0
            // distance-growth rule, including sub-.5 alpha and transparent holes.
            for(int y=0;y<height;++y)for(int x=0;x<width;++x){double squared=1e12;for(const auto &point:foreground){const double dx=x-point.x(),dy=y-point.y();squared=std::min(squared,dx*dx+dy*dy);}const auto index=size_t(y)*width+x;const float distance=float(std::sqrt(squared));grown[index]=float(std::max(double(alpha[index]),std::clamp(.5-distance,0.,1.)));}
            const double angle=effect.value(QStringLiteral("angle")).toDouble()*3.14159265358979323846/180;const bool shadow=kind==QStringLiteral("dropShadow");const double distance=effect.value(QStringLiteral("distance")).toDouble();const auto blurred=effectAlphaBlur(grown,width,height,effect.value(QStringLiteral("size")).toDouble(),shadow?-std::cos(angle)*distance:0,shadow?std::sin(angle)*distance:0);const QColor color(effect.value(QStringLiteral("color")).toString());const double opacity=effect.value(QStringLiteral("opacity")).toDouble();QImage effectPixels(width,height,QImage::Format_RGBA8888);
            // Preserve the previous per-pixel JSON evaluation as an independent
            // reference for compiled range, contour and world-space noise parameters.
            const auto response=[&](double value,int x,int y){
                if(value<=0)return 0.;value=std::clamp(value/std::max(.01,effect.value(QStringLiteral("range")).toDouble(100)/100),0.,1.);
                const auto curve=effect.value(QStringLiteral("fxContour")).toArray();if(curve.size()>=2){int i=1;while(i<curve.size()-1&&curve[i].toObject().value(QStringLiteral("x")).toDouble()<value)++i;const auto a=curve[i-1].toObject(),b=curve[i].toObject();const double lo=a.value(QStringLiteral("x")).toDouble(),hi=b.value(QStringLiteral("x")).toDouble(),t=hi>lo?std::clamp((value-lo)/(hi-lo),0.,1.):0;value=a.value(QStringLiteral("y")).toDouble()*(1-t)+b.value(QStringLiteral("y")).toDouble()*t;}
                const double noise=effect.value(QStringLiteral("noise")).toDouble()/100;if(noise>0){quint32 seed=quint32(x+bounds.x()-pad)*0x9e3779b1U^quint32(y+bounds.y()-pad)*0x85ebca6bU;seed^=seed>>16;seed*=0x7feb352dU;seed^=seed>>15;value*=1-noise+noise*(seed&65535)/65535.;}return std::clamp(value,0.,1.);
            };
            for(int y=0;y<height;++y)for(int x=0;x<width;++x){auto *pixel=effectPixels.scanLine(y)+x*4;pixel[0]=uchar(color.red());pixel[1]=uchar(color.green());pixel[2]=uchar(color.blue());pixel[3]=uchar(roundByte(std::clamp(response(double(blurred[size_t(y)*width+x]),x,y)*opacity*color.alphaF(),0.,1.)*255));}
            QImage composed(width,height,QImage::Format_ARGB32_Premultiplied);composed.fill(Qt::transparent);{QPainter painter(&composed);painter.drawImage(0,0,effectPixels);painter.drawImage(0,0,inside);}QImage output(expanded.size(),QImage::Format_ARGB32_Premultiplied);output.fill(Qt::transparent);{QPainter painter(&output);painter.drawImage(bounds.topLeft(),composed);}return output.copy(pad,pad,raw.width(),raw.height());
        };
        for(const auto &kind:{QStringLiteral("dropShadow"),QStringLiteral("outerGlow")})for(int pattern=0;pattern<4;++pattern)for(int variant=0;variant<6;++variant){
            QImage raw(23,19,QImage::Format_ARGB32_Premultiplied);raw.fill(Qt::transparent);
            for(int y=0;y<raw.height();++y)for(int x=0;x<raw.width();++x){int alpha=0;if(pattern==1)alpha=(x*17+y*13)%127+1;else if(pattern==2)alpha=(x==0||y==0||x==raw.width()-1||y==raw.height()-1)?128:255;else if(pattern==3&&!(x>=8&&x<=14&&y>=6&&y<=12))alpha=1+(x*29+y*31)%255;raw.setPixelColor(x,y,QColor(35,91,173,alpha));}
            QJsonObject effect{{QStringLiteral("enabled"),true},{QStringLiteral("size"),12},{QStringLiteral("spread"),0},{QStringLiteral("distance"),8},{QStringLiteral("angle"),31.5},{QStringLiteral("color"),QStringLiteral("#ab17395b")},{QStringLiteral("opacity"),.18},{QStringLiteral("blend"),QStringLiteral("source-over")},{QStringLiteral("range"),100},{QStringLiteral("noise"),0}};if(variant){effect[QStringLiteral("range")]=variant==1?0:37.;effect[QStringLiteral("noise")]=variant==2?100:23.;}
            if(variant>=3){const auto point=[](double x,double y){return QJsonObject{{QStringLiteral("x"),x},{QStringLiteral("y"),y}};};QJsonArray curve{point(0,.1)};if(variant>=4){curve.append(point(.4,.9));curve.append(point(.4,.2));curve.append(point(1,.7));}effect[QStringLiteral("fxContour")]=curve;}
            if(variant==5){effect.remove(QStringLiteral("range"));effect.remove(QStringLiteral("noise"));}
            QJsonObject properties{{QStringLiteral("styles"),QJsonObject{{kind,effect}}},{QStringLiteral("fillOpacity"),1}};
            QCOMPARE(applyEffects(raw,properties),oldReference(raw,properties,kind));
        }
    }
    void effectAlphaPreviousSampling(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/effect-alpha-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto data=QJsonDocument::fromJson(file.readAll()).object();const int width=data.value(QStringLiteral("width")).toInt(),height=data.value(QStringLiteral("height")).toInt();const auto bytes=QByteArray::fromBase64(data.value(QStringLiteral("input")).toString().toLatin1());std::vector<float> alpha(size_t(width)*height);for(size_t i=0;i<alpha.size();++i)alpha[i]=uchar(bytes[qsizetype(i)])/255.f;
        QJsonArray results;int largest=0;for(const auto &value:data.value(QStringLiteral("cases")).toArray()){auto entry=value.toObject();const auto expected=QByteArray::fromBase64(entry.take(QStringLiteral("alpha")).toString().toLatin1());const auto actual=effectAlphaBlur(alpha,width,height,entry.value(QStringLiteral("size")).toDouble(),entry.value(QStringLiteral("dx")).toDouble(),entry.value(QStringLiteral("dy")).toDouble(),entry.value(QStringLiteral("inverse")).toBool());int maximum=0;for(size_t i=0;i<actual.size();++i)maximum=std::max(maximum,std::abs(qRound(actual[i]*255)-int(uchar(expected[qsizetype(i)]))));entry[QStringLiteral("maximum")]=maximum;results.append(entry);largest=std::max(largest,maximum);}
        const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){QFile report(evidence+QStringLiteral("/effect-alpha-sampling.json"));QVERIFY(report.open(QIODevice::WriteOnly));report.write(QJsonDocument(results).toJson());}QVERIFY2(largest<=1,qPrintable(QStringLiteral("Alpha sampling error %1").arg(largest)));
    }
    void subjectCombinedMaskPreviousPixels_data(){
        QTest::addColumn<QJsonObject>("entry");QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/subject-combine-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto cases=QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray();QCOMPARE(cases.size(),40);for(const auto &value:cases){const auto entry=value.toObject();QTest::newRow(qPrintable(entry.value(QStringLiteral("name")).toString()))<<entry;}
    }
    void subjectCombinedMaskPreviousPixels(){
        QFETCH(QJsonObject,entry);QTemporaryDir directory;QFile file(directory.filePath(QStringLiteral("reference.ccomp")));QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(entry.value(QStringLiteral("project")).toObject()).toJson());file.close();auto pool=std::make_shared<PagePool>();const auto source=ProjectStore::load(file.fileName(),pool);
        const auto decode=[&](const char *key){return QImage::fromData(QByteArray::fromBase64(entry.value(QString::fromLatin1(key)).toString().toLatin1()),"PNG").convertToFormat(QImage::Format_RGBA8888);};const auto input=decode("input"),expected=decode("png");const auto output=refinedSubjectMask(source,source.activeId(),input,0,0,true,pool);const auto actual=output.region(QRect({},input.size()));int maximum=0;
        for(int y=0;y<input.height();++y)for(int x=0;x<input.width()*4;++x)maximum=std::max(maximum,std::abs(int(actual.constScanLine(y)[x])-int(expected.constScanLine(y)[x])));
        if(maximum>2){const auto directory=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!directory.isEmpty()){const auto name=QString::fromLatin1(QTest::currentDataTag());actual.save(directory+QStringLiteral("/combined-")+name+QStringLiteral("-actual.png"));expected.save(directory+QStringLiteral("/combined-")+name+QStringLiteral("-expected.png"));}}
        QVERIFY2(maximum<=2,qPrintable(QStringLiteral("RGBA error %1").arg(maximum)));
    }
    void aiCancellationOwnsDescendantProcesses(){
        QTemporaryDir directory;QVERIFY(directory.isValid());QFile script(directory.filePath(QStringLiteral("install.ps1")));QVERIFY(script.open(QIODevice::WriteOnly));
        script.write(R"PS(param([string]$Root)
$ErrorActionPreference='Stop'
$child=Start-Process -FilePath "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -ArgumentList '-NoProfile','-Command','Start-Sleep -Seconds 120' -WindowStyle Hidden -PassThru
[IO.File]::WriteAllText((Join-Path $Root 'child.pid'),[string]$child.Id)
@{progress=1;stage="Child started";childPid=$child.Id}|ConvertTo-Json -Compress
Start-Sleep -Seconds 120
)PS");script.close();
        QElapsedTimer timer;timer.start();QString failure;quint32 pid=0;try{runAi({directory.path(),directory.path(),directory.filePath(QStringLiteral("cache"))},{{QStringLiteral("task"),QStringLiteral("install")}},[&]{return pid>0||timer.elapsed()>10000;},[&](const QJsonObject &progress){if(progress.contains(QStringLiteral("childPid")))pid=quint32(progress.value(QStringLiteral("childPid")).toInteger());});}catch(const std::exception &error){failure=QString::fromUtf8(error.what());}
        QVERIFY2(failure.contains(QStringLiteral("cancelled")),qPrintable(failure));QVERIFY(pid>0);QCOMPARE(QDir(directory.path()).entryList({QStringLiteral(".prepare-*")},QDir::Dirs|QDir::Hidden|QDir::NoDotAndDotDot).size(),0);
        QProcess probe;probe.start(QStringLiteral("powershell.exe"),{QStringLiteral("-NoProfile"),QStringLiteral("-Command"),QStringLiteral("if(Get-Process -Id %1 -ErrorAction SilentlyContinue){exit 1}else{exit 0}").arg(pid)});QVERIFY(probe.waitForFinished(10000));QCOMPARE(probe.exitCode(),0);
    }
    void subjectRefinementPreviousPixels_data(){
        QTest::addColumn<QJsonObject>("entry");QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/subject-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));
        const auto cases=QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray();QCOMPARE(cases.size(),56);
        for(const auto &value:cases){const auto entry=value.toObject();const auto name=QStringLiteral("w%1-edge%2-blur%3").arg(entry.value(QStringLiteral("width")).toInt()).arg(entry.value(QStringLiteral("edge")).toInt()).arg(entry.value(QStringLiteral("feather")).toDouble());QTest::newRow(qPrintable(name))<<entry;}
    }
    void subjectRefinementPreviousPixels(){
        QFETCH(QJsonObject,entry);const auto decode=[&](const char *key){return QImage::fromData(QByteArray::fromBase64(entry.value(QString::fromLatin1(key)).toString().toLatin1()),"PNG").convertToFormat(QImage::Format_RGBA8888);};
        const auto input=decode("input"),expected=decode("png");QVERIFY(!input.isNull());auto pool=std::make_shared<PagePool>();auto source=blankDocument(input.size(),pool);source.layers[0].pixels=TiledImage::fromImage(input,pool);
        const auto output=refinedSubjectMask(source,source.activeId(),input,entry.value(QStringLiteral("feather")).toDouble(),entry.value(QStringLiteral("edge")).toInt(),false,pool);const auto actual=output.region(QRect({},input.size()));
        int maximum=0;for(int y=0;y<input.height();++y)for(int x=0;x<input.width()*4;++x)maximum=std::max(maximum,std::abs(int(actual.constScanLine(y)[x])-int(expected.constScanLine(y)[x])));
        if(maximum>2){const auto directory=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!directory.isEmpty()){const auto name=QString::fromLatin1(QTest::currentDataTag());actual.save(directory+QStringLiteral("/subject-")+name+QStringLiteral("-actual.png"));expected.save(directory+QStringLiteral("/subject-")+name+QStringLiteral("-expected.png"));}}
        QVERIFY2(maximum<=2,qPrintable(QStringLiteral("RGBA error %1").arg(maximum)));
    }
    void actualBeautyCachesMatchPreviousEditableRendering(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/beauty-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto fixture=QJsonDocument::fromJson(file.readAll()).object();QFile inputOracle(QStringLiteral(COMPOSITOR_FIXTURES "/beauty-input-oracle.json"));QVERIFY(inputOracle.open(QIODevice::ReadOnly));const auto rawInput=QJsonDocument::fromJson(inputOracle.readAll()).object();const auto source=QImage::fromData(QByteArray::fromBase64(rawInput.value(QStringLiteral("png")).toString().mid(22).toLatin1()),"PNG").convertToFormat(QImage::Format_RGBA8888);QVERIFY(!source.isNull());for(const auto &item:fixture.value(QStringLiteral("cases")).toArray()){const auto entry=item.toObject();auto face=fixture.value(QStringLiteral("face")).toObject();for(auto key:{"settings","enabled","scope","regions"})face[QString::fromLatin1(key)]=entry.value(QString::fromLatin1(key));const QJsonObject filter{{QStringLiteral("kind"),QStringLiteral("beauty")},{QStringLiteral("enabled"),true},{QStringLiteral("strength"),1},{QStringLiteral("values"),QJsonObject{{QStringLiteral("faces"),QJsonArray{face}}}}};const auto actual=filterImage(source,filter);const auto expected=QImage::fromData(QByteArray::fromBase64(entry.value(QStringLiteral("png")).toString().toLatin1()),"PNG").convertToFormat(QImage::Format_RGBA8888);QCOMPARE(actual.size(),expected.size());int maximum=0;for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width()*4;++x){maximum=std::max(maximum,std::abs(int(actual.constScanLine(y)[x])-int(expected.constScanLine(y)[x])));if(x%4==3)QCOMPARE(actual.constScanLine(y)[x],source.constScanLine(y)[x]);}QVERIFY2(maximum<=1,qPrintable(entry.value(QStringLiteral("mode")).toString()+QString::number(maximum)));const auto pages=TiledImage::fromImage(source,std::make_shared<PagePool>());const QRect area(37,29,std::min(120,source.width()-37),std::min(100,source.height()-29));QCOMPARE(filteredRegion(pages,area,{filter}),actual.copy(area));}
    }
    void fillAndShapeActualLayerBoundsMatchOldUi_data(){
        QTest::addColumn<QJsonObject>("reference");for(const auto *name:{"/fill-ui-oracles.json","/fill-ui-affine-oracles.json"}){QFile file(QStringLiteral(COMPOSITOR_FIXTURES)+QString::fromLatin1(name));QVERIFY(file.open(QIODevice::ReadOnly));for(const auto &value:QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();QTest::newRow(entry.value(QStringLiteral("name")).toString().toUtf8())<<entry;}}
    }
    void fillAndShapeActualLayerBoundsMatchOldUi(){
        QFETCH(QJsonObject,reference);const auto expected=QImage::fromData(QByteArray::fromBase64(reference.value(QStringLiteral("png")).toString().toLatin1()),"PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);QVERIFY(!expected.isNull());QImage actual(expected.size(),QImage::Format_ARGB32_Premultiplied);actual.fill(Qt::transparent);const bool normalized=reference.value(QStringLiteral("target"))==QStringLiteral("shape");auto gradient=reference.value(QStringLiteral("gradient")).toObject();if(normalized)for(auto key:{"start","end"}){auto point=gradient.value(QString::fromLatin1(key)).toObject();point[QStringLiteral("x")]=point.value(QStringLiteral("x")).toDouble()/72;point[QStringLiteral("y")]=point.value(QStringLiteral("y")).toDouble()/54;gradient[QString::fromLatin1(key)]=point;}
        {QPainter painter(&actual);painter.setRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::SmoothPixmapTransform);if(reference.contains(QStringLiteral("matrix"))&&!reference.value(QStringLiteral("matrix")).isNull()){const auto m=reference.value(QStringLiteral("matrix")).toArray();painter.setTransform(QTransform(m[0].toDouble(),m[1].toDouble(),m[2].toDouble(),m[3].toDouble(),m[4].toDouble(),m[5].toDouble()));}else if(reference.value(QStringLiteral("transformed")).toBool())painter.setTransform(QTransform(1.1,.2,-.1,.8,3,2));QPainterPath path;path.addRect(QRectF({},actual.size()));paintFill(painter,path,{{QStringLiteral("kind"),QStringLiteral("gradient")},{QStringLiteral("gradient"),gradient}},actual.size(),normalized);}
        int alpha=0,color=0;QPoint worst;for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width();++x){const auto a=actual.pixel(x,y),e=expected.pixel(x,y);alpha=std::max(alpha,std::abs(qAlpha(a)-qAlpha(e)));const int difference=std::max({std::abs(qRed(a)-qRed(e)),std::abs(qGreen(a)-qGreen(e)),std::abs(qBlue(a)-qBlue(e))});if(difference>color){color=difference;worst={x,y};}}
        for(const auto &value:reference.value(QStringLiteral("helperMissingCoordinates")).toArray()){const auto point=value.toObject();QCOMPARE(point.value(QStringLiteral("alpha")).toInt(),0);QCOMPARE(qAlpha(expected.pixel(point.value(QStringLiteral("x")).toInt(),point.value(QStringLiteral("y")).toInt())),0);QCOMPARE(qAlpha(actual.pixel(point.value(QStringLiteral("x")).toInt(),point.value(QStringLiteral("y")).toInt())),0);}
        if(alpha>1||color>2){const auto directory=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!directory.isEmpty()){const auto name=QString::fromLatin1(QTest::currentDataTag());actual.save(directory+QStringLiteral("/fill-ui-")+name+QStringLiteral("-actual.png"));expected.save(directory+QStringLiteral("/fill-ui-")+name+QStringLiteral("-expected.png"));}}QVERIFY2(alpha<=1,qPrintable(QStringLiteral("Alpha %1, RGB %2, at %3,%4").arg(alpha).arg(color).arg(worst.x()).arg(worst.y())));QVERIFY2(color<=2,qPrintable(QStringLiteral("RGB %1 at %2,%3").arg(color).arg(worst.x()).arg(worst.y())));
        const auto snapshot=fillUiSnapshot(reference);const auto composed=render(snapshot,QRect({},snapshot.size()),.1,false);const auto composedDifference=fillUiDifference(composed,expected);QVERIFY2(composedDifference.alpha<=1&&composedDifference.color<=2,qPrintable(QStringLiteral("Full compositor alpha %1 RGB %2").arg(composedDifference.alpha).arg(composedDifference.color)));
        if(!gradient.value(QStringLiteral("reverse")).toBool()&&gradient.value(QStringLiteral("useOpacity")).toBool()){QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath(QStringLiteral("gradient.ccompx"));Snapshot reopened;try{ProjectStore::save(path,snapshot);reopened=ProjectStore::load(path,std::make_shared<PagePool>());}catch(const std::exception &error){QFAIL(error.what());}QCOMPARE(reopened.layers[0].properties,snapshot.layers[0].properties);QVERIFY(reopened.layers[0].pixels.isNull());const auto difference=fillUiDifference(render(reopened,QRect({},reopened.size()),.1,false),expected);QVERIFY2(difference.alpha<=1&&difference.color<=2,qPrintable(QStringLiteral("Reopened alpha %1 RGB %2").arg(difference.alpha).arg(difference.color)));}

    }
    void fillPixelsPreviousReference(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/fill-oracles.json")),sources(QStringLiteral(COMPOSITOR_FIXTURES "/fill-source-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));QVERIFY(sources.open(QIODevice::ReadOnly));const auto rawCases=QJsonDocument::fromJson(sources.readAll()).object().value(QStringLiteral("cases")).toArray();int index=0;for(const auto &value:QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();auto expected=QImage::fromData(QByteArray::fromBase64(entry.value(QStringLiteral("png")).toString().toLatin1()),"PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);QVERIFY(!expected.isNull());const auto raw=rawCases[index].toObject();QCOMPARE(raw.value(QStringLiteral("png")),entry.value(QStringLiteral("png")));if(!raw.value(QStringLiteral("sourcePng")).isNull()){const auto generated=QImage::fromData(QByteArray::fromBase64(raw.value(QStringLiteral("sourcePng")).toString().toLatin1()),"PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);QCOMPARE(generated.size(),expected.size());int holes=0;for(int y=0;y<expected.height();++y)for(int x=0;x<expected.width();++x){if(generated.pixel(x,y)!=expected.pixel(x,y)){QVERIFY(entry.value(QStringLiteral("transformed")).toBool());QCOMPARE(x,0);QVERIFY(y>=5&&y<=14);QCOMPARE(expected.pixel(x,y),QRgb(0));++holes;}}QCOMPARE(holes,entry.value(QStringLiteral("transformed")).toBool()?10:0);expected=generated;}QImage actual(expected.size(),QImage::Format_ARGB32_Premultiplied);actual.fill(Qt::transparent);{QPainter painter(&actual);if(entry.value(QStringLiteral("transformed")).toBool())painter.setTransform(QTransform(1.1,.2,-.1,.8,3,2));QPainterPath path;path.addRect(QRectF(-100,-100,300,300));paintFill(painter,path,{{QStringLiteral("kind"),QStringLiteral("gradient")},{QStringLiteral("gradient"),entry.value(QStringLiteral("gradient"))}},actual.size());}int maximum=0;for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width()*4;++x)maximum=std::max(maximum,std::abs(int(actual.constScanLine(y)[x])-int(expected.constScanLine(y)[x])));if(maximum>2){const auto directory=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!directory.isEmpty()){actual.save(directory+QStringLiteral("/fill-actual.png"));expected.save(directory+QStringLiteral("/fill-expected.png"));}}QVERIFY2(maximum<=2,qPrintable(QStringLiteral("Reference %1: premultiplied channel error %2").arg(index).arg(maximum)));++index;}QCOMPARE(index,40);
    }
    void curveParametersPreviousReference(){QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/curve-parameter-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));for(const auto &value:QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();CurveParameters metadata;const auto segments=curveSegments(entry.value(QStringLiteral("input")).toObject(),&metadata);const auto spans=entry.value(QStringLiteral("spans")).toArray(),nodes=entry.value(QStringLiteral("parameters")).toArray();QCOMPARE(metadata.spans.size(),size_t(spans.size()));QCOMPARE(metadata.spans.size(),segments.size());QCOMPARE(metadata.nodes.size(),size_t(nodes.size()));for(size_t i=0;i<metadata.spans.size();++i){QVERIFY(std::abs(metadata.spans[i].first-spans[qsizetype(i)].toArray()[0].toDouble())<1e-8);QVERIFY(std::abs(metadata.spans[i].second-spans[qsizetype(i)].toArray()[1].toDouble())<1e-8);}for(size_t i=0;i<metadata.nodes.size();++i)QVERIFY(std::abs(metadata.nodes[i]-nodes[qsizetype(i)].toDouble())<1e-8);}}
    void boundedHistoryRetainsDirtyState(){Document document(blankDocument({8,8},std::make_shared<PagePool>()));document.setHistoryLimit(5);for(int i=0;i<10;++i)document.edit(QStringLiteral("Name"),[&](Snapshot &state){state.layers[0].properties[QStringLiteral("name")]=QString::number(i);});for(int i=0;i<5;++i)QVERIFY(document.undo());QVERIFY(!document.canUndo());QVERIFY(document.dirty());QCOMPARE(document.snapshot().layers[0].properties.value(QStringLiteral("name")).toString(),QStringLiteral("4"));for(int i=0;i<5;++i)QVERIFY(document.redo());QVERIFY(!document.canRedo());}
    void zeroWidthShapeStrokeDoesNotBecomeHairline(){auto pool=std::make_shared<PagePool>();auto source=blankDocument({120,80},pool);const auto id=createShape(source,QStringLiteral("rect"),{20,20},{90,60},QStringLiteral("#2288aa"),1);auto shape=source.find(id)->properties.value(QStringLiteral("shape")).toObject();shape[QStringLiteral("fill")]=QStringLiteral("none");shape[QStringLiteral("stroke")]=QStringLiteral("#ff0000");shape[QStringLiteral("strokeWidth")]=0;source.find(id)->properties[QStringLiteral("shape")]=shape;const auto image=render(source,QRect({},source.size()),1,false);for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)QCOMPARE(qAlpha(image.pixel(x,y)),0);}
    void rasterizePreviousMetadata(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/rasterize-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));for(const auto &value:QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();auto pool=std::make_shared<PagePool>();auto source=blankDocument({300,240},pool);source.layers={Layer{entry.value(QStringLiteral("input")).toObject(),{}, {}}};source.properties[QStringLiteral("activeId")]=source.layers[0].id();const auto result=flattenLayers(source,QStringLiteral("rasterize"),pool);QCOMPARE(result.layers[0].pixels.size(),QSize(entry.value(QStringLiteral("width")).toInt(),entry.value(QStringLiteral("height")).toInt()));const auto expected=entry.value(QStringLiteral("output")).toObject();for(auto i=expected.begin();i!=expected.end();++i){const auto actual=result.layers[0].properties.value(i.key());if(i.value().isDouble())QVERIFY(std::abs(actual.toDouble()-i.value().toDouble())<1e-8);else QCOMPARE(actual,i.value());}}
    }
    void flattenLayersPixelsHiddenContentAndRollback(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({80,60},pool);QImage red(80,60,QImage::Format_RGBA8888);red.fill(Qt::red);source.layers[0].pixels=TiledImage::fromImage(red,pool);Layer top{baseLayer(QStringLiteral("raster"),QStringLiteral("Top")),TiledImage(80,60,pool),{}};top.pixels.setPixel(20,30,Qt::green);source.layers.push_back(top);source.properties[QStringLiteral("activeId")]=top.id();const auto before=render(source,QRect({},source.size()),1,false);auto merged=flattenLayers(source,QStringLiteral("mergeDown"),pool);QCOMPARE(merged.layers.size(),size_t(1));QCOMPARE(render(merged,QRect({},source.size()),1,false),before);QCOMPARE(source.layers.size(),size_t(2));source.layers[0].properties[QStringLiteral("locked")]=true;QVERIFY_THROWS_EXCEPTION(std::runtime_error,flattenLayers(source,QStringLiteral("mergeDown"),pool));source.layers[0].properties[QStringLiteral("locked")]=false;
        Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Group")),{}, {}};group.properties[QStringLiteral("blend")]=QStringLiteral("pass-through");group.properties[QStringLiteral("collapsed")]=false;Layer hidden{baseLayer(QStringLiteral("raster"),QStringLiteral("Hidden")),TiledImage(80,60,pool),{}};hidden.properties[QStringLiteral("visible")]=false;hidden.properties[QStringLiteral("parentId")]=group.id();hidden.pixels.setPixel(1,1,Qt::blue);source.layers.push_back(hidden);source.layers.push_back(group);canonicalizeLayers(source);merged=flattenLayers(source,QStringLiteral("mergeVisible"),pool);QCOMPARE(merged.layers.size(),size_t(2));const auto *kept=merged.find(hidden.id());QVERIFY(kept);QVERIFY(!kept->properties.value(QStringLiteral("visible")).toBool());QVERIFY(kept->properties.value(QStringLiteral("parentId")).toString().isEmpty());QCOMPARE(kept->pixels.contentIdentity(),hidden.pixels.contentIdentity());QCOMPARE(render(merged,QRect({},source.size()),1,false),before);QVERIFY_THROWS_EXCEPTION(std::runtime_error,flattenLayers(source,QStringLiteral("mergeVisible"),pool,[]{return true;}));
    }
    void rasterizeKeepsMaskAndTransform(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({200,160},pool);const auto id=createShape(source,QStringLiteral("rect"),{30,40},{130,100},QStringLiteral("#2288aa"),.7);source=pixelCommand(source,QStringLiteral("addMask"),{},Qt::white,1,false,pool);const auto mask=source.find(id)->mask.contentIdentity();const auto before=render(source,QRect({},source.size()),1,false);const auto result=flattenLayers(source,QStringLiteral("rasterize"),pool);const auto *layer=result.find(id);QCOMPARE(layer->type(),QStringLiteral("raster"));QCOMPARE(layer->mask.contentIdentity(),mask);QCOMPARE(layer->properties.value(QStringLiteral("opacity")).toDouble(),.7);QVERIFY(!layer->properties.contains(QStringLiteral("shape")));QCOMPARE(render(result,QRect({},source.size()),1,false),before);QVERIFY(source.find(id)->pixels.isNull());
    }
    void curveOperationsPreviousReference(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/curve-operation-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));for(const auto &value:QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();const bool rebuilding=entry.value(QStringLiteral("kind"))==QStringLiteral("rebuild");const auto input=entry.value(QStringLiteral("input")).toObject();const auto result=rebuilding?rebuildCurve(input,entry.value(QStringLiteral("count")).toInt(),entry.value(QStringLiteral("degree")).toInt()):connectCurves(entry.value(QStringLiteral("a")).toObject(),entry.value(QStringLiteral("b")).toObject(),entry.value(QStringLiteral("endA"))==QStringLiteral("start"),entry.value(QStringLiteral("endB"))==QStringLiteral("end"),entry.value(QStringLiteral("smooth")).toBool());const auto expected=entry.value(QStringLiteral("output")).toObject();auto actualMetadata=result,expectedMetadata=expected;actualMetadata.remove(QStringLiteral("points"));expectedMetadata.remove(QStringLiteral("points"));QCOMPARE(actualMetadata,expectedMetadata);const auto points=result.value(QStringLiteral("points")).toArray(),reference=expected.value(QStringLiteral("points")).toArray();QCOMPARE(points.size(),reference.size());for(int i=0;i<points.size();++i)for(const auto axis:{QStringLiteral("x"),QStringLiteral("y")})QVERIFY(std::abs(points[i].toObject().value(axis).toDouble()-reference[i].toObject().value(axis).toDouble())<1e-8);if(rebuilding)QVERIFY(std::abs(curveDeviation(input,result)-entry.value(QStringLiteral("deviation")).toDouble())<1e-8);}
    }
    void curveFramePreviousReference(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/curve-frame-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));for(const auto &value:QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();const auto output=frameCurve(entry.value(QStringLiteral("input")).toObject());const auto expected=entry.value(QStringLiteral("output")).toObject();QCOMPARE(output.origin.x(),expected.value(QStringLiteral("x")).toDouble());QCOMPARE(output.origin.y(),expected.value(QStringLiteral("y")).toDouble());QCOMPARE(output.shape,expected.value(QStringLiteral("shape")).toObject());}
    }
    void shapeMaskSelectionAndAtomicCancellation(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({700,80},pool);source=pixelCommand(source,QStringLiteral("addMask"),{},Qt::black,1,false,pool);const auto identity=source.layers[0].mask.contentIdentity();const auto result=shapeMask(source,QStringLiteral("rect"),{490,10},{550,60},Selection(QRect(500,20,30,20)),Qt::black,1,pool);QCOMPARE(result.layers.size(),source.layers.size());QCOMPARE(result.layers[0].mask.pixel(510,25),QColor(Qt::black));QCOMPARE(result.layers[0].mask.pixel(520,25),QColor(Qt::black));QCOMPARE(result.layers[0].mask.pixel(495,25),QColor(Qt::white));QCOMPARE(result.layers[0].mask.pixel(510,45),QColor(Qt::white));QCOMPARE(source.layers[0].mask.contentIdentity(),identity);QVERIFY_THROWS_EXCEPTION(std::runtime_error,shapeMask(source,QStringLiteral("rect"),{0,0},{700,80},{},Qt::black,1,pool,[]{return true;}));QCOMPARE(source.layers[0].mask.contentIdentity(),identity);
    }
    void shapeGeometryPreviousReference(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/shape-geometry-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));for(const auto &value:QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();const auto corners=shapeCorners(entry.value(QStringLiteral("shape")).toObject());const auto expected=entry.value(QStringLiteral("corners")).toArray();QCOMPARE(corners.size(),size_t(expected.size()));for(size_t i=0;i<corners.size();++i){const auto old=expected[qsizetype(i)].toObject();const auto &c=corners[i];for(const auto &[key,point]:std::vector<std::pair<QString,QPointF>>{{QStringLiteral("v"),c.vertex},{QStringLiteral("a"),c.a},{QStringLiteral("b"),c.b},{QStringLiteral("direction"),c.direction}}){const auto p=old.value(key).toObject();QVERIFY(std::abs(point.x()-p.value(QStringLiteral("x")).toDouble())<1e-8);QVERIFY(std::abs(point.y()-p.value(QStringLiteral("y")).toDouble())<1e-8);}QVERIFY(std::abs(c.radius-old.value(QStringLiteral("radius")).toDouble())<1e-8);QVERIFY(std::abs(c.cut-old.value(QStringLiteral("cut")).toDouble())<1e-8);}}
    }
    void freeTransformPreviousReference_data(){QTest::addColumn<QJsonObject>("reference");QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/transform-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto root=QJsonDocument::fromJson(file.readAll()).object();for(const auto &value:root.value(QStringLiteral("cases")).toArray()){auto entry=value.toObject();entry[QStringLiteral("input")]=root.value(QStringLiteral("sources")).toObject().value(entry.value(QStringLiteral("mode")).toString());const auto name=entry.value(QStringLiteral("mode")).toString()+QLatin1Char('-')+entry.value(QStringLiteral("handle")).toString()+QStringLiteral("-%1-%2").arg(entry.value(QStringLiteral("centered")).toBool()).arg(entry.value(QStringLiteral("proportional")).toBool());QTest::newRow(name.toLatin1().constData())<<entry;}}
    void freeTransformPreviousReference(){
        QFETCH(QJsonObject,reference);const auto s=[](const char *v){return QString::fromLatin1(v);};const auto input=reference.value(s("input")).toObject();auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({320,240},pool);snapshot.layers.clear();for(auto it=input.begin();it!=input.end();++it)if(it.key()!=s("layers"))snapshot.properties[it.key()]=it.value();const auto take=[&](QJsonObject &props){const auto canvas=props.take(s("canvas")).toObject();if(canvas.isEmpty())return TiledImage();const auto bytes=QByteArray::fromBase64(canvas.value(s("rgba")).toString().toLatin1());const QImage image(reinterpret_cast<const uchar *>(bytes.constData()),canvas.value(s("width")).toInt(),canvas.value(s("height")).toInt(),QImage::Format_RGBA8888);return TiledImage::fromImage(image,pool);};for(const auto &value:input.value(s("layers")).toArray()){auto props=value.toObject();const auto pixels=take(props);TiledImage mask;if(props.contains(s("mask"))){auto m=props.value(s("mask")).toObject();mask=take(m);props[s("mask")]=m;}snapshot.layers.push_back({props,pixels,mask});}snapshot.selectedLayers={snapshot.activeId()};const bool mask=reference.value(s("mode"))==s("mask")||reference.value(s("mode"))==s("linkedMask");const auto frame=transformFrame(snapshot,mask);QVERIFY(frame.has_value());const auto point=[&](const char *key){const auto p=reference.value(s(key)).toObject();return QPointF(p.value(s("x")).toDouble(),p.value(s("y")).toDouble());};const auto before=ProjectStore::metadata(snapshot);const auto result=freeTransform(snapshot,*frame,reference.value(s("handle")).toString(),point("start"),point("point"),reference.value(s("centered")).toBool(),reference.value(s("proportional")).toBool());const auto expected=reference.value(s("output")).toArray();QCOMPARE(result.layers.size(),size_t(expected.size()));std::function<bool(QJsonValue,QJsonValue)> equal=[&](QJsonValue a,QJsonValue b){if(b.isDouble())return a.isDouble()&&std::abs(a.toDouble()-b.toDouble())<=1e-8;if(b.isObject()){const auto ao=a.toObject(),bo=b.toObject();for(auto it=bo.begin();it!=bo.end();++it)if(!equal(ao.value(it.key()),it.value())){qWarning()<<it.key()<<ao.value(it.key())<<it.value();return false;}return true;}if(b.isArray()){const auto aa=a.toArray(),ba=b.toArray();if(aa.size()!=ba.size())return false;for(qsizetype i=0;i<ba.size();++i)if(!equal(aa[i],ba[i]))return false;return true;}return a==b;};for(size_t i=0;i<result.layers.size();++i){QVERIFY(equal(result.layers[i].properties,expected[qsizetype(i)]));QCOMPARE(result.layers[i].pixels.contentIdentity(),snapshot.layers[i].pixels.contentIdentity());QCOMPARE(result.layers[i].mask.contentIdentity(),snapshot.layers[i].mask.contentIdentity());}QCOMPARE(ProjectStore::metadata(snapshot),before);QVERIFY_THROWS_EXCEPTION(std::runtime_error,freeTransform(snapshot,*frame,s("e"),{},QPointF(1000000,0)));QCOMPARE(ProjectStore::metadata(snapshot),before);
    }
    void artboardsPreviousLayoutAndAtomicFailure(){
        const auto s=[](const char *v){return QString::fromLatin1(v);};auto pool=std::make_shared<PagePool>();auto source=blankDocument({120,90},pool);auto &layer=source.layers[0];layer.properties[s("name")]=s("Raster");layer.properties[s("x")]=7;layer.properties[s("y")]=11;layer.pixels=TiledImage(12,10,pool);layer.pixels.setPixel(3,4,Qt::green);layer.mask=TiledImage(8,8,pool);layer.mask.setPixel(2,3,Qt::white);layer.properties[s("mask")]=QJsonObject{{s("x"),9},{s("y"),13},{s("scale"),1},{s("rotation"),0},{s("defaultColor"),255},{s("density"),1},{s("feather"),0},{s("enabled"),true},{s("linked"),true}};source.properties[s("guides")]=QJsonArray{QJsonObject{{s("id"),s("gx")},{s("axis"),s("x")},{s("position"),25}},QJsonObject{{s("id"),s("gy")},{s("axis"),s("y")},{s("position"),31}}};auto ruler=rulerSettings(source);ruler[s("origin")]=QJsonObject{{s("x"),9},{s("y"),11}};source.properties[s("ruler")]=ruler;const auto identity=layer.pixels.contentIdentity(),mask=layer.mask.contentIdentity();
        const auto summary=[&](const Snapshot &state){const auto index=[&](const QString &id){for(size_t i=0;i<state.layers.size();++i)if(state.layers[i].id()==id)return int(i);return -1;};QJsonArray layers;for(const auto &l:state.layers){const auto p=l.properties;QJsonObject item{{s("name"),p.value(s("name"))},{s("type"),l.type()},{s("x"),p.value(s("x"))},{s("y"),p.value(s("y"))},{s("parentIndex"),index(p.value(s("parentId")).toString())}};if(isArtboard(l))item[s("artboard")]=p.value(s("artboard"));if(!l.pixels.isNull())item[s("pixels")]=QJsonObject{{s("width"),l.pixels.width()},{s("height"),l.pixels.height()}};if(!l.mask.isNull()){const auto m=p.value(s("mask")).toObject();item[s("mask")]=QJsonObject{{s("x"),m.value(s("x"))},{s("y"),m.value(s("y"))},{s("width"),l.mask.width()},{s("height"),l.mask.height()},{s("linked"),m.value(s("linked"))}};}layers.append(item);}return QJsonObject{{s("width"),state.size().width()},{s("height"),state.size().height()},{s("activeIndex"),index(state.activeId())},{s("guides"),state.properties.value(s("guides"))},{s("ruler"),state.properties.value(s("ruler"))},{s("layers"),layers}};};
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/artboard-snapshot-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto cases=QJsonDocument::fromJson(file.readAll()).object().value(s("cases")).toArray();auto state=source;const auto first=createArtboard(state,{-20,-15,80,60},s("#ffffff"));QCOMPARE(summary(state),cases[0].toObject().value(s("output")).toObject());createArtboard(state,{-112,0,80,60},s("#ffffff"),first);QCOMPARE(summary(state),cases[1].toObject().value(s("output")).toObject());resizeArtboard(state,first,{112,0,90,45});QCOMPARE(summary(state),cases[2].toObject().value(s("output")).toObject());positionArtboard(state,first,{130,-10});QCOMPARE(summary(state),cases[3].toObject().value(s("output")).toObject());const auto exported=artboardProject(state,first);QCOMPARE(summary(exported),cases[4].toObject().value(s("output")).toObject());QCOMPARE(exported.layers[0].pixels.contentIdentity(),identity);QCOMPARE(exported.layers[0].mask.contentIdentity(),mask);QCOMPARE(source.layers[0].properties.value(s("x")).toDouble(),7.);
        Document document(source);QVERIFY(document.edit(s("Board"),[&](Snapshot &p){createArtboard(p,{-100,-80,80,60},s("transparent"));}));QCOMPARE(document.snapshot().size(),QSize(80,60));const auto revision=document.revision();QVERIFY_THROWS_EXCEPTION(std::runtime_error,document.edit(s("Overflow"),[&](Snapshot &p){createArtboard(p,{16000,0,1000,60},s("#ffffff"));}));QCOMPARE(document.revision(),revision);QVERIFY(document.undo());QVERIFY(!document.dirty());QCOMPARE(document.snapshot().layers[0].pixels.contentIdentity(),identity);
    }
    void snappingPreviousReferenceAndPagedBounds(){
        const auto rect=[](QJsonObject p){return QRectF(p.value(QStringLiteral("x")).toDouble(),p.value(QStringLiteral("y")).toDouble(),p.value(QStringLiteral("width")).toDouble(),p.value(QStringLiteral("height")).toDouble());};QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/snap-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto source=QJsonDocument::fromJson(file.readAll()).object();for(const auto &value:source.value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject(),expected=entry.value(QStringLiteral("output")).toObject();std::vector<SnapTarget> targets;for(const auto &v:entry.value(QStringLiteral("targets")).toArray()){const auto p=v.toObject();targets.push_back({rect(p),p.value(QStringLiteral("id")).toString(),p.value(QStringLiteral("axis")).toString(),p.value(QStringLiteral("canvas")).toBool(),p.value(QStringLiteral("guide")).toBool()});}const auto result=snapBox(rect(entry.value(QStringLiteral("box")).toObject()),targets,{entry.value(QStringLiteral("dx")).toDouble(),entry.value(QStringLiteral("dy")).toDouble()},entry.value(QStringLiteral("threshold")).toDouble());QCOMPARE(result.delta,QPointF(expected.value(QStringLiteral("dx")).toDouble(),expected.value(QStringLiteral("dy")).toDouble()));QCOMPARE(result.box,rect(expected.value(QStringLiteral("box")).toObject()));const auto hits=expected.value(QStringLiteral("hits")).toArray();QCOMPARE(result.hits.size(),size_t(hits.size()));for(size_t i=0;i<result.hits.size();++i){const auto h=hits[qsizetype(i)].toObject();const auto &hit=result.hits[i];QCOMPARE(hit.x,h.value(QStringLiteral("axis"))==QStringLiteral("x"));QCOMPARE(hit.delta,h.value(QStringLiteral("delta")).toDouble());QCOMPARE(hit.value,h.value(QStringLiteral("value")).toDouble());QCOMPARE(hit.spacing,h.value(QStringLiteral("kind"))==QStringLiteral("spacing"));QCOMPARE(targets[size_t(hit.target)].box,rect(h.value(QStringLiteral("target")).toObject()));if(hit.pair>=0)QCOMPARE(targets[size_t(hit.pair)].box,rect(h.value(QStringLiteral("pair")).toObject()));}for(int i=0;i<2;++i){const auto gap=boxGap(rect(entry.value(QStringLiteral("box")).toObject()),targets[3].box,i==0);const auto old=entry.value(QStringLiteral("gaps")).toArray()[i];QCOMPARE(gap.has_value(),!old.isNull());if(gap)QCOMPARE(*gap,qMakePair(old.toObject().value(QStringLiteral("start")).toDouble(),old.toObject().value(QStringLiteral("end")).toDouble()));}}
        auto pool=std::make_shared<PagePool>();TiledImage pixels(12000,8000,pool);pixels.setPixel(513,27,Qt::red);QCOMPARE(pixels.contentBounds(),QRect(513,27,1,1));const auto before=pixels;pixels.setPixel(1024,70,Qt::green);QCOMPARE(pixels.contentBounds(),QRect(513,27,512,44));QCOMPARE(before.contentBounds(),QRect(513,27,1,1));QCOMPARE(before.contentBounds(true),QRect(512,0,512,512));pool->trim();const auto stats=pool->stats();QCOMPARE(before.contentBounds(),QRect(513,27,1,1));QCOMPARE(pool->stats().resident,stats.resident);
    }
    void guidesPhysicalUnitsLimitsAndRollback(){
        auto source=blankDocument({120,90},std::make_shared<PagePool>());Document document(source);QCOMPARE(rulerSettings(source).value(QStringLiteral("visible")).toBool(),true);QVERIFY(!source.properties.contains(QStringLiteral("ruler")));QString id;QVERIFY(document.edit(QStringLiteral("Guide"),[&](Snapshot &state){id=addGuide(state,QStringLiteral("x"),-13.5);setRulerOrigin(state,{9,11});}));QCOMPARE(document.snapshot().properties.value(QStringLiteral("guides")).toArray().size(),1);QVERIFY(document.edit(QStringLiteral("Unit"),[](Snapshot &state){guideCommand(state,QStringLiteral("rulerUnit"),QStringLiteral("mm"));}));QVERIFY(std::abs(rulerPixelsPerUnit(document.snapshot())-300/25.4)<1e-10);document.edit(QStringLiteral("Lock"),[](Snapshot &state){guideCommand(state,QStringLiteral("lockGuides"));});const auto revision=document.revision();QVERIFY_THROWS_EXCEPTION(std::runtime_error,document.edit(QStringLiteral("Refused"),[&](Snapshot &state){moveGuide(state,id,50);}));QCOMPARE(document.revision(),revision);QVERIFY(document.undo());document.begin(QStringLiteral("Cancelled"));document.preview([&](Snapshot &state){moveGuide(state,id,30);});document.cancel();QCOMPARE(document.snapshot().properties.value(QStringLiteral("guides")).toArray()[0].toObject().value(QStringLiteral("position")).toDouble(),-13.5);document.edit(QStringLiteral("Delete"),[&](Snapshot &state){deleteGuide(state,id);});QCOMPARE(document.snapshot().properties.value(QStringLiteral("guides")).toArray().size(),0);QVERIFY(document.undo());
        auto limits=source;for(int i=0;i<200;++i)addGuide(limits,QStringLiteral("y"),i);QVERIFY_THROWS_EXCEPTION(std::runtime_error,addGuide(limits,QStringLiteral("y"),1));QVERIFY_THROWS_EXCEPTION(std::runtime_error,setRulerOrigin(limits,{100001,0}));QVERIFY_THROWS_EXCEPTION(std::runtime_error,guideCommand(limits,QStringLiteral("rulerUnit"),QStringLiteral("unknown")));QVERIFY(!guideCommand(limits,QStringLiteral("unknown")));
    }
    void imageResizePreviousMetadataAndAtomicCancellation(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/image-resize-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto reference=QJsonDocument::fromJson(file.readAll()).object(),input=reference.value(QStringLiteral("input")).toObject();auto pool=std::make_shared<PagePool>();auto source=blankDocument({160,120},pool);source.layers.clear();for(auto it=input.begin();it!=input.end();++it)if(it.key()!=QStringLiteral("layers"))source.properties[it.key()]=it.value();
        const auto takePixels=[&](QJsonObject &p){const auto size=p.take(QStringLiteral("canvas")).toObject();return size.isEmpty()?TiledImage():TiledImage(size.value(QStringLiteral("width")).toInt(),size.value(QStringLiteral("height")).toInt(),pool);};
        for(const auto &value:input.value(QStringLiteral("layers")).toArray()){auto p=value.toObject();auto pixels=takePixels(p);TiledImage mask;if(p.contains(QStringLiteral("mask"))){auto m=p.value(QStringLiteral("mask")).toObject();mask=takePixels(m);p[QStringLiteral("mask")]=m;}source.layers.push_back({p,pixels,mask});}source.layers[0].pixels.setPixel(19,17,QColor(31,87,129,101));const auto identity=source.layers[0].pixels.contentIdentity(),hash=source.layers[0].pixels.pixelHash();
        std::function<bool(QJsonValue,QJsonValue)> equal=[&](QJsonValue actual,QJsonValue expected){if(expected.isDouble())return actual.isDouble()&&std::abs(actual.toDouble()-expected.toDouble())<=1e-8;if(expected.isObject()){const auto a=actual.toObject(),b=expected.toObject();for(auto it=b.begin();it!=b.end();++it)if(!equal(a.value(it.key()),it.value())){qWarning()<<it.key()<<a.value(it.key())<<it.value();return false;}return true;}if(expected.isArray()){const auto a=actual.toArray(),b=expected.toArray();if(a.size()!=b.size())return false;for(qsizetype i=0;i<b.size();++i)if(!equal(a[i],b[i]))return false;return true;}return actual==expected;};
        for(const auto &value:reference.value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject(),expected=entry.value(QStringLiteral("output")).toObject();const QSize target(entry.value(QStringLiteral("width")).toInt(),entry.value(QStringLiteral("height")).toInt());auto resized=resizeImage(source,target,entry.value(QStringLiteral("resolution")).toDouble(),QStringLiteral("nearest"));auto root=expected;root.remove(QStringLiteral("layers"));QVERIFY(equal(resized.properties,root));QCOMPARE(resized.layers.size(),size_t(expected.value(QStringLiteral("layers")).toArray().size()));for(size_t i=0;i<resized.layers.size();++i){auto p=expected.value(QStringLiteral("layers")).toArray()[qsizetype(i)].toObject();const auto pixels=takePixels(p);QCOMPARE(resized.layers[i].pixels.size(),pixels.size());if(p.contains(QStringLiteral("mask"))){auto m=p.value(QStringLiteral("mask")).toObject();const auto mask=takePixels(m);QCOMPARE(resized.layers[i].mask.size(),mask.size());p[QStringLiteral("mask")]=m;}QVERIFY(equal(resized.layers[i].properties,p));}QCOMPARE(source.layers[0].pixels.contentIdentity(),identity);QCOMPARE(source.layers[0].pixels.pixelHash(),hash);}
        const auto dpiOnly=resizeImage(source,source.size(),144,QStringLiteral("auto"));QCOMPARE(dpiOnly.layers[0].pixels.contentIdentity(),identity);int checks=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,resizeImage(source,{320,240},300,QStringLiteral("high"),[&]{return ++checks>4;}));QCOMPARE(source.layers[0].pixels.pixelHash(),hash);QVERIFY_THROWS_EXCEPTION(std::runtime_error,resizeImage(source,{0,20},300,QStringLiteral("auto")));QVERIFY_THROWS_EXCEPTION(std::runtime_error,resizeImage(source,{20,20},0,QStringLiteral("auto")));QVERIFY_THROWS_EXCEPTION(std::runtime_error,resizeImage(source,{20,20},300,QStringLiteral("unknown")));
    }
    void imageResizePreservesCurveControlPointGeometry(){
        auto pool=std::make_shared<PagePool>();
        for(const auto mode:{QStringLiteral("control"),QStringLiteral("interpolate")})for(const auto target:{QSize(50,50),QSize(50,75),QSize(150,200)}){
            auto scene=blankDocument({100,100},pool);Layer layer{baseLayer(QStringLiteral("shape"),QStringLiteral("Curve")),{}, {}};
            auto shape=curveSettings(mode,{{10,20},{30,70},{60,10},{80,40}});shape[QStringLiteral("width")]=100;shape[QStringLiteral("height")]=80;layer.properties[QStringLiteral("shape")]=shape;
            layer.properties[QStringLiteral("x")]=7;layer.properties[QStringLiteral("y")]=11;layer.properties[QStringLiteral("rotation")]=17;layer.properties[QStringLiteral("skew")]=.2;scene.layers.push_back(layer);
            const auto before=ProjectStore::metadata(scene);const auto resized=resizeImage(scene,target,300,QStringLiteral("nearest"));const auto &changed=resized.layers.back();const auto originalTransform=layerTransform(layer.properties),changedTransform=layerTransform(changed.properties);
            const auto originalPoints=shape.value(QStringLiteral("points")).toArray();const auto changedShape=changed.properties.value(QStringLiteral("shape")).toObject();const auto changedPoints=changedShape.value(QStringLiteral("points")).toArray();QCOMPARE(changedPoints.size(),originalPoints.size());QCOMPARE(changedShape.value(QStringLiteral("mode")),shape.value(QStringLiteral("mode")));
            for(int i=0;i<originalPoints.size();++i){const auto a=originalPoints[i].toObject(),b=changedPoints[i].toObject();const auto previous=originalTransform.map(QPointF(a.value(QStringLiteral("x")).toDouble(),a.value(QStringLiteral("y")).toDouble()));const QPointF expected(previous.x()*target.width()/100.,previous.y()*target.height()/100.);const auto actual=changedTransform.map(QPointF(b.value(QStringLiteral("x")).toDouble(),b.value(QStringLiteral("y")).toDouble()));QVERIFY(QLineF(actual,expected).length()<1e-8);}
            QCOMPARE(ProjectStore::metadata(scene),before);
        }
    }
    void importedImagesFitParentAndRollback(){
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({64,48},pool);Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Group")),{}, {}};group.properties[QStringLiteral("blend")]=QStringLiteral("pass-through");group.properties[QStringLiteral("collapsed")]=false;const auto parent=group.id();snapshot.layers.push_back(group);snapshot.properties[QStringLiteral("activeId")]=parent;
        QImage image(80,40,QImage::Format_RGBA8888);for(int y=0;y<40;++y)for(int x=0;x<80;++x)image.setPixelColor(x,y,QColor((x*29)%256,(y*37)%256,(x+y)%256,255));const auto path=directory.filePath(QStringLiteral("图像.png"));QVERIFY(image.save(path,"PNG"));const auto hash=[&]{QFile file(path);if(!file.open(QIODevice::ReadOnly))return QByteArray();return QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256);};const auto before=hash();const auto result=importImages(snapshot,{ImageSource{path,QStringLiteral("Imported"),{},image.size()}},pool);const auto *layer=result.find(result.activeId());QVERIFY(layer);QCOMPARE(layer->pixels.size(),QSize(64,32));QCOMPARE(layer->properties.value(QStringLiteral("x")).toDouble(),0.);QCOMPARE(layer->properties.value(QStringLiteral("y")).toDouble(),8.);QCOMPARE(layer->properties.value(QStringLiteral("parentId")).toString(),parent);QCOMPARE(hash(),before);QCOMPARE(snapshot.layers.size(),size_t(2));QCOMPARE(result.layers.back().id(),parent);
        auto board=snapshot;auto *area=board.find(parent);area->properties[QStringLiteral("x")]=9;area->properties[QStringLiteral("y")]=7;area->properties[QStringLiteral("artboard")]=QJsonObject{{QStringLiteral("width"),30},{QStringLiteral("height"),20},{QStringLiteral("background"),QStringLiteral("transparent")}};QImage small(20,10,QImage::Format_RGBA8888);small.fill(QColor(31,87,129,101));const auto placed=importImages(board,{ImageSource{{},QStringLiteral("Small"),small,small.size()}},pool);const auto *item=placed.find(placed.activeId());QCOMPARE(item->properties.value(QStringLiteral("x")).toDouble(),14.);QCOMPARE(item->properties.value(QStringLiteral("y")).toDouble(),12.);QCOMPARE(item->pixels.pixel(4,5),small.pixelColor(4,5));
        const auto broken=directory.filePath(QStringLiteral("broken.png"));{QFile file(broken);QVERIFY(file.open(QIODevice::WriteOnly));file.write("broken");}QVERIFY_THROWS_EXCEPTION(std::runtime_error,importImages(snapshot,{ImageSource{{},QStringLiteral("Good"),small,small.size()},ImageSource{broken,QStringLiteral("Bad"),{},{2,2}}},pool));QCOMPARE(snapshot.layers.size(),size_t(2));QCOMPARE(hash(),before);QVERIFY_THROWS_EXCEPTION(std::runtime_error,importImages(snapshot,{ImageSource{{},QStringLiteral("Cancelled"),small,small.size()}},pool,[]{return true;}));
    }
    void cancelledResamplingPreservesItsSource(){auto pool=std::make_shared<PagePool>();QImage image(73,61,QImage::Format_RGBA8888);for(int y=0;y<61;++y)for(int x=0;x<73;++x)image.setPixelColor(x,y,QColor(x,y,x+y,(x*13+y*17)%256));const auto source=TiledImage::fromImage(image,pool);const auto identity=source.contentIdentity(),hash=source.pixelHash();int checks=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,resample(source,{2200,1800},QStringLiteral("bicubic"),[&]{return ++checks>5;}));QCOMPARE(source.contentIdentity(),identity);QCOMPARE(source.pixelHash(),hash);QVERIFY_THROWS_EXCEPTION(std::runtime_error,resample(source,{0,30},QStringLiteral("bilinear")));}
    void resamplingPreviousCanvas_data(){QTest::addColumn<QJsonObject>("reference");for(const auto &name:QStringList{QStringLiteral("resampling-oracles.json"),QStringLiteral("resampling-anisotropic-oracles.json")}){QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/")+name);QVERIFY(file.open(QIODevice::ReadOnly));const auto source=QJsonDocument::fromJson(file.readAll()).object();for(const auto &value:source.value(QStringLiteral("cases")).toArray()){auto entry=value.toObject();entry[QStringLiteral("input")]=source.value(QStringLiteral("input"));entry[QStringLiteral("sourceWidth")]=source.value(QStringLiteral("width"));entry[QStringLiteral("sourceHeight")]=source.value(QStringLiteral("height"));QTest::newRow((entry.value(QStringLiteral("method")).toString()+QStringLiteral("-%1x%2").arg(entry.value(QStringLiteral("width")).toInt()).arg(entry.value(QStringLiteral("height")).toInt())).toLatin1().constData())<<entry;}}}
    void resamplingPreviousCanvas(){QFETCH(QJsonObject,reference);const auto bytes=QByteArray::fromBase64(reference.value(QStringLiteral("input")).toString().toLatin1()),expected=QByteArray::fromBase64(reference.value(QStringLiteral("rgba")).toString().toLatin1());const QSize original(reference.value(QStringLiteral("sourceWidth")).toInt(),reference.value(QStringLiteral("sourceHeight")).toInt()),target(reference.value(QStringLiteral("width")).toInt(),reference.value(QStringLiteral("height")).toInt());QImage image(reinterpret_cast<const uchar *>(bytes.constData()),original.width(),original.height(),QImage::Format_RGBA8888);auto pool=std::make_shared<PagePool>();const auto source=TiledImage::fromImage(image,pool),output=resample(source,target,reference.value(QStringLiteral("method")).toString());const auto actual=output.region(QRect({},target));int alpha=0;double color=0;for(int y=0;y<target.height();++y){const auto *a=actual.constScanLine(y);for(int x=0;x<target.width();++x){const auto *b=reinterpret_cast<const uchar *>(expected.constData())+(y*target.width()+x)*4;alpha=std::max(alpha,std::abs(int(a[x*4+3])-b[3]));for(int c=0;c<3;++c)color=std::max(color,std::abs(a[x*4+c]*a[x*4+3]/255.-b[c]*b[3]/255.));}}QVERIFY2(alpha<=reference.value(QStringLiteral("maxAlphaDifference")).toInt()&&color<=reference.value(QStringLiteral("maxPremultipliedDifference")).toDouble(),qPrintable(QStringLiteral("alpha %1, RGB %2").arg(alpha).arg(color)));QCOMPARE(source.pixelHash(),TiledImage::fromImage(image,pool).pixelHash());}
    void canvasGeometryPreservesSourcesAndCoordinates(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({64,48},pool);snapshot.layers[0].pixels.setPixel(25,21,QColor(31,87,129,101));snapshot=pixelCommand(snapshot,QStringLiteral("addMask"),{},Qt::red,1,false,pool);snapshot.layers[0].properties[QStringLiteral("locked")]=true;snapshot.properties[QStringLiteral("guides")]=QJsonArray{QJsonObject{{QStringLiteral("id"),QStringLiteral("gx")},{QStringLiteral("axis"),QStringLiteral("x")},{QStringLiteral("position"),13}}};snapshot.properties[QStringLiteral("ruler")]=QJsonObject{{QStringLiteral("unit"),QStringLiteral("mm")},{QStringLiteral("visible"),true},{QStringLiteral("guidesVisible"),true},{QStringLiteral("locked"),false},{QStringLiteral("origin"),QJsonObject{{QStringLiteral("x"),5},{QStringLiteral("y"),7}}}};const auto source=snapshot.layers[0].pixels.contentIdentity(),mask=snapshot.layers[0].mask.contentIdentity();
        const auto odd=resizeCanvas(snapshot,{63,47});QCOMPARE(odd.layers[0].properties.value(QStringLiteral("x")).toDouble(),0.);QCOMPARE(odd.layers[0].properties.value(QStringLiteral("y")).toDouble(),0.);const auto smaller=resizeCanvas(snapshot,{62,46});QCOMPARE(smaller.layers[0].properties.value(QStringLiteral("x")).toDouble(),-1.);QCOMPARE(smaller.layers[0].properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("y")).toDouble(),-1.);QCOMPARE(smaller.layers[0].pixels.contentIdentity(),source);QCOMPARE(smaller.layers[0].mask.contentIdentity(),mask);
        const auto grown=resizeCanvas(snapshot,{80,60},{1,1});QCOMPARE(grown.layers[0].properties.value(QStringLiteral("x")).toDouble(),16.);QCOMPARE(grown.properties.value(QStringLiteral("guides")).toArray()[0].toObject().value(QStringLiteral("position")).toDouble(),29.);QCOMPARE(grown.properties.value(QStringLiteral("ruler")).toObject().value(QStringLiteral("origin")).toObject().value(QStringLiteral("y")).toDouble(),19.);
        const auto cropped=cropCanvas(snapshot,{12,9,40,30});QCOMPARE(cropped.size(),QSize(40,30));QCOMPARE(cropped.layers[0].properties.value(QStringLiteral("x")).toDouble(),-12.);QCOMPARE(cropped.layers[0].pixels.contentIdentity(),source);QCOMPARE(cropped.layers[0].mask.contentIdentity(),mask);QCOMPARE(render(cropped,{0,0,40,30}),render(snapshot,{12,9,40,30}));QVERIFY_THROWS_EXCEPTION(std::runtime_error,resizeCanvas(snapshot,{0,30}));QVERIFY_THROWS_EXCEPTION(std::runtime_error,cropCanvas(snapshot,{-100001,0,40,30}));
        Document document(snapshot);QVERIFY(document.edit(QStringLiteral("Crop"),[](Snapshot &state){state=cropCanvas(state,{12,9,40,30});}));QVERIFY(document.undo());QVERIFY(!document.dirty());QCOMPARE(document.snapshot().layers[0].pixels.contentIdentity(),source);
    }
    void cancellationBeforeCompletedResultDelivery(){
        Scheduler scheduler;bool delivered=false,cancelled=false;const auto id=scheduler.submit(QStringLiteral("owner"),QStringLiteral("Completed work"),1,[](const Scheduler::Cancellation &)->QVariant{return true;},[&](const Scheduler::Result &result){delivered=true;cancelled=result.cancelled;});const auto watchers=scheduler.findChildren<QFutureWatcherBase *>();QCOMPARE(watchers.size(),1);QElapsedTimer timer;timer.start();while(!watchers[0]->isFinished()&&timer.elapsed()<5000)QThread::msleep(1);QVERIFY(watchers[0]->isFinished());QVERIFY(!delivered);scheduler.cancel(id);QTRY_VERIFY(delivered);QVERIFY(cancelled);QCOMPARE(scheduler.pending(),0);QCOMPARE(scheduler.reserved(),qint64(0));
    }
    void selectedPixelCommandsMasksAndBytePreservation(){try{
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({80,60},pool);QImage image(35,29,QImage::Format_RGBA8888);for(int y=0;y<29;++y)for(int x=0;x<35;++x)image.setPixelColor(x,y,QColor((x*31)%256,(y*47)%256,(x*19+y*13)%256,(x+y)%64));snapshot.layers[0].pixels=TiledImage::fromImage(image,pool);const Selection selection(6,5,10,9);auto filled=pixelCommand(snapshot,QStringLiteral("fillSelection"),selection,Qt::red,1,false,pool);QCOMPARE(filled.layers[0].pixels.pixel(9,8),QColor(Qt::red));for(int y=0;y<29;++y)for(int x=0;x<35;++x)if(!selection.bounds().contains(x,y))QCOMPARE(filled.layers[0].pixels.pixel(x,y),image.pixelColor(x,y));
        auto cleared=pixelCommand(filled,QStringLiteral("clearSelection"),selection,Qt::green,.1,false,pool);QCOMPARE(cleared.layers[0].pixels.pixel(9,8).alpha(),0);QCOMPARE(snapshot.layers[0].pixels.pixel(9,8),image.pixelColor(9,8));QVERIFY_THROWS_EXCEPTION(std::runtime_error,pixelCommand(snapshot,QStringLiteral("fillSelection"),selection,Qt::red,1,false,pool,[]{return true;}));QCOMPARE(snapshot.layers[0].pixels.pixelHash(),TiledImage::fromImage(image,pool).pixelHash());
        BrushSettings settings;settings.selection=selection;settings.diameter=30;settings.hardness=1;settings.color=Qt::blue;auto brushed=snapshot.layers[0].pixels;BrushStroke stroke(brushed,settings);stroke.append(brushed,{10,10});for(int y=0;y<29;++y)for(int x=0;x<35;++x)if(!selection.bounds().contains(x,y))QCOMPARE(brushed.pixel(x,y),image.pixelColor(x,y));
        auto masked=pixelCommand(filled,QStringLiteral("addMask"),selection,Qt::red,1,false,pool);QCOMPARE(masked.layers[0].mask.size(),snapshot.size());QCOMPARE(masked.layers[0].mask.pixel(9,8),QColor(Qt::white));QCOMPARE(masked.layers[0].mask.pixel(1,1),QColor(Qt::black));QCOMPARE(masked.layers[0].properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("defaultColor")).toInt(),0);const auto before=render(masked,{0,0,80,60});auto applied=pixelCommand(masked,QStringLiteral("applyMask"),{},Qt::red,1,false,pool);QVERIFY(applied.layers[0].mask.isNull());QCOMPARE(render(applied,{0,0,80,60}),before);
        auto inverted=pixelCommand(masked,QStringLiteral("invertMask"),{},Qt::red,1,false,pool);QCOMPARE(inverted.layers[0].mask.pixel(9,8),QColor(Qt::black));QCOMPARE(inverted.layers[0].mask.pixel(1,1),QColor(Qt::white));QCOMPARE(inverted.layers[0].properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("defaultColor")).toInt(),255);
        auto shifted=masked;auto mask=shifted.layers[0].properties.value(QStringLiteral("mask")).toObject();mask[QStringLiteral("x")]=7;mask[QStringLiteral("y")]=9;shifted.layers[0].properties[QStringLiteral("mask")]=mask;const auto expanded=pixelCommand(shifted,QStringLiteral("expandMask"),{},Qt::red,1,false,pool);QCOMPARE(expanded.layers[0].mask.size(),QSize(87,69));QCOMPARE(render(expanded,{0,0,80,60}),render(shifted,{0,0,80,60}));
        auto positioned=snapshot;positioned.layers[0].properties[QStringLiteral("x")]=20;positioned.layers[0].properties[QStringLiteral("y")]=15;positioned=pixelCommand(positioned,QStringLiteral("fillSelection"),Selection(0,0,4,4),Qt::green,1,false,pool);QCOMPARE(positioned.layers[0].properties.value(QStringLiteral("x")).toDouble(),0.);QCOMPARE(positioned.layers[0].properties.value(QStringLiteral("y")).toDouble(),0.);QCOMPARE(positioned.layers[0].pixels.pixel(25,20),image.pixelColor(5,5));QCOMPARE(positioned.layers[0].pixels.pixel(2,2),QColor(Qt::green));
    }catch(const std::exception &e){QFAIL(e.what());}
    }
    void selectionScaleMatchesPreviousCanvas(){
        for(const auto &name:QStringList{QStringLiteral("selection-scale-oracles.json"),QStringLiteral("selection-scale-boundary-oracles.json")}){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/")+name);QVERIFY(file.open(QIODevice::ReadOnly));const auto object=QJsonDocument::fromJson(file.readAll()).object();const QSize source(object.value(QStringLiteral("width")).toInt(),object.value(QStringLiteral("height")).toInt());const auto alpha=QByteArray::fromBase64(object.value(QStringLiteral("input")).toString().toLatin1());auto pool=std::make_shared<PagePool>();for(const auto &value:object.value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();const QSize target(entry.value(QStringLiteral("width")).toInt(),entry.value(QStringLiteral("height")).toInt());const auto actual=scaleSelectionAlpha(alpha,source,target,pool).region(QRect({},target));const auto expected=QByteArray::fromBase64(entry.value(QStringLiteral("alpha")).toString().toLatin1());for(int y=0;y<target.height();++y){const auto *row=actual.constScanLine(y);for(int x=0;x<target.width();++x)QCOMPARE(row[x*4+3],uchar(expected[y*target.width()+x]));}}
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,scaleSelectionAlpha(alpha,source,{30,20},pool,[]{return true;}));
        }
    }
    void tiledRasterSamplingPreservesFullSourceAcrossViewports(){
        QImage source(1037,789,QImage::Format_RGBA8888);quint32 seed=7919;for(int y=0;y<source.height();++y){auto *p=source.scanLine(y);for(int x=0;x<source.width()*4;++x){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;p[x]=uchar(seed);}}
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({1100,850},pool);snapshot.layers[0].pixels=TiledImage::fromImage(source,pool);
        for(double zoom:{.15,.333,.5,1.,1.27,2.})for(double angle:{0.,17.}){auto &props=snapshot.layers[0].properties;props[QStringLiteral("rotation")]=angle;props[QStringLiteral("x")]=17.3;props[QStringLiteral("y")]=23.7;const QRect viewport(83,57,780,670);QImage expected(QSize(qRound(viewport.width()*zoom),qRound(viewport.height()*zoom)),QImage::Format_ARGB32_Premultiplied);expected.fill(Qt::transparent);{QPainter painter(&expected);painter.setRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.scale(zoom,zoom);painter.translate(-viewport.x(),-viewport.y());painter.setTransform(layerTransform(props),true);// Rounded output sizes can extend beyond the requested world rectangle.
        // Use the original image as the reference; a two-pixel crop truncates minified edge coverage.
        painter.drawImage(QPointF(),source);}const auto actual=render(snapshot,viewport,zoom);int alpha=0,color=0;for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width();++x){const auto a=actual.pixel(x,y),e=expected.pixel(x,y);alpha=std::max(alpha,std::abs(qAlpha(a)-qAlpha(e)));color=std::max({color,std::abs(qRed(a)-qRed(e)),std::abs(qGreen(a)-qGreen(e)),std::abs(qBlue(a)-qBlue(e))});}if(alpha>1||color>2){const auto out=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");actual.save(out+QStringLiteral("/sampling-actual.png"));expected.save(out+QStringLiteral("/sampling-expected.png"));}QVERIFY2(alpha<=1&&color<=2,qPrintable(QStringLiteral("zoom=%1 angle=%2 alpha=%3 color=%4").arg(zoom).arg(angle).arg(alpha).arg(color)));}
    }
    void minifiedRasterSamplingKeepsItsPhaseAcrossAlignedViewports(){
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({1400,1100},pool);QImage source(1371,1033,QImage::Format_RGBA8888);quint32 seed=7919;
        for(int y=0;y<source.height();++y){auto *row=source.scanLine(y);for(int x=0;x<source.width()*4;++x){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;row[x]=uchar(seed);}}
        scene.layers[0].pixels=TiledImage::fromImage(source,pool);scene.layers[0].properties[QStringLiteral("x")]=17.3;scene.layers[0].properties[QStringLiteral("y")]=23.7;
        for(double scale:{.15,.25})for(bool viewport:{false,true}){
            const int documentShift=scale==.15?20:4,outputShift=qRound(documentShift*scale);const QRect first(83,57,780,670),second=first.translated(documentShift,0);
            const auto a=viewport?renderViewport(scene,first,scale):render(scene,first,scale),b=viewport?renderViewport(scene,second,scale):render(scene,second,scale);
            // A whole output-pixel pan samples the exact same document positions.
            QCOMPARE(a.copy(outputShift,0,a.width()-outputShift,a.height()),b.copy(0,0,b.width()-outputShift,b.height()));
        }
    }
    void selectionReferenceAndSparseCombinations(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/selection-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto reference=QJsonDocument::fromJson(file.readAll()).object();const auto input=QByteArray::fromBase64(reference.value(QStringLiteral("input")).toString().toLatin1());const int width=reference.value(QStringLiteral("width")).toInt(),height=reference.value(QStringLiteral("height")).toInt();QImage image(reinterpret_cast<const uchar *>(input.constData()),width,height,QImage::Format_RGBA8888);
        for(const auto &value:reference.value(QStringLiteral("cases")).toArray()){const auto entry=value.toObject();std::vector<QPointF> seeds;for(const auto &seed:entry.value(QStringLiteral("seeds")).toArray())seeds.emplace_back(seed.toObject().value(QStringLiteral("x")).toDouble(),seed.toObject().value(QStringLiteral("y")).toDouble());QCOMPARE(colorSelection(image,seeds,entry.value(QStringLiteral("tolerance")).toInt(),entry.value(QStringLiteral("contiguous")).toBool()),QByteArray::fromBase64(entry.value(QStringLiteral("output")).toString().toLatin1()));}
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,colorSelection(image,{{0,0}},32,true,[]{return true;}));
        auto pool=std::make_shared<PagePool>(2LL*1024*1024,32LL*1024*1024);
        for(const auto &value:reference.value(QStringLiteral("combinations")).toArray()){const auto entry=value.toObject();const auto make=[&](const QString &key){auto bytes=QByteArray::fromBase64(entry.value(key).toString().toLatin1());QImage alpha(10,10,QImage::Format_RGBA8888);alpha.fill(key==QStringLiteral("b")&&entry.value(QStringLiteral("mode"))==QStringLiteral("subtract")?Qt::transparent:Qt::white);for(int i=0;i<64;++i)alpha.setPixelColor(i%8+1,i/8+1,QColor(255,255,255,uchar(bytes[i])));return Selection::fromAlpha(TiledImage::fromImage(alpha,pool));};const auto a=make(QStringLiteral("a")),b=make(QStringLiteral("b"));const auto combined=a.combined(b,entry.value(QStringLiteral("mode")).toString(),{10,10},pool);const auto actual=combined.region({1,1,8,8});const auto expected=QByteArray::fromBase64(entry.value(QStringLiteral("output")).toString().toLatin1());for(int i=0;i<64;++i)QCOMPARE(actual.pixelColor(i%8,i/8).alpha(),int(uchar(expected[i])));}
        const auto before=pool->stats();const Selection full(0,0,12000,8000),hole(500,20,20,20);const auto removed=full.combined(hole,QStringLiteral("subtract"),{12000,8000},pool);QVERIFY(!removed.path().contains({510,30}));QVERIFY(removed.path().contains({1,1}));QCOMPARE(removed.bounds(),QRect(0,0,12000,8000));QCOMPARE(pool->stats().pages,before.pages);
        BrushSettings settings;settings.selection=removed;settings.diameter=20;settings.hardness=1;settings.color=Qt::red;TiledImage pixels(12000,8000,pool);BrushStroke stroke(pixels,settings);stroke.append(pixels,{499,30});QCOMPARE(pixels.pixel(499,30).alpha(),255);QCOMPARE(pixels.pixel(505,30).alpha(),0);QVERIFY(pixels.allocatedTiles()<=2);
    }
    void snapHysteresisKeepsNearbyGuidesStable(){
        const QRectF box(0,0,20,20);const std::vector<SnapTarget> targets{{QRectF(100,0,0,500),QStringLiteral("first"),QStringLiteral("x"),false,true},{QRectF(102,0,0,500),QStringLiteral("second"),QStringLiteral("x"),false,true}};
        auto held=snapBox(box,targets,{100,30},3);QCOMPARE(held.delta.x(),100.);
        for(double x:{100.9,101.1,100.95,101.05,103.9}){held=snapBox(box,targets,{x,30},3,&held);QCOMPARE(held.delta.x(),100.);QCOMPARE(held.delta.y(),30.);}
        QCOMPARE(snapBox(box,targets,{101.1,30},3).delta.x(),102.);const auto released=snapBox(box,targets,{104.6,30},3,&held);QCOMPARE(released.delta.x(),102.);
    }
    void pureTranslationPreservesLinkedMaskBasis(){
        auto pool=std::make_shared<PagePool>();Layer layer{baseLayer(QStringLiteral("raster"),QStringLiteral("Masked")),TiledImage(32,24,pool),TiledImage(32,24,pool)};auto &p=layer.properties;p[QStringLiteral("x")]=12;p[QStringLiteral("y")]=17;p[QStringLiteral("scale")]=1.4;p[QStringLiteral("scaleY")]=.8;p[QStringLiteral("rotation")]=27;p[QStringLiteral("skew")]=.2;QJsonObject mask{{QStringLiteral("x"),20.25},{QStringLiteral("y"),24.75},{QStringLiteral("scale"),.9},{QStringLiteral("rotation"),-12},{QStringLiteral("linked"),true}};p[QStringLiteral("mask")]=mask;
        transformLayerProperties(layer,{{QStringLiteral("x"),125},{QStringLiteral("y"),-30}});mask[QStringLiteral("x")]=133.25;mask[QStringLiteral("y")]=-22.25;QCOMPARE(p.value(QStringLiteral("mask")).toObject(),mask);QVERIFY_THROWS_EXCEPTION(std::runtime_error,transformLayerProperties(layer,{{QStringLiteral("x"),100001}}));
    }
    void affineLinkedMasksAndGroupMovement(){
        auto pool=std::make_shared<PagePool>();Layer raster{baseLayer(QStringLiteral("raster"),QStringLiteral("Pixel")),TiledImage(24,18,pool),TiledImage(20,20,pool)};auto &p=raster.properties;p[QStringLiteral("x")]=12;p[QStringLiteral("y")]=17;p[QStringLiteral("scale")]=1.4;p[QStringLiteral("scaleY")]=.8;p[QStringLiteral("rotation")]=27;p[QStringLiteral("skew")]=.2;p[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),20},{QStringLiteral("y"),24},{QStringLiteral("scale"),.9},{QStringLiteral("rotation"),-12},{QStringLiteral("linked"),true},{QStringLiteral("enabled"),true},{QStringLiteral("density"),.6},{QStringLiteral("feather"),2},{QStringLiteral("defaultColor"),255}};const auto previous=layerTransform(p),mask=layerTransform(p.value(QStringLiteral("mask")).toObject());transformLayerProperties(raster,{{QStringLiteral("x"),31},{QStringLiteral("y"),9},{QStringLiteral("scale"),2.1},{QStringLiteral("rotation"),60}});QVERIFY(std::abs(p.value(QStringLiteral("scaleY")).toDouble()-1.2)<1e-9);const auto after=layerTransform(p),afterMask=layerTransform(p.value(QStringLiteral("mask")).toObject());for(const auto &point:{QPointF(0,0),QPointF(4,8),QPointF(19,19)})QVERIFY(QLineF(afterMask.map(point),after.map(previous.inverted().map(mask.map(point)))).length()<1e-8);
        auto snapshot=blankDocument({120,100},pool);Layer group{baseLayer(QStringLiteral("group"),QStringLiteral("Group")),{},TiledImage(120,100,pool)};group.properties[QStringLiteral("collapsed")]=false;group.properties[QStringLiteral("blend")]=QStringLiteral("pass-through");group.properties[QStringLiteral("mask")]=p.value(QStringLiteral("mask"));raster.properties[QStringLiteral("parentId")]=group.id();snapshot.layers.push_back(raster);snapshot.layers.push_back(group);snapshot.properties[QStringLiteral("activeId")]=group.id();snapshot.selectedLayers={group.id(),raster.id()};
        for(bool maskOnly:{false,true}){const TranslationPlan plan(snapshot,maskOnly);for(const QPointF delta:{QPointF(),QPointF(7.125,-3.25),QPointF(-50,125)}){auto expected=snapshot;translateSelection(expected,delta,maskOnly);const auto actual=plan.translated(delta);QCOMPARE(ProjectStore::metadata(actual),ProjectStore::metadata(expected));for(size_t i=0;i<actual.layers.size();++i){QVERIFY(actual.layers[i].pixels.sameContent(snapshot.layers[i].pixels));QVERIFY(actual.layers[i].mask.sameContent(snapshot.layers[i].mask));}}QVERIFY_THROWS_EXCEPTION(std::runtime_error,plan.translated({100001,0}));}
        auto locked=snapshot;locked.find(raster.id())->properties[QStringLiteral("locked")]=true;QVERIFY_THROWS_EXCEPTION(std::runtime_error,(void)TranslationPlan(locked));auto invalid=snapshot;invalid.properties[QStringLiteral("width")]=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,(void)TranslationPlan(invalid));
        Document document(snapshot);QVERIFY(document.edit(QStringLiteral("Move"),[](Snapshot &s){translateSelection(s,{7,-3});}));QCOMPARE(document.snapshot().find(group.id())->properties.value(QStringLiteral("x")).toDouble(),0.);QCOMPARE(document.snapshot().find(raster.id())->properties.value(QStringLiteral("x")).toDouble(),38.);QCOMPARE(document.snapshot().find(group.id())->properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("x")).toDouble(),group.properties.value(QStringLiteral("mask")).toObject().value(QStringLiteral("x")).toDouble()+7);QVERIFY(document.undo());QVERIFY(!document.dirty());document.edit(QStringLiteral("Lock descendant"),[&](Snapshot &s){s.find(raster.id())->properties[QStringLiteral("locked")]=true;});const auto revision=document.revision();QVERIFY_THROWS_EXCEPTION(std::runtime_error,document.edit(QStringLiteral("Refused move"),[](Snapshot &s){translateSelection(s,{20,10});}));QCOMPARE(document.revision(),revision);QCOMPARE(document.snapshot().find(raster.id())->properties.value(QStringLiteral("x")).toDouble(),31.);
    }
    void layerTreesSelectionAndAtomicGuards(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({48,32},pool);snapshot.layers[0].pixels.setPixel(9,11,Qt::red);Layer second{baseLayer(QStringLiteral("raster"),QStringLiteral("Second")),TiledImage(48,32,pool),{}};second.pixels.setPixel(10,11,Qt::green);const auto first=snapshot.layers[0].id(),other=second.id();snapshot.layers.push_back(second);snapshot.properties[QStringLiteral("activeId")]=other;snapshot.selectedLayers={first,other};Document document(snapshot);const auto before=render(document.snapshot(),{0,0,48,32});QVERIFY(applyLayerCommand(document,QStringLiteral("group")));const auto group=document.snapshot().activeId();QCOMPARE(document.snapshot().layers.size(),size_t(3));QCOMPARE(render(document.snapshot(),{0,0,48,32}),before);QVERIFY(document.undo());QCOMPARE(document.snapshot().selectedLayers,(QSet<QString>{first,other}));QVERIFY(document.redo());QVERIFY(applyLayerCommand(document,QStringLiteral("duplicate")));const auto copy=document.snapshot().activeId();QVERIFY(copy!=group);QCOMPARE(document.snapshot().layers.size(),size_t(6));QString cloned;for(const auto &layer:document.snapshot().layers)if(layer.properties.value(QStringLiteral("parentId"))==copy&&layer.pixels.pixel(9,11)==QColor(Qt::red))cloned=layer.id();QVERIFY(!cloned.isEmpty());document.edit(QStringLiteral("Edit copy"),[&](Snapshot &s){s.find(cloned)->pixels.setPixel(9,11,Qt::blue);});QCOMPARE(document.snapshot().find(first)->pixels.pixel(9,11),QColor(Qt::red));
        document.selectLayer(group);document.edit(QStringLiteral("Lock child"),[&](Snapshot &s){s.find(first)->properties[QStringLiteral("locked")]=true;});const auto revision=document.revision(),count=document.snapshot().layers.size();const auto selected=document.snapshot().selectedLayers;QVERIFY_THROWS_EXCEPTION(std::runtime_error,applyLayerCommand(document,QStringLiteral("deleteLayer")));QCOMPARE(document.revision(),revision);QCOMPARE(document.snapshot().layers.size(),count);QCOMPARE(document.snapshot().selectedLayers,selected);
        document.selectLayer(copy);QVERIFY_THROWS_EXCEPTION(std::runtime_error,applyLayerCommand(document,QStringLiteral("reparent"),cloned));QCOMPARE(document.revision(),revision);QVERIFY_THROWS_EXCEPTION(std::runtime_error,applyLayerCommand(document,QStringLiteral("reparent"),copy));QCOMPARE(document.revision(),revision);QVERIFY(applyLayerCommand(document,QStringLiteral("ungroup")));QVERIFY(!document.snapshot().find(copy));QCOMPARE(document.snapshot().find(cloned)->properties.value(QStringLiteral("parentId")).toString(),QString());
    }
    void brushStrokeOpacityMaskAndLargeSelection(){
        auto pool=std::make_shared<PagePool>();TiledImage pixels(1024,64,pool);BrushSettings settings;settings.color=Qt::red;settings.opacity=.35;settings.hardness=1;settings.diameter=20;BrushStroke stroke(pixels,settings);for(const auto &point:{QPointF(490,24),QPointF(530,24),QPointF(490,24),QPointF(530,24)})stroke.append(pixels,point);for(int x=492;x<=528;++x){QCOMPARE(pixels.pixel(x,24).red(),255);QVERIFY(std::abs(pixels.pixel(x,24).alpha()-89)<=1);}QCOMPARE(pixels.pixel(480,0).alpha(),0);
        QImage black(1024,64,QImage::Format_RGBA8888);black.fill(Qt::black);auto mask=TiledImage::fromImage(black,pool);settings.mask=true;settings.erase=true;BrushStroke eraser(mask,settings);eraser.append(mask,{510,24});eraser.append(mask,{530,24});QCOMPARE(mask.pixel(514,24).alpha(),255);QVERIFY(std::abs(mask.pixel(514,24).red()-89)<=1);
        auto smallPool=std::make_shared<PagePool>(2LL*1024*1024,32LL*1024*1024);TiledImage large(12000,8000,smallPool);settings.mask=settings.erase=false;settings.selection={500,20,20,20};settings.diameter=40;settings.opacity=1;settings.localToDocument=QTransform::fromScale(2,1);BrushStroke constrained(large,settings);constrained.append(large,{510,30});QCOMPARE(large.pixel(255,30).alpha(),255);QCOMPARE(large.pixel(249,30).alpha(),0);QCOMPARE(large.pixel(260,30).alpha(),0);QVERIFY(large.allocatedTiles()<=2);QVERIFY(smallPool->stats().resident<=2LL*1024*1024);
    }
    void canvasBlurReference_data(){QTest::addColumn<QJsonObject>("reference");QFile f(QStringLiteral(COMPOSITOR_FIXTURES "/blur-oracles.json"));QVERIFY(f.open(QIODevice::ReadOnly));const auto object=QJsonDocument::fromJson(f.readAll()).object();for(const auto &v:object.value(QStringLiteral("cases")).toArray()){auto entry=v.toObject();entry[QStringLiteral("input")]=object.value(QStringLiteral("input"));QTest::newRow(QByteArray::number(entry.value(QStringLiteral("sigma")).toDouble()).constData())<<entry;}}
    void canvasBlurReference(){QFETCH(QJsonObject,reference);const auto bytes=QByteArray::fromBase64(reference.value(QStringLiteral("input")).toString().toLatin1()),expected=QByteArray::fromBase64(reference.value(QStringLiteral("output")).toString().toLatin1());QImage input(reinterpret_cast<const uchar *>(bytes.constData()),96,80,QImage::Format_RGBA8888);const auto output=canvasBlur(input,reference.value(QStringLiteral("sigma")).toDouble());double rgb=0;int alpha=0;for(int y=0;y<80;++y)for(int x=0;x<96;++x){const auto *actual=output.constScanLine(y)+x*4;const auto *target=reinterpret_cast<const uchar *>(expected.constData())+(y*96+x)*4;alpha=std::max(alpha,std::abs(int(actual[3])-target[3]));for(int c=0;c<3;++c)rgb=std::max(rgb,std::abs(actual[c]*actual[3]/255.-target[c]*target[3]/255.));}QVERIFY2(alpha<=reference.value(QStringLiteral("maxAlphaDifference")).toInt(),qPrintable(QStringLiteral("Alpha max %1").arg(alpha)));QVERIFY2(rgb<=reference.value(QStringLiteral("maxPremultipliedDifference")).toDouble(),qPrintable(QStringLiteral("Premultiplied RGB max %1").arg(rgb)));}
    void shareAlignedPresentationTiles(){
        auto pool=std::make_shared<PagePool>();
        TiledImage display(1030,518,pool);
        display.setPixel(12,12,Qt::red);display.setPixel(555,50,Qt::magenta);
        auto before=display;
        TiledImage patch(518,518,std::make_shared<PagePool>());
        patch.setPixel(517,517,Qt::blue);
        auto id=display.contentIdentity();
        QVERIFY(!display.shareAlignedTiles({1,0},patch));
        QVERIFY(!display.shareAlignedTiles({},patch));
        QVERIFY(!display.shareAlignedTiles({},TiledImage(512,512,std::make_shared<PagePool>(1024*1024))));
        QCOMPARE(display.contentIdentity(),id);
        QVERIFY(display.shareAlignedTiles({512,0},patch));
        QVERIFY(display.contentIdentity()!=id);
        QCOMPARE(display.pixel(1029,517),QColor(Qt::blue));
        QCOMPARE(display.pixel(555,50).alpha(),0);
        QCOMPARE(display.pixel(12,12),QColor(Qt::red));
        QCOMPARE(before.pixel(555,50),QColor(Qt::magenta));
        patch.setPixel(517,517,Qt::yellow);
        QCOMPARE(display.pixel(1029,517),QColor(Qt::blue));
        display.pool()->trimShared({});
        QCOMPARE(display.pixel(1029,517),QColor(Qt::blue));
    }
    void crossPageCopyOnWrite() {
        auto pool = std::make_shared<PagePool>(); TiledImage pixels(1030,1030,pool);
        pixels.setPixel(511,511,QColor(23,45,67,89)); const auto snapshot = pixels;
        pixels.setPixel(512,512,QColor(99,88,77,66));
        QCOMPARE(snapshot.pixel(511,511),QColor(23,45,67,89)); QCOMPARE(snapshot.pixel(512,512).alpha(),0);
        QCOMPARE(pixels.pixel(512,512),QColor(99,88,77,66)); QCOMPARE(snapshot.allocatedTiles(),1); QCOMPARE(pixels.allocatedTiles(),2);
        pixels.setPixel(1029,1029,Qt::red); QCOMPARE(pixels.region(QRect(1028,1028,4,4)).pixelColor(1,1),QColor(Qt::red));
    }
    void pageBudgetAndReload() {
        auto pool = std::make_shared<PagePool>(2*1024*1024,32*1024*1024); TiledImage pixels(1600,600,pool);
        for (int x : {0,512,1024,1536}) pixels.setPixel(x,0,QColor(x%255,60,90,127));
        QVERIFY(pool->stats().resident <= 2*1024*1024);QVERIFY(pool->stats().resident<qint64(pixels.allocatedTiles())*512*512*4);QCOMPARE(pool->stats().disk,qint64(0));
        for (int x : {0,512,1024,1536}) QCOMPARE(pixels.pixel(x,0),QColor(x%255,60,90,127));
        pool->trim(); QCOMPARE(pool->stats().resident,qint64(0));QVERIFY(pool->stats().disk>0); QCOMPARE(pixels.pixel(1536,0),QColor(1536%255,60,90,127));
    }
    void alphaBoundsRowsMatchNaiveOracle(){
        for(const QSize size:{QSize(1,1),QSize(7,5),QSize(513,519)})for(int pattern=0;pattern<5;++pattern){
            QImage image(size,QImage::Format_RGBA8888);image.fill(QColor(91,37,123,0));
            for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x){int alpha=0;if(pattern==1)alpha=255;else if(pattern==2)alpha=1;else if(pattern==3&&x>0&&y>0&&x<size.width()-1&&y<size.height()-1&&(x*17+y*31)%43==0)alpha=(x+y)%255+1;else if(pattern==4&&((x==size.width()-1&&y==size.height()-1)||(x==size.width()/2&&y==0)||(x==0&&y==size.height()/2)))alpha=1;image.setPixelColor(x,y,QColor(91,37,123,alpha));}
            QRect expected;for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x)if(image.pixelColor(x,y).alpha())expected=expected.united(QRect(x,y,1,1));
            auto pool=std::make_shared<PagePool>(2LL*1024*1024,64LL*1024*1024);const auto pixels=TiledImage::fromImage(image,pool);if(pattern%2)pool->trim();QCOMPARE(pixels.contentBounds(),expected);QCOMPARE(pixels.region(QRect({},size)),image);pool->trim();const auto resident=pool->stats().resident;QCOMPARE(pixels.contentBounds(),expected);QCOMPARE(pool->stats().resident,resident);
        }
    }
    void completeAndPartialCompactPageWritesPreserveIdentityAndAtomicity(){
        auto pool=std::make_shared<PagePool>(2LL*1024*1024,32LL*1024*1024);const QSize size(513,519);QImage image(size,QImage::Format_RGBA8888);
        for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x)image.setPixelColor(x,y,QColor(x%256,y%256,(x*17+y*11)%256,(x+y)%256));
        auto pixels=TiledImage::fromImage(image,pool);const auto original=pixels;const auto identity=pixels.contentIdentity();pool->trim();pixels.replaceRegion({},image);QCOMPARE(pixels.contentIdentity(),identity);QCOMPARE(pixels.region(QRect({},size)),image);
        QImage edge(1,7,QImage::Format_RGBA8888);edge.fill(QColor(9,37,81,173));pixels.replaceRegion({512,512},edge);for(int y=0;y<7;++y)image.setPixelColor(512,512+y,edge.pixelColor(0,y));QCOMPARE(pixels.region(QRect({},size)),image);const auto edgeIdentity=pixels.contentIdentity();pixels.replaceRegion({512,512},edge);QCOMPARE(pixels.contentIdentity(),edgeIdentity);
        QImage patch(2,3,QImage::Format_RGBA8888);patch.fill(QColor(7,41,93,1));pixels.replaceRegion({511,510},patch);for(int y=0;y<3;++y)for(int x=0;x<2;++x)image.setPixelColor(511+x,510+y,patch.pixelColor(x,y));QCOMPARE(pixels.region(QRect({},size)),image);const auto partialIdentity=pixels.contentIdentity();pixels.replaceRegion({511,510},patch);QCOMPARE(pixels.contentIdentity(),partialIdentity);QCOMPARE(original.contentIdentity(),identity);
        int calls=0;QImage replacement(size,QImage::Format_RGBA8888);replacement.fill(Qt::yellow);QVERIFY_THROWS_EXCEPTION(std::runtime_error,pixels.replaceRegion({},replacement,[&]{return ++calls>=3;}));QCOMPARE(pixels.contentIdentity(),partialIdentity);QCOMPARE(pixels.region(QRect({},size)),image);
        QImage oversized(520,530,QImage::Format_RGBA8888);oversized.fill(QColor(21,43,65,87));pixels.replaceRegion({-3,-4},oversized);QCOMPARE(pixels.region(QRect({},size)),oversized.copy(3,4,size.width(),size.height()));QCOMPARE(original.contentIdentity(),identity);
    }
    void compactEdgePagesPreservePixelsBoundsAndCopies(){
        for(const auto size:{QSize(1,1),QSize(17,23),QSize(511,509),QSize(513,519),QSize(1025,1),QSize(1,1025)}){
            auto pool=std::make_shared<PagePool>(2LL*1024*1024,32LL*1024*1024);QImage image(size,QImage::Format_RGBA8888);quint32 random=0x73a51c29;
            for(qsizetype i=0;i<image.sizeInBytes();++i){random^=random<<13;random^=random>>17;random^=random<<5;image.bits()[i]=uchar(random);}image.setPixelColor(0,0,QColor(7,11,13,211));image.setPixelColor(size.width()-1,size.height()-1,QColor(17,23,89,173));
            const auto expected=QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(image.constBits()),image.sizeInBytes()),QCryptographicHash::Sha256);const auto pixels=TiledImage::fromImage(image,pool);const auto identity=pixels.contentIdentity();
            QCOMPARE(pool->stats().resident,image.sizeInBytes());QCOMPARE(pool->stats().disk,qint64(0));QCOMPARE(pixels.region(QRect({},size)),image);QCOMPARE(pixels.pixelHash(),expected);QCOMPARE(pixels.contentBounds(),QRect({},size));QCOMPARE(pixels.contentBounds(true),QRect({},size));
            const auto outside=pixels.region(QRect(-2,-3,size.width()+4,size.height()+6));QCOMPARE(outside.pixelColor(0,0),QColor(Qt::transparent));QCOMPARE(outside.pixelColor(2,3),image.pixelColor(0,0));QCOMPARE(outside.pixelColor(size.width()+1,size.height()+2),image.pixelColor(size.width()-1,size.height()-1));
            auto edited=pixels;const QPointF last(size.width()-.5,size.height()-.5);edited.paintSegment(last,last,2,1,Qt::red,1,false);QCOMPARE(edited.pixel(size.width()-1,size.height()-1),QColor(Qt::red));QCOMPARE(pixels.pixelHash(),expected);QCOMPARE(pixels.contentIdentity(),identity);QVERIFY(edited.contentIdentity()!=identity);
            pool->trim();QCOMPARE(pool->stats().resident,qint64(0));QVERIFY(pool->stats().disk>0);QCOMPARE(pixels.region(QRect({},size)),image);QCOMPARE(pixels.pixelHash(),expected);QVERIFY(pool->stats().resident<=2LL*1024*1024);
            if(size==QSize(513,519)){QTemporaryDir directory;auto snapshot=blankDocument(size,pool);snapshot.layers[0].pixels=pixels;const auto path=directory.filePath(QStringLiteral("compact-edges.ccompx"));ProjectStore::save(path,snapshot);const auto reopened=ProjectStore::load(path,pool);QCOMPARE(reopened.layers[0].pixels.pixelHash(),expected);}
        }
    }
    void transientPixelReadsKeepWorkingSetAndBoundTheirCache(){
        auto pool=std::make_shared<PagePool>(2LL*1024*1024,32LL*1024*1024);std::vector<std::shared_ptr<Page>> pages;std::vector<QByteArray> hashes;
        for(int i=0;i<20;++i){const QByteArray bytes(512*512*4,char('a'+i));hashes.push_back(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256));pages.push_back(pool->create(bytes));}
        QVERIFY(pages.front()->compressedResident);const auto before=pool->stats();
        {PixelReadScope scan;const auto first=pool->read(pages.front());{PixelReadScope nested;QVERIFY(pool->read(pages.front()).constData()==first.constData());}for(size_t i=0;i<pages.size();++i)QCOMPARE(QCryptographicHash::hash(pool->read(pages[i]),QCryptographicHash::Sha256),hashes[i]);QCOMPARE(pool->stats().resident,before.resident);QCOMPARE(pool->stats().disk,before.disk);QVERIFY(pages.front()->compressedResident);}
        (void)pool->read(pages.front());QVERIFY(!pages.front()->compressedResident);QVERIFY(!pages.front()->encodedReplica.isEmpty());pool->trim();const auto cold=pool->stats();QCOMPARE(cold.resident,qint64(0));QVERIFY(cold.disk>0);
        auto other=std::make_shared<PagePool>(2LL*1024*1024,32LL*1024*1024);const auto foreign=other->create(QByteArray(512*512*4,'z'));other->trim();QCOMPARE(foreign->id,pages.front()->id);
        {PixelReadScope scan;const auto first=pool->read(pages.front());{PixelReadScope nested;QVERIFY(pool->read(pages.front()).constData()==first.constData());}
            for(size_t i=1;i<=16;++i)QCOMPARE(QCryptographicHash::hash(pool->read(pages[i]),QCryptographicHash::Sha256),hashes[i]);const auto reloaded=pool->read(pages.front());QVERIFY(reloaded.constData()!=first.constData());QCOMPARE(QCryptographicHash::hash(reloaded,QCryptographicHash::Sha256),hashes.front());QCOMPARE(other->read(foreign),QByteArray(512*512*4,'z'));
            QCOMPARE(pool->stats().resident,cold.resident);QCOMPARE(pool->stats().disk,cold.disk);QCOMPARE(other->stats().resident,qint64(0));QVERIFY(pages.front()->bytes.isEmpty());}
        (void)pool->read(pages.front());QVERIFY(!pages.front()->bytes.isEmpty());QVERIFY(pool->stats().resident>0);QVERIFY(pool->stats().resident<=2LL*1024*1024);
    }
    void compressedResidentPagesPromoteAndPreserveCopies(){
        constexpr qint64 limit=2LL*1024*1024;auto pool=std::make_shared<PagePool>(limit,32LL*1024*1024);std::vector<std::shared_ptr<Page>> pages;std::vector<QByteArray> hashes;
        for(int i=0;i<12;++i){QByteArray bytes(512*512*4,'\0');for(int y=0;y<32;++y)for(int x=0;x<32;++x){auto *pixel=bytes.data()+(y*512+x)*4;pixel[0]=char(x+i*11);pixel[1]=char(y*7);pixel[2]=char(x*y+i);pixel[3]=char(31+(x+y)%225);}hashes.push_back(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256));pages.push_back(pool->create(bytes));}
        const auto accounted=[&]{qint64 bytes=0;for(const auto &page:pages)bytes+=page->bytes.size()+page->encodedReplica.size();return bytes;};
        QVERIFY(pages.front()->compressedResident);QVERIFY(pages.front()->bytes.capacity()<=pages.front()->bytes.size());QVERIFY(pool->stats().resident<=limit);QCOMPARE(pool->stats().disk,qint64(0));QCOMPARE(pool->stats().resident,accounted());
        const auto encoded=pages.front()->bytes;
        for(int repeat=0;repeat<3;++repeat){const auto promoted=pool->read(pages.front());QCOMPARE(QCryptographicHash::hash(promoted,QCryptographicHash::Sha256),hashes.front());QVERIFY(!pages.front()->compressedResident);QVERIFY(pages.front()->encodedReplica.constData()==encoded.constData());QVERIFY(pool->read(pages.front()).constData()==promoted.constData());QCOMPARE(pool->stats().resident,accounted());
            const QByteArray pressure(512*512*4,char('g'+repeat));hashes.push_back(QCryptographicHash::hash(pressure,QCryptographicHash::Sha256));pages.push_back(pool->create(pressure));QVERIFY(pages.front()->compressedResident);QVERIFY(pages.front()->encodedReplica.isEmpty());QVERIFY(pages.front()->bytes.constData()==encoded.constData());QCOMPARE(pool->stats().resident,accounted());}
        std::atomic_bool intact=true;const auto read=[&](int first){try{for(int repeat=0;repeat<3;++repeat)for(int i=first;i<int(pages.size());i+=2)if(QCryptographicHash::hash(pool->read(pages[size_t(i)]),QCryptographicHash::Sha256)!=hashes[size_t(i)]||pool->stats().resident>limit)intact.store(false);}catch(...){intact.store(false);}};std::thread left([&]{read(0);}),right([&]{read(1);});left.join();right.join();QVERIFY(intact.load());QCOMPARE(pool->stats().disk,qint64(0));
        QCOMPARE(pool->stats().resident,accounted());for(const auto &page:pages)if(page->compressedResident)QVERIFY(page->encodedReplica.isEmpty());
        (void)pool->read(pages.front());(void)pool->read(pages.back());QVERIFY(!pages.back()->encodedReplica.isEmpty());const qint64 beforeRelease=pool->stats().resident,released=pages.back()->bytes.size()+pages.back()->encodedReplica.size();pages.pop_back();hashes.pop_back();QCOMPARE(pool->stats().resident,beforeRelease-released);
        QImage ink(600,32,QImage::Format_RGBA8888);ink.fill(QColor(41,83,127,173));const auto original=TiledImage::fromImage(ink,pool);const auto identity=original.contentIdentity(),hash=original.pixelHash();auto edited=original;edited.setPixel(513,7,QColor(201,33,77,99));QCOMPARE(original.contentIdentity(),identity);QCOMPARE(original.pixelHash(),hash);QCOMPARE(original.pixel(513,7),QColor(41,83,127,173));QCOMPARE(edited.pixel(513,7),QColor(201,33,77,99));
        pool->trim();QCOMPARE(pool->stats().resident,qint64(0));QVERIFY(pool->stats().disk>0);for(const auto &page:pages){QVERIFY(page->bytes.isEmpty());QVERIFY(page->encodedReplica.isEmpty());}for(size_t i=0;i<pages.size();++i)QCOMPARE(QCryptographicHash::hash(pool->read(pages[i]),QCryptographicHash::Sha256),hashes[i]);QVERIFY(pool->stats().resident<=limit);QCOMPARE(original.pixelHash(),hash);
    }
    void failedAdmissionLeavesPixels() {
        auto pool = std::make_shared<PagePool>(1024*1024,1024*1024); TiledImage pixels(1024,1024,pool);
        QImage noise(512,512,QImage::Format_RGBA8888); quint32 state = 123;
        for (qsizetype i=0;i<noise.sizeInBytes();++i) { state ^= state<<13; state ^= state>>17; state ^= state<<5; noise.bits()[i] = uchar(state); }
        pixels.replaceRegion({},noise); const auto original = pixels.pixelHash();
        QVERIFY_EXCEPTION_THROWN(pixels.replaceRegion({512,0},noise),std::runtime_error);
        QCOMPARE(pixels.pixelHash(),original); QCOMPARE(pixels.allocatedTiles(),1);
    }
    void transactionIdentityAndSave() {
        auto pool = std::make_shared<PagePool>(); Document document(blankDocument({64,64},pool)); QVERIFY(!document.dirty());
        QVERIFY(!document.edit(QStringLiteral("noop"),[](Snapshot &) {})); QVERIFY(!document.canUndo());
        document.edit(QStringLiteral("pixel"),[](Snapshot &snapshot) { snapshot.layers[0].pixels.setPixel(5,6,Qt::red); }); QVERIFY(document.dirty());
        const auto save = document.beginSave(); document.edit(QStringLiteral("later"),[](Snapshot &snapshot) { snapshot.layers[0].pixels.setPixel(7,8,Qt::blue); });
        QVERIFY(document.completeSave(save,QStringLiteral("saved.ccompx"))); QVERIFY(document.dirty());
        QVERIFY(document.undo()); QVERIFY(!document.dirty()); QVERIFY(document.undo()); QVERIFY(document.dirty());
        QVERIFY(document.redo()); QVERIFY(!document.dirty()); QVERIFY(document.redo()); QVERIFY(document.dirty());
        QVERIFY(document.revision() > save.revision);
    }
    void cancelAndFailureRollback() {
        auto pool = std::make_shared<PagePool>(); Document document(blankDocument({64,64},pool));
        document.begin(QStringLiteral("brush")); document.preview([](Snapshot &snapshot) { snapshot.layers[0].pixels.setPixel(0,0,Qt::red); }); document.cancel();
        QVERIFY(!document.dirty()); QCOMPARE(document.snapshot().layers[0].pixels.pixel(0,0).alpha(),0); QVERIFY(!document.canUndo());
        QVERIFY_EXCEPTION_THROWN(document.edit(QStringLiteral("failure"),[](Snapshot &snapshot) { snapshot.layers[0].pixels.setPixel(0,0,Qt::red); throw std::runtime_error("fault"); }),std::runtime_error);
        QVERIFY(!document.dirty()); QVERIFY(!document.inTransaction());
        Document other(blankDocument({64,64},pool)); const auto token = other.beginSave(); QVERIFY(!document.completeSave(token,QStringLiteral("bad")));
    }
    void streamedPngAndCrc() {
        QByteArray bytes; QBuffer output(&bytes); QVERIFY(output.open(QIODevice::WriteOnly));
        writePng(output,{800,3},[](int y) { QImage row(800,1,QImage::Format_RGBA8888); row.fill(QColor(20,y,200,128)); return row; });
        output.close(); QBuffer input(&bytes); input.open(QIODevice::ReadOnly); validatePng(input,0,bytes.size(),{800,3});
        auto decoded = QImage::fromData(bytes,"PNG"); QVERIFY(!decoded.isNull()); QCOMPARE(decoded.pixelColor(799,2),QColor(20,2,200,128));
        bytes[40] = char(bytes[40]^1); QBuffer bad(&bytes); bad.open(QIODevice::ReadOnly); QVERIFY_EXCEPTION_THROWN(validatePng(bad,0,bytes.size(),{800,3}),std::runtime_error);
    }
    void containerAndLegacyRoundtrip() {
        QTemporaryDir directory; auto pool = std::make_shared<PagePool>(); auto snapshot = blankDocument({600,520},pool);
        snapshot.layers[0].pixels.setPixel(511,511,QColor(12,34,56,78)); snapshot.layers[0].pixels.setPixel(599,519,Qt::green);
        snapshot.layers[0].properties[QStringLiteral("customPreserved")] = QStringLiteral("中文与未修改参数");
        auto mask = baseLayer(QStringLiteral("raster"),QStringLiteral("mask")); mask.remove(QStringLiteral("id")); mask.remove(QStringLiteral("type")); mask.remove(QStringLiteral("name"));
        mask[QStringLiteral("density")] = 1; mask[QStringLiteral("feather")] = 0; mask[QStringLiteral("defaultColor")] = 255; mask[QStringLiteral("enabled")] = true; mask[QStringLiteral("linked")] = true;
        snapshot.layers[0].properties[QStringLiteral("mask")] = mask; snapshot.layers[0].mask = TiledImage(16,16,pool); snapshot.layers[0].mask.setPixel(1,1,Qt::white);
        for (const bool legacy : {false,true}) {
            const auto path = directory.filePath(legacy ? QStringLiteral("旧.ccomp") : QStringLiteral("新.ccompx")); ProjectStore::save(path,snapshot,legacy);
            const auto loaded = ProjectStore::load(path,pool); QCOMPARE(loaded.size(),snapshot.size()); QCOMPARE(loaded.layers[0].pixels.pixelHash(),snapshot.layers[0].pixels.pixelHash());
            QCOMPARE(loaded.layers[0].mask.pixelHash(),snapshot.layers[0].mask.pixelHash()); QCOMPARE(loaded.layers[0].properties.value(QStringLiteral("customPreserved")),snapshot.layers[0].properties.value(QStringLiteral("customPreserved")));
        }
    }
    void atomicCancelAndCorruption() {
        QTemporaryDir directory; auto pool = std::make_shared<PagePool>(); const auto snapshot = blankDocument({40,40},pool); const auto path = directory.filePath(QStringLiteral("target.ccompx"));
        ProjectStore::save(path,snapshot); QFile existing(path); QVERIFY(existing.open(QIODevice::ReadOnly)); const auto bytes = existing.readAll(); existing.close();
        QVERIFY_EXCEPTION_THROWN(ProjectStore::save(path,snapshot,false,[] { return true; }),std::runtime_error);
        existing.open(QIODevice::ReadOnly); QCOMPARE(existing.readAll(),bytes); existing.close();
        auto broken = bytes; broken[broken.size()-20] = char(broken[broken.size()-20]^1); QVERIFY(existing.open(QIODevice::WriteOnly)); existing.write(broken); existing.close();
        QVERIFY_EXCEPTION_THROWN(ProjectStore::load(path,pool),std::runtime_error);
    }
    void metadataHierarchy() {
        auto pool = std::make_shared<PagePool>(); auto snapshot = blankDocument({16,16},pool); auto metadata = ProjectStore::metadata(snapshot); validateMetadata(metadata);
        auto layers = metadata.value(QStringLiteral("layers")).toArray(); layers.append(layers[0]); metadata[QStringLiteral("layers")] = layers; QVERIFY_EXCEPTION_THROWN(validateMetadata(metadata),std::runtime_error);
        metadata = ProjectStore::metadata(snapshot); metadata[QStringLiteral("version")] = 20; QVERIFY_EXCEPTION_THROWN(validateMetadata(metadata),std::runtime_error);
    }
    void baselineFilterAndAdjustmentOracles() {
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/render-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto root=QJsonDocument::fromJson(file.readAll()).object();
        const int width=root.value(QStringLiteral("width")).toInt(),height=root.value(QStringLiteral("height")).toInt();const auto bytes=QByteArray::fromBase64(root.value(QStringLiteral("input")).toString().toLatin1());
        const QImage image(reinterpret_cast<const uchar *>(bytes.constData()),width,height,width*4,QImage::Format_RGBA8888);
        for(const auto &value:root.value(QStringLiteral("cases")).toArray()){
            const auto test=value.toObject();const auto kind=test.value(QStringLiteral("kind")).toString(),name=test.value(QStringLiteral("name")).toString();const auto params=test.value(QStringLiteral("values")).toObject();
            const auto expected=QByteArray::fromBase64(test.value(QStringLiteral("output")).toString().toLatin1());
            const auto actual=test.value(QStringLiteral("category"))==QStringLiteral("filter")?filterImage(image,{{QStringLiteral("kind"),kind},{QStringLiteral("values"),params}}):adjustImage(image,kind,params);
            QCOMPARE(actual.size(),image.size());int maximum=0;for(int y=0;y<height;++y)for(int x=0;x<width*4;++x)maximum=std::max(maximum,std::abs(int(actual.constScanLine(y)[x])-int(uchar(expected[y*width*4+x]))));
            QVERIFY2(maximum<=test.value(QStringLiteral("maxChannelDifference")).toInt(),qPrintable(name+QStringLiteral(" max difference: ")+QString::number(maximum)));
        }
    }
    void adjustmentColorRangeCubeAndChannelOracles(){
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/adjustment-controls-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto fixture=QJsonDocument::fromJson(file.readAll()).object();const auto input=QByteArray::fromBase64(fixture.value(QStringLiteral("input")).toString().toLatin1());const int width=fixture.value(QStringLiteral("width")).toInt(),height=fixture.value(QStringLiteral("height")).toInt();const QImage image(reinterpret_cast<const uchar *>(input.constData()),width,height,width*4,QImage::Format_RGBA8888);for(const auto &entry:fixture.value(QStringLiteral("cases")).toArray()){const auto test=entry.toObject();const auto actual=adjustImage(image,test.value(QStringLiteral("kind")).toString(),test.value(QStringLiteral("values")).toObject());const auto expected=QByteArray::fromBase64(test.value(QStringLiteral("output")).toString().toLatin1());int maximum=0;for(int y=0;y<height;++y)for(int x=0;x<width*4;++x){maximum=std::max(maximum,std::abs(int(actual.constScanLine(y)[x])-int(uchar(expected[y*width*4+x]))));if(x%4==3)QCOMPARE(actual.constScanLine(y)[x],uchar(input[y*width*4+x]));}QVERIFY2(maximum<=test.value(QStringLiteral("maxChannelDifference")).toInt(),qPrintable(test.value(QStringLiteral("name")).toString()+QString::number(maximum)));}
    }
    void baselineCurveOracles() {
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/render-oracles.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto root=QJsonDocument::fromJson(file.readAll()).object();
        for(const auto &value:root.value(QStringLiteral("curves")).toArray()){
            const auto test=value.toObject();const auto expected=test.value(QStringLiteral("segments")).toArray();const auto actual=curveSegments(test.value(QStringLiteral("shape")).toObject());
            QCOMPARE(actual.size(),size_t(expected.size()));const double tolerance=test.value(QStringLiteral("maxCoordinateDifference")).toDouble();
            for(size_t i=0;i<actual.size();++i)for(int j=0;j<4;++j){const auto point=expected[int(i)].toArray()[j].toObject();QVERIFY2(QLineF(actual[i][size_t(j)],QPointF(point.value(QStringLiteral("x")).toDouble(),point.value(QStringLiteral("y")).toDouble())).length()<=tolerance,qPrintable(test.value(QStringLiteral("name")).toString()));}
        }
    }
    void filterTileHaloAndGlobalCoordinates() {
        auto pool=std::make_shared<PagePool>();QImage image(530,35,QImage::Format_RGBA8888);for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)image.setPixelColor(x,y,QColor((x*31+y*7)%256,(x+y*17)%256,(x*3+y*11)%256,(x*5+y*19)%256));
        const auto source=TiledImage::fromImage(image,pool);
        for(const auto &kind:{QStringLiteral("gaussian"),QStringLiteral("median"),QStringLiteral("motion"),QStringLiteral("radial"),QStringLiteral("average")}){
            const QJsonObject params{{QStringLiteral("radius"),2},{QStringLiteral("angle"),27},{QStringLiteral("centerX"),37},{QStringLiteral("centerY"),63},{QStringLiteral("method"),QStringLiteral("spin")}};
            const QJsonObject filter{{QStringLiteral("kind"),kind},{QStringLiteral("values"),params}};
            const auto expected=filterImage(image,filter),actual=filteredRegion(source,QRect({},image.size()),QJsonArray{filter});int maximum=0;for(int y=0;y<image.height();++y)for(int x=0;x<image.width()*4;++x)maximum=std::max(maximum,std::abs(int(expected.constScanLine(y)[x])-int(actual.constScanLine(y)[x])));QVERIFY2(maximum<=1,qPrintable(kind+QStringLiteral(" tiled max: ")+QString::number(maximum)));
        }
    }
    void boundedJobsCancellationAndFailure() {
        Scheduler scheduler(nullptr,1,1024);int done=0,success=0,cancelled=0,failures=0;
        const auto first=scheduler.submit(QStringLiteral("doc-a"),QStringLiteral("work"),1024,[](const Scheduler::Cancellation &cancel)->QVariant{for(int i=0;i<50&&!cancel->load();++i)QThread::msleep(1);return 7;},[&](const Scheduler::Result &result){++done;if(result.cancelled)++cancelled;else if(result.error.isEmpty())++success;});
        scheduler.submit(QStringLiteral("doc-b"),QStringLiteral("failure"),1024,[](const Scheduler::Cancellation &)->QVariant{throw std::runtime_error("injected worker failure");},[&](const Scheduler::Result &result){++done;if(!result.error.isEmpty())++failures;});
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,scheduler.submit(QStringLiteral("doc"),QStringLiteral("oversize"),1025,{},{}));scheduler.cancel(first);
        QTRY_COMPARE_WITH_TIMEOUT(done,2,3000);QCOMPARE(cancelled,1);QCOMPARE(success,0);QCOMPARE(failures,1);QCOMPARE(scheduler.reserved(),qint64(0));QCOMPARE(scheduler.pending(),0);
    }
    void crashedProcessRecoveryFallbackAndClaim() {
        QTemporaryDir profile;QProcess child;child.start(QCoreApplication::applicationDirPath()+QStringLiteral("/recovery_fixture.exe"),{profile.path()});QVERIFY(child.waitForFinished(10000));QVERIFY2(child.exitCode()==23,child.readAllStandardError().constData());
        auto pool=std::make_shared<PagePool>();RecoveryStore store(profile.path());auto candidates=store.candidates();QCOMPARE(candidates.size(),size_t(1));auto latest=candidates[0];
        auto recovered=store.recover(latest,pool);QCOMPARE(recovered.layers[0].pixels.pixel(1,1),QColor(Qt::blue));QVERIFY(store.candidates().empty());
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,store.recover(latest,pool));store.releaseRecovered(latest,false);
        QFile file(latest.path);QVERIFY(file.open(QIODevice::ReadWrite));QVERIFY(file.seek(9));const auto byte=file.read(1);QVERIFY(file.seek(9));file.write(QByteArray(1,char(byte[0]^1)));file.close();
        candidates=store.candidates();QCOMPARE(candidates.size(),size_t(1));QVERIFY(candidates[0].previousGeneration);recovered=store.recover(candidates[0],pool);QCOMPARE(recovered.layers[0].pixels.pixel(1,1),QColor(Qt::red));
        Document copy(recovered,true);QVERIFY(copy.dirty());QVERIFY(copy.path().isEmpty());store.releaseRecovered(candidates[0],true);QVERIFY(store.candidates().empty());
    }
    void recoveryEpochAndActiveSessionProtection() {
        try {
        QTemporaryDir profile;auto pool=std::make_shared<PagePool>();Document document(blankDocument({32,32},pool),true);RecoveryStore first(profile.path());const auto epoch=first.epoch(document.id());first.invalidate(document.id());
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,first.checkpoint(document.id(),document.snapshot(),epoch));
        first.checkpoint(document.id(),document.snapshot(),first.epoch(document.id()));RecoveryStore second(profile.path());QVERIFY(second.candidates().empty());first.discardOwned(document.id());QVERIFY(second.candidates().empty());
        } catch(const std::exception &error) { QFAIL(error.what()); }
    }
    void baselineComposition_data() {
        QTest::addColumn<QJsonObject>("reference");for(const auto &name:{QStringLiteral("composition-oracles.json"),QStringLiteral("effects-blur-oracles.json"),QStringLiteral("effects-advanced-valid-oracles.json"),QStringLiteral("effects-offcanvas-preview-oracles.json"),QStringLiteral("pattern-fill-oracles.json")}){QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/")+name);QVERIFY(file.open(QIODevice::ReadOnly));const auto root=QJsonDocument::fromJson(file.readAll()).object();
        for(const auto &value:root.value(QStringLiteral("cases")).toArray()){const auto test=value.toObject();QTest::newRow(test.value(QStringLiteral("name")).toString().toUtf8().constData())<<test;}}

    }
    void baselineComposition() {
        QFETCH(QJsonObject,reference);QTemporaryDir directory;const auto path=directory.filePath(QStringLiteral("reference.ccomp"));QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(reference.value(QStringLiteral("project")).toObject()).toJson(QJsonDocument::Compact));file.close();
        auto pool=std::make_shared<PagePool>();const auto snapshot=ProjectStore::load(path,pool);const auto actual=compositor::render(snapshot,QRect({},snapshot.size()));const auto expected=QByteArray::fromBase64(reference.value(QStringLiteral("output")).toString().toLatin1());
        QCOMPARE(expected.size(),actual.width()*actual.height()*4);int maximumColor=0,maximumAlpha=0;
        for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width();++x){const auto color=actual.pixel(x,y);const int at=(y*actual.width()+x)*4,a=uchar(expected[at+3]);maximumAlpha=std::max(maximumAlpha,std::abs(qAlpha(color)-a));const std::array<int,3> channels{qRed(color),qGreen(color),qBlue(color)};for(int c=0;c<3;++c)maximumColor=std::max(maximumColor,std::abs(channels[size_t(c)]-qRound(uchar(expected[at+c])*a/255.)));}
        if(maximumAlpha>reference.value(QStringLiteral("maxAlphaDifference")).toInt()||maximumColor>reference.value(QStringLiteral("maxPremultipliedDifference")).toInt()){const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){const auto name=reference.value(QStringLiteral("name")).toString();actual.save(evidence+QStringLiteral("/effect-")+name+QStringLiteral("-actual.png"));QImage(reinterpret_cast<const uchar *>(expected.constData()),actual.width(),actual.height(),QImage::Format_RGBA8888).save(evidence+QStringLiteral("/effect-")+name+QStringLiteral("-expected.png"));}}
        QVERIFY2(maximumAlpha<=reference.value(QStringLiteral("maxAlphaDifference")).toInt(),qPrintable(QStringLiteral("alpha difference: ")+QString::number(maximumAlpha)));
        QVERIFY2(maximumColor<=reference.value(QStringLiteral("maxPremultipliedDifference")).toInt(),qPrintable(QStringLiteral("premultiplied difference: ")+QString::number(maximumColor)));
    }
    void nativeIccMatchesBaselineWasm() {
        QFile fixture(QStringLiteral(COMPOSITOR_FIXTURES "/color-oracle.json"));QVERIFY(fixture.open(QIODevice::ReadOnly));const auto reference=QJsonDocument::fromJson(fixture.readAll()).object();
        QFile profileFile(reference.value(QStringLiteral("profilePath")).toString());if(!profileFile.open(QIODevice::ReadOnly))QSKIP("Local baseline ICC profile is unavailable; not an ICC validation pass");const auto icc=profileFile.readAll();QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(icc,QCryptographicHash::Sha256).toHex()),reference.value(QStringLiteral("profileSha256")).toString());
        const auto profile=ColorProfile::create(icc);const auto reused=ColorProfile::create(icc);QCOMPARE(profile.get(),reused.get());const auto input=QByteArray::fromBase64(reference.value(QStringLiteral("inputRgb")).toString().toLatin1()),expectedCmyk=QByteArray::fromBase64(reference.value(QStringLiteral("expectedCmyk")).toString().toLatin1()),expectedProof=QByteArray::fromBase64(reference.value(QStringLiteral("expectedProofRgb")).toString().toLatin1());
        const auto cmyk=profile->toCmyk(input),proof=profile->toRgb(cmyk);QCOMPARE(cmyk.size(),expectedCmyk.size());QCOMPARE(proof.size(),input.size());int maxCmyk=0,maxRgb=0;for(qsizetype i=0;i<cmyk.size();++i)maxCmyk=std::max(maxCmyk,std::abs(int(uchar(cmyk[i]))-int(uchar(expectedCmyk[i]))));for(qsizetype i=0;i<proof.size();++i)maxRgb=std::max(maxRgb,std::abs(int(uchar(proof[i]))-int(uchar(expectedProof[i]))));QVERIFY2(maxCmyk<=reference.value(QStringLiteral("maxCmykDifference")).toInt(),qPrintable(QStringLiteral("CMYK difference ")+QString::number(maxCmyk)));QVERIFY2(maxRgb<=reference.value(QStringLiteral("maxRgbDifference")).toInt(),qPrintable(QStringLiteral("RGB difference ")+QString::number(maxRgb)));
        QImage alpha(9,1,QImage::Format_RGBA8888);for(int x=0;x<9;++x)alpha.setPixelColor(x,0,QColor(60,130,200,x*31));const auto result=profile->proof(alpha);for(int x=0;x<9;++x)QCOMPARE(qAlpha(result.pixel(x,0)),x*31);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,ColorProfile::create(QByteArray(128,'\0')));
    }
    void psdAtomicFailureAndMalformedInput() {
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({27,19},pool);QImage pixels(27,19,QImage::Format_RGBA8888);for(int y=0;y<pixels.height();++y)for(int x=0;x<pixels.width();++x)pixels.setPixelColor(x,y,QColor((x*31+y*17)%256,(x*7+y*19)%256,(x*11+y*29)%256,(x+y)%3?255:127));snapshot.layers[0].pixels=TiledImage::fromImage(pixels,pool);const auto path=directory.filePath(QStringLiteral("atomic.psd"));PsdStore::save(path,snapshot);QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto original=file.readAll();file.close();QCOMPARE(PsdStore::load(path,pool).snapshot.layers[0].pixels.pixelHash(),snapshot.layers[0].pixels.pixelHash());
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,PsdStore::save(path,snapshot,[]{return true;}));QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),original);file.close();
        const auto old=ProjectStore::beginWrite(path),latest=ProjectStore::beginWrite(path);QVERIFY(latest.current());QVERIFY_THROWS_EXCEPTION(std::runtime_error,PsdStore::save(path,snapshot,{},old));QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),original);file.close();
        for(int size:{0,25,30,63,int(original.size()-1)}){const auto bad=directory.filePath(QString::number(size)+QStringLiteral(".psd"));QFile truncated(bad);QVERIFY(truncated.open(QIODevice::WriteOnly));truncated.write(original.left(size));truncated.close();QVERIFY_THROWS_EXCEPTION(std::runtime_error,PsdStore::load(bad,pool));}
        auto bad=original;bad[4]=0;bad[5]=2;QFile psb(directory.filePath(QStringLiteral("large.psd")));QVERIFY(psb.open(QIODevice::WriteOnly));psb.write(bad);psb.close();QVERIFY_THROWS_EXCEPTION(std::runtime_error,PsdStore::load(psb.fileName(),pool));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,psd::parseEngine(QByteArrayView("<< /Text (unclosed")));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,psd::parseEngine(QByteArrayView("<< /Font 1 /Font 2 >>")));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,psd::parseEngine(QByteArrayView("[1 2")));
    }
    void psdTileBandsAndMergedZip() {
        try {
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();const QSize size(513,519);auto snapshot=blankDocument(size,pool);QImage pixels(size,QImage::Format_RGBA8888),mask(size,QImage::Format_RGBA8888);
        for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x){pixels.setPixelColor(x,y,QColor((x*31+y*17)%256,(x*7+y*19)%256,(x*11+y*29)%256,1+(x+y)%255));const auto value=(x*3+y*7)%256;mask.setPixelColor(x,y,QColor(value,value,value));}
        snapshot.layers[0].pixels=TiledImage::fromImage(pixels,pool);snapshot.layers[0].mask=TiledImage::fromImage(mask,pool);snapshot.layers[0].properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),0},{QStringLiteral("y"),0},{QStringLiteral("scale"),1},{QStringLiteral("rotation"),0},{QStringLiteral("linked"),true},{QStringLiteral("enabled"),false},{QStringLiteral("density"),1},{QStringLiteral("feather"),0},{QStringLiteral("defaultColor"),255}};const auto layeredPath=directory.filePath(QStringLiteral("tile-bands.psd"));PsdStore::save(layeredPath,snapshot);const auto layered=PsdStore::load(layeredPath,pool,{},{},{},true);QCOMPARE(layered.snapshot.layers[0].pixels.pixelHash(),snapshot.layers[0].pixels.pixelHash());QCOMPARE(layered.snapshot.layers[0].mask.pixelHash(),snapshot.layers[0].mask.pixelHash());QCOMPARE(layered.preview.size(),size);
        QFile saved(layeredPath);QVERIFY(saved.open(QIODevice::ReadOnly));auto warningBytes=saved.readAll();saved.close();const auto blendOffset=warningBytes.indexOf("8BIMnorm");QVERIFY(blendOffset>=0);warningBytes.replace(blendOffset+4,4,"zzzz");QFile warningFile(directory.filePath(QStringLiteral("warning.psd")));QVERIFY(warningFile.open(QIODevice::WriteOnly));QCOMPARE(warningFile.write(warningBytes),qint64(warningBytes.size()));warningFile.close();
        const auto defaultPreview=PsdStore::load(warningFile.fileName(),pool);QVERIFY(defaultPreview.needsConfirmation);QVERIFY(!defaultPreview.preview.isNull());const auto withoutPreview=PsdStore::load(warningFile.fileName(),pool,{},{},{},false,false,false);QVERIFY(withoutPreview.needsConfirmation);QCOMPARE(withoutPreview.warnings,defaultPreview.warnings);QVERIFY(withoutPreview.preview.isNull());QCOMPARE(withoutPreview.snapshot.layers[0].pixels.pixelHash(),snapshot.layers[0].pixels.pixelHash());QCOMPARE(withoutPreview.snapshot.layers[0].mask.pixelHash(),snapshot.layers[0].mask.pixelHash());QVERIFY(!PsdStore::load(warningFile.fileName(),pool,{},{},{},true,false,false).preview.isNull());
        QByteArray planes(size.width()*size.height()*3,0);for(int y=0;y<size.height();++y){auto *row=pixels.scanLine(y);for(int x=0;x<size.width();++x){for(int c=0;c<3;++c)planes[c*size.width()*size.height()+y*size.width()+x]=char(row[x*4+c]);row[x*4+3]=255;}}
        for(int compression:{0,2,3}){auto encoded=planes;if(compression==3)for(int row=0;row<size.height()*3;++row)for(int x=size.width()-1;x>0;--x){const auto i=row*size.width()+x;encoded[i]=char(quint8(encoded[i])-quint8(encoded[i-1]));}if(compression>=2)encoded=qCompress(encoded).mid(4);QFile file(directory.filePath(QString::number(compression)+QStringLiteral(".psd")));QVERIFY(file.open(QIODevice::WriteOnly));psd::Writer w(file);w.bytes("8BPS");w.u16(1);w.zeros(6);w.u16(3);w.u32(size.height());w.u32(size.width());w.u16(8);w.u16(3);w.u32(0);w.u32(0);w.u32(0);w.u16(compression);w.bytes(encoded);file.close();const auto imported=PsdStore::load(file.fileName(),pool,{},{},{},false,false,false);QCOMPARE(imported.snapshot.layers[0].pixels.region(QRect({},size)),pixels);}
        } catch(const std::exception &error) { QFAIL(error.what()); }
    }
    void psdMaskParametersPrecedeRealMaskAndLegacyPadding(){
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();
        const auto write=[&](const QString &name,const QByteArray &mask){const auto path=directory.filePath(name+QStringLiteral(".psd"));QFile file(path);psd::require(file.open(QIODevice::WriteOnly),"Cannot write PSD mask fixture");psd::Writer w(file);w.bytes("8BPS");w.u16(1);w.zeros(6);w.u16(3);w.u32(1);w.u32(3);w.u16(8);w.u16(3);w.u32(0);w.u32(0);
            w.section([&]{w.section([&]{w.i16(1);w.i32(0);w.i32(0);w.i32(1);w.i32(3);w.u16(4);for(int c:{0,1,2,-2}){w.i16(c);w.u32(5);}w.bytes("8BIMnorm");w.u8(255);w.u8(0);w.u8(8);w.u8(0);w.section([&]{w.section([&]{w.bytes(mask);});w.u32(0);w.u8(1);w.bytes("M");w.zeros(2);});for(int c=0;c<4;++c){w.u16(0);w.bytes(QByteArray(3,char(c==0?255:0)));}},4);w.u32(0);},2);w.u16(0);w.zeros(9);return path;
        };
        for(int flags:{-1,0,1,2,3,4,8,15})for(bool realMask:{false,true}){
            QByteArray bytes;QBuffer buffer(&bytes);QVERIFY(buffer.open(QIODevice::WriteOnly));psd::Writer w(buffer);w.i32(0);w.i32(0);w.i32(1);w.i32(3);w.u8(255);w.u8(flags<0?0:16);
            if(flags>=0){w.u8(flags);if(flags&1)w.u8(64);if(flags&2)w.f64(2.5);if(flags&4)w.u8(96);if(flags&8)w.f64(3.5);}
            if(realMask){w.u8(0);w.u8(255);w.i32(0);w.i32(0);w.i32(1);w.i32(3);}else if(flags<0)w.u16(0);buffer.close();
            const auto imported=PsdStore::load(write(QString::number(flags)+QString::number(realMask),bytes),pool);const auto mask=imported.snapshot.layers[0].properties.value(QStringLiteral("mask")).toObject();QCOMPARE(mask.value(QStringLiteral("density")).toDouble(),flags>=0&&(flags&1)?64/255.:1.);QCOMPARE(mask.value(QStringLiteral("feather")).toDouble(),flags>=0&&(flags&2)?2.5:0.);QCOMPARE(imported.needsConfirmation,realMask);QCOMPARE(imported.snapshot.layers[0].mask.pixel(1,0),QColor(Qt::black));
        }
        QByteArray truncated;QBuffer buffer(&truncated);QVERIFY(buffer.open(QIODevice::WriteOnly));psd::Writer w(buffer);w.i32(0);w.i32(0);w.i32(1);w.i32(3);w.u8(255);w.u8(16);w.u8(2);buffer.close();QVERIFY_THROWS_EXCEPTION(std::runtime_error,PsdStore::load(write(QStringLiteral("truncated-feather"),truncated),pool));
    }
    void psdMixedChannelBandsAndMalformedRle() {
        try {
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();const QSize size(513,519);QImage pixels(size,QImage::Format_RGBA8888);for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x)pixels.setPixelColor(x,y,QColor(x<128?y%256:(x*17+y)%256,(x+y*3)%256,(x*5+y)%256,1+(x+y)%255));std::array<QByteArray,4> channels;
        for(int index=0;index<4;++index){const int component=index?index-1:3;QByteArray plane(size.width()*size.height(),0);for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x)plane[y*size.width()+x]=char(pixels.constScanLine(y)[x*4+component]);
            if(index==0)channels[index]=QByteArray::fromHex("0000")+plane;
            else if(index==1){QBuffer buffer(&channels[index]);QVERIFY(buffer.open(QIODevice::WriteOnly));psd::Writer w(buffer);w.u16(1);QByteArray rows;for(int y=0;y<size.height();++y){QByteArray row;row.append(char(-128));row.append(char(-127));row.append(plane[y*size.width()]);for(int x=128;x<size.width();){const int count=std::min(128,size.width()-x);row.append(char(count-1));row.append(plane.constData()+y*size.width()+x,count);x+=count;}w.u16(row.size());rows.append(row);}w.bytes(rows);}
            else{if(index==3)for(int y=0;y<size.height();++y)for(int x=size.width()-1;x>0;--x){const int at=y*size.width()+x;plane[at]=char(quint8(plane[at])-quint8(plane[at-1]));}channels[index]=QByteArray::fromHex(index==2?"0002":"0003")+qCompress(plane).mid(4);}
        }
        const auto write=[&](const QString &name,const std::array<QByteArray,4> &data){const auto path=directory.filePath(name+QStringLiteral(".psd"));QFile file(path);psd::require(file.open(QIODevice::WriteOnly),"Cannot write PSD test fixture");psd::Writer w(file);w.bytes("8BPS");w.u16(1);w.zeros(6);w.u16(3);w.u32(size.height());w.u32(size.width());w.u16(8);w.u16(3);w.u32(0);w.u32(0);w.section([&]{w.section([&]{w.i16(1);w.i32(0);w.i32(0);w.i32(size.height());w.i32(size.width());w.u16(4);for(int i=0;i<4;++i){w.i16(i-1);w.u32(data[i].size());}w.bytes("8BIMnorm");w.u8(255);w.u8(0);w.u8(8);w.u8(0);w.section([&]{w.u32(0);w.u32(0);w.u8(1);w.bytes("M");w.zeros(2);});for(const auto &channel:data)w.bytes(channel);},4);w.u32(0);},2);w.u16(0);w.zeros(size.width()*size.height()*3);return path;};
        const auto path=write(QStringLiteral("mixed"),channels);const auto imported=PsdStore::load(path,pool);QCOMPARE(imported.snapshot.layers[0].pixels.region(QRect({},size)),pixels);auto direct=channels;direct[2]=direct[3]=channels[1];const auto directPath=write(QStringLiteral("direct"),direct);int checks=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,PsdStore::load(directPath,pool,{},[&]{return ++checks>20;}));
        auto malformed=channels;malformed[1][2+size.height()*2+1]=char(-126);QVERIFY_THROWS_EXCEPTION(std::runtime_error,PsdStore::load(write(QStringLiteral("short-row"),malformed),pool));malformed=channels;malformed[1][2]=0;malformed[1][3]=1;QVERIFY_THROWS_EXCEPTION(std::runtime_error,PsdStore::load(write(QStringLiteral("bad-length"),malformed),pool));
        } catch(const std::exception &error) { QFAIL(error.what()); }
    }
    void obsoleteDestinationCannotReplaceNewerSave() {
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({32,32},pool);const auto path=directory.filePath(QStringLiteral("shared.ccompx"));ProjectStore::save(path,snapshot);const auto old=ProjectStore::beginWrite(path),latest=ProjectStore::beginWrite(path);QVERIFY(!old.current());QVERIFY(latest.current());
        snapshot.layers[0].pixels.setPixel(1,1,Qt::green);ProjectStore::save(path,snapshot,false,{},latest);QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto preserved=file.readAll();file.close();
        auto obsolete=snapshot;obsolete.layers[0].pixels.setPixel(1,1,Qt::red);QVERIFY_THROWS_EXCEPTION(std::runtime_error,ProjectStore::save(path,obsolete,false,{},old));file.open(QIODevice::ReadOnly);QCOMPARE(file.readAll(),preserved);file.close();QCOMPARE(ProjectStore::load(path,pool).layers[0].pixels.pixel(1,1),QColor(Qt::green));
    }
    void hardeningBoundaryRegressions() {
        // 1. ToneCurve: unsorted, duplicate x, all-equal x, and NaN/Inf inputs.
        const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
        const QJsonArray unsortedBad{QJsonArray{255.,240.},QJsonArray{128.,180.},QJsonArray{0.,10.},QJsonArray{nan,50.},QJsonArray{50.,inf},QJsonArray{-inf,20.}};
        const QJsonArray withDupX{QJsonArray{255.,240.},QJsonArray{128.,180.},QJsonArray{128.,180.},QJsonArray{0.,10.},QJsonArray{nan,50.}};
        const QJsonArray clean{QJsonArray{0.,10.},QJsonArray{128.,180.},QJsonArray{255.,240.}};
        for(bool smooth:{false,true}){
            ToneCurve a(unsortedBad,smooth),b(clean,smooth),dup(withDupX,smooth),sameX(QJsonArray{QJsonArray{100.,20.},QJsonArray{100.,200.}},smooth);
            double prevDup=-1.;
            for(int v=0;v<=255;v+=17){
                const double av=a(v),bv=b(v),dv=dup(v),sv=sameX(v);
                QVERIFY(std::isfinite(av)&&av>=0.&&av<=255.);QVERIFY(std::isfinite(dv)&&dv>=0.&&dv<=255.);QVERIFY(std::isfinite(sv)&&sv>=0.&&sv<=255.);
                QVERIFY(std::abs(av-bv)<=1e-6);QVERIFY(dv>=prevDup-1e-9);prevDup=dv;
            }
            QCOMPARE(dup(0.),10.);QCOMPARE(dup(128.),180.);QCOMPARE(dup(255.),240.);
        }
        // 2. Median filter radius bounds & filterHalo consistency.
        QImage sample(12,10,QImage::Format_RGBA8888);
        for(int y=0;y<sample.height();++y)for(int x=0;x<sample.width();++x)sample.setPixelColor(x,y,QColor((x*23)%256,(y*29)%256,((x+y)*17)%256,255));
        const auto medianFilter=[](double r){return QJsonObject{{QStringLiteral("kind"),QStringLiteral("median")},{QStringLiteral("enabled"),true},{QStringLiteral("strength"),1.},{QStringLiteral("values"),QJsonObject{{QStringLiteral("radius"),r}}}};};
        for(double r:{0.,-5.}){
            const auto f=medianFilter(r);QCOMPARE(filterHalo(f),0);QCOMPARE(filterImage(sample,f),sample);
        }
        const auto nanMedian=medianFilter(nan),oneMedian=medianFilter(1.);
        QCOMPARE(filterHalo(nanMedian),1);QCOMPARE(filterImage(sample,nanMedian),filterImage(sample,oneMedian));
        const auto huge=medianFilter(1000.),clamped=medianFilter(100.);
        QCOMPARE(filterHalo(huge),100);QCOMPARE(filterImage(sample,huge),filterImage(sample,clamped));
        // 3. renderSmartWarp: singular projective midpoint & extreme out-of-bounds quad clipping.
        auto pool=std::make_shared<PagePool>();QImage tileImg(16,16,QImage::Format_RGBA8888);tileImg.fill(QColor(40,120,200,255));auto source=TiledImage::fromImage(tileImg,pool);
        const auto makeWarp=[](const QJsonArray &quad){
            QJsonObject bounds{{QStringLiteral("Left"),0.},{QStringLiteral("Top "),0.},{QStringLiteral("Rght"),16.},{QStringLiteral("Btom"),16.}};
            QJsonObject warp{{QStringLiteral("bounds"),bounds},{QStringLiteral("warpStyle"),QStringLiteral("warpNone")}};
            return QJsonObject{{QStringLiteral("descriptor"),QJsonObject{{QStringLiteral("warp"),warp}}},{QStringLiteral("quad"),quad}};
        };
        // Bow-tie quad swaps bottom corners so projective w crosses zero at midpoint.
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,renderSmartWarp(source,makeWarp(QJsonArray{0.,0.,16.,0.,0.,16.,16.,16.}),{16,16},pool));
        // Extreme coordinates far outside cacheSize clip cleanly without integer overflow or crash.
        const auto farOut=renderSmartWarp(source,makeWarp(QJsonArray{1e6,1e6,1e6+32.,1e6,1e6+32.,1e6+32.,1e6,1e6+32.}),{32,32},pool);
        QCOMPARE(farOut.size(),QSize(32,32));QCOMPARE(farOut.pixel(0,0).alpha(),0);
        // 4. ColorProfile::digest() isolates same-name distinct CMYK ICC profiles.
        const auto buildSyntheticCmykIcc=[](const QByteArray &descText,quint8 lutSeed){
            auto u32=[](quint32 v){QByteArray b(4,'\0');b[0]=char((v>>24)&255);b[1]=char((v>>16)&255);b[2]=char((v>>8)&255);b[3]=char(v&255);return b;};
            auto pad4=[](QByteArray b){while(b.size()%4)b.append('\0');return b;};
            QByteArray desc("desc\0\0\0\0",8);desc+=u32(quint32(descText.size()+1))+descText+'\0'+QByteArray(12,'\0');desc=pad4(desc);
            QByteArray wtpt("XYZ \0\0\0\0",8);wtpt+=u32(0x0000F6D6)+u32(0x00010000)+u32(0x0000D32D);
            auto mft1=[&](quint8 inCh,quint8 outCh,int clutBytes){
                QByteArray t("mft1\0\0\0\0",8);t.append(char(inCh));t.append(char(outCh));t.append(char(2));t.append('\0');
                for(int r=0;r<3;++r)for(int c=0;c<3;++c)t+=u32(r==c?0x00010000:0);
                for(int ch=0;ch<inCh;++ch)for(int i=0;i<256;++i)t.append(char(i));
                for(int i=0;i<clutBytes;++i)t.append(char((i*17+lutSeed)&255));
                for(int ch=0;ch<outCh;++ch)for(int i=0;i<256;++i)t.append(char(i));
                return pad4(t);
            };
            QByteArray a2b0=mft1(4,3,16*3),b2a0=mft1(3,4,8*4);
            struct Tag{const char *sig;QByteArray data;};std::vector<Tag> tags{{"desc",desc},{"wtpt",wtpt},{"A2B0",a2b0},{"B2A0",b2a0}};
            QByteArray header(128,'\0');header.replace(8,4,u32(0x02100000));header.replace(12,4,"prtr");header.replace(16,4,"CMYK");header.replace(20,4,"XYZ ");header.replace(36,4,"acsp");
            header.replace(68,4,u32(0x0000F6D6));header.replace(72,4,u32(0x00010000));header.replace(76,4,u32(0x0000D32D));
            QByteArray table=u32(quint32(tags.size()));quint32 offset=128+4+quint32(tags.size())*12;QByteArray body;
            for(const auto &tag:tags){table.append(tag.sig,4);table+=u32(offset);table+=u32(quint32(tag.data.size()));body+=tag.data;offset+=quint32(tag.data.size());}
            QByteArray icc=header+table+body;icc.replace(0,4,u32(quint32(icc.size())));return icc;
        };
        const auto iccA=buildSyntheticCmykIcc("Same CMYK Profile",11),iccB=buildSyntheticCmykIcc("Same CMYK Profile",97);
        const auto profA=ColorProfile::create(iccA),profA2=ColorProfile::create(iccA),profB=ColorProfile::create(iccB);
        QCOMPARE(profA.get(),profA2.get());QVERIFY(profA.get()!=profB.get());
        QCOMPARE(profA->name(),profB->name());QCOMPARE(profA->name(),QStringLiteral("Same CMYK Profile"));
        QVERIFY(!profA->digest().isEmpty());QVERIFY(profA->digest()!=profB->digest());
    }
    void alignAndDistributeLayers() {
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({500,400},pool);
        auto makeRect=[&](const QString &name,QRect rect){
            Layer l{baseLayer(QStringLiteral("raster"),name),TiledImage(rect.width(),rect.height(),pool),{}};
            QImage img(rect.size(),QImage::Format_RGBA8888);img.fill(Qt::red);l.pixels=TiledImage::fromImage(img,pool);
            l.properties[QStringLiteral("x")]=double(rect.x());l.properties[QStringLiteral("y")]=double(rect.y());
            scene.layers.push_back(l);return l.id();
        };
        const auto a=makeRect(QStringLiteral("A"),{20,30,20,20});
        const auto b=makeRect(QStringLiteral("B"),{180,90,100,40});
        const auto c=makeRect(QStringLiteral("C"),{320,230,20,20});
        scene.properties[QStringLiteral("activeId")]=a;scene.selectedLayers={a,b,c};
        Document doc(scene);
        // 1. Horizontal equal-spacing distribution on unequal widths: [20..40], [180..280], [320..340].
        // Span = 340 - 20 = 320, total width = 20+100+20 = 140, free = 180, gap = 90 => B moves to x = 40+90 = 130!
        QVERIFY(canAlignLayers(doc.snapshot(),LayerAlignment::DistributeHorizontal));
        QVERIFY(alignLayers(doc,LayerAlignment::DistributeHorizontal));
        QCOMPARE(doc.snapshot().find(a)->properties.value(QStringLiteral("x")).toDouble(),20.);
        QCOMPARE(doc.snapshot().find(b)->properties.value(QStringLiteral("x")).toDouble(),130.);
        QCOMPARE(doc.snapshot().find(c)->properties.value(QStringLiteral("x")).toDouble(),320.);
        // Repeating when already evenly spaced is a clean no-op (no extra undo step).
        const auto historyBefore=doc.historyLabels().size();
        QVERIFY(!alignLayers(doc,LayerAlignment::DistributeHorizontal));
        QCOMPARE(doc.historyLabels().size(),historyBefore);
        QVERIFY(doc.undo());
        QCOMPARE(doc.snapshot().find(b)->properties.value(QStringLiteral("x")).toDouble(),180.);
        // 2. Vertical equal-spacing distribution: [30..50], [90..130], [230..250].
        // Span = 250 - 30 = 220, total height = 20+40+20 = 80, free = 140, gap = 70 => B moves to y = 50+70 = 120!
        QVERIFY(alignLayers(doc,LayerAlignment::DistributeVertical));
        QCOMPARE(doc.snapshot().find(b)->properties.value(QStringLiteral("y")).toDouble(),120.);
        QVERIFY(doc.undo());
        // 3. Multi-layer alignment respects transformed bounding box (scale=2 on B => width 200, right=380).
        doc.edit(QStringLiteral("Scale B"),[&](Snapshot &st){st.find(b)->properties[QStringLiteral("scale")]=2.;st.find(b)->properties[QStringLiteral("scaleY")]=2.;});
        doc.selectLayers({a,b},a);
        QVERIFY(!canAlignLayers(doc.snapshot(),LayerAlignment::DistributeHorizontal));
        QVERIFY(canAlignLayers(doc.snapshot(),LayerAlignment::Right));
        QVERIFY(alignLayers(doc,LayerAlignment::Right));
        // Union right = max(20+20, 180+200) = 380 => A (width 20) moves to x = 360.
        QCOMPARE(doc.snapshot().find(a)->properties.value(QStringLiteral("x")).toDouble(),360.);
        QVERIFY(doc.undo());QVERIFY(doc.undo());
        // 4. Single-layer alignment to active selection bounds vs canvas bounds.
        doc.selectLayer(a);
        QVERIFY(alignLayers(doc,LayerAlignment::HorizontalCenter,QRectF(100,100,200,100)));
        QCOMPARE(doc.snapshot().find(a)->properties.value(QStringLiteral("x")).toDouble(),190.);
        QVERIFY(doc.undo());
        QVERIFY(alignLayers(doc,LayerAlignment::Bottom));
        QCOMPARE(doc.snapshot().find(a)->properties.value(QStringLiteral("y")).toDouble(),380.);
        QVERIFY(doc.undo());
        // 5. Clipping group relationship preserved & locked layers rejected cleanly.
        doc.edit(QStringLiteral("Clip B to A"),[&](Snapshot &st){st.find(b)->properties[QStringLiteral("clipping")]=true;});
        doc.selectLayers({a,b},a);
        QVERIFY(alignLayers(doc,LayerAlignment::Left));
        QVERIFY(doc.snapshot().find(b)->properties.value(QStringLiteral("clipping")).toBool());
        QVERIFY(doc.undo());
        doc.edit(QStringLiteral("Lock B"),[&](Snapshot &st){st.find(b)->properties[QStringLiteral("locked")]=true;});
        QVERIFY(!canAlignLayers(doc.snapshot(),LayerAlignment::Left));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,alignLayers(doc,LayerAlignment::Left));
    }
    void psdExportIssuesListsLayersAndReasons() {
        auto pool=std::make_shared<PagePool>();
        auto clean=blankDocument({64,48},pool);
        QVERIFY(PsdStore::exportIssues(clean).empty());
        QVERIFY(PsdStore::exportWarnings(clean).isEmpty());
        // Add a filtered raster layer, a vector shape layer, and a pattern fill layer.
        Layer filtered{baseLayer(QStringLiteral("raster"),QStringLiteral("模糊主图")),TiledImage(32,32,pool),{}};
        filtered.properties[QStringLiteral("filters")]=QJsonArray{QJsonObject{{QStringLiteral("id"),QStringLiteral("f1")},{QStringLiteral("kind"),QStringLiteral("gaussian")},{QStringLiteral("enabled"),true},{QStringLiteral("strength"),1.},{QStringLiteral("values"),QJsonObject{{QStringLiteral("radius"),3.}}}}};
        const auto filteredId=filtered.id();clean.layers.push_back(filtered);
        const auto shapeId=createShape(clean,QStringLiteral("rect"),{4,4},{40,30},QStringLiteral("#336699"),1);
        clean.find(shapeId)->properties[QStringLiteral("name")]=QStringLiteral("矢量按钮");
        Layer patternFill{baseLayer(QStringLiteral("fill"),QStringLiteral("纹理底图")),{},{}};
        patternFill.properties[QStringLiteral("width")]=64;patternFill.properties[QStringLiteral("height")]=48;
        patternFill.properties[QStringLiteral("fill")]=QJsonObject{{QStringLiteral("kind"),QStringLiteral("pattern")},{QStringLiteral("color"),QStringLiteral("#222222")},{QStringLiteral("color2"),QStringLiteral("#eeeeee")},{QStringLiteral("angle"),0},{QStringLiteral("pattern"),QStringLiteral("checker")},{QStringLiteral("scale"),100},{QStringLiteral("alpha"),1.}};
        const auto fillId=patternFill.id();clean.layers.push_back(patternFill);
        // A solid shape is editable in PSD. A stroked shape still needs
        // the fallback warning, in the original layer order.
        const auto solidIssues=PsdStore::exportIssues(clean);
        QCOMPARE(solidIssues.size(),size_t(2));
        QCOMPARE(solidIssues[0].layerId,fillId);QCOMPARE(solidIssues[1].layerId,filteredId);
        auto &button=clean.find(shapeId)->properties;
        auto props=button.value(QStringLiteral("shape")).toObject();
        props[QStringLiteral("stroke")]=QStringLiteral("#222222");
        button[QStringLiteral("shape")]=props;
        const auto issues=PsdStore::exportIssues(clean);
        QCOMPARE(issues.size(),size_t(3));
        // Top-to-bottom order matches the Layers panel.
        QCOMPARE(issues[0].layerId,fillId);QCOMPARE(issues[0].layerName,QStringLiteral("纹理底图"));
        QCOMPARE(issues[1].layerId,shapeId);QCOMPARE(issues[1].layerName,QStringLiteral("矢量按钮"));QCOMPARE(issues[1].category,QStringLiteral("矢量形状"));
        QCOMPARE(issues[2].layerId,filteredId);QCOMPARE(issues[2].layerName,QStringLiteral("模糊主图"));QCOMPARE(issues[2].category,QStringLiteral("滤镜栈"));QVERIFY(issues[2].reason.contains(QStringLiteral("gaussian")));
        const auto warnings=PsdStore::exportWarnings(clean);
        QCOMPARE(warnings.size(),3);
        QVERIFY(warnings.join(QLatin1Char('\n')).contains(QStringLiteral("模糊主图")));
        QVERIFY(warnings.join(QLatin1Char('\n')).contains(QStringLiteral("矢量按钮")));
    }
    void selectionRefinementAndLoadFromLayer() {
        auto pool=std::make_shared<PagePool>();
        const QSize canvas(120,100);
        const Selection box(QRect(30,20,40,30));
        // 1. Invert, expand, contract, border, feather, smooth.
        const auto inv=modifySelectionMask(box,canvas,QStringLiteral("invert"),1,pool);
        QCOMPARE(inv.region(QRect(0,0,1,1)).pixelColor(0,0).alpha(),255);
        QCOMPARE(inv.region(QRect(45,35,1,1)).pixelColor(0,0).alpha(),0);
        const auto expanded=modifySelectionMask(box,canvas,QStringLiteral("expand"),4,pool);
        QCOMPARE(expanded.bounds(),QRect(26,16,48,38));
        const auto contracted=modifySelectionMask(box,canvas,QStringLiteral("contract"),3,pool);
        QCOMPARE(contracted.bounds(),QRect(33,23,34,24));
        const auto ring=modifySelectionMask(box,canvas,QStringLiteral("border"),4,pool);
        QCOMPARE(ring.bounds(),QRect(28,18,44,34));
        QCOMPARE(ring.region(QRect(50,35,1,1)).pixelColor(0,0).alpha(),0); // Hollow interior
        QCOMPARE(ring.region(QRect(29,35,1,1)).pixelColor(0,0).alpha(),255); // Outer edge
        QCOMPARE(ring.region(QRect(31,35,1,1)).pixelColor(0,0).alpha(),255); // Inner edge
        const auto feathered=modifySelectionMask(box,canvas,QStringLiteral("feather"),4,pool);
        QCOMPARE(feathered.region(QRect(50,35,1,1)).pixelColor(0,0).alpha(),255);
        const int edgeAlpha=feathered.region(QRect(30,35,1,1)).pixelColor(0,0).alpha();
        QVERIFY(edgeAlpha>60&&edgeAlpha<210); // Smooth Gaussian transition across boundary
        QCOMPARE(feathered.region(QRect(5,5,1,1)).pixelColor(0,0).alpha(),0);
        // 2. Load selection from raster alpha, vector shape, and layer mask (even when disabled).
        auto doc=blankDocument(canvas,pool);
        QImage boxImg(30,20,QImage::Format_RGBA8888);boxImg.fill(Qt::transparent);
        for(int y=5;y<15;++y)for(int x=4;x<24;++x)boxImg.setPixelColor(x,y,QColor(255,40,10,200));
        Layer raster{baseLayer(QStringLiteral("raster"),QStringLiteral("AlphaLayer")),TiledImage::fromImage(boxImg,pool),{}};
        raster.properties[QStringLiteral("x")]=10;raster.properties[QStringLiteral("y")]=15;
        raster.properties[QStringLiteral("visible")]=false; // Hidden layer can still load selection
        QImage maskImg(120,100,QImage::Format_RGBA8888);maskImg.fill(Qt::black);
        for(int y=40;y<60;++y)for(int x=50;x<80;++x)maskImg.setPixelColor(x,y,Qt::white);
        raster.mask=TiledImage::fromImage(maskImg,pool);
        raster.properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),0},{QStringLiteral("y"),0},{QStringLiteral("scale"),1},{QStringLiteral("scaleY"),1},{QStringLiteral("rotation"),0},{QStringLiteral("skew"),0},{QStringLiteral("flipX"),false},{QStringLiteral("flipY"),false},{QStringLiteral("defaultColor"),0},{QStringLiteral("density"),1},{QStringLiteral("feather"),0},{QStringLiteral("enabled"),false},{QStringLiteral("linked"),true}};
        const auto rasterId=raster.id();doc.layers.push_back(std::move(raster));
        const auto shapeId=createShape(doc,QStringLiteral("rect"),{70,10},{100,35},QStringLiteral("#22aa44"),1);
        const auto fromRaster=selectionFromLayer(doc,rasterId,false,pool);
        QCOMPARE(fromRaster.bounds(),QRect(14,20,20,10));
        QCOMPARE(fromRaster.region(QRect(20,25,1,1)).pixelColor(0,0).alpha(),200);
        const auto fromMask=selectionFromLayer(doc,rasterId,true,pool);
        QCOMPARE(fromMask.bounds(),QRect(50,40,30,20));
        const auto fromShape=selectionFromLayer(doc,shapeId,false,pool);
        QCOMPARE(fromShape.bounds(),QRect(70,10,30,25));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,selectionFromLayer(doc,shapeId,true,pool));
    }
    void scaledWebpAndSelectedLayerExport() {
        auto pool=std::make_shared<PagePool>();
        auto doc=blankDocument({160,120},pool);
        QImage bg(160,120,QImage::Format_RGBA8888);bg.fill(QColor(20,30,40,255));
        doc.layers[0].pixels=TiledImage::fromImage(bg,pool);
        QImage badge(60,40,QImage::Format_RGBA8888);badge.fill(Qt::transparent);
        for(int y=5;y<35;++y)for(int x=10;x<50;++x)badge.setPixelColor(x,y,QColor(220,90,40,255));
        Layer fg{baseLayer(QStringLiteral("raster"),QStringLiteral("Badge")),TiledImage::fromImage(badge,pool),{}};
        fg.properties[QStringLiteral("x")]=50;fg.properties[QStringLiteral("y")]=30;
        const auto fgId=fg.id();doc.layers.push_back(std::move(fg));
        doc.properties[QStringLiteral("activeId")]=fgId;doc.selectedLayers={fgId};
        // 1. Selected layer transparent slice with tight trimming.
        const auto trimmed=selectedLayersExportSnapshot(doc,{fgId},true);
        QCOMPARE(trimmed.size(),QSize(40,30));
        const auto untrimmed=selectedLayersExportSnapshot(doc,{fgId},false);
        QCOMPARE(untrimmed.size(),QSize(160,120));
        // 2. Scaled PNG export (0.5x and 2x).
        QByteArray halfPng;QBuffer halfBuf(&halfPng);QVERIFY(halfBuf.open(QIODevice::WriteOnly));
        writeRenderedImage(halfBuf,trimmed,ImageExportOptions{QStringLiteral("png"),92,false,{20,15},true});
        const QImage halfImg=QImage::fromData(halfPng,"PNG");
        QCOMPARE(halfImg.size(),QSize(20,15));
        QCOMPARE(halfImg.pixelColor(10,7),QColor(220,90,40,255));
        // 3. WebP export (lossy + lossless with transparency).
        if(supportsWebpExport()){
            QByteArray losslessWebp,lossyWebp;
            QBuffer llBuf(&losslessWebp),lyBuf(&lossyWebp);
            QVERIFY(llBuf.open(QIODevice::WriteOnly)&&lyBuf.open(QIODevice::WriteOnly));
            writeRenderedImage(llBuf,untrimmed,ImageExportOptions{QStringLiteral("webp"),80,true,{80,60},true});
            writeRenderedImage(lyBuf,untrimmed,ImageExportOptions{QStringLiteral("webp"),75,false,{80,60},true});
            const QImage llImg=QImage::fromData(losslessWebp,"WEBP"),lyImg=QImage::fromData(lossyWebp,"WEBP");
            QCOMPARE(llImg.size(),QSize(80,60));QCOMPARE(lyImg.size(),QSize(80,60));
            QCOMPARE(llImg.pixelColor(2,2).alpha(),0); // Transparent margin preserved
            QCOMPARE(llImg.pixelColor(40,25),QColor(220,90,40,255));
        }
        // 4. Fast byte size estimator.
        const QImage sample=render(doc,QRect({},doc.size()),1.,true,false,true);
        const qint64 pngEst=estimateExportBytes(sample,{1600,1200},ImageExportOptions{QStringLiteral("png"),92,false,{1600,1200},true});
        const qint64 jpgEst=estimateExportBytes(sample,{1600,1200},ImageExportOptions{QStringLiteral("jpeg"),80,false,{1600,1200},true});
        QVERIFY(pngEst>0&&jpgEst>0);
    }
    void stampVisibleCopyPasteStyleAndColorLabels() {
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({80,60},pool);
        QImage bg(80,60,QImage::Format_RGBA8888);bg.fill(QColor(30,60,90,255));
        scene.layers[0].pixels=TiledImage::fromImage(bg,pool);
        scene.layers[0].properties[QStringLiteral("locked")]=true; // Locked base must not block stampVisible
        QImage top(30,20,QImage::Format_RGBA8888);top.fill(QColor(220,80,40,255));
        Layer fg{baseLayer(QStringLiteral("raster"),QStringLiteral("Foreground")),TiledImage::fromImage(top,pool),{}};
        fg.properties[QStringLiteral("x")]=10;fg.properties[QStringLiteral("y")]=15;
        fg.properties[QStringLiteral("stylesEnabled")]=true;
        fg.properties[QStringLiteral("fillOpacity")]=0.85;
        fg.properties[QStringLiteral("styles")]=QJsonObject{{QStringLiteral("dropShadow"),QJsonObject{{QStringLiteral("enabled"),true},{QStringLiteral("color"),QStringLiteral("#112233")},{QStringLiteral("opacity"),0.6},{QStringLiteral("distance"),4.},{QStringLiteral("size"),6.},{QStringLiteral("angle"),120.}}}};
        const auto fgId=fg.id();scene.layers.push_back(std::move(fg));
        Layer hidden{baseLayer(QStringLiteral("raster"),QStringLiteral("Hidden")),TiledImage::fromImage(top,pool),{}};
        hidden.properties[QStringLiteral("visible")]=false;hidden.properties[QStringLiteral("x")]=40;
        const auto hiddenId=hidden.id();scene.layers.push_back(std::move(hidden));
        // 1. Stamp Visible preserves all 3 original layers (even locked) and matches composited pixels.
        const QImage expected=render(scene,QRect({},scene.size()),1,false);
        const auto stamped=flattenLayers(scene,QStringLiteral("stampVisible"),pool);
        QCOMPARE(stamped.layers.size(),size_t(4));
        QCOMPARE(stamped.layers.back().properties.value(QStringLiteral("name")).toString(),QStringLiteral("盖印可见图层"));
        QCOMPARE(stamped.activeId(),stamped.layers.back().id());
        QCOMPARE(stamped.layers.back().pixels.region(QRect({},scene.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied),expected);
        // 2. Copy & Paste Layer Style across multiple selected layers in a single undo step.
        Document doc(stamped);
        const auto clip=copyLayerStyle(doc.snapshot(),fgId);
        QVERIFY(!clip.isEmpty());
        QCOMPARE(clip.fillOpacity.value_or(0.),0.85);
        const auto stampedId=stamped.layers.back().id();
        doc.selectLayers({hiddenId,stampedId},stampedId);
        QVERIFY(pasteLayerStyle(doc,clip));
        QVERIFY(doc.snapshot().find(hiddenId)->properties.value(QStringLiteral("styles")).toObject().contains(QStringLiteral("dropShadow")));
        QCOMPARE(doc.snapshot().find(stampedId)->properties.value(QStringLiteral("fillOpacity")).toDouble(),0.85);
        QVERIFY(doc.undo());
        QVERIFY(!doc.snapshot().find(hiddenId)->properties.contains(QStringLiteral("styles")));
        // Locked layer rejected for paste.
        doc.selectLayer(scene.layers[0].id());
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,pasteLayerStyle(doc,clip));
        // 3. Layer Color Label roundtrips cleanly through ProjectStore and validates enum.
        QVERIFY(setLayerLabelColor(doc,{fgId,stampedId},QStringLiteral("blue")));
        QCOMPARE(doc.snapshot().find(fgId)->properties.value(QStringLiteral("labelColor")).toString(),QStringLiteral("blue"));
        QTemporaryDir dir;const auto path=dir.filePath(QStringLiteral("labels.ccompx"));
        ProjectStore::save(path,doc.snapshot());
        const auto reopened=ProjectStore::load(path,pool);
        QCOMPARE(reopened.find(fgId)->properties.value(QStringLiteral("labelColor")).toString(),QStringLiteral("blue"));
        QVERIFY(setLayerLabelColor(doc,{fgId},QString()));
        QVERIFY(!doc.snapshot().find(fgId)->properties.contains(QStringLiteral("labelColor")));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,setLayerLabelColor(doc,{fgId},QStringLiteral("neon")));
    }
    void extendedBlendModesRenderClipAndPsdRoundtrip() {
        auto pool=std::make_shared<PagePool>();
        const QStringList extended{QStringLiteral("color-dodge"),QStringLiteral("color-burn"),QStringLiteral("linear-dodge"),QStringLiteral("exclusion"),QStringLiteral("hue"),QStringLiteral("saturation"),QStringLiteral("color"),QStringLiteral("luminosity")};
        auto baseScene=blankDocument({16,16},pool);
        QImage bg(16,16,QImage::Format_RGBA8888);bg.fill(QColor(100,120,140,255));
        baseScene.layers[0].pixels=TiledImage::fromImage(bg,pool);
        QImage top(16,16,QImage::Format_RGBA8888);top.fill(QColor(80,150,200,255));
        Layer upper{baseLayer(QStringLiteral("raster"),QStringLiteral("BlendTop")),TiledImage::fromImage(top,pool),{}};
        baseScene.layers.push_back(upper);
        // 1. Exact W3C rendering for linear-dodge, exclusion, color-dodge, color-burn, and HSL modes.
        auto renderMode=[&](const QString &mode,double opacity=1.){
            auto st=baseScene;st.layers[1].properties[QStringLiteral("blend")]=mode;st.layers[1].properties[QStringLiteral("opacity")]=opacity;
            return render(st,QRect(0,0,16,16),1,false).pixelColor(8,8);
        };
        const QColor addC=renderMode(QStringLiteral("linear-dodge"));
        QCOMPARE(addC,QColor(180,255,255,255));
        const QColor addHalf=renderMode(QStringLiteral("linear-dodge"),0.5);
        QVERIFY(std::abs(addHalf.red()-140)<=1&&std::abs(addHalf.green()-188)<=1&&std::abs(addHalf.blue()-198)<=1);
        const QColor excC=renderMode(QStringLiteral("exclusion"));
        QVERIFY(std::abs(excC.red()-qRound(100+80-2.*100*80/255.))<=1);
        const QColor dodgeC=renderMode(QStringLiteral("color-dodge"));
        QVERIFY(dodgeC.red()>140&&dodgeC.blue()==255);
        const QColor burnC=renderMode(QStringLiteral("color-burn"));
        QVERIFY(burnC.red()==0&&burnC.blue()<140);
        // HSL modes preserve expected luminance relationships.
        const auto lum=[](QColor c){return 0.3*c.red()+0.59*c.green()+0.11*c.blue();};
        const double bgLum=lum(QColor(100,120,140)),topLum=lum(QColor(80,150,200));
        QVERIFY(std::abs(lum(renderMode(QStringLiteral("color")))-bgLum)<=2.0);
        QVERIFY(std::abs(lum(renderMode(QStringLiteral("hue")))-bgLum)<=2.0);
        QVERIFY(std::abs(lum(renderMode(QStringLiteral("saturation")))-bgLum)<=2.0);
        QVERIFY(std::abs(lum(renderMode(QStringLiteral("luminosity")))-topLum)<=2.0);
        // 2. Clipping mask with extended blend mode works accurately.
        {
            auto clipped=baseScene;
            clipped.layers[1].properties[QStringLiteral("clipping")]=true;
            clipped.layers[1].properties[QStringLiteral("blend")]=QStringLiteral("linear-dodge");
            const QColor c=render(clipped,QRect(0,0,16,16),1,false).pixelColor(8,8);
            QCOMPARE(c,QColor(180,255,255,255));
        }
        // 3. GPU supports() cleanly falls back to CPU for extended blend modes.
        for(const auto &mode:extended){
            auto st=baseScene;st.layers[1].properties[QStringLiteral("blend")]=mode;
            QVERIFY(!GpuCompositor::supports(st,1.));
        }
        QVERIFY(GpuCompositor::supports(baseScene,1.));
        // 4. PSD save + load roundtrips all 8 extended blend modes with 0 export issues.
        auto psdScene=blankDocument({16,16},pool);
        psdScene.layers[0].pixels=TiledImage::fromImage(bg,pool);
        for(const auto &mode:extended){
            Layer l{baseLayer(QStringLiteral("raster"),mode),TiledImage::fromImage(top,pool),{}};
            l.properties[QStringLiteral("blend")]=mode;
            psdScene.layers.push_back(std::move(l));
        }
        QVERIFY(PsdStore::exportIssues(psdScene).empty());
        QTemporaryDir dir;const auto path=dir.filePath(QStringLiteral("blends.psd"));
        PsdStore::save(path,psdScene);
        const auto loaded=PsdStore::load(path,pool);
        QVERIFY(!loaded.needsConfirmation);
        QCOMPARE(loaded.snapshot.layers.size(),psdScene.layers.size());
        for(int i=0;i<extended.size();++i)QCOMPARE(loaded.snapshot.layers[size_t(i+1)].properties.value(QStringLiteral("blend")).toString(),extended[i]);
    }
    void dodgeBurnSpongeRespectsRangeSelectionAndAlpha() {
        auto pool=std::make_shared<PagePool>();
        QImage base(64,64,QImage::Format_RGBA8888);base.fill(Qt::transparent);
        for(int y=8;y<56;++y)for(int x=8;x<56;++x)base.setPixelColor(x,y,QColor(160,100,80,255));
        // 1. Dodge inside selection only; outside selection & transparent margin untouched.
        auto pixels=TiledImage::fromImage(base,pool);
        ToneBrushSettings dodgeSet;dodgeSet.kind=QStringLiteral("dodge");dodgeSet.range=QStringLiteral("midtones");dodgeSet.diameter=24;dodgeSet.hardness=1.;dodgeSet.exposure=1.;dodgeSet.selection=Selection(QRect(16,16,20,20));
        ToneBrushStroke dodge(pixels,dodgeSet);
        dodge.append(pixels,{24,24});dodge.append(pixels,{30,24});
        QVERIFY(pixels.pixel(24,24).red()>170&&pixels.pixel(24,24).green()>110);
        QCOMPARE(pixels.pixel(44,44),QColor(160,100,80,255)); // Outside selection
        QCOMPARE(pixels.pixel(2,2).alpha(),0); // Transparent margin stays transparent
        // 2. Burn darkens pixels.
        auto burnPixels=TiledImage::fromImage(base,pool);
        ToneBrushSettings burnSet;burnSet.kind=QStringLiteral("burn");burnSet.range=QStringLiteral("midtones");burnSet.diameter=24;burnSet.hardness=1.;burnSet.exposure=1.;
        ToneBrushStroke burn(burnPixels,burnSet);
        burn.append(burnPixels,{32,32});burn.append(burnPixels,{38,32});
        QVERIFY(burnPixels.pixel(32,32).red()<145&&burnPixels.pixel(32,32).green()<90);
        // 3. Sponge desaturate & saturate preserve Rec.709 luminance.
        auto satPixels=TiledImage::fromImage(base,pool),desatPixels=TiledImage::fromImage(base,pool);
        const auto lum=[](QColor c){return 0.2126*c.red()+0.7152*c.green()+0.0722*c.blue();};
        const double origLum=lum(QColor(160,100,80));
        ToneBrushSettings spSet;spSet.kind=QStringLiteral("sponge");spSet.diameter=24;spSet.hardness=1.;spSet.exposure=1.;spSet.spongeMode=QStringLiteral("desaturate");
        ToneBrushStroke(desatPixels,spSet).append(desatPixels,{32,32});
        const QColor d=desatPixels.pixel(32,32);
        QVERIFY((d.red()-d.blue())<(160-80));
        QVERIFY(std::abs(lum(d)-origLum)<=2.0);
        spSet.spongeMode=QStringLiteral("saturate");
        ToneBrushStroke(satPixels,spSet).append(satPixels,{32,32});
        const QColor sC=satPixels.pixel(32,32);
        QVERIFY((sC.red()-sC.blue())>(160-80));
        QVERIFY(std::abs(lum(sC)-origLum)<=2.0);
    }
    void smudgeAndLocalBlurRespectSelectionAndAlpha() {
        auto pool=std::make_shared<PagePool>();
        // Left half red (x<32), right half blue (x>=32), with top 8 rows transparent.
        QImage base(64,64,QImage::Format_RGBA8888);base.fill(Qt::transparent);
        for(int y=8;y<64;++y)for(int x=0;x<64;++x)base.setPixelColor(x,y,x<32?QColor(220,30,30,255):QColor(30,60,220,255));
        // 1. Smudge drags red across the seam into the blue half, clipped to selection.
        auto smPixels=TiledImage::fromImage(base,pool);
        SmudgeSettings smSet;smSet.mode=QStringLiteral("smudge");smSet.diameter=20;smSet.hardness=0.8;smSet.strength=0.85;smSet.selection=Selection(QRect(16,20,36,28));
        SmudgeStroke smudge(smPixels,smSet);
        smudge.append(smPixels,{24,34});
        smudge.append(smPixels,{34,34});
        smudge.append(smPixels,{44,34});
        const QColor smeared=smPixels.pixel(36,34);
        QVERIFY(smeared.red()>100&&smeared.blue()<180);
        // Outside selection stays exact original blue & transparent margin untouched.
        QCOMPARE(smPixels.pixel(36,56),QColor(30,60,220,255));
        QCOMPARE(smPixels.pixel(32,2).alpha(),0);
        // 2. Local blur softens the sharp seam while preserving transparent premultiplication and selection clipping.
        auto blPixels=TiledImage::fromImage(base,pool);
        SmudgeSettings blSet;blSet.mode=QStringLiteral("blur");blSet.diameter=20;blSet.hardness=1.;blSet.strength=1.;blSet.selection=Selection(QRect(20,20,24,24));
        SmudgeStroke blur(blPixels,blSet);
        blur.append(blPixels,{32,32});
        blur.append(blPixels,{32,32});
        const QColor softened=blPixels.pixel(32,32);
        QVERIFY(softened.red()>60&&softened.blue()>100);
        QCOMPARE(blPixels.pixel(32,56),QColor(30,60,220,255)); // Outside selection untouched
    }
    void colorRangeSelectionPresetsSamplingAndInvert() {
        auto pool=std::make_shared<PagePool>();
        QImage img(64,64,QImage::Format_RGBA8888);img.fill(Qt::transparent);
        // 4 quadrants: TL=red, TR=blue, BL=dark gray (shadow), BR=bright white (highlight); center strip=midtone gray.
        for(int y=0;y<32;++y){
            for(int x=0;x<32;++x)img.setPixelColor(x,y,QColor(230,30,30,255));
            for(int x=32;x<64;++x)img.setPixelColor(x,y,QColor(30,60,235,255));
        }
        for(int y=32;y<64;++y){
            for(int x=0;x<32;++x)img.setPixelColor(x,y,QColor(18,18,18,255));
            for(int x=32;x<64;++x)img.setPixelColor(x,y,QColor(245,245,245,255));
        }
        for(int y=28;y<36;++y)for(int x=24;x<40;++x)img.setPixelColor(x,y,QColor(128,128,128,255));
        // 1. Sampled color (red + blue) selects TL & TR, excludes BL & BR.
        ColorRangeOptions opt;opt.preset=QStringLiteral("sampled");opt.samples={QColor(230,30,30),QColor(30,60,235)};opt.fuzziness=45;
        auto mask=colorRangeMask(img,opt);
        QCOMPARE(mask.size(),64*64);
        auto at=[&](const QByteArray &m,int x,int y){return uchar(m[y*64+x]);};
        QVERIFY(at(mask,10,10)>240&&at(mask,50,10)>240);
        QCOMPARE(at(mask,10,50),uchar(0));
        QCOMPARE(at(mask,50,50),uchar(0));
        // Invert swaps selection accurately.
        opt.invert=true;
        auto invMask=colorRangeMask(img,opt);
        QVERIFY(at(invMask,10,10)<15&&at(invMask,10,50)>240);
        // 2. Highlights / Shadows / Midtones presets.
        ColorRangeOptions hi;hi.preset=QStringLiteral("highlights");hi.fuzziness=80;
        auto hiMask=colorRangeMask(img,hi);
        QVERIFY(at(hiMask,50,50)>230&&at(hiMask,10,50)==0);
        ColorRangeOptions sh;sh.preset=QStringLiteral("shadows");sh.fuzziness=80;
        auto shMask=colorRangeMask(img,sh);
        QVERIFY(at(shMask,10,50)>230&&at(shMask,50,50)==0);
        ColorRangeOptions mid;mid.preset=QStringLiteral("midtones");mid.fuzziness=80;
        auto midMask=colorRangeMask(img,mid);
        QVERIFY(at(midMask,32,32)>230&&at(midMask,50,50)==0&&at(midMask,10,50)==0);
        // 3. Hue preset (blues) selects blue quadrant, excludes red & neutral gray.
        ColorRangeOptions blues;blues.preset=QStringLiteral("blues");blues.fuzziness=60;
        auto scene=blankDocument({64,64},pool);
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        const auto sel=colorRangeSelection(scene,blues,pool);
        QVERIFY(!sel.isEmpty());
        const QImage reg=sel.region(QRect(0,0,64,64));
        QVERIFY(reg.pixelColor(50,10).alpha()>220);
        QCOMPARE(reg.pixelColor(10,10).alpha(),0);
        QCOMPARE(reg.pixelColor(32,32).alpha(),0);
    }
    void batchExportLayersAndArtboardsMultiScaleAndDedup() {
        QCOMPARE(sanitizeExportFileName(QStringLiteral("  bad:name/with*?chars.. ")),QStringLiteral("bad_name_with_chars"));
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({80,60},pool);
        scene.layers[0].properties[QStringLiteral("name")]=QStringLiteral("Icon");
        QImage iconA(80,60,QImage::Format_RGBA8888);iconA.fill(Qt::transparent);
        for(int y=10;y<30;++y)for(int x=10;x<30;++x)iconA.setPixelColor(x,y,QColor(220,40,40,255));
        scene.layers[0].pixels=TiledImage::fromImage(iconA,pool);
        QImage iconB(80,60,QImage::Format_RGBA8888);iconB.fill(Qt::transparent);
        for(int y=20;y<50;++y)for(int x=40;x<60;++x)iconB.setPixelColor(x,y,QColor(40,80,220,255));
        Layer second{baseLayer(QStringLiteral("raster"),QStringLiteral("Icon")),TiledImage::fromImage(iconB,pool),{}};
        scene.layers.push_back(second);
        QTemporaryDir outDir;
        BatchExportPlan plan;
        plan.outputDir=outDir.path();
        plan.prefix=QStringLiteral("app_");
        plan.suffix=QStringLiteral("_v1");
        plan.format=QStringLiteral("png");
        plan.trimTransparent=true;
        plan.scales={1.,2.};
        plan.items={{scene.layers[0].id(),QStringLiteral("Icon"),false},{scene.layers[1].id(),QStringLiteral("Icon"),false}};
        int progressTicks=0;
        const auto res=executeBatchExport(scene,plan,[&](int,int,const QString &){++progressTicks;});
        QCOMPARE(res.exportedFiles,4);
        QCOMPARE(res.writtenPaths.size(),4);
        QVERIFY(progressTicks>=4);
        // Check exact trimmed dimensions & deduplication of identical layer names.
        QImage a1(outDir.filePath(QStringLiteral("app_Icon_v1@1x.png")));
        QImage a2(outDir.filePath(QStringLiteral("app_Icon_v1@2x.png")));
        QImage b1(outDir.filePath(QStringLiteral("app_Icon_v1@1x-2.png")));
        QImage b2(outDir.filePath(QStringLiteral("app_Icon_v1@2x-2.png")));
        QCOMPARE(a1.size(),QSize(20,20));
        QCOMPARE(a2.size(),QSize(40,40));
        QCOMPARE(b1.size(),QSize(20,30));
        QCOMPARE(b2.size(),QSize(40,60));
        // WebP batch export check when plugin is available.
        if(supportsWebpExport()){
            QTemporaryDir webpDir;
            BatchExportPlan wp=plan;wp.outputDir=webpDir.path();wp.format=QStringLiteral("webp");wp.scales={1.};wp.items={plan.items[0]};
            const auto wr=executeBatchExport(scene,wp);
            QCOMPARE(wr.exportedFiles,1);
            QCOMPARE(QImage(wr.writtenPaths.front()).size(),QSize(20,20));
        }
    }
    void liquifyPushBloatPuckerReconstructAndSelection() {
        auto pool=std::make_shared<PagePool>();
        QImage base(80,80,QImage::Format_RGBA8888);
        for(int y=0;y<80;++y)for(int x=0;x<80;++x)base.setPixelColor(x,y,x<40?QColor(220,30,30,255):QColor(30,60,220,255));
        const auto src=TiledImage::fromImage(base,pool);
        // 1. Forward warp (Push) moves red across seam into blue half, respecting selection.
        LiquifyField field({80,80});
        field.stroke(LiquifyTool::Push,{32,40},{56,40},28,0.9,0.5);
        QVERIFY(field.isModified());
        const Selection sel(20,20,44,40);
        const auto pushed=field.apply(src,sel,QTransform());
        QVERIFY(pushed.pixel(44,40).red()>140);
        QCOMPARE(pushed.pixel(44,70),QColor(30,60,220,255)); // Outside selection untouched
        // 2. Reconstruct reduces displacement back toward original; Reset restores exact 0 displacement.
        for(int i=0;i<10;++i)field.stroke(LiquifyTool::Reconstruct,{44,40},{44,40},30,1.,0.5);
        const auto recon=field.apply(src);
        QVERIFY(recon.pixel(44,40).blue()>pushed.pixel(44,40).blue());
        field.reset();
        QVERIFY(!field.isModified());
        QCOMPARE(field.apply(src).pixelHash(),src.pixelHash());
        // 3. Bloat expands a central red disc, Pucker shrinks it.
        QImage dot(80,80,QImage::Format_RGBA8888);dot.fill(QColor(30,60,220,255));
        for(int y=32;y<48;++y)for(int x=32;x<48;++x)dot.setPixelColor(x,y,QColor(220,30,30,255));
        const auto dotSrc=TiledImage::fromImage(dot,pool);
        LiquifyField bloatField({80,80});
        for(int i=0;i<6;++i)bloatField.stroke(LiquifyTool::Bloat,{40,40},{40,40},32,0.8,0.5);
        const auto bloated=bloatField.apply(dotSrc);
        QVERIFY(bloated.pixel(49,40).red()>120); // Red expanded outward
        LiquifyField puckerField({80,80});
        for(int i=0;i<6;++i)puckerField.stroke(LiquifyTool::Pucker,{40,40},{40,40},32,0.8,0.5);
        const auto puckered=puckerField.apply(dotSrc);
        QVERIFY(puckered.pixel(33,40).blue()>120); // Blue pulled inward
    }
    void brushSymmetryVerticalDualRadialAndArtisticProfile() {
        auto pool=std::make_shared<PagePool>();
        QCOMPARE(buildSymmetryTransforms(QStringLiteral("off"),{50,50}).size(),size_t(0));
        QCOMPARE(buildSymmetryTransforms(QStringLiteral("vertical"),{50,50}).size(),size_t(1));
        QCOMPARE(buildSymmetryTransforms(QStringLiteral("horizontal"),{50,50}).size(),size_t(1));
        QCOMPARE(buildSymmetryTransforms(QStringLiteral("dual"),{50,50}).size(),size_t(3));
        QCOMPARE(buildSymmetryTransforms(QStringLiteral("radial"),{50,50},6).size(),size_t(5));
        // 1. Simple BrushStroke with dual symmetry paints all 4 quadrants cleanly.
        TiledImage canvas(100,100,pool);
        BrushSettings bs;bs.diameter=12;bs.hardness=1.;bs.opacity=1.;bs.color=QColor(220,40,40,255);
        bs.symmetryTransforms=buildSymmetryTransforms(QStringLiteral("dual"),{50,50});
        BrushStroke stroke(canvas,bs);
        stroke.append(canvas,{20,25});stroke.append(canvas,{25,25});
        QVERIFY(canvas.pixel(22,25).red()>200);
        QVERIFY(canvas.pixel(78,25).red()>200);
        QVERIFY(canvas.pixel(22,75).red()>200);
        QVERIFY(canvas.pixel(78,75).red()>200);
        QCOMPARE(canvas.pixel(50,50).alpha(),0);
        // 2. ArtisticStroke (MyPaint profile) with vertical symmetry mirrors cleanly.
        TiledImage artCanvas(100,100,pool);
        BrushSettings abs;abs.diameter=14;abs.hardness=1.;abs.opacity=1.;abs.color=QColor(40,80,230,255);
        abs.profile=BrushProfile{};
        abs.symmetryTransforms=buildSymmetryTransforms(QStringLiteral("vertical"),{50,50});
        BrushStroke artStroke(artCanvas,abs);
        artStroke.append(artCanvas,{20,50},1.,.016,{},false);
        artStroke.append(artCanvas,{28,50},1.,.016,{},false);
        artStroke.finish(artCanvas,{28,50},1.,false);
        QVERIFY(artCanvas.pixel(24,50).blue()>180);
        QVERIFY(artCanvas.pixel(76,50).blue()>180);
    }
    void filmGrainVignetteAndThreeStopGradientMap() {
        auto pool=std::make_shared<PagePool>();
        // 1. Monochrome & color film grain noise: deterministic, tile-seamless, preserves alpha.
        QImage gray(64,64,QImage::Format_RGBA8888);gray.fill(QColor(128,128,128,255));
        for(int y=0;y<8;++y)for(int x=0;x<64;++x)gray.setPixelColor(x,y,QColor(0,0,0,0));
        const QJsonObject monoNoise{{QStringLiteral("id"),QStringLiteral("n1")},{QStringLiteral("kind"),QStringLiteral("noise")},{QStringLiteral("enabled"),true},{QStringLiteral("strength"),1.},{QStringLiteral("values"),QJsonObject{{QStringLiteral("amount"),40},{QStringLiteral("size"),2},{QStringLiteral("monochrome"),true}}}};
        const QImage noisy=filterImage(gray,monoNoise);
        QCOMPARE(noisy.pixelColor(10,2).alpha(),0); // Transparent margin untouched
        int varied=0;
        for(int y=16;y<48;++y)for(int x=16;x<48;++x){
            const QColor c=noisy.pixelColor(x,y);
            QCOMPARE(c.red(),c.green());QCOMPARE(c.green(),c.blue());
            if(c.red()!=128)++varied;
        }
        QVERIFY(varied>500);
        // Sub-tile origin matches exact pixels of full-image noise.
        const QImage sub=filterImage(gray.copy(16,16,24,24),monoNoise,QPoint(16,16));
        QCOMPARE(sub,noisy.copy(16,16,24,24));
        // 2. Vignette darkens corners, preserves center, brightens on negative amount, tile-exact.
        QImage flat(80,80,QImage::Format_RGBA8888);flat.fill(QColor(180,180,180,255));
        auto vigScene=blankDocument({80,80},pool);
        vigScene.layers[0].pixels=TiledImage::fromImage(flat,pool);
        const QJsonObject darkVig{{QStringLiteral("id"),QStringLiteral("v1")},{QStringLiteral("kind"),QStringLiteral("vignette")},{QStringLiteral("enabled"),true},{QStringLiteral("strength"),1.},{QStringLiteral("values"),QJsonObject{{QStringLiteral("amount"),80},{QStringLiteral("midpoint"),40},{QStringLiteral("feather"),40},{QStringLiteral("roundness"),50}}}};
        vigScene.layers[0].properties[QStringLiteral("filters")]=QJsonArray{darkVig,monoNoise};
        const QImage vFull=filteredRegion(vigScene.layers[0].pixels,QRect(0,0,80,80),QJsonArray{darkVig});
        QVERIFY(vFull.pixelColor(40,40).red()>=175);
        QVERIFY(vFull.pixelColor(2,2).red()<80);
        const QImage vCornerTile=filteredRegion(vigScene.layers[0].pixels,QRect(0,0,24,24),QJsonArray{darkVig});
        QCOMPARE(vCornerTile,vFull.copy(0,0,24,24));
        // Negative amount brightens corners.
        QJsonObject lightVig=darkVig;auto lv=lightVig.value(QStringLiteral("values")).toObject();lv[QStringLiteral("amount")]=-80;lightVig[QStringLiteral("values")]=lv;
        const QImage vLight=filteredRegion(vigScene.layers[0].pixels,QRect(0,0,80,80),QJsonArray{lightVig});
        QVERIFY(vLight.pixelColor(2,2).red()>220);
        // ProjectStore save + load roundtrips both new filters cleanly.
        QTemporaryDir dir;const auto path=dir.filePath(QStringLiteral("grain-vig.ccompx"));
        ProjectStore::save(path,vigScene);
        const auto reopened=ProjectStore::load(path,pool);
        QCOMPARE(reopened.layers[0].properties.value(QStringLiteral("filters")).toArray().size(),2);
        // 3. 3-stop Gradient Map with midColor and reverse.
        QImage ramp(3,1,QImage::Format_RGBA8888);
        ramp.setPixelColor(0,0,QColor(0,0,0,255));
        ramp.setPixelColor(1,0,QColor(128,128,128,255));
        ramp.setPixelColor(2,0,QColor(255,255,255,255));
        const QJsonObject g3{{QStringLiteral("color"),QStringLiteral("#102030")},{QStringLiteral("midColor"),QStringLiteral("#d07020")},{QStringLiteral("color2"),QStringLiteral("#f0f4fa")}};
        const QImage mapped=adjustImage(ramp,QStringLiteral("gradientMap"),g3);
        QCOMPARE(mapped.pixelColor(0,0),QColor(0x10,0x20,0x30,255));
        QVERIFY(std::abs(mapped.pixelColor(1,0).red()-0xd0)<=2&&std::abs(mapped.pixelColor(1,0).green()-0x70)<=2);
        QCOMPARE(mapped.pixelColor(2,0),QColor(0xf0,0xf4,0xfa,255));
        QJsonObject gRev=g3;gRev[QStringLiteral("reverse")]=true;
        const QImage revMapped=adjustImage(ramp,QStringLiteral("gradientMap"),gRev);
        QCOMPARE(revMapped.pixelColor(0,0),QColor(0xf0,0xf4,0xfa,255));
        QCOMPARE(revMapped.pixelColor(2,0),QColor(0x10,0x20,0x30,255));
    }
    void guideLayoutGeneratesColumnsRowsMarginsAndDedups() {
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({1000,600},pool);
        GuideLayoutOptions opts;opts.columns=3;opts.rows=2;opts.gutterX=20;opts.gutterY=20;opts.marginLeft=40;opts.marginRight=40;opts.marginTop=30;opts.marginBottom=30;opts.clearExisting=true;
        const int added=applyGuideLayout(scene,opts);
        // Columns: 2 margins (40,960) + 4 inner gutter edges = 6 vertical; Rows: 2 margins (30,570) + 2 inner gutter edges = 4 horizontal => 10 guides.
        QCOMPARE(added,10);
        QCOMPARE(scene.properties.value(QStringLiteral("guides")).toArray().size(),10);
        QVERIFY(rulerSettings(scene).value(QStringLiteral("guidesVisible")).toBool());
        // Re-running without clearExisting deduplicates identical positions (adds 0).
        opts.clearExisting=false;
        QCOMPARE(applyGuideLayout(scene,opts),0);
        // Locked guides reject layout generation.
        guideCommand(scene,QStringLiteral("lockGuides"));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,applyGuideLayout(scene,opts));
    }
    void refineSelectionEdgeAndDecontaminateColors() {
        auto pool=std::make_shared<PagePool>();
        const Selection rectSel(QRect(20,20,40,40));
        RefineEdgeOptions opt;
        opt.smooth=2;opt.feather=4.;opt.shiftEdge=25;opt.contrast=20;
        const Selection refined=refineSelectionMask(rectSel,{100,100},opt,pool);
        QVERIFY(!refined.isEmpty());
        const QImage reg=refined.region(QRect(0,0,100,100));
        // Interior stays solidly selected; expanded & feathered boundary has soft alpha.
        QCOMPARE(qAlpha(reg.pixel(40,40)),255);
        QVERIFY(qAlpha(reg.pixel(17,40))>0&&qAlpha(reg.pixel(17,40))<255);
        QCOMPARE(qAlpha(reg.pixel(2,2)),0);
        // Decontaminate removes green fringe on semi-transparent boundary pixels next to red interior.
        QImage src(60,60,QImage::Format_RGBA8888);
        src.fill(QColor(30,220,30,255));
        QImage mask(60,60,QImage::Format_Grayscale8);
        mask.fill(0);
        for(int y=15;y<45;++y)for(int x=15;x<45;++x){
            const bool border=(x==15||x==44||y==15||y==44);
            mask.scanLine(y)[x]=border?110:255;
            src.setPixelColor(x,y,border?QColor(40,210,40,255):QColor(225,25,25,255));
        }
        const QImage cleaned=decontaminateEdgePixels(src,mask,100);
        const QColor fringe=cleaned.pixelColor(15,30);
        QVERIFY(fringe.red()>140&&fringe.green()<110);
        // Solid interior pixel stays untouched.
        QCOMPARE(cleaned.pixelColor(30,30),QColor(225,25,25,255));
    }
    void contentAwareFillReconstructsHoleAndPreservesOutside() {
        auto pool=std::make_shared<PagePool>();
        QImage img(128,128,QImage::Format_RGBA8888);
        img.fill(QColor(80,150,210,255));
        // Put a contrasting red blemish in the center (54..74, 54..74).
        for(int y=54;y<74;++y)for(int x=54;x<74;++x)img.setPixelColor(x,y,QColor(230,30,30,255));
        const TiledImage src=TiledImage::fromImage(img,pool);
        const Selection hole(QRect(54,54,20,20));
        const TiledImage filled=contentAwareFill(src,hole,QTransform());
        const QImage out=filled.region(QRect(0,0,128,128));
        // Center of hole should now match surrounding blue-sky color closely.
        const QColor mid=out.pixelColor(64,64);
        QVERIFY(std::abs(mid.red()-80)<25&&std::abs(mid.green()-150)<25&&std::abs(mid.blue()-210)<25);
        // Pixels outside selection remain 100% byte-identical.
        QCOMPARE(out.pixelColor(10,10),QColor(80,150,210,255));
        QCOMPARE(out.pixelColor(53,64),QColor(80,150,210,255));
    }
    void hslMixerEightColorBandsAndPersistence() {
        QImage swatches(3,1,QImage::Format_RGBA8888);
        swatches.setPixelColor(0,0,QColor(220,40,40,255));   // Pure Red (0 deg)
        swatches.setPixelColor(1,0,QColor(40,80,220,255));   // Pure Blue (~226 deg)
        swatches.setPixelColor(2,0,QColor(128,128,128,255)); // Neutral gray
        QJsonObject bands;
        bands[QStringLiteral("red")]=QJsonArray{60,-20,25};  // Shift red toward yellow & brighten
        const QImage out=adjustImage(swatches,QStringLiteral("hslMixer"),QJsonObject{{QStringLiteral("bands"),bands}});
        // Red pixel shifted toward yellow (green increases strongly).
        QVERIFY(out.pixelColor(0,0).green()>140);
        // Blue pixel and neutral gray stay untouched!
        QCOMPARE(out.pixelColor(1,0),QColor(40,80,220,255));
        QCOMPARE(out.pixelColor(2,0),QColor(128,128,128,255));
        // Roundtrip persistence as an adjustment layer in .ccompx.
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({64,64},pool);
        Layer adj{baseLayer(QStringLiteral("adjustment"),QStringLiteral("8色 HSL 混色器")),{},{}};
        adj.properties[QStringLiteral("adjustment")]=QJsonObject{{QStringLiteral("kind"),QStringLiteral("hslMixer")},{QStringLiteral("values"),QJsonObject{{QStringLiteral("bands"),bands}}}};
        scene.layers.push_back(adj);
        QTemporaryDir dir;const auto path=dir.filePath(QStringLiteral("hsl-mixer.ccompx"));
        ProjectStore::save(path,scene);
        const auto loaded=ProjectStore::load(path,pool);
        QCOMPARE(loaded.layers.back().properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("kind")).toString(),QStringLiteral("hslMixer"));
        QCOMPARE(loaded.layers.back().properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("values")).toObject().value(QStringLiteral("bands")).toObject().value(QStringLiteral("red")).toArray()[0].toDouble(),60.);
    }
    void straightenAndPerspectiveCropTransformAccurately() {
        // Horizontal tilt +5 deg -> correction -5 deg; near-vertical 94 deg -> correction -4 deg.
        const double angleFiveRad=5.0*3.14159265358979323846/180.0;
        const double corr5=computeStraightenAngle(QPointF(0,0),QPointF(100.0*std::cos(angleFiveRad),100.0*std::sin(angleFiveRad)));
        QVERIFY(std::abs(corr5-(-5.0))<1e-3);
        const double angleNinetyFourRad=94.0*3.14159265358979323846/180.0;
        const double corr94=computeStraightenAngle(QPointF(0,0),QPointF(100.0*std::cos(angleNinetyFourRad),100.0*std::sin(angleNinetyFourRad)));
        QVERIFY(std::abs(corr94-(-4.0))<1e-3);
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({200,100},pool);
        QImage img(200,100,QImage::Format_RGBA8888);img.fill(QColor(60,130,210,255));
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        const auto straightened=straightenAndCropCanvas(scene,-5.,pool);
        const QSize expSz=inscribedRotatedSize({200,100},-5.);
        QCOMPARE(straightened.size(),expSz);
        // Zero transparent corners after inscribed crop.
        const QImage stImg=straightened.layers[0].pixels.region(QRect({},expSz));
        QCOMPARE(stImg.pixelColor(0,0).alpha(),255);
        QCOMPARE(stImg.pixelColor(expSz.width()-1,expSz.height()-1).alpha(),255);
        // Perspective crop warps an inner trapezoid cleanly into a rectangle.
        const std::array<QPointF,4> quad{QPointF(20,15),QPointF(180,25),QPointF(170,85),QPointF(30,90)};
        const auto persp=perspectiveCropCanvas(scene,quad,pool);
        QVERIFY(persp.size().width()>130&&persp.size().width()<170);
        QVERIFY(persp.size().height()>55&&persp.size().height()<80);
        QCOMPARE(persp.layers[0].pixels.pixel(persp.size().width()/2,persp.size().height()/2),QColor(60,130,210,255));
    }
    void frequencySeparationReconstructsOriginalAccurately() {
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({80,80},pool);
        QImage img(80,80,QImage::Format_RGBA8888);
        for(int y=0;y<80;++y)for(int x=0;x<80;++x){
            const int checker=((x/4+y/4)&1)?24:-24;
            img.setPixelColor(x,y,QColor(std::clamp(120+x+checker,0,255),std::clamp(110+y/2+checker,0,255),std::clamp(150-x/2+checker,0,255),255));
        }
        scene.layers[0].pixels=TiledImage::fromImage(img,pool);
        const QImage before=compositor::render(scene,QRect(0,0,80,80));
        const Snapshot separated=buildFrequencySeparation(scene,4.0,pool);
        QCOMPARE(int(separated.layers.size()),4); // original (hidden) + low + high + group
        QVERIFY(!separated.layers.front().properties.value(QStringLiteral("visible")).toBool(true));
        const QImage after=compositor::render(separated,QRect(0,0,80,80));
        int maxDiff=0;
        for(int y=8;y<72;++y)for(int x=8;x<72;++x){
            const QColor a=before.pixelColor(x,y),b=after.pixelColor(x,y);
            maxDiff=std::max({maxDiff,std::abs(a.red()-b.red()),std::abs(a.green()-b.green()),std::abs(a.blue()-b.blue())});
        }
        QVERIFY2(maxDiff<=3,qPrintable(QStringLiteral("Frequency separation reconstruction diff too large: %1").arg(maxDiff)));
        scene.layers.front().properties[QStringLiteral("opacity")]=.5;
        const auto half=buildFrequencySeparation(scene,4.,pool);
        QCOMPARE(compositor::render(half,{0,0,80,80}).pixelColor(40,40).alpha(),
                 compositor::render(scene,{0,0,80,80}).pixelColor(40,40).alpha());
    }
    void autoColorAndWhiteBalanceNeutralizeCast() {
        // Low-contrast cool-tinted image (range 60..190, blue cast)
        QImage img(64,64,QImage::Format_RGBA8888);
        for(int y=0;y<64;++y)for(int x=0;x<64;++x){
            const int v=60+(x*120)/63;
            img.setPixelColor(x,y,QColor(std::max(0,v-18),v,std::min(255,v+28),255));
        }
        const auto a=analyzeAutoColor(img);
        QVERIFY(a.black>=50&&a.black<=70);
        QVERIFY(a.white>=170&&a.white<=200);
        QVERIFY(a.temperature>20.);
        const QImage balanced=adjustImage(img,QStringLiteral("whiteBalance"),QJsonObject{{QStringLiteral("temperature"),a.temperature},{QStringLiteral("tint"),a.tint}});
        const QColor before=img.pixelColor(32,32),after=balanced.pixelColor(32,32);
        QVERIFY(std::abs(after.red()-after.blue())<std::abs(before.red()-before.blue()));
    }
    void colorGradingThreeWayWheelsAndPersistence() {
        QImage ramp(3,1,QImage::Format_RGBA8888);
        ramp.setPixelColor(0,0,QColor(45,45,45,255));    // Shadow
        ramp.setPixelColor(1,0,QColor(128,128,128,255)); // Midtone
        ramp.setPixelColor(2,0,QColor(215,215,215,255)); // Highlight
        // Classic teal shadows (200 deg, sat 80) + warm orange highlights (35 deg, sat 80).
        QJsonObject wheels;
        wheels[QStringLiteral("shadows")]=QJsonArray{200,80,0};
        wheels[QStringLiteral("midtones")]=QJsonArray{0,0,0};
        wheels[QStringLiteral("highlights")]=QJsonArray{35,80,0};
        const QJsonObject vals{{QStringLiteral("blending"),30},{QStringLiteral("balance"),0},{QStringLiteral("wheels"),wheels}};
        const QImage out=adjustImage(ramp,QStringLiteral("colorGrading"),vals);
        QVERIFY(out.pixelColor(0,0).blue()>out.pixelColor(0,0).red()+15);
        QVERIFY(out.pixelColor(2,0).red()>out.pixelColor(2,0).blue()+15);
        // Persistence roundtrip in .ccompx.
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({32,32},pool);
        Layer adj{baseLayer(QStringLiteral("adjustment"),QStringLiteral("色彩分级")),{},{}};
        adj.properties[QStringLiteral("adjustment")]=QJsonObject{{QStringLiteral("kind"),QStringLiteral("colorGrading")},{QStringLiteral("values"),vals}};
        scene.layers.push_back(adj);
        QTemporaryDir dir;const auto path=dir.filePath(QStringLiteral("grading.ccompx"));
        ProjectStore::save(path,scene);
        const auto loaded=ProjectStore::load(path,pool);
        QCOMPARE(loaded.layers.back().properties.value(QStringLiteral("adjustment")).toObject().value(QStringLiteral("kind")).toString(),QStringLiteral("colorGrading"));
    }
    void textWarpRendersNonDestructivelyAndPersists() {
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({320,180},pool);
        Layer txt{baseLayer(QStringLiteral("text"),QStringLiteral("标题")),{},{}};
        txt.properties[QStringLiteral("text")]=QStringLiteral("PRISM");
        txt.properties[QStringLiteral("font")]=QStringLiteral("Microsoft YaHei");
        txt.properties[QStringLiteral("bold")]=false;
        txt.properties[QStringLiteral("fontSize")]=48;
        txt.properties[QStringLiteral("color")]=QStringLiteral("#ffffff");
        txt.properties[QStringLiteral("x")]=40;txt.properties[QStringLiteral("y")]=60;
        txt.properties[QStringLiteral("textWarp")]=QJsonObject{{QStringLiteral("style"),QStringLiteral("arch")},{QStringLiteral("bend"),60},{QStringLiteral("horizontal"),0},{QStringLiteral("vertical"),0}};
        scene.layers.push_back(txt);
        // Text remains editable string and roundtrips cleanly in .ccompx.
        QTemporaryDir dir;const auto path=dir.filePath(QStringLiteral("text-warp.ccompx"));
        ProjectStore::save(path,scene);
        const auto loaded=ProjectStore::load(path,pool);
        QCOMPARE(loaded.layers.back().properties.value(QStringLiteral("text")).toString(),QStringLiteral("PRISM"));
        QCOMPARE(loaded.layers.back().properties.value(QStringLiteral("textWarp")).toObject().value(QStringLiteral("style")).toString(),QStringLiteral("arch"));
        QCOMPARE(loaded.layers.back().properties.value(QStringLiteral("textWarp")).toObject().value(QStringLiteral("bend")).toDouble(),60.);
    }
    void batchDoesNotReplaceExistingOrLateFiles(){
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({32,32},pool);
        scene.layers.front().pixels.setPixel(3,4,Qt::red);
        QTemporaryDir dir;QVERIFY(dir.isValid());
        BatchExportPlan plan;plan.outputDir=dir.path();plan.scales={1.};
        plan.items={{scene.activeId(),QStringLiteral("icon"),false}};
        const auto seed=[&](const QString &name){
            QFile file(dir.filePath(name));QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::NewOnly));
            QCOMPARE(file.write("original"),qint64(8));
        };
        seed(QStringLiteral("icon.png"));
        const auto output=executeBatchExport(scene,plan,[&](int done,int,const QString &name){if(!done)seed(name);});
        QCOMPARE(output.exportedFiles,1);
        QCOMPARE(QFileInfo(output.writtenPaths.first()).fileName(),QStringLiteral("icon-3.png"));
        for(const auto &name:{QStringLiteral("icon.png"),QStringLiteral("icon-2.png")}){
            QFile file(dir.filePath(name));QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),QByteArray("original"));
        }
    }
    void saveProtectsLoadedVersionAndLegacyCapabilities(){
        auto pool=std::make_shared<PagePool>();
        auto state=blankDocument({12,12},pool);
        QTemporaryDir dir;QVERIFY(dir.isValid());
        const auto path=dir.filePath(QStringLiteral("version.ccompx"));
        ProjectStore::save(path,state);
        const auto version=ProjectStore::diskVersion(path);
        auto external=state;external.layers[0].pixels.setPixel(1,1,Qt::blue);
        ProjectStore::save(path,external);
        auto ticket=ProjectStore::beginWrite(path);ticket.protectDestination(path,version);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,ProjectStore::save(path,state,false,{},ticket));
        QCOMPARE(ProjectStore::load(path,pool).layers[0].pixels.pixel(1,1),QColor(Qt::blue));
        state.layers[0].properties[QStringLiteral("blend")]=QStringLiteral("linear-light");
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,ProjectStore::save(dir.filePath(QStringLiteral("old.ccomp")),state,true));
    }
    void selectionMasksTrackGeometryAndExactSamples(){
        auto pool=std::make_shared<PagePool>();auto scene=blankDocument({4096,64},pool);
        scene.layers[0].pixels.setPixel(100,8,Qt::green);
        ColorRangeOptions options;options.samples={Qt::green};options.fuzziness=0;
        const auto range=colorRangeSelection(scene,options,pool);
        QCOMPARE(range.region({100,8,1,1}).pixelColor(0,0).alpha(),255);
        scene.properties[QStringLiteral("savedSelections")]=QJsonArray{encodeSavedSelection(QStringLiteral("A"),Selection(40,30,15,16))};
        const auto saved=[&](const Snapshot &state){
            return decodeSavedSelection(state.properties.value(QStringLiteral("savedSelections")).toArray().first().toObject(),pool).bounds();
        };
        QCOMPARE(saved(cropCanvas(scene,{20,10,95,50})),QRect(20,20,15,16));
        QCOMPARE(saved(resizeImage(scene,{8192,128},300,QStringLiteral("bilinear"))),QRect(80,60,30,32));
    }
    void damagedJournalUsesIndependentReceipt(){
        QTemporaryDir dir;QVERIFY(dir.isValid());
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({32,32},pool);
        Document doc(state);
        {
            RecoveryStore store(dir.path());
            for(auto c:{Qt::red,Qt::green}){
                state.layers[0].pixels.setPixel(0,0,c);store.checkpoint(doc.id(),state,store.epoch(doc.id()));
            }
        }
        QDirIterator journals(dir.path(),{QStringLiteral("*.journal")},QDir::Files,QDirIterator::Subdirectories);
        QVERIFY(journals.hasNext());QFile file(journals.next());QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.close();
        RecoveryStore store(dir.path());const auto candidates=store.candidates();
        QCOMPARE(candidates.size(),size_t(1));const auto recovered=store.recover(candidates.front(),pool);
        QCOMPARE(recovered.layers[0].pixels.pixel(0,0),QColor(Qt::green));
        store.releaseRecovered(candidates.front(),false);
        QFile backup(file.fileName()+QStringLiteral(".receipt"));QVERIFY(backup.open(QIODevice::WriteOnly|QIODevice::Truncate));backup.close();
        const auto uncertain=store.candidates();QCOMPARE(uncertain.size(),size_t(2));
        store.recover(uncertain.front(),pool);store.releaseRecovered(uncertain.front(),true);
        QCOMPARE(store.candidates().size(),size_t(1));
    }
    void saveAndLoadNamedSelectionRoundtripsInProject() {
        auto pool=std::make_shared<PagePool>();
        auto scene=blankDocument({120,120},pool);
        const Selection orig(QRect(25,30,45,50));
        const QJsonObject encoded=encodeSavedSelection(QStringLiteral("主体选区"),orig);
        scene.properties[QStringLiteral("savedSelections")]=QJsonArray{encoded};
        QTemporaryDir dir;const auto path=dir.filePath(QStringLiteral("saved-sel.ccompx"));
        ProjectStore::save(path,scene);
        const auto loaded=ProjectStore::load(path,pool);
        const auto arr=loaded.properties.value(QStringLiteral("savedSelections")).toArray();
        QCOMPARE(arr.size(),1);
        const Selection decoded=decodeSavedSelection(arr[0].toObject(),pool);
        QCOMPARE(decoded.bounds(),QRect(25,30,45,50));
        const QImage reg=decoded.region(QRect(0,0,120,120));
        QCOMPARE(qAlpha(reg.pixel(40,50)),255);
        QCOMPARE(qAlpha(reg.pixel(5,5)),0);
    }
};
QTEST_GUILESS_MAIN(CoreTests)
#include "core-tests.moc"
