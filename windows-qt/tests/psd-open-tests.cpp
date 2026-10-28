#include "interop/psd-store.h"
#include "render/compositor.h"
#include "render/cancellation.h"
#include "domain/shapes.h"
#include "render/effects.h"
#include "ui/main-window.h"
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDir>
#include <QtTest>
using namespace compositor;
static QString s(const char *v){return QString::fromLatin1(v);}
class PsdOpenTests:public QObject {
    Q_OBJECT
private slots:
    void fallbackAndCancellation(){
        auto snapshot=blankDocument({64,64},std::make_shared<PagePool>());auto properties=baseLayer(s("shape"),s("vector"));properties[s("shape")]=shapeSettings(s("ellipse"),{40,30},s("#cb4721"));properties[s("x")]=12;properties[s("y")]=9;snapshot.layers.push_back({properties,{},{}});SourcePresentationStats stats;const auto actual=renderPresentationSource(snapshot,std::make_shared<PagePool>(),{},&stats);const auto expected=renderTiled(snapshot,QRect({},snapshot.size()),std::make_shared<PagePool>());QVERIFY(!stats.reused);QCOMPARE(actual.region(QRect({},snapshot.size())),expected.region(QRect({},snapshot.size())));QVERIFY_EXCEPTION_THROWN(renderPresentationSource(snapshot,std::make_shared<PagePool>(),[]{return true;}),std::runtime_error);
    }
    void stages(){
        const auto path=qEnvironmentVariable("COMPOSITOR_ZOOM_PSD"),output=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");QVERIFY(!path.isEmpty());QDir().mkpath(output);QJsonArray rows;QElapsedTimer timer;const auto record=[&](const char *stage){const double ms=timer.nsecsElapsed()/1e6;rows.append(QJsonObject{{s("stage"),s(stage)},{s("ms"),ms}});QFile f(output+s("/stages.json"));QVERIFY(f.open(QIODevice::WriteOnly));f.write(QJsonDocument(rows).toJson());qInfo("%s %.2f ms",stage,ms);};
        timer.start();const auto imported=PsdStore::load(path,std::make_shared<PagePool>());record("decode");const auto &snapshot=imported.snapshot;const auto full=QRect({},snapshot.size());QJsonArray layers;for(const auto &layer:snapshot.layers){auto props=layer.properties;const auto x=props.value(s("x")),y=props.value(s("y"));props[s("x")]=0;props[s("y")]=0;const int padding=effectPadding(props)+4;const auto bounds=layerTransform(props).mapRect(QRectF({},layerSize(layer))).toAlignedRect().adjusted(-padding,-padding,padding,padding);layers.append(QJsonObject{{s("name"),props.value(s("name"))},{s("type"),layer.type()},{s("x"),x},{s("y"),y},{s("area"),double(qint64(bounds.width())*bounds.height())},{s("pixels"),!layer.pixels.isNull()},{s("rendered"),layerIsRendered(snapshot,layer)},{s("effects"),effectsEnabled(props)}});}QFile details(output+s("/layers.json"));QVERIFY(details.open(QIODevice::WriteOnly));details.write(QJsonDocument(layers).toJson());details.close();if(qEnvironmentVariableIsSet("COMPOSITOR_INSPECT_ONLY"))return;SourcePresentationStats stats;timer.restart();const auto candidate=renderPresentationSource(snapshot,std::make_shared<PagePool>(),{},&stats);record("optimized-source");rows.append(QJsonObject{{s("reused"),stats.reused},{s("warmMs"),stats.warmMs},{s("composeMs"),stats.composeMs}});timer.restart();const auto reference=renderTiled(snapshot,full,std::make_shared<PagePool>());record("reference-source");double difference=0;int maximum=0;quint64 samples=0;for(int y=0;y<full.height();y+=256){QRect strip(0,y,full.width(),std::min(256,full.height()-y));const auto a=reference.region(strip).convertToFormat(QImage::Format_RGBA8888),b=candidate.region(strip).convertToFormat(QImage::Format_RGBA8888);for(int j=0;j<a.height();++j){const auto *p=a.constScanLine(j),*q=b.constScanLine(j);for(int i=0;i<a.width()*4;++i){const int d=std::abs(int(p[i])-int(q[i]));difference+=d;maximum=std::max(maximum,d);++samples;}}}rows.append(QJsonObject{{s("meanError"),difference/std::max(quint64(1),samples)},{s("maxError"),maximum},{s("layers"),int(snapshot.layers.size())}});QFile f(output+s("/stages.json"));QVERIFY(f.open(QIODevice::WriteOnly));f.write(QJsonDocument(rows).toJson());QCOMPARE(maximum,0);QVERIFY(stats.reused);
    }
};
QTEST_MAIN(PsdOpenTests)
#include "psd-open-tests.moc"
