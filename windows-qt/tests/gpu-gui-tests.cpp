#include "ui/canvas-view.h"
#include "render/gpu-compositor.h"
#include "render/compositor.h"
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
    void prepare(CanvasView &view){view.resize(640,480);view.tool=s("brush");view.show();QVERIFY(QTest::qWaitForWindowExposed(&view));QCOMPARE(view.windowHandle()->surfaceType(),QSurface::RasterSurface);view.actualSize();}
    void compare(CanvasView &gpu,CanvasView &cpu){
        static int comparison=0;++comparison;gpu.update();cpu.update();QTest::qWait(40);const auto a=gpu.grab().toImage().convertToFormat(QImage::Format_RGB32),e=cpu.grab().toImage().convertToFormat(QImage::Format_RGB32);QCOMPARE(a.size(),e.size());int max=0;for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x){const auto ap=a.pixel(x,y),ep=e.pixel(x,y);max=std::max({max,std::abs(qRed(ap)-qRed(ep)),std::abs(qGreen(ap)-qGreen(ep)),std::abs(qBlue(ap)-qBlue(ep))});}const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty()){a.save(evidence+QStringLiteral("/gpu-canvas-%1.png").arg(comparison));e.save(evidence+QStringLiteral("/cpu-canvas-%1.png").arg(comparison));}qInfo()<<comparison<<gpu.renderBackend()<<max;QVERIFY2(max<=2,qPrintable(QStringLiteral("Presented RGB maximum error: %1").arg(max)));
    }
private slots:
    void hardwarePresentationFallbackAndOwnership(){
        QCOMPARE(QGuiApplication::platformName(),s("windows"));QCOMPARE(GpuCompositor::allocatedBytes(),qint64(0));
        {auto doc=document();CanvasView gpu(doc);prepare(gpu);QTRY_COMPARE(gpu.renderBackend(),gpu.devicePixelRatioF()==1?s("gpu"):s("cpu-presented"));
            qputenv("COMPOSITOR_DISABLE_GPU","1");CanvasView cpu(doc);qunsetenv("COMPOSITOR_DISABLE_GPU");prepare(cpu);QCOMPARE(cpu.renderBackend(),s("cpu"));compare(gpu,cpu);
            doc->edit(s("Pixel COW"),[](Snapshot &snapshot){snapshot.layers.back().pixels.setPixel(71,81,Qt::red);});compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),gpu.devicePixelRatioF()==1?s("gpu"):s("cpu-presented"));
            doc->edit(s("Unsupported transform"),[](Snapshot &snapshot){snapshot.layers.back().properties[s("rotation")]=17;});compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),s("cpu-presented"));QVERIFY(doc->undo());compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),gpu.devicePixelRatioF()==1?s("gpu"):s("cpu-presented"));
            gpu.fit();cpu.fit();compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),s("cpu-presented"));gpu.actualSize();cpu.actualSize();compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),gpu.devicePixelRatioF()==1?s("gpu"):s("cpu-presented"));
            gpu.hide();cpu.hide();QTest::qWait(20);gpu.show();cpu.show();compare(gpu,cpu);QCOMPARE(gpu.renderBackend(),gpu.devicePixelRatioF()==1?s("gpu"):s("cpu-presented"));
            QWidget other;other.resize(640,480);gpu.setParent(&other);gpu.show();other.show();QVERIFY(QTest::qWaitForWindowExposed(&other));gpu.update();QTRY_COMPARE(gpu.renderBackend(),gpu.devicePixelRatioF()==1?s("gpu"):s("cpu-presented"));compare(gpu,cpu);gpu.setParent(nullptr);gpu.show();QTest::qWait(30);
        }
        QCOMPARE(GpuCompositor::allocatedBytes(),qint64(0));
        for(int i=0;i<4;++i){auto doc=document();{CanvasView first(doc),second(doc);prepare(first);prepare(second);QTRY_COMPARE(first.renderBackend(),first.devicePixelRatioF()==1?s("gpu"):s("cpu-presented"));QTRY_COMPARE(second.renderBackend(),second.devicePixelRatioF()==1?s("gpu"):s("cpu-presented"));if(first.devicePixelRatioF()==1)QVERIFY(GpuCompositor::allocatedBytes()>0);}QCOMPARE(GpuCompositor::allocatedBytes(),qint64(0));}
    }
};
QTEST_MAIN(GpuGuiTests)
#include "gpu-gui-tests.moc"
