#include "ui/main-window.h"
#include "ui/panel-workspace.h"
#include "render/compositor.h"
#include "persistence/project-store.h"
#include <DockWidget.h>
#include <QAction>
#include <QSlider>
#include <QToolButton>
#include <QSemaphore>
#include <QScopeGuard>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QDir>
#include <QtTest>
using namespace compositor;
static QString s(const char *v){return QString::fromLatin1(v);}
class ZoomPresentationTests:public QObject {
    Q_OBJECT
    QString output=qEnvironmentVariable("COMPOSITOR_ZOOM_EVIDENCE");
    void exercise(MainWindow &window,const QString &name){
        auto *v=window.canvas();QVERIFY(v);v->showTransform=false;v->tool=s("hand");window.refresh();QTRY_VERIFY_WITH_TIMEOUT(v->property("zoomPresentationReady").toBool(),120000);QTRY_COMPARE_WITH_TIMEOUT(v->scheduler->pending(),0,120000);
        const auto metadata=ProjectStore::metadata(v->document()->snapshot());const auto full=QRect({},v->document()->snapshot().size());const auto source=renderTiled(v->document()->snapshot(),full,std::make_shared<PagePool>()).region(full);QVERIFY(!source.isNull());const auto startZoom=v->zoom();const QPointF anchor(v->width()*.43,v->height()*.56),world=v->documentPoint(anchor);
        QSemaphore entered,release;const auto block=v->scheduler->submit(s("zoom-check"),s("Hold render workers"),512LL*1024*1024,[&](const auto &)->QVariant{entered.release();release.acquire();return true;},[](const auto &){});QVERIFY(entered.tryAcquire(1,10000));auto unblock=qScopeGuard([&]{release.release();v->scheduler->cancel(block);});QJsonArray rows;QImage last;
        for(double scale:{1.,1.6,.8,.25,.6,.15,1.2,.4,startZoom}){
            QElapsedTimer timer;timer.start();v->setZoom(scale,anchor);v->repaint();const auto actual=v->grab().toImage();const double elapsed=timer.nsecsElapsed()/1e6;QVERIFY(QLineF(world,v->documentPoint(anchor)).length()<1e-6);QCOMPARE(v->scheduler->pending(),1);
            const auto density=v->zoom()*v->devicePixelRatioF();QVERIFY(v->property("zoomSourceScale").toDouble()+.001>=std::min(1.,density));
            const QPointF pan=-v->documentPoint({})*v->zoom();const QRect inside=QRectF(pan,QSizeF(full.size())*v->zoom()).toAlignedRect().adjusted(5,5,-5,-5).intersected(QRect(30,30,v->width()-40,v->height()-40));QVERIFY(!inside.isEmpty());
            QImage expected(v->size()*v->devicePixelRatioF(),QImage::Format_ARGB32_Premultiplied);expected.setDevicePixelRatio(v->devicePixelRatioF());expected.fill(Qt::transparent);{QPainter p(&expected);p.setRenderHint(QPainter::SmoothPixmapTransform);p.drawImage(QRectF(pan,QSizeF(full.size())*v->zoom()),source);}
            int missing=0,maximum=0;double sum=0;int samples=0;for(int y=inside.top();y<=inside.bottom();y+=3)for(int x=inside.left();x<=inside.right();x+=3){const QPoint at(qRound(x*v->devicePixelRatioF()),qRound(y*v->devicePixelRatioF()));const auto a=actual.pixelColor(at),b=expected.pixelColor(at);if(b.alpha()==255&&(a==QColor("#e8e8e8")||a==Qt::white)&&a!=b)++missing;if(scale>=1)for(int delta:{std::abs(a.red()-b.red()),std::abs(a.green()-b.green()),std::abs(a.blue()-b.blue())}){maximum=std::max(maximum,delta);sum+=delta;++samples;}}
            rows.append(QJsonObject{{s("zoom"),scale},{s("eventAndGrabMs"),elapsed},{s("missingSamples"),missing},{s("nativeMeanError"),samples?sum/samples:0},{s("nativeMaxError"),maximum}});QCOMPARE(missing,0);if(scale>=1){QVERIFY2(maximum<=2,qPrintable(QString::number(maximum)));}
            if(!output.isEmpty())actual.save(output+s("/")+name+s("-")+QString::number(scale,'f',3)+s(".png"));last=actual;
        }
        release.release();unblock.dismiss();v->scheduler->cancel(block);QTRY_COMPARE_WITH_TIMEOUT(v->scheduler->pending(),0,10000);QTest::qWait(300);QCOMPARE(v->grab().toImage(),last);QCOMPARE(ProjectStore::metadata(v->document()->snapshot()),metadata);
        if(!output.isEmpty()){window.grab().save(output+s("/")+name+s("-workspace.png"));QFile file(output+s("/")+name+s(".json"));QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(rows).toJson());}
    }
    void dragThenZoom(MainWindow &window,const QString &name){
        auto *v=window.canvas();QVERIFY(v);QTRY_VERIFY_WITH_TIMEOUT(v->property("zoomPresentationReady").toBool(),120000);QTRY_COMPARE_WITH_TIMEOUT(v->scheduler->pending(),0,120000);v->tool=s("move");v->autoSelect=false;v->snappingEnabled=false;v->showTransform=false;
        for(const auto &layer:v->document()->snapshot().layers)if(layer.type()==s("raster")&&!layer.properties.value(s("locked")).toBool()&&layer.properties.value(s("visible")).toBool(true)){v->document()->selectLayer(layer.id());break;}
        QSemaphore entered,release;const auto block=v->scheduler->submit(s("drag-zoom-check"),s("Hold full compositor"),512LL*1024*1024,[&](const auto &)->QVariant{entered.release();release.acquire();return true;},[](const auto &){});QVERIFY(entered.tryAcquire(1,10000));auto unblock=qScopeGuard([&]{release.release();v->scheduler->cancel(block);});
        const auto before=ProjectStore::metadata(v->document()->snapshot());const QPointF start(v->width()/2.,v->height()/2.);const auto mouse=[&](QEvent::Type type,QPointF point,Qt::MouseButtons buttons){QMouseEvent event(type,point,v->mapToGlobal(point.toPoint()),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,buttons,Qt::NoModifier);QApplication::sendEvent(v,&event);};mouse(QEvent::MouseButtonPress,start,Qt::LeftButton);mouse(QEvent::MouseMove,start+QPointF(19,11),Qt::LeftButton);mouse(QEvent::MouseButtonRelease,start+QPointF(19,11),Qt::NoButton);QVERIFY(v->document()->canUndo());QVERIFY(ProjectStore::metadata(v->document()->snapshot())!=before);
        struct Capture{QImage image;QPointF pan;double zoom,ms;};std::vector<Capture> captures;for(double zoom:{1.,1.6,1.2}){QElapsedTimer timer;timer.start();v->setZoom(zoom,start);v->repaint();auto image=v->grab().toImage();captures.push_back({image,-v->documentPoint({})*v->zoom(),v->zoom(),timer.nsecsElapsed()/1e6});}
        const auto full=QRect({},v->document()->snapshot().size());const auto source=renderTiled(v->document()->snapshot(),full,std::make_shared<PagePool>()).region(full);QJsonArray rows;
        for(const auto &c:captures){QImage expected(c.image.size(),QImage::Format_ARGB32_Premultiplied);expected.setDevicePixelRatio(v->devicePixelRatioF());expected.fill(Qt::transparent);{QPainter p(&expected);p.setRenderHint(QPainter::SmoothPixmapTransform);p.drawImage(QRectF(c.pan,QSizeF(full.size())*c.zoom),source);}const auto inside=QRectF(c.pan,QSizeF(full.size())*c.zoom).toAlignedRect().adjusted(8,8,-8,-8).intersected(QRect(32,32,v->width()-48,v->height()-48));double sum=0;int count=0,maximum=0;for(int y=inside.top();y<=inside.bottom();y+=3)for(int x=inside.left();x<=inside.right();x+=3){const QPoint at(qRound(x*v->devicePixelRatioF()),qRound(y*v->devicePixelRatioF()));const auto a=c.image.pixelColor(at),b=expected.pixelColor(at);if(b.alpha()!=255)continue;for(int delta:{std::abs(a.red()-b.red()),std::abs(a.green()-b.green()),std::abs(a.blue()-b.blue())}){sum+=delta;++count;maximum=std::max(maximum,delta);}}const double mean=sum/std::max(1,count);rows.append(QJsonObject{{s("zoom"),c.zoom},{s("meanError"),mean},{s("maxError"),maximum},{s("eventAndGrabMs"),c.ms}});if(!output.isEmpty())c.image.save(output+s("/")+name+s("-")+QString::number(c.zoom,'f',1)+s(".png"));}
        if(!output.isEmpty()){QFile file(output+s("/")+name+s(".json"));QVERIFY(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(rows).toJson());}for(const auto &row:rows){QVERIFY2(row.toObject().value(s("meanError")).toDouble()<.2,QJsonDocument(row.toObject()).toJson(QJsonDocument::Compact).constData());QVERIFY2(row.toObject().value(s("eventAndGrabMs")).toDouble()<250,QJsonDocument(row.toObject()).toJson(QJsonDocument::Compact).constData());}
        release.release();unblock.dismiss();v->scheduler->cancel(block);QTRY_VERIFY_WITH_TIMEOUT(v->property("zoomPresentationRevision").toULongLong()==v->document()->visualRevision(),120000);QVERIFY(v->document()->undo());QCOMPARE(ProjectStore::metadata(v->document()->snapshot()),before);
    }
