#include "ui/canvas-view.h"
#include "render/gpu-compositor.h"
#include "render/compositor.h"
#include <QJsonArray>
#include <QApplication>
#include <QWindow>
#include <QTemporaryDir>
#include <QWheelEvent>
#include <QtTest>

using namespace compositor;
static QString s(const char *v){return QString::fromLatin1(v);}
class GpuGuiTests : public QObject {
    Q_OBJECT
    std::shared_ptr<Document> document(){
        auto pool=std::make_shared<PagePool>();auto snapshot=blankDocument({256,192},pool);snapshot.layers.clear();
        for(int i=0;i<4;++i){QImage image(256,192,QImage::Format_RGBA8888);quint32 seed=quint32(317+i);for(int y=0;y<192;++y)for(int x=0;x<256;++x){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;image.setPixelColor(x,y,QColor(int(seed&255),int((seed>>8)&255),int((seed>>16)&255),int(seed>>24)));}Layer layer{baseLayer(s("raster"),QString::number(i)),TiledImage::fromImage(image,pool),{}};layer.properties[s("blend")]=i%2?s("soft-light"):s("source-over");layer.properties[s("opacity")]=.85;snapshot.layers.push_back(layer);}snapshot.properties[s("activeId")]=snapshot.layers.back().id();return std::make_shared<Document>(snapshot);
    }
    void prepare(CanvasView &view){view.resize(640,480);view.tool=s("hand");view.show();QVERIFY(QTest::qWaitForWindowExposed(&view));QCOMPARE(view.windowHandle()->surfaceType(),QSurface::RasterSurface);view.actualSize();}
    void compare(CanvasView &gpu,CanvasView &cpu,int tolerance=2){
        static int comparison=0;++comparison;gpu.update();cpu.update();QTRY_VERIFY_WITH_TIMEOUT(!gpu.interacting()&&!cpu.interacting()&&gpu.effectsReady()&&cpu.effectsReady(),5000);const auto a=gpu.grab().toImage().convertToFormat(QImage::Format_RGB32),e=cpu.grab().toImage().convertToFormat(QImage::Format_RGB32);QCOMPARE(a.size(),e.size());int max=0;for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x){const auto ap=a.pixel(x,y),ep=e.pixel(x,y);max=std::max({max,std::abs(qRed(ap)-qRed(ep)),std::abs(qGreen(ap)-qGreen(ep)),std::abs(qBlue(ap)-qBlue(ep))});}const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){a.save(evidence+QStringLiteral("/gpu-canvas-%1.png").arg(comparison));e.save(evidence+QStringLiteral("/cpu-canvas-%1.png").arg(comparison));}qInfo()<<comparison<<gpu.renderBackend()<<max;QVERIFY2(max<=tolerance,qPrintable(QStringLiteral("Presented RGB maximum error: %1").arg(max)));
    }
