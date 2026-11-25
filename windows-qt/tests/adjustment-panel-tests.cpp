#include "ui/adjustment-panel.h"
#include "ui/filter-dialog.h"
#include "render/tone-curve.h"
#include "render/filters.h"
#include "ui/main-window.h"
#include "ui/panel-workspace.h"
#include "ui/editor-theme.h"
#include "persistence/project-store.h"
#include <DockWidget.h>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QtEndian>
#include <QJsonArray>
#include <QPushButton>
#include <QSlider>
#include <QStatusBar>
#include <QTabBar>
#include <QToolButton>
#include <QtTest>
using namespace compositor;
static QString s(const char *v){return QString::fromLatin1(v);}
class AdjustmentPanelTests:public QObject {
    Q_OBJECT
    void capture(QWidget &widget,const QString &name){const auto folder=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(folder.isEmpty())return;QDir().mkpath(folder);QTest::qWait(80);QVERIFY(widget.grab().save(folder+s("/")+name+s(".png")));}
    std::shared_ptr<Document> document(){auto state=blankDocument({640,480},std::make_shared<PagePool>());Layer layer{baseLayer(s("adjustment"),QStringLiteral("亮度/对比度")),{},{}};layer.properties[s("adjustment")]=QJsonObject{{s("kind"),s("brightness")},{s("values"),QJsonObject{{s("brightness"),0},{s("contrast"),0}}}};state.properties[s("activeId")]=layer.id();state.selectedLayers={layer.id()};state.layers.push_back(layer);return std::make_shared<Document>(state);}
private slots:
    void smoothCurveRendering(){
        const auto defaults=editableAdjustmentValues(s("curves"),QJsonObject{{s("amount"),0}});QCOMPARE(defaults.value(s("points")).toObject().value(s("rgb")).toArray().size(),2);
        const auto legacy=editableAdjustmentValues(s("curves"),QJsonObject{{s("amount"),25}});QCOMPARE(legacy.value(s("points")).toObject().value(s("rgb")).toArray().size(),17);QCOMPARE(editableAdjustmentValues(s("curves"),legacy),legacy);

        const QJsonArray points{QJsonArray{0,0},QJsonArray{64,48},QJsonArray{192,208},QJsonArray{255,255}};ToneCurve smooth(points,true),linear(points,false);
        for(const auto &p:points){auto pair=p.toArray();QVERIFY(std::abs(smooth(pair[0].toDouble())-pair[1].toDouble())<1e-8);}
        for(double x:{64.,192.}){const double e=.001,left=(smooth(x)-smooth(x-e))/e,right=(smooth(x+e)-smooth(x))/e;QVERIFY(std::abs(left-right)<.001);}
        double previous=-1;for(int i=0;i<=2550;++i){const double value=smooth(i/10.);QVERIFY(value>=previous);QVERIFY(value>=0&&value<=255);previous=value;}QVERIFY(std::abs(smooth(32)-linear(32))>1);
        QImage image(256,1,QImage::Format_RGBA8888);for(int i=0;i<256;++i)image.setPixelColor(i,0,QColor(i,i,i));QJsonObject values{{s("amount"),0},{s("points"),QJsonObject{{s("rgb"),points}}},{s("interpolation"),s("smooth")}};auto result=adjustImage(image,s("curves"),values);for(int i=0;i<256;++i)QVERIFY(std::abs(result.pixelColor(i,0).red()-smooth(i))<=.5+1e-8);
        values.remove(s("interpolation"));result=adjustImage(image,s("curves"),values);for(int i=0;i<256;++i)QVERIFY(std::abs(result.pixelColor(i,0).red()-linear(i))<=.5+1e-8);
        ToneCurve extrema(QJsonArray{QJsonArray{0,0},QJsonArray{64,200},QJsonArray{128,60},QJsonArray{255,255}},true);for(int i=64;i<=128;++i)QVERIFY(extrema(i)>=60&&extrema(i)<=200);
    }