private slots:
    void dragThenZoomReal(){
        const auto path=qEnvironmentVariable("COMPOSITOR_ZOOM_PSD");if(path.isEmpty())QSKIP("Set PSD");QDir().mkpath(output);QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1600,900);window.show();window.openPath(path);QTRY_VERIFY_WITH_TIMEOUT(window.canvas(),120000);dragThenZoom(window,s("drag-real"));
    }
    void sourcePixelsAndToolbar(){
        if(!output.isEmpty())QDir().mkpath(output);QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1600,900);window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));auto pool=std::make_shared<PagePool>();auto doc=blankDocument({2400,1800},pool);QImage pixels(2400,1800,QImage::Format_RGBA8888);for(int y=0;y<pixels.height();++y)for(int x=0;x<pixels.width();++x)pixels.setPixelColor(x,y,QColor(20+(x/7%2)*160,30+(y/11%2)*150,60+(x/127%2)*100));doc.layers[0].pixels=TiledImage::fromImage(pixels,pool);window.addDocument(doc,false);QTest::qWait(180);
        auto *home=window.findChild<QToolButton *>(s("workspace-home"));auto *body=window.findChild<QWidget *>(s("zoom-step-body"));auto *slot=window.findChild<QWidget *>(s("zoom-step-slot"));QVERIFY(home&&body&&slot);const auto homePosition=home->mapTo(&window,QPoint());const auto canvasGeometry=window.canvas()->geometry();QTest::keyPress(window.canvas(),Qt::Key_Alt);QVERIFY(body->isVisible());auto *alignment=window.findChild<QWidget *>(s("move-alignment"));QVERIFY(alignment);QVERIFY(slot->mapTo(&window,QPoint()).x()>=alignment->mapTo(&window,QPoint(alignment->width(),0)).x());QVERIFY(slot->mapTo(&window,QPoint(slot->width(),0)).x()<window.width()-100);QCOMPARE(home->mapTo(&window,QPoint()),homePosition);QCOMPARE(window.canvas()->geometry(),canvasGeometry);if(!output.isEmpty())window.grab().save(output+s("/actual-slider-right.png"));QTest::keyRelease(window.canvas(),Qt::Key_Alt);QVERIFY(!body->isVisible());QCOMPARE(home->mapTo(&window,QPoint()),homePosition);
        auto *panels=window.findChild<PanelWorkspace *>();QVERIFY(panels->layout()->contentsMargins().right()>=8);for(auto *dock:panels->dockWidgetsMap())if(dock->isVisible()&&!dock->isInFloatingContainer()&&!dock->isAutoHide()){const int right=dock->mapTo(&window,QPoint(dock->width(),0)).x();QVERIFY(right<=window.width()-8);}
        exercise(window,s("detail"));
    }
    void realPsd(){
        const auto path=qEnvironmentVariable("COMPOSITOR_ZOOM_PSD");if(path.isEmpty())QSKIP("Set real PSD path");if(!output.isEmpty())QDir().mkpath(output);QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1600,900);window.show();window.openPath(path);QTRY_VERIFY_WITH_TIMEOUT(window.canvas(),120000);try{if(qEnvironmentVariableIsSet("COMPOSITOR_CAPTURE_ONLY")){QTRY_VERIFY_WITH_TIMEOUT(window.canvas()->property("zoomPresentationReady").toBool(),120000);QTRY_COMPARE_WITH_TIMEOUT(window.canvas()->scheduler->pending(),0,120000);QTest::keyPress(window.canvas(),Qt::Key_Alt);window.grab().save(output+s("/actual-real-slider-right.png"));QTest::keyRelease(window.canvas(),Qt::Key_Alt);}else exercise(window,s("real-psd"));}catch(const std::exception &e){QFAIL(e.what());}
    }
};
QTEST_MAIN(ZoomPresentationTests)
#include "zoom-presentation-tests.moc"
