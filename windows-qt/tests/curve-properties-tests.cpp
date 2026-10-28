#include "ui/main-window.h"
#include "ui/panel-workspace.h"
#include "domain/curves.h"
#include "render/compositor.h"
#include "persistence/project-store.h"
#include <DockWidget.h>
#include <QAction>
#include <QColorDialog>
#include <QComboBox>
#include <QPushButton>
#include <QCheckBox>
#include <QJsonArray>
#include <QDir>
#include <QtTest>
using namespace compositor;
static QString s(const char *v){return QString::fromLatin1(v);}
class CurvePropertiesTests:public QObject {
    Q_OBJECT
    QString output=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");
    void prepare(MainWindow &window){window.resize(1500,950);window.show();window.addDocument(blankDocument({900,600},std::make_shared<PagePool>()),false);QTest::qWait(120);auto *dock=window.findChild<PanelWorkspace *>()->dockWidgetsMap().value(s("properties-dock"));QVERIFY(dock);dock->toggleView(true);dock->setAsCurrentTab();window.canvas()->actualSize();QTest::qWait(100);}
    void capture(MainWindow &window,const QString &name){QTest::qWait(80);if(!output.isEmpty()){QDir().mkpath(output);window.grab().save(output+s("/")+name+s(".png"));}}
    void number(MainWindow &window,const char *name,double value){auto *field=window.findChild<QDoubleSpinBox *>(s(name));QVERIFY(field);field->setValue(value);QMetaObject::invokeMethod(field,"editingFinished",Qt::DirectConnection);QCoreApplication::processEvents();}
    static QPointF screen(CanvasView *v,QPointF world){return (world-v->documentPoint({}))*v->zoom();}
    static void mouse(CanvasView *v,QEvent::Type type,QPointF at,Qt::MouseButtons buttons){QMouseEvent e(type,at,v->mapToGlobal(at.toPoint()),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,buttons,Qt::NoModifier);QApplication::sendEvent(v,&e);}
private slots:
    void toolContextAndSynchronization(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());prepare(window);auto *v=window.canvas();
        const std::vector<std::pair<const char *,const char *>> fields{{"move","move-auto-select"},{"penControl","curve-degree"},{"penInterpolate","curve-tool-mode"},{"brush","brush-size"},{"eraser","brush-opacity"},{"select","selection-mode"},{"objectSelect","selection-size"},{"quickSelect","selection-size"},{"wand","selection-tolerance"},{"text","type-font"},{"gradient","tool-gradient-type"},{"eyedropper","eyedropper-size"},{"artboard","artboard-width"},{"rect","shape-tool-fill"},{"ellipse","shape-tool-kind"},{"triangle","shape-tool-kind"},{"polygon","shape-tool-sides"},{"line","shape-tool-stroke"},{"hand","action-fit"},{"crop","action-cropSelection"}};
        for(const auto &[tool,field]:fields){v->changeTool(s(tool));QCoreApplication::processEvents();auto *panel=window.findChild<QWidget *>(s("tool-properties"));QVERIFY(panel);QCOMPARE(panel->property("tool").toString(),s(tool));auto *control=panel->findChild<QWidget *>(s("tool-property-")+s(field));QVERIFY2(control,field);QVERIFY2(!control->isHidden(),field);}
        v->changeTool(s("brush"));QCoreApplication::processEvents();number(window,"tool-property-brush-size",47);QCOMPARE(v->diameter,47.);auto *source=window.findChild<QDoubleSpinBox *>(s("brush-size"));source->setValue(63);QCOMPARE(window.findChild<QDoubleSpinBox *>(s("tool-property-brush-size"))->value(),63.);capture(window,s("brush-properties"));
        v->changeTool(s("wand"));QCoreApplication::processEvents();auto *mirror=window.findChild<QComboBox *>(s("tool-property-selection-mode"));QVERIFY(mirror);mirror->setCurrentIndex(1);QMetaObject::invokeMethod(mirror,"activated",Qt::DirectConnection,Q_ARG(int,1));QCOMPARE(v->selectionMode,s("add"));capture(window,s("selection-properties"));
    }
    void curveEditingAndDefaults(){
        QTemporaryDir profile;QString saved;{
        MainWindow window(nullptr,profile.path());prepare(window);auto *v=window.canvas();auto doc=v->document();const auto background=doc->snapshot().activeId();v->curveSnapping=false;v->snappingEnabled=false;
        for(const auto &mode:{s("penInterpolate"),s("penControl")}){
            doc->selectLayer(background);v->changeTool(mode);v->setCurveOption(s("strokeWidth"),6.);v->setCurveOption(s("stroke"),s("#df482f"));const QPointF points[]={{140,180},{280,70},{410,280},{560,160}};
            for(const auto &point:points){const auto at=screen(v,point);mouse(v,QEvent::MouseButtonPress,at,Qt::LeftButton);mouse(v,QEvent::MouseButtonRelease,at,Qt::NoButton);}QVERIFY(v->curveDrawing());QTest::keyClick(v,Qt::Key_Return);QVERIFY(!v->curveDrawing());const auto id=doc->snapshot().activeId();const auto original=ProjectStore::metadata(doc->snapshot());v->changeTool(s("move"));mouse(v,QEvent::MouseButtonDblClick,screen(v,points[0]),Qt::LeftButton);QCOMPARE(v->tool,mode);QCOMPARE(doc->snapshot().activeId(),id);QCOMPARE(ProjectStore::metadata(doc->snapshot()),original);
            const auto shape=doc->snapshot().find(id)->properties.value(s("shape")).toObject();const auto node=shape.value(s("points")).toArray()[1].toObject();const auto world=layerTransform(doc->snapshot().find(id)->properties).map(QPointF(node.value(s("x")).toDouble(),node.value(s("y")).toDouble()));const auto at=screen(v,world);mouse(v,QEvent::MouseMove,at,Qt::NoButton);QCOMPARE(v->property("curveHoverNode").toInt(),1);QTest::qWait(50);capture(window,mode+s("-node-hover"));mouse(v,QEvent::MouseButtonPress,at,Qt::LeftButton);mouse(v,QEvent::MouseMove,at+QPointF(24,17),Qt::LeftButton);mouse(v,QEvent::MouseButtonRelease,at+QPointF(24,17),Qt::NoButton);QVERIFY(ProjectStore::metadata(doc->snapshot())!=original);QVERIFY(doc->undo());QCOMPARE(ProjectStore::metadata(doc->snapshot()),original);window.refresh();
            // A selected object's values are distinct from new-curve defaults.
            doc->selectLayer(background);window.refresh();v->setCurveOption(s("strokeWidth"),13.);doc->selectLayer(id);window.refresh();QCOMPARE(v->curveToolSettings().value(s("strokeWidth")).toDouble(),6.);doc->selectLayer(background);window.refresh();QCOMPARE(v->curveToolSettings(true).value(s("strokeWidth")).toDouble(),13.);
            // Use separate geometry for the next mode so its first click creates a new curve.
            doc->edit(s("Remove test curve"),[&](Snapshot &state){std::erase_if(state.layers,[&](const Layer &l){return l.id()==id;});state.properties[s("activeId")]=background;state.selectedLayers={background};});window.refresh();
        }
        v->changeTool(s("penControl"));v->addCurveCoordinate({160,180});v->addCurveCoordinate({340,100});const auto color=v->curveToolSettings().value(s("stroke")).toString();bool visited=false;QTimer::singleShot(100,&window,[&]{auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->setCurrentColor(Qt::green);QCoreApplication::processEvents();QCOMPARE(v->curveToolSettings().value(s("stroke")).toString(),QColor(Qt::green).name());visited=true;dialog->reject();});window.findChild<QPushButton *>(s("tool-property-curve-tool-stroke"))->click();QVERIFY(visited);QCOMPARE(v->curveToolSettings().value(s("stroke")).toString(),color);
        v->setCurveOption(s("dashGap"),9.);v->setCurveOption(s("strokeWidth"),17.);QCOMPARE(v->curveToolSettings().value(s("dashGap")).toDouble(),9.);v->finishCurve();window.refresh();saved=profile.filePath(s("curve.ccomp"));ProjectStore::save(saved,doc->snapshot());const auto reloaded=ProjectStore::load(saved,std::make_shared<PagePool>());QCOMPARE(ProjectStore::metadata(reloaded),ProjectStore::metadata(doc->snapshot()));capture(window,s("curve-properties-final"));if(!output.isEmpty())ProjectStore::save(output+s("/curve-inspection.ccomp"),doc->snapshot());
        }
        MainWindow reopened(nullptr,profile.path());prepare(reopened);reopened.canvas()->changeTool(s("penControl"));QCOMPARE(reopened.canvas()->curveToolSettings(true).value(s("strokeWidth")).toDouble(),17.);QCOMPARE(reopened.canvas()->curveToolSettings(true).value(s("dashGap")).toDouble(),9.);
    }
};
QTEST_MAIN(CurvePropertiesTests)
#include "curve-properties-tests.moc"