    void smoothPersistenceAndLegacy(){
        QTemporaryDir dir;auto doc=document();auto state=doc->snapshot();auto *layer=state.find(state.activeId());
        QJsonObject values{{s("amount"),0},{s("interpolation"),s("smooth")}};
        values[s("points")]=QJsonObject{{s("rgb"),QJsonArray{QJsonArray{0,0},QJsonArray{128,160},QJsonArray{255,255}}}};
        layer->properties[s("adjustment")]=QJsonObject{{s("kind"),s("curves")},{s("values"),values}};
        const auto path=dir.filePath(s("smooth.ccompx"));ProjectStore::save(path,state);auto reopened=ProjectStore::load(path,std::make_shared<PagePool>());QCOMPARE(ProjectStore::metadata(reopened),ProjectStore::metadata(state));QVERIFY_THROWS_EXCEPTION(std::runtime_error,ProjectStore::save(dir.filePath(s("legacy.ccomp")),state,true));
        // Build an authentic v18 envelope from the unchanged compatible payload.
        state=doc->snapshot();ProjectStore::save(path,state);QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto bytes=file.readAll();file.close();const auto length=qFromLittleEndian<quint64>(bytes.constData()+bytes.size()-48);const auto start=bytes.size()-48-length;auto manifest=QJsonDocument::fromJson(bytes.mid(start,length)).object();auto project=manifest.value(s("project")).toObject();project[s("version")]=18;manifest[s("project")]=project;auto json=QJsonDocument(manifest).toJson(QJsonDocument::Compact);bytes=bytes.left(start);bytes.replace(0,8,"CCOMP18\n");bytes+=json;QByteArray footer(48,0);qToLittleEndian<quint64>(json.size(),footer.data());auto hash=QCryptographicHash::hash(json,QCryptographicHash::Sha256);memcpy(footer.data()+8,hash.constData(),32);memcpy(footer.data()+40,"CCEND18\n",8);bytes+=footer;QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write(bytes);file.close();reopened=ProjectStore::load(path,std::make_shared<PagePool>());QCOMPARE(reopened.properties.value(s("version")).toInt(),19);QCOMPARE(reopened.layers.back().properties,state.layers.back().properties);
    }
    void transactionsAndComparison(){
        AdjustmentPanel panel;panel.setStyleSheet(editorWorkspaceStyle());panel.resize(320,640);panel.show();auto doc=document();panel.changed=[&]{panel.setDocument(doc);};panel.setDocument(doc);QTest::qWait(100);auto original=ProjectStore::metadata(doc->snapshot());
        auto *slider=panel.findChild<QSlider *>(s("adjustment-slider-parameter-brightness"));QVERIFY(slider);const auto history=doc->historyPosition();slider->setValue(10);slider->setValue(25);slider->setValue(45);QVERIFY(doc->inTransaction());QMetaObject::invokeMethod(slider,"sliderReleased",Qt::DirectConnection);QVERIFY(!doc->inTransaction());QCOMPARE(doc->historyPosition(),history+1);QVERIFY(doc->undo());panel.setDocument(doc);QCOMPARE(ProjectStore::metadata(doc->snapshot()),original);QVERIFY(doc->redo());panel.setDocument(doc);
        const auto edited=ProjectStore::metadata(doc->snapshot());const auto revision=doc->revision();auto *compare=panel.findChild<QPushButton *>(s("adjustment-compare"));QTest::mousePress(compare,Qt::LeftButton);QVERIFY(doc->inTransaction());QVERIFY(!doc->snapshot().find(doc->snapshot().activeId())->properties.value(s("visible")).toBool());panel.setDocument(doc);QTest::mouseRelease(compare,Qt::LeftButton);QVERIFY(panel.findChild<QCheckBox *>(s("adjustment-preview"))->isChecked());QVERIFY(!doc->inTransaction());QCOMPARE(doc->revision(),revision);QCOMPARE(ProjectStore::metadata(doc->snapshot()),edited);
        QTest::mousePress(compare,Qt::LeftButton);panel.hide();QTest::mouseRelease(compare,Qt::LeftButton);QVERIFY(!doc->inTransaction());QCOMPARE(ProjectStore::metadata(doc->snapshot()),edited);panel.show();
        auto *preview=panel.findChild<QCheckBox *>(s("adjustment-preview"));preview->click();QVERIFY(!doc->snapshot().find(doc->snapshot().activeId())->properties.value(s("visible")).toBool());QVERIFY(doc->undo());panel.setDocument(doc);QVERIFY(preview->isChecked());
        panel.findChild<QPushButton *>(s("adjustment-reset"))->click();QCOMPARE(ProjectStore::metadata(doc->snapshot()),original);QVERIFY(doc->undo());panel.setDocument(doc);QCOMPARE(ProjectStore::metadata(doc->snapshot()),edited);
        slider=panel.findChild<QSlider *>(s("adjustment-slider-parameter-brightness"));slider->setValue(60);QTest::keyClick(slider,Qt::Key_Escape);QCOMPARE(ProjectStore::metadata(doc->snapshot()),edited);QVERIFY(!doc->inTransaction());
        doc->edit(s("lock"),[](Snapshot &state){state.find(state.activeId())->properties[s("locked")]=true;});panel.setDocument(doc);QVERIFY(!panel.findChild<QPushButton *>(s("adjustment-reset"))->isEnabled());QVERIFY(!preview->isEnabled());capture(panel,s("locked"));
    }
    void creationAndCategories(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.resize(1400,900);window.show();window.addDocument(blankDocument({640,480},std::make_shared<PagePool>()),false);auto *dock=window.findChild<PanelWorkspace *>()->dockWidgetsMap().value(s("adjustments-dock"));QVERIFY(dock);dock->toggleView(true);dock->setAsCurrentTab();QTest::qWait(150);auto *panel=window.findChild<QWidget *>(s("adjustment-panel"));QVERIFY(panel);auto *tabs=panel->findChild<QTabBar *>(s("adjustment-categories"));QCOMPARE(tabs->count(),3);
        auto doc=window.canvas()->document();auto *tile=panel->findChild<QToolButton *>(s("adjustment-tile-curves"));QVERIFY(tile);tile->click();QVERIFY(!QApplication::activeModalWidget());QCOMPARE(doc->snapshot().layers.size(),size_t(2));QCOMPARE(doc->snapshot().find(doc->snapshot().activeId())->type(),s("adjustment"));tile->click();QCOMPARE(doc->snapshot().layers.size(),size_t(2));
        const auto pointCount=[&]{return doc->snapshot().find(doc->snapshot().activeId())->properties.value(s("adjustment")).toObject().value(s("values")).toObject().value(s("points")).toObject().value(s("rgb")).toArray().size();};QCOMPARE(pointCount(),2);capture(*panel,s("default-two-points"));
        auto *curve=panel->findChild<QWidget *>(s("curves-editor"));QVERIFY(curve);QTest::mouseClick(curve,Qt::LeftButton,Qt::NoModifier,curve->rect().center());QTest::qWait(450);QCOMPARE(pointCount(),3);
        panel->findChild<QPushButton *>(s("adjustment-reset"))->click();QCOMPARE(pointCount(),2);QVERIFY(doc->undo());window.refresh();QCOMPARE(pointCount(),3);QVERIFY(doc->redo());window.refresh();QCOMPARE(pointCount(),2);
        auto *preset=panel->findChild<QComboBox *>(s("parameter-curve-preset"));QVERIFY(preset);preset->setCurrentIndex(2);QMetaObject::invokeMethod(preset,"activated",Qt::DirectConnection,Q_ARG(int,2));QTest::qWait(450);QVERIFY(!doc->inTransaction());auto values=doc->snapshot().find(doc->snapshot().activeId())->properties.value(s("adjustment")).toObject().value(s("values")).toObject();QCOMPARE(values.value(s("points")).toObject().value(s("rgb")).toArray().size(),4);
        for(int width:{280,320,380}){panel->setFixedWidth(width);panel->resize(width,680);QTest::qWait(80);capture(*panel,QStringLiteral("curves-%1").arg(width));}
        for(int i=0;i<3;++i){tabs->setCurrentIndex(i);QTest::qWait(50);int count=0;for(auto *button:panel->findChildren<QToolButton *>())if(button->objectName().startsWith(s("adjustment-tile-"))&&button->isVisible())++count;QCOMPARE(count,i==0?4:(i==1?9:6));capture(*panel,QStringLiteral("category-%1").arg(i));}
        for(const auto &kind:{s("hue"),s("whiteBalance"),s("hslMixer"),s("colorGrading"),s("invert"),s("photo"),s("gradientMap"),s("lookup"),s("selective")}){panel->findChild<QToolButton *>(s("adjustment-tile-")+kind)->click();QVERIFY(!QApplication::activeModalWidget());QCOMPARE(doc->snapshot().find(doc->snapshot().activeId())->properties.value(s("adjustment")).toObject().value(s("kind")).toString(),kind);}
        panel->findChild<QToolButton *>(s("adjustment-tile-curves"))->click();QCOMPARE(pointCount(),2);
        const auto saved=profile.filePath(s("adjustments.ccompx"));ProjectStore::save(saved,doc->snapshot());QCOMPARE(ProjectStore::metadata(ProjectStore::load(saved,std::make_shared<PagePool>())),ProjectStore::metadata(doc->snapshot()));
        window.addDocument(blankDocument({320,240},std::make_shared<PagePool>()),false);window.refresh();QVERIFY(!panel->findChild<QPushButton *>(s("adjustment-reset"))->isEnabled());capture(window,s("workspace"));
    }
};
QTEST_MAIN(AdjustmentPanelTests)
#include "adjustment-panel-tests.moc"
