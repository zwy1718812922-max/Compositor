#include "platform/runtime-diagnostics.h"
#include "ui-benchmark.h"
#include "domain/affine.h"
#include "ui/main-window.h"
#include "render/compositor.h"
#include "domain/layer-commands.h"
#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include "ui/panel-workspace.h"
#include <DockWidget.h>
#include <DockAreaWidget.h>
#include <QSplitter>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <limits>
#include <optional>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QListWidget>
#include <QMouseEvent>
#include <QWidget>
#include <QSaveFile>
#include <QSettings>
#include <QTimer>
#include <QWheelEvent>
#include <stdexcept>
#include <cmath>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
static void require(bool condition,const char *message){if(!condition)throw std::runtime_error(message);}
static QByteArray digest(const QString &path){QFile file(path);require(file.open(QIODevice::ReadOnly),"Cannot read benchmark input");QCryptographicHash hash(QCryptographicHash::Sha256);require(hash.addData(&file),"Cannot hash benchmark input");return hash.result().toHex();}
class UiBenchmark final:public QObject {
    MainWindow &window_;
    QDir output_;
    QJsonArray steps_,results_,viewportTrace_;
    QJsonObject inputs_,step_;
    QTimer timer_,rapidTimer_;
    QJsonArray rapidTrace_;
    QHash<quint64,double> moveTimes_;
    quint64 lastMoveVisual_=0;
    int moveUpdates_=0;
    QPointF rapidPoint_;
    double rapidExpectedZoom_=0;
    int rapidIndex_=0;
    bool rapidRunning_=false,resizeStarted_=false,resizeConfigured_=false;
    QElapsedTimer elapsed_;
    QPointer<QWidget> surface_;
    QPointer<CanvasView> originalView_;
    quint64 frames_=0,firstFrame_=0,presentedVisual_=0,oldRevision_=0;
    int index_=-1,viewportAttempts_=0;
    qint64 resizedAt_=0;
    bool active_=false,waitingDialog_=false,done_=false;
    double interactiveFrameMs_=-1,inputDispatchMs_=0;bool cameraAppliedImmediately_=false;
    QString operation_,target_;
    qint64 startedEpoch_=0;
    double displayMs_=-1,openDocumentMs_=-1,openPaintMs_=-1;
    std::optional<double> expectedCurveX_;
    QString input(const QString &key)const{const auto value=inputs_.value(key).toObject();require(!value.isEmpty(),"Unknown benchmark input");return value.value(s("path")).toString();}
    QString target(const QString &name)const{require(!name.isEmpty()&&QFileInfo(name).fileName()==name&&name!=s(".")&&name!=s(".."),"Benchmark output must be a new simple filename");const auto path=output_.filePath(name);require(!QFileInfo::exists(path),"Benchmark output already exists");return path;}
    QAction *action(const QString &name){auto *value=window_.findChild<QAction *>(name);require(value,"Benchmark action is unavailable");return value;}
    void mouse(CanvasView *view,QEvent::Type type,QPointF point,Qt::MouseButton button,Qt::MouseButtons buttons){QMouseEvent event(type,point,view->mapToGlobal(point),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);}
    void key(CanvasView *view,int code){QKeyEvent press(QEvent::KeyPress,code,Qt::NoModifier),release(QEvent::KeyRelease,code,Qt::NoModifier);QApplication::sendEvent(view,&press);QApplication::sendEvent(view,&release);}
    void resizeViewport(CanvasView *view,QSize size){auto *workspace=window_.findChild<PanelWorkspace *>();auto *dock=workspace?workspace->findDockWidget(s("canvas-dock")):nullptr;require(dock&&!dock->isInFloatingContainer(),"The benchmark canvas must remain docked");window_.resize(window_.width(),window_.height()+size.height()-view->height());auto *area=dock->dockAreaWidget();require(area,"Missing benchmark canvas dock area");auto *splitter=qobject_cast<QSplitter *>(area->parentWidget());require(splitter&&splitter->orientation()==Qt::Horizontal&&splitter->count()>=2,"Missing benchmark side panels");auto sizes=splitter->sizes();const int index=splitter->indexOf(area),other=index==0?1:index-1,delta=size.width()-view->width();require(index>=0&&other>=0&&index<sizes.size()&&other<sizes.size(),"Invalid benchmark splitter indices");sizes[index]+=delta;sizes[other]-=delta;splitter->setSizes(sizes);}
    void observe(){auto *view=window_.canvas();auto *surface=view?view->findChild<QWidget *>(s("native-gpu-surface")):nullptr;if(surface!=surface_){surface_=surface;firstFrame_=surface?surface->property("presentedFrames").toULongLong():0;if(view)view->update();}frames_=surface?surface->property("presentedFrames").toULongLong():0;presentedVisual_=surface&&surface->property("presentedVisual").isValid()?surface->property("presentedVisual").toULongLong():std::numeric_limits<quint64>::max();}
    bool ready()const{const auto *view=window_.canvas();return view&&surface_&&surface_->isVisible()&&view->effectsReady()&&view->scheduler&&view->scheduler->pending()==0&&frames_>firstFrame_&&presentedVisual_==view->document()->visualRevision();}
    void write(bool passed,const QString &error={}){QJsonObject report{{s("schema"),1},{s("passed"),passed&&done_},{s("complete"),done_},{s("error"),error},{s("results"),results_},{s("inputs"),inputs_},{s("viewportTrace"),viewportTrace_},{s("qt"),s(qVersion())},{s("platform"),QGuiApplication::platformName()},{s("dpr"),window_.devicePixelRatioF()}};QSaveFile file(output_.filePath(s("result.json")));require(file.open(QIODevice::WriteOnly),"Cannot write benchmark report");const auto bytes=QJsonDocument(report).toJson();require(file.write(bytes)==bytes.size()&&file.commit(),"Cannot commit benchmark report");}
    void fail(const QString &error){if(done_)return;if(auto *view=window_.canvas();view&&rapidRunning_)results_.append(QJsonObject{{s("op"),operation_},{s("failed"),true},{s("updates"),moveUpdates_},{s("events"),rapidTrace_},{s("sceneStatus"),view->property("moveSceneStatus").toString()},{s("sceneActive"),view->property("moveSceneActive").toBool()},{s("prepareMs"),view->property("moveScenePrepareMs").toDouble()}});done_=true;timer_.stop();rapidTimer_.stop();if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget()))dialog->reject();try{write(false,error);}catch(...){}QCoreApplication::exit(2);}
    void complete(){if(step_.contains(s("screenshot")))window_.grab().save(target(step_.value(s("screenshot")).toString()));auto *view=window_.canvas();if(!view){require(operation_==s("startup"),"Missing benchmark document");results_.append(QJsonObject{{s("op"),operation_},{s("homeVisible"),true},{s("documents"),0},{s("ms"),elapsed_.nsecsElapsed()/1e6}});write(true);active_=false;QTimer::singleShot(0,this,[this]{next();});return;}if(operation_==s("center")&&step_.contains(s("point"))){const auto expected=step_.value(s("point")).toArray();const auto center=view->documentPoint(QPointF(view->width()/2.,view->height()/2.));require(std::abs(view->zoom()-1)<1e-8&&std::abs(center.x()-expected[0].toDouble())<.01&&std::abs(center.y()-expected[1].toDouble())<.01,"Benchmark camera did not reach requested actual-size center");}const double total=elapsed_.nsecsElapsed()/1e6;QJsonObject row{{s("op"),operation_},{s("interactiveFrameMs"),interactiveFrameMs_},{s("inputDispatchMs"),inputDispatchMs_},{s("cameraAppliedImmediately"),cameraAppliedImmediately_},{s("label"),step_.value(s("label"))},{s("warmup"),step_.value(s("warmup")).toBool()},{s("ms"),displayMs_<0?total:displayMs_},{s("readableMs"),total},{s("startedEpochMs"),double(startedEpoch_)},{s("completedEpochMs"),double(QDateTime::currentMSecsSinceEpoch())},{s("viewportWidth"),view->width()},{s("viewportHeight"),view->height()},{s("zoom"),view->zoom()},{s("centerWorldX"),view->documentPoint(QPointF(view->width()/2.,view->height()/2.)).x()},{s("centerWorldY"),view->documentPoint(QPointF(view->width()/2.,view->height()/2.)).y()},{s("sharpWorkMs"),view->property("sharpCameraWorkMs").toDouble()},{s("sourceReused"),view->property("sourceReused").toBool()},{s("sourceIncremental"),view->property("sourceIncremental").toBool()},{s("sourceHistoryHit"),view->property("sourceHistoryHit").toBool()},{s("sourceWarmMs"),view->property("sourceWarmMs").toDouble()},{s("sourceComposeMs"),view->property("sourceComposeMs").toDouble()},{s("sourceRawLayersMs"),view->property("sourceRawLayersMs").toDouble()},{s("sourceEffectsMs"),view->property("sourceEffectsMs").toDouble()},{s("sourceFinalTilesMs"),view->property("sourceFinalTilesMs").toDouble()},{s("backend"),view->renderBackend()},{s("viewportAdjustments"),viewportAttempts_},{s("revision"),double(view->document()->revision())},{s("transaction"),view->document()->inTransaction()},{s("canUndo"),view->document()->canUndo()},{s("jobs"),view->scheduler->pending()},{s("reserved"),double(view->scheduler->reserved())}};if(operation_==s("open")){row[s("documentReadyMs")]=openDocumentMs_;row[s("firstPaintMs")]=openPaintMs_;row[s("viewportHit")]=view->property("persistentViewportHit").toBool();row[s("decodeHits")]=view->property("decodeHits").toInt();}if(operation_==s("rapidChain")||operation_==s("smoothDrag")||operation_==s("wheelBurst")||operation_==s("panBurst")){
            row[s("events")]=rapidTrace_;
            row[s("presentedFrames")]=double(frames_-firstFrame_);
            // A burst can issue multiple paints for a single input sample.
            row[s("paintRate")]=1000.*double(std::min<quint64>(frames_-firstFrame_,rapidTrace_.size()))/std::max(1.,total);
        }if(operation_==s("smoothDrag")){row[s("updates")]=moveUpdates_;row[s("distinctInputs")]=moveTimes_.size();row[s("samples")]=90;row[s("prepareMs")]=view->property("moveScenePrepareMs").toDouble();}if(!target_.isEmpty())row[s("output")]=target_;if(const auto point=view->selectedCurvePoint())row[s("curveWorldX")]=point->x();if(operation_==s("startup"))row[s("readyEpochMs")]=double(QDateTime::currentMSecsSinceEpoch());results_.append(row);write(true);active_=false;QTimer::singleShot(0,this,[this]{next();});}
    void next(){try{if(++index_>=steps_.size()){done_=true;timer_.stop();write(true);QCoreApplication::exit(0);return;}step_=steps_[index_].toObject();operation_=step_.value(s("op")).toString();interactiveFrameMs_=-1;inputDispatchMs_=0;cameraAppliedImmediately_=false;target_.clear();displayMs_=-1;openDocumentMs_=openPaintMs_=-1;expectedCurveX_.reset();viewportAttempts_=0;resizedAt_=0;waitingDialog_=false;resizeStarted_=resizeConfigured_=false;observe();auto *view=window_.canvas();require(view||operation_==s("startup")||operation_==s("open"),"No benchmark canvas");originalView_=view;oldRevision_=view?view->document()->revision():0;firstFrame_=frames_;startedEpoch_=QDateTime::currentMSecsSinceEpoch();elapsed_.start();active_=true;
        if(operation_==s("startup")){if(view)view->update();return;}
        if(operation_==s("open")){window_.openPath(input(step_.value(s("input")).toString()));return;}
        if(operation_==s("resize")){action(s("imageSize"))->trigger();return;}
        if(operation_==s("import")){window_.importImagePaths({input(step_.value(s("input")).toString())});return;}
        if(operation_==s("save")||operation_==s("export")){target_=target(step_.value(s("output")).toString());require(target_.endsWith(operation_==s("save")?s(".ccompx"):s(".png")),"Unexpected benchmark output extension");waitingDialog_=true;action(operation_==s("save")?s("saveAs"):s("export"))->trigger();return;}
        if(operation_==s("viewport")){const int width=step_.value(s("width")).toInt(),height=step_.value(s("height")).toInt();require(width>=320&&width<=1600&&height>=240&&height<=1000,"Invalid benchmark viewport");resizeViewport(view,{width,height});return;}
        if(operation_==s("center")){const auto coordinates=step_.value(s("point")).toArray();const QPointF center(coordinates.size()==2?coordinates[0].toDouble():view->document()->snapshot().size().width()/2.,coordinates.size()==2?coordinates[1].toDouble():view->document()->snapshot().size().height()/2.),point(view->width()/2.,view->height()/2.);const auto delta=(view->documentPoint(point)-center)*view->zoom();mouse(view,QEvent::MouseButtonPress,point,Qt::MiddleButton,Qt::MiddleButton);mouse(view,QEvent::MouseMove,point+delta,Qt::NoButton,Qt::MiddleButton);mouse(view,QEvent::MouseButtonRelease,point+delta,Qt::MiddleButton,Qt::NoButton);return;}
        if(operation_==s("stylesOpen")){action(s("layerStyles"))->trigger();return;}
        if(operation_==s("stylesClose")){auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());require(dialog&&dialog->objectName()==s("styles-dialog"),"No benchmark styles dialog");dialog->reject();return;}
        if(operation_==s("effectPreview")){auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());require(dialog&&dialog->objectName()==s("styles-dialog"),"No benchmark styles dialog");auto *field=dialog->findChild<QDoubleSpinBox *>(s("effect-distance"));require(field,"No shadow distance control");const double value=step_.value(s("value")).toDouble(-1);require(value>=0&&value<=64&&value!=field->value(),"Invalid shadow distance");elapsed_.restart();startedEpoch_=QDateTime::currentMSecsSinceEpoch();field->setValue(value);return;}
        if(operation_==s("undo")||operation_==s("redo")){require(operation_==s("undo")?view->document()->canUndo():view->document()->canRedo(),"Benchmark history is unavailable");action(operation_)->trigger();return;}
        if(operation_==s("brushResponse")){
            view->changeTool(s("brush"));view->diameter=20;view->hardness=1;view->opacity=1;view->setToolColors(Qt::red,Qt::white);
            const auto doc=view->document();
            auto &scene=doc->snapshot();
            auto layer=std::find_if(scene.layers.begin(),scene.layers.end(),[&](auto &l){
                return l.type()==s("raster")&&!l.properties.contains(s("smartObject"))&&l.pixels.size()==scene.size()&&
                    !layerLocked(scene,l)&&layerVisible(scene,l)&&layerTransform(l.properties).isIdentity();
            });
            require(layer!=scene.layers.end(),"Benchmark needs an unlocked canvas raster");
            doc->selectLayer(layer->id());
            auto start=doc->revision();
            QPointF point(view->width()/2.,view->height()/2.);
            elapsed_.restart();mouse(view,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);
            mouse(view,QEvent::MouseMove,point+QPointF(6,3),Qt::NoButton,Qt::LeftButton);
            inputDispatchMs_=elapsed_.nsecsElapsed()/1e6;view->repaint();if(surface_)surface_->repaint();
            interactiveFrameMs_=elapsed_.nsecsElapsed()/1e6;
            mouse(view,QEvent::MouseButtonRelease,point+QPointF(6,3),Qt::LeftButton,Qt::NoButton);
            require(doc->revision()>start,"Brush did not change the canvas");return;
        }
        if(operation_==s("visibility")){
            auto doc=view->document();auto id=doc->snapshot().activeId();
            auto *item=doc->snapshot().find(id);require(item,"Missing active layer");
            elapsed_.restart();
            doc->edit(s("visibility"),[&](Snapshot &state){auto &p=state.find(id)->properties;p[s("visible")]=!p.value(s("visible")).toBool(true);});
            window_.refresh();inputDispatchMs_=elapsed_.nsecsElapsed()/1e6;view->update();return;
        }
        if(operation_==s("panBurst")){
            view->changeTool(s("hand"));rapidPoint_={view->width()*.5,view->height()*.5};
            mouse(view,QEvent::MouseButtonPress,rapidPoint_,Qt::LeftButton,Qt::LeftButton);
            rapidIndex_=0;rapidTrace_={};rapidRunning_=true;rapidTimer_.setTimerType(Qt::PreciseTimer);rapidTimer_.start(8);return;
        }
        if(operation_==s("editProof")){const auto document=view->document();const auto *layer=document->snapshot().find(document->snapshot().activeId());require(layer&&layer->type()==s("raster")&&!layer->pixels.isNull(),"Startup proof needs a pixel layer");const auto identity=layer->pixels.contentIdentity();const auto revision=document->revision();view->changeTool(s("brush"));view->diameter=5;view->hardness=1;view->opacity=1;view->setToolColors(Qt::red,Qt::white);const QPointF point(view->width()/2.,view->height()/2.);mouse(view,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);mouse(view,QEvent::MouseButtonRelease,point,Qt::LeftButton,Qt::NoButton);require(document->revision()==revision+1&&document->canUndo(),"Startup did not accept a brush edit");action(s("undo"))->trigger();require(document->revision()==revision+2&&document->snapshot().find(document->snapshot().activeId())->pixels.contentIdentity()==identity,"Startup proof could not undo its edit");return;}
        if(operation_==s("tool")){const auto value=step_.value(s("value")).toString();require(value==s("hand")||value==s("penControl"),"Unsupported benchmark tool");view->changeTool(value);view->update();return;}
        if(operation_==s("actualSize")){view->actualSize();inputDispatchMs_=elapsed_.nsecsElapsed()/1e6;cameraAppliedImmediately_=view->zoom()==1;return;}
        if(operation_==s("fit")){view->fit();inputDispatchMs_=elapsed_.nsecsElapsed()/1e6;cameraAppliedImmediately_=!view->property("cameraPending").toBool();return;}
        if(operation_==s("wheelBurst")){
            const double step=step_.value(s("zoomStep")).toDouble(view->wheelZoomStep);require(step>=1.01&&step<=2,"Invalid wheel step");view->wheelZoomStep=step;
            view->changeTool(s("move"));view->showTransform=true;view->autoSelect=false;view->snappingEnabled=false;rapidPoint_={view->width()*.6,view->height()*.45};
            if(step_.value(s("afterMove")).toBool()){const auto name=step_.value(s("layerContains")).toString();for(const auto &layer:view->document()->snapshot().layers)if(layer.properties.value(s("name")).toString().contains(name)){view->document()->selectLayer(layer.id());break;}const auto *layer=view->document()->snapshot().find(view->document()->snapshot().activeId());require(layer,"Missing wheel benchmark layer");const auto center=layerTransform(layer->properties).map(QPointF(layerSize(*layer).width()/2,layerSize(*layer).height()/2));const auto at=(center-view->documentPoint({}))*view->zoom();mouse(view,QEvent::MouseButtonPress,at,Qt::LeftButton,Qt::LeftButton);mouse(view,QEvent::MouseMove,at+QPointF(19,11),Qt::NoButton,Qt::LeftButton);mouse(view,QEvent::MouseButtonRelease,at+QPointF(19,11),Qt::LeftButton,Qt::NoButton);require(view->document()->canUndo(),"Wheel benchmark move did not commit");}
            rapidExpectedZoom_=view->zoom();rapidIndex_=0;rapidTrace_={};rapidRunning_=true;rapidTimer_.setTimerType(Qt::PreciseTimer);rapidTimer_.start(8);return;
        }
        if(operation_==s("rapidChain")||operation_==s("smoothDrag")){view->changeTool(s("move"));view->autoSelect=step_.value(s("autoSelect")).toBool(true);view->showTransform=step_.value(s("showTransform")).toBool(true);view->snappingEnabled=step_.value(s("snapping")).toBool(true);const auto name=step_.value(s("layerContains")).toString();if(!name.isEmpty()){const auto &layers=view->document()->snapshot().layers;const auto found=std::find_if(layers.begin(),layers.end(),[&](const Layer &layer){return layer.properties.value(s("name")).toString().contains(name);});require(found!=layers.end(),"Requested benchmark material is missing");view->document()->selectLayer(found->id());}const auto *layer=view->document()->snapshot().find(view->document()->snapshot().activeId());require(layer,"No selected material");const auto center=layerTransform(layer->properties).map(QPointF(layerSize(*layer).width()/2,layerSize(*layer).height()/2));rapidPoint_=(center-view->documentPoint({}))*view->zoom();require(view->rect().contains(rapidPoint_.toPoint()),"Material center is off screen");rapidExpectedZoom_=std::min(32.,view->zoom()*std::pow(view->wheelZoomStep,20));rapidIndex_=0;rapidTrace_={};moveTimes_.clear();lastMoveVisual_=0;moveUpdates_=0;rapidRunning_=true;rapidTimer_.start(8);return;}
        if(operation_==s("moveZoom")){view->changeTool(s("move"));view->autoSelect=false;view->showTransform=false;view->snappingEnabled=false;const QPointF point(view->width()/2.,view->height()/2.);mouse(view,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);mouse(view,QEvent::MouseMove,point+QPointF(19,11),Qt::NoButton,Qt::LeftButton);mouse(view,QEvent::MouseButtonRelease,point+QPointF(19,11),Qt::LeftButton,Qt::NoButton);require(view->document()->canUndo(),"Material did not move");elapsed_.restart();view->setZoom(1,point);view->repaint();return;}
        if(operation_==s("pan")){const auto delta=step_.value(s("delta")).toArray();require(delta.size()==2&&std::abs(delta[0].toDouble())<=100&&std::abs(delta[1].toDouble())<=100,"Invalid pan delta");view->changeTool(s("hand"));const QPointF point(view->width()/2.,view->height()/2.);elapsed_.restart();startedEpoch_=QDateTime::currentMSecsSinceEpoch();const auto before=view->documentPoint(point);mouse(view,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);mouse(view,QEvent::MouseMove,point+QPointF(delta[0].toDouble(),delta[1].toDouble()),Qt::NoButton,Qt::LeftButton);mouse(view,QEvent::MouseButtonRelease,point+QPointF(delta[0].toDouble(),delta[1].toDouble()),Qt::LeftButton,Qt::NoButton);inputDispatchMs_=elapsed_.nsecsElapsed()/1e6;cameraAppliedImmediately_=view->documentPoint(point)!=before;return;}
        if(operation_==s("zoom")){const int angle=step_.value(s("angle")).toInt();require(angle&&std::abs(angle)<=120,"Invalid zoom delta");const QPointF point(view->width()/2.,view->height()/2.);QWheelEvent event(point,view->mapToGlobal(point),{},QPoint(0,angle),Qt::NoButton,Qt::AltModifier,Qt::NoScrollPhase,false);elapsed_.restart();startedEpoch_=QDateTime::currentMSecsSinceEpoch();const double before=view->zoom();QApplication::sendEvent(view,&event);inputDispatchMs_=elapsed_.nsecsElapsed()/1e6;cameraAppliedImmediately_=view->zoom()!=before;return;}
        if(operation_==s("curveSelect")){const auto point=step_.value(s("point")).toArray();require(point.size()==2,"Invalid curve point");view->changeTool(s("penControl"));const QPointF local=(QPointF(point[0].toDouble(),point[1].toDouble())-view->documentPoint({}))*view->zoom();mouse(view,QEvent::MouseButtonPress,local,Qt::LeftButton,Qt::LeftButton);mouse(view,QEvent::MouseButtonRelease,local,Qt::LeftButton,Qt::NoButton);require(view->selectedCurvePoint().has_value(),"The benchmark curve point was not selected");return;}
        if(operation_==s("curveMove")){require(view->selectedCurvePoint().has_value(),"No selected benchmark curve point");const int delta=step_.value(s("delta")).toInt();require(delta==1||delta==-1,"Invalid curve movement");expectedCurveX_=view->selectedCurvePoint()->x()+delta;elapsed_.restart();startedEpoch_=QDateTime::currentMSecsSinceEpoch();key(view,delta>0?Qt::Key_Right:Qt::Key_Left);return;}
        throw std::runtime_error("Unknown benchmark operation");
    }catch(const std::exception &error){fail(QString::fromUtf8(error.what()));}}
    void tick(){try{observe();if(!active_||done_)return;if(elapsed_.elapsed()>180000){fail(s("Timed out: ")+operation_);return;}if(waitingDialog_){if(auto *dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget())){dialog->selectFile(target_);waitingDialog_=false;elapsed_.restart();startedEpoch_=QDateTime::currentMSecsSinceEpoch();firstFrame_=frames_;QMetaObject::invokeMethod(dialog,"accept",Qt::QueuedConnection);}return;}auto *view=window_.canvas();if(!view){if(operation_==s("startup")&&window_.isVisible()){auto *home=window_.findChild<QWidget *>(s("empty-workspace"));require(home&&home->isVisible(),"Home is not visible");complete();}return;}
        if(operation_==s("resize")){if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())){require(dialog->objectName()==s("image-size-dialog"),"Unexpected resize dialog");if(!resizeStarted_){auto *linked=dialog->findChild<QCheckBox *>(s("image-linked"));auto *width=dialog->findChild<QDoubleSpinBox *>(s("image-width"));auto *height=dialog->findChild<QDoubleSpinBox *>(s("image-height"));auto *method=dialog->findChild<QComboBox *>(s("image-method"));require(linked&&width&&height&&method,"Missing resize controls");linked->setChecked(false);width->setValue(step_.value(s("width")).toInt());height->setValue(step_.value(s("height")).toInt());method->setCurrentIndex(method->findData(s("bilinear")));resizeStarted_=true;QMetaObject::invokeMethod(dialog,"accept",Qt::QueuedConnection);}return;}require(resizeStarted_,"Resize dialog did not open");require(view->document()->snapshot().size()==QSize(step_.value(s("width")).toInt(),step_.value(s("height")).toInt()),"Resize did not apply");if(!resizeConfigured_){resizeConfigured_=true;QList<QString> ids;for(const auto &layer:view->document()->snapshot().layers)if(layer.type()==s("raster")&&layerVisible(view->document()->snapshot(),layer)&&!layerLocked(view->document()->snapshot(),layer))ids.append(layer.id());require(ids.size()>2,"Resize check needs multiple materials");const auto active=view->document()->snapshot().activeId();view->document()->selectLayers({active,ids[ids.size()/3]},active);view->document()->edit(s("Benchmark complex layer"),[&](Snapshot &state){state.find(ids[ids.size()/3])->properties[s("blend")]=s("multiply");});window_.refresh();}}
        if(operation_==s("stylesOpen")){auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog)return;require(dialog->objectName()==s("styles-dialog"),"Unexpected benchmark modal");auto *list=dialog->findChild<QListWidget *>(s("styles-list"));require(list,"No styles list");for(int i=0;i<list->count();++i)if(list->item(i)->data(Qt::UserRole).toString()==s("dropShadow")){list->setCurrentRow(i);require(list->item(i)->checkState()==Qt::Checked,"Benchmark fixture must enable the shadow");complete();return;}throw std::runtime_error("No shadow entry");}
        if(operation_==s("viewport")){const auto size=QSize(step_.value(s("width")).toInt(),step_.value(s("height")).toInt());if(view->size()!=size){if(elapsed_.elapsed()-resizedAt_<100)return;viewportTrace_.append(QJsonObject{{s("windowWidth"),window_.width()},{s("windowHeight"),window_.height()},{s("canvasWidth"),view->width()},{s("canvasHeight"),view->height()},{s("minimumWidth"),window_.minimumSizeHint().width()},{s("minimumHeight"),window_.minimumSizeHint().height()}});require(++viewportAttempts_<=20,"Benchmark viewport did not converge");resizedAt_=elapsed_.elapsed();resizeViewport(view,size);return;}}
        if(operation_==s("open")&&view==originalView_)return;if(operation_==s("open")){if(openDocumentMs_<0)openDocumentMs_=elapsed_.nsecsElapsed()/1e6;if(openPaintMs_<0&&view->property("firstFrameVisual").isValid()&&view->property("firstFrameVisual").toULongLong()==view->document()->visualRevision())openPaintMs_=elapsed_.nsecsElapsed()/1e6;}if((operation_==s("import")||operation_==s("curveMove"))&&view->document()->revision()==oldRevision_)return;if(operation_==s("save")&&(view->document()->path()!=target_||view->document()->isSaving()))return;
        if(operation_==s("save")||operation_==s("export")){if(view->scheduler->pending()!=0||!QFileInfo::exists(target_))return;if(displayMs_<0)displayMs_=elapsed_.nsecsElapsed()/1e6;QFile file(target_);require(file.open(QIODevice::ReadOnly),"Committed benchmark output is unreadable");if(operation_==s("save"))require([](const QByteArray &header){return header=="CCOMP19\n"||header=="CCOMP20\n"||header=="CCOMP21\n"||header=="CCOMP22\n"||header=="CCOMP23\n";}(file.read(8)),"Invalid benchmark project header");else{QImageReader reader(target_);require(reader.size()==view->document()->snapshot().size(),"Benchmark PNG dimensions differ");}complete();return;}
        if((operation_==s("smoothDrag")||operation_==s("wheelBurst")||operation_==s("panBurst"))&&rapidRunning_)return;
        if(operation_==s("visibility")&&frames_>firstFrame_&&presentedVisual_==view->document()->visualRevision()&&interactiveFrameMs_<0)interactiveFrameMs_=elapsed_.nsecsElapsed()/1e6;
        if(operation_==s("wheelBurst")&&!view->property("cameraPending").toBool())require(std::abs(view->zoom()-rapidExpectedZoom_)<1e-6,"Wheel burst target was lost");
        if(operation_==s("rapidChain")){if(rapidRunning_||view->property("cameraPending").toBool())return;if(displayMs_<0){require(std::abs(view->zoom()-rapidExpectedZoom_)<1e-6,"Rapid wheel zoom target was lost");if(view->property("displayedContentVisual").toULongLong()!=view->document()->visualRevision())return;const auto frame=window_.grab();displayMs_=elapsed_.nsecsElapsed()/1e6;frame.save(target(step_.value(s("immediateScreenshot")).toString()));}}
        if(operation_==s("moveZoom")&&displayMs_<0&&view->zoom()==1&&view->property("sharpCameraRevision").toULongLong()==view->document()->visualRevision()){const auto image=view->grab();displayMs_=elapsed_.nsecsElapsed()/1e6;image.save(target(step_.value(s("immediateScreenshot")).toString()));}if(operation_==s("moveZoom")&&displayMs_<0)return;if((operation_==s("zoom")||operation_==s("pan")||operation_==s("actualSize")||operation_==s("fit"))&&cameraAppliedImmediately_&&interactiveFrameMs_<0&&frames_>firstFrame_&&presentedVisual_==view->document()->visualRevision())interactiveFrameMs_=elapsed_.nsecsElapsed()/1e6;if(!ready())return;if(expectedCurveX_){const auto point=view->selectedCurvePoint();require(point&&std::abs(point->x()-*expectedCurveX_)<1e-8,"The benchmark curve point did not move exactly one pixel");}complete();
    }catch(const std::exception &error){fail(QString::fromUtf8(error.what()));}}