private slots:
    void blurPreviewsMatchCpu(){
        for(const auto &kind:{s("gaussian"),s("box")}){auto doc=document();doc->edit(s("Blur"),[&](Snapshot &state){state.properties[s("width")]=300;state.properties[s("height")]=220;state.layers.back().properties[s("x")]=7;state.layers.back().properties[s("y")]=9;state.layers.back().properties[s("filters")]=QJsonArray{QJsonObject{{s("kind"),kind},{s("enabled"),true},{s("strength"),.73},{s("values"),QJsonObject{{s("radius"),3.2}}}}};});QVERIFY(GpuCompositor::supports(doc->snapshot()));CanvasView gpu(doc);prepare(gpu);qputenv("COMPOSITOR_DISABLE_GPU","1");CanvasView cpu(doc);qunsetenv("COMPOSITOR_DISABLE_GPU");prepare(cpu);compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),gpu.devicePixelRatioF()==1?s("gpu"):s("cpu-presented"));}
    }
    void scaledAndHighDpiPresentation(){
        auto doc=document();CanvasView gpu(doc);prepare(gpu);qputenv("COMPOSITOR_DISABLE_GPU","1");CanvasView cpu(doc);qunsetenv("COMPOSITOR_DISABLE_GPU");prepare(cpu);
        for(double zoom:{.5,.75,1.,1.25,1.5,2.}){gpu.setZoom(zoom,{311.3,217.7});cpu.setZoom(zoom,{311.3,217.7});compare(gpu,cpu,5);const auto pan=-gpu.documentPoint(QPointF())*gpu.zoom()*gpu.devicePixelRatioF();const bool aligned=std::abs(pan.x()-std::round(pan.x()))<1e-6&&std::abs(pan.y()-std::round(pan.y()))<1e-6;QCOMPARE(gpu.renderBackend(),gpu.devicePixelRatioF()==1||aligned?s("gpu"):s("cpu-presented"));}gpu.actualSize();cpu.actualSize();const auto anchor=-gpu.documentPoint(QPointF())*3;gpu.setZoom(1.5,anchor);cpu.setZoom(1.5,anchor);compare(gpu,cpu,5);QCOMPARE(gpu.renderBackend(),s("gpu"));
    }
    void adjustmentPreviewsMatchCpu(){
        for(const auto &kind:{s("brightness"),s("curves"),s("hue")}){
            auto doc=document();doc->edit(s("Adjustment"),[&](Snapshot &state){Layer layer{baseLayer(s("adjustment"),kind),{},{}};QJsonObject values;if(kind==s("brightness"))values={{s("brightness"),25},{s("contrast"),18}};if(kind==s("hue"))values={{s("hue"),37},{s("saturation"),22},{s("lightness"),-13}};if(kind==s("curves"))values={{s("amount"),0},{s("points"),QJsonObject{{s("rgb"),QJsonArray{QJsonArray{0,0},QJsonArray{80,105},QJsonArray{255,255}}},{s("red"),QJsonArray{QJsonArray{0,4},QJsonArray{255,240}}}}}};layer.properties[s("adjustment")]=QJsonObject{{s("kind"),kind},{s("values"),values}};layer.properties[s("opacity")]=.7;state.layers.push_back(layer);});
            QVERIFY(GpuCompositor::supports(doc->snapshot()));CanvasView gpu(doc);prepare(gpu);qputenv("COMPOSITOR_DISABLE_GPU","1");CanvasView cpu(doc);qunsetenv("COMPOSITOR_DISABLE_GPU");prepare(cpu);compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),gpu.devicePixelRatioF()==1?s("gpu"):s("cpu-presented"));
        }
    }
    void maskAndRotation(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({256,192},pool);
        auto &layer=state.layers.front();
        QImage image(120,90,QImage::Format_RGBA8888);image.fill(Qt::blue);
        layer.pixels=TiledImage::fromImage(image,pool);
        image.fill(Qt::black);QPainter painter(&image);painter.fillRect(8,6,61,59,Qt::white);painter.end();
        layer.mask=TiledImage::fromImage(image,pool);
        layer.properties[s("mask")]=QJsonObject{{s("x"),0},{s("y"),0},{s("scale"),1},{s("rotation"),0},
            {s("density"),1},{s("feather"),0},{s("defaultColor"),0},{s("enabled"),true},{s("linked"),false}};
        auto doc=std::make_shared<Document>(state);
        CanvasView gpu(doc);prepare(gpu);qputenv("COMPOSITOR_DISABLE_GPU","1");CanvasView cpu(doc);qunsetenv("COMPOSITOR_DISABLE_GPU");prepare(cpu);
        compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),s("gpu"));
        for(double zoom:{.5,1.5,2.}){
            gpu.setZoom(zoom,{320,240});cpu.setZoom(zoom,{320,240});compare(gpu,cpu,5);
            QCOMPARE(gpu.renderBackend(),s("gpu"));
        }
        gpu.actualSize();cpu.actualSize();
        doc->edit(s("Quarter turn"),[](Snapshot &snap){auto &p=snap.layers.front().properties;p[s("x")]=90;p[s("rotation")]=90;});
        compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),s("gpu"));
    }
    void incrementalNativePatch(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({300,200},pool);
        QImage patch(50,45,QImage::Format_RGBA8888);patch.fill(Qt::red);
        state.layers.push_back({baseLayer(s("raster"),s("patch")),TiledImage::fromImage(patch,pool),{}});
        auto doc=std::make_shared<Document>(state);CanvasView gpu(doc);prepare(gpu);QTRY_COMPARE(gpu.renderBackend(),s("gpu"));
        qputenv("COMPOSITOR_DISABLE_GPU","1");CanvasView cpu(doc);qunsetenv("COMPOSITOR_DISABLE_GPU");prepare(cpu);
        compare(gpu,cpu);doc->edit(s("Move"),[](Snapshot &next){next.layers.back().properties[QStringLiteral("x")]=30;});
        compare(gpu,cpu);auto damage=gpu.findChild<QWidget *>(s("native-gpu-surface"))->property("gpuDamage").toRect();
        QVERIFY(!damage.isEmpty()&&damage.width()<100);QVERIFY(doc->undo());compare(gpu,cpu);
    }
    void hardwarePresentationFallbackAndOwnership(){
        QCOMPARE(QGuiApplication::platformName(),s("windows"));QCOMPARE(GpuCompositor::allocatedBytes(),qint64(0));
        {auto doc=document();CanvasView gpu(doc);prepare(gpu);QTRY_COMPARE(gpu.renderBackend(),s("gpu"));
            qputenv("COMPOSITOR_DISABLE_GPU","1");CanvasView cpu(doc);qunsetenv("COMPOSITOR_DISABLE_GPU");prepare(cpu);QCOMPARE(cpu.renderBackend(),s("cpu"));compare(gpu,cpu);
            QVERIFY(GpuCompositor::allocatedBytes()>0);
            QVERIFY(gpu.releaseGpuCache());
            QCOMPARE(GpuCompositor::allocatedBytes(),qint64(0));
            doc->edit(s("Pixel COW"),[](Snapshot &snapshot){snapshot.layers.back().pixels.setPixel(71,81,Qt::red);});compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),s("gpu"));
            doc->edit(s("Unsupported transform"),[](Snapshot &snapshot){snapshot.layers.back().properties[s("rotation")]=17;});compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),s("cpu-presented"));QVERIFY(doc->undo());compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),s("gpu"));
            gpu.fit();cpu.fit();compare(gpu,cpu,5);{const auto fitPan=-gpu.documentPoint(QPointF())*gpu.zoom()*gpu.devicePixelRatioF();const bool fitAligned=std::abs(fitPan.x()-std::round(fitPan.x()))<1e-6&&std::abs(fitPan.y()-std::round(fitPan.y()))<1e-6;QCOMPARE(gpu.renderBackend(),gpu.devicePixelRatioF()==1||fitAligned?s("gpu"):s("cpu-presented"));}gpu.actualSize();cpu.actualSize();compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),s("gpu"));
            gpu.hide();cpu.hide();QTest::qWait(20);gpu.show();cpu.show();compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),s("gpu"));
            QWidget other;other.resize(640,480);gpu.setParent(&other);gpu.show();other.show();QVERIFY(QTest::qWaitForWindowExposed(&other));gpu.update();QTRY_COMPARE(gpu.renderBackend(),s("gpu"));compare(gpu,cpu);gpu.setParent(nullptr);gpu.show();QTest::qWait(30);
        }
        QCOMPARE(GpuCompositor::allocatedBytes(),qint64(0));
        for(int i=0;i<4;++i){auto doc=document();{CanvasView first(doc),second(doc);prepare(first);prepare(second);QTRY_COMPARE(first.renderBackend(),s("gpu"));QTRY_COMPARE(second.renderBackend(),s("gpu"));QVERIFY(GpuCompositor::allocatedBytes()>0);}QCOMPARE(GpuCompositor::allocatedBytes(),qint64(0));}
    }
};
QTEST_MAIN(GpuGuiTests)
#include "gpu-gui-tests.moc"