public:
    UiBenchmark(MainWindow &window,QDir output,QJsonObject inputs,QJsonArray steps):QObject(&window),window_(window),output_(std::move(output)),steps_(std::move(steps)),inputs_(std::move(inputs)){connect(&rapidTimer_,&QTimer::timeout,this,[this]{try{auto *view=window_.canvas();require(view,"Missing rapid-input canvas");QElapsedTimer eventTime;eventTime.start();const int i=rapidIndex_++;QString phase;
        if(operation_==s("panBurst")){
            if(i>=100){mouse(view,QEvent::MouseButtonRelease,rapidPoint_,Qt::LeftButton,Qt::NoButton);rapidRunning_=false;rapidTimer_.stop();return;}
            const double offset=i<50?i+1:99-i;
            const auto point=rapidPoint_+QPointF(offset*1.5,offset);
            mouse(view,QEvent::MouseMove,point,Qt::NoButton,Qt::LeftButton);
            const auto inputMs=eventTime.nsecsElapsed()/1e6;view->repaint();if(surface_)surface_->repaint();
            rapidTrace_.append(QJsonObject{{s("ms"),eventTime.nsecsElapsed()/1e6},{s("inputMs"),inputMs},
                {s("zoom"),view->zoom()},{s("pending"),view->property("cameraPending").toBool()},
                {s("sourceScale"),view->property("zoomSourceScale").toDouble()}});
            return;
        }
        if(operation_==s("wheelBurst")){
            if(i>=100){rapidRunning_=false;rapidTimer_.stop();return;}
            const int angle=i<45?120:i<90?-120:i%2?120:-120;rapidExpectedZoom_=std::clamp(rapidExpectedZoom_*std::pow(view->wheelZoomStep,angle/120.),.01,32.);const double started=elapsed_.nsecsElapsed()/1e6;
            QWheelEvent wheel(rapidPoint_,view->mapToGlobal(rapidPoint_),{},QPoint(0,angle),Qt::NoButton,Qt::AltModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(view,&wheel);const double inputMs=eventTime.nsecsElapsed()/1e6;view->repaint();if(surface_)surface_->repaint();
            rapidTrace_.append(QJsonObject{{s("startedMs"),started},{s("ms"),eventTime.nsecsElapsed()/1e6},{s("inputMs"),inputMs},{s("angle"),angle},{s("zoom"),view->zoom()},{s("targetZoom"),rapidExpectedZoom_},{s("pending"),view->property("cameraPending").toBool()},{s("sourceScale"),view->property("zoomSourceScale").toDouble()},{s("shownVisual"),double(view->property("displayedContentVisual").toULongLong())},{s("inputVisual"),double(view->document()->visualRevision())}});return;
        }
        if(operation_==s("smoothDrag")){
            if(i==0)mouse(view,QEvent::MouseButtonPress,rapidPoint_,Qt::LeftButton,Qt::LeftButton);
            else if(i<=90){const int step=i<=45?i:92-i;mouse(view,QEvent::MouseMove,rapidPoint_+QPointF(step*2,step*.5),Qt::NoButton,Qt::LeftButton);const auto revision=view->document()->visualRevision();moveTimes_[revision]=elapsed_.nsecsElapsed()/1e6;view->repaint();const auto shown=view->property("displayedContentVisual").toULongLong();const bool updated=shown!=lastMoveVisual_;if(updated&&moveTimes_.contains(shown))++moveUpdates_;lastMoveVisual_=shown;rapidTrace_.append(QJsonObject{{s("ms"),eventTime.nsecsElapsed()/1e6},{s("lagMs"),moveTimes_.contains(shown)?elapsed_.nsecsElapsed()/1e6-moveTimes_[shown]:-1},{s("updated"),updated},{s("inputVisual"),double(revision)},{s("shownVisual"),double(shown)},{s("sceneActive"),view->property("moveSceneActive").toBool()},{s("compositeMs"),view->property("moveSceneCompositeMs").toDouble()}});}
            else{require(view->property("moveSceneActive").toBool()&&!moveTimes_.isEmpty()&&moveUpdates_>=std::max(1,int(std::ceil(moveTimes_.size()*.8))),"Material content did not keep up with drag inputs");if(step_.contains(s("immediateScreenshot")))window_.grab().save(target(step_.value(s("immediateScreenshot")).toString()));displayMs_=elapsed_.nsecsElapsed()/1e6;mouse(view,QEvent::MouseButtonRelease,rapidPoint_+QPointF(4,1),Qt::LeftButton,Qt::NoButton);require(view->document()->canUndo(),"Smooth drag did not commit");rapidRunning_=false;rapidTimer_.stop();}return;
        }
        if(i==0||i==32){phase=s("press");mouse(view,QEvent::MouseButtonPress,rapidPoint_,Qt::LeftButton,Qt::LeftButton);}
        else if(i>=1&&i<=10){phase=s("move-0");mouse(view,QEvent::MouseMove,rapidPoint_+QPointF(i*2,i),Qt::NoButton,Qt::LeftButton);}
        else if(i==11||i==43){phase=s("release");rapidPoint_+=QPointF(20,10);mouse(view,QEvent::MouseButtonRelease,rapidPoint_,Qt::LeftButton,Qt::NoButton);if(i==43){require(view->document()->canUndo(),"Rapid movement did not commit");rapidRunning_=false;rapidTimer_.stop();}}
        else if(i>=12&&i<=31){phase=s("wheel");QWheelEvent wheel(rapidPoint_,view->mapToGlobal(rapidPoint_),{},QPoint(0,120),Qt::NoButton,Qt::AltModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(view,&wheel);}
        else{const int step=i-32;phase=s("move-1");mouse(view,QEvent::MouseMove,rapidPoint_+QPointF(step*2,step),Qt::NoButton,Qt::LeftButton);}
        view->repaint();rapidTrace_.append(QJsonObject{{s("phase"),phase},{s("ms"),eventTime.nsecsElapsed()/1e6}});
    }catch(const std::exception &e){fail(QString::fromUtf8(e.what()));}});timer_.setInterval(5);connect(&timer_,&QTimer::timeout,this,[this]{tick();});timer_.start();QTimer::singleShot(0,this,[this]{next();});}
};
int runUiBenchmark(QApplication &application,const QString &planPath){QFile file(planPath);require(file.open(QIODevice::ReadOnly)&&file.size()<=1024*1024,"Invalid benchmark plan");const auto plan=QJsonDocument::fromJson(file.readAll()).object();require(plan.value(s("schema")).toInt()==1,"Unsupported benchmark plan");const auto steps=plan.value(s("steps")).toArray();require(!steps.isEmpty()&&steps.size()<=256,"Invalid benchmark step count");const auto path=QFileInfo(plan.value(s("outputRoot")).toString()).absoluteFilePath();require(!QFileInfo::exists(path),"Benchmark output directory already exists");const auto inputs=plan.value(s("inputs")).toObject();for(auto it=inputs.begin();it!=inputs.end();++it){const auto entry=it.value().toObject();require(digest(entry.value(s("path")).toString())==entry.value(s("sha256")).toString().toLatin1(),"Benchmark input SHA256 differs");}require(QDir().mkpath(path),"Cannot create benchmark output directory");QDir output(path);
    const auto seed=plan.value(s("seedViewports")).toString();
    if(!seed.isEmpty()){
        QDir cache(output.filePath(s("profile/viewports")));require(cache.mkpath(s(".")),"Cannot seed viewport cache");
        qint64 total=0;
        for(const auto &file:QDir(seed).entryInfoList({s("*.png"),s("*.rgba")},QDir::Files|QDir::NoSymLinks)){
            total+=file.size();require(total<=768LL*1024*1024&&file.completeBaseName().size()==64&&
                QFile::copy(file.absoluteFilePath(),cache.filePath(file.fileName())),"Invalid viewport seed");
        }
    }
    QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,output.filePath(s("qt-settings")));QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,output.filePath(s("qt-settings-system")));QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);RuntimeDiagnostics diagnostics(output.filePath(s("profile")));MainWindow window(nullptr,output.filePath(s("profile")));window.resize(std::clamp(plan.value(s("windowWidth")).toInt(1440),1000,4096),std::clamp(plan.value(s("windowHeight")).toInt(920),680,2160));UiBenchmark driver(window,output,inputs,steps);window.show();return application.exec();}
}
