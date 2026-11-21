#include "editor-number.h"
#include "color-picker.h"
#include "main-window.h"
#include "domain/curves.h"
#include "domain/layer-commands.h"
#include <QColorDialog>
#include <QComboBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QScopeGuard>
#include <stdexcept>
#include <QSpinBox>
#include <QStatusBar>
#include <QToolBar>
#include <QJsonDocument>
#include <algorithm>
#include <tuple>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
void MainWindow::setCurveDefaults(const QJsonObject &shape){
    if(shape.isEmpty()){auto values=layerDefaults_.values();values.remove(s("curve"));layerDefaults_=LayerDefaults(values);}
    else{auto layer=baseLayer(s("shape"),s("Curve defaults"));layer[s("shape")]=shape;layerDefaults_.remember(layer);}
    const auto defaults=layerDefaults_.applyCurve(curveSettings(s("interpolate"),{}));settings_->setValue(s("layerDefaults"),QJsonDocument(layerDefaults_.values()).toJson(QJsonDocument::Compact));
    for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i))){view->curveDegree=defaults.value(s("degree")).toInt(3);view->curveStyle=defaults.value(s("pathStyle")).toString(s("solid"));if(shape.isEmpty()){view->preferredPenTool=s("penInterpolate");view->curveSnapping=true;view->curveReference=true;view->curveDistance=0;}}
    if(shape.isEmpty()){settings_->setValue(s("curve/tool"),s("penInterpolate"));settings_->setValue(s("curve/snapping"),true);settings_->setValue(s("curve/reference"),true);settings_->setValue(s("curve/distance"),0);}settings_->sync();
}
void MainWindow::editToolStroke(bool curve){
    const QPointer<CanvasView> view=canvas();if(!view)return;const auto document=view->document();const auto originalDefaults=layerDefaults_.values();const auto original=curve?view->curveToolSettings():shapeToolSettings();QStringList ids;
    if(curve&&!view->curveDrawing()){const auto *layer=document->snapshot().find(document->snapshot().activeId());if(layer&&layer->type()==s("shape")&&layer->properties.value(s("shape")).toObject().value(s("kind"))==s("path"))ids.append(layer->id());}else if(!curve)ids=shapeToolTargets();
    for(const auto &id:ids)if(layerLocked(document->snapshot(),*document->snapshot().find(id)))throw std::runtime_error("Unlock the selected shapes before changing color");
    const bool owned=!ids.isEmpty();if(owned&&document->inTransaction())throw std::runtime_error("Finish the current edit before changing stroke color");if(owned)document->begin(QStringLiteral("描边颜色"));const auto serial=document->transactionSerial();bool done=false;
    const auto rollback=qScopeGuard([&]{if(!done&&owned&&document->inTransaction()&&document->transactionSerial()==serial)document->cancel();});
    const auto preview=[&](QColor color){if(!view||canvas()!=view)return;try{if(owned){if(!document->inTransaction()||document->transactionSerial()!=serial)return;document->preview([&](Snapshot &state){for(const auto &id:ids){auto *layer=state.find(id);if(!layer)return;auto shape=layer->properties.value(s("shape")).toObject();shape[s("stroke")]=color.name();layer->properties[s("shape")]=shape;}});refresh();}else if(curve)view->setCurveOption(s("stroke"),color.name());else changeShapeOptions([&](QJsonObject &shape){shape[s("stroke")]=color.name();});}catch(const std::exception &e){statusBar()->showMessage(QString::fromUtf8(e.what()),10000);}};
    const auto selected=chooseNativeColor(QColor(original.value(s("stroke")).toString(s("#000000"))),this,curve?QStringLiteral("曲线颜色"):QStringLiteral("形状描边"),{},preview);
    if(owned&&document->inTransaction()&&document->transactionSerial()==serial){if(selected.isValid())document->commit();else document->cancel();}if(!selected.isValid()){if(curve&&!owned&&view)view->setCurveOption(s("stroke"),original.value(s("stroke")));layerDefaults_=LayerDefaults(originalDefaults);settings_->setValue(s("layerDefaults"),QJsonDocument(originalDefaults).toJson(QJsonDocument::Compact));}done=true;refresh();
}
void MainWindow::setupCurveAppearance(){
    addToolBarBreak();auto *bar=addToolBar(QStringLiteral("曲线外观"));bar->setObjectName(s("curve-appearance"));
    const auto choice=[&](const char *key,const std::vector<std::pair<QString,QString>> &items){auto *field=new QComboBox(bar);field->setObjectName(s("curve-tool-")+s(key));for(const auto &[value,label]:items)field->addItem(label,value);bar->addWidget(field);connect(field,&QComboBox::activated,this,[this,field,key=QString::fromLatin1(key)]{run([&]{if(!canvas())return;if(key==s("mode"))canvas()->changeTool(field->currentData().toString());else canvas()->setCurveOption(key,field->currentData().toString());});});};
    choice("mode",{{s("penInterpolate"),QStringLiteral("内插点曲线")},{s("penControl"),QStringLiteral("控制点曲线")}});choice("pathStyle",{{s("solid"),QStringLiteral("实线")},{s("dash"),QStringLiteral("虚线")},{s("path"),QStringLiteral("仅路径")}});
    auto *color=new QPushButton(QStringLiteral("曲线颜色"),bar);color->setObjectName(s("curve-tool-stroke"));bar->addWidget(color);connect(color,&QPushButton::clicked,this,[this]{run([&]{editToolStroke(true);});});
    for(const auto &[key,label,low,high]:std::vector<std::tuple<QString,QString,double,double>>{{s("strokeWidth"),QStringLiteral("线宽 "),.1,500},{s("dashLength"),QStringLiteral("线段 "),.1,10000},{s("dashGap"),QStringLiteral("间距 "),.1,10000}}){auto *field=new EditorNumber(bar);field->setObjectName(s("curve-tool-")+key);field->setRange(low,high);field->setDecimals(3);field->setSingleStep(.1);field->setPrefix(label);bar->addWidget(field);connect(field,&QDoubleSpinBox::editingFinished,this,[this,field,key]{run([&]{if(canvas())canvas()->setCurveOption(key,field->value());});});}
    choice("lineCap",{{s("round"),QStringLiteral("圆头")},{s("butt"),QStringLiteral("直角端点")}});choice("closure",{{s("smooth"),QStringLiteral("平滑闭合")},{s("sharp"),QStringLiteral("尖角闭合")}});bar->addAction(action(s("curveResetDefaults"),QStringLiteral("恢复曲线默认设置"),{},[this]{setCurveDefaults({});statusBar()->showMessage(QStringLiteral("已恢复新建曲线的默认设置。"),10000);}));
}
void MainWindow::refreshCurveAppearance(){
    auto *bar=findChild<QToolBar *>(s("curve-appearance"));if(!bar)return;auto *view=canvas();bar->setVisible(view&&(view->tool==s("penInterpolate")||view->tool==s("penControl")));if(!view)return;const auto shape=view->curveToolSettings();const auto *layer=view->document()->snapshot().find(view->document()->snapshot().activeId());const bool locked=!view->curveDrawing()&&layer&&layer->type()==s("shape")&&layer->properties.value(s("shape")).toObject().value(s("kind"))==s("path")&&layerLocked(view->document()->snapshot(),*layer);const bool drawing=shape.value(s("pathStyle"))!=s("path");
    if(auto *degree=findChild<QSpinBox *>(s("curve-degree"))){QSignalBlocker guard(degree);degree->setValue(shape.value(s("degree")).toInt(3));degree->setEnabled(!locked);}
    for(const auto &key:{s("strokeWidth"),s("dashLength"),s("dashGap")})if(auto *field=bar->findChild<QDoubleSpinBox *>(s("curve-tool-")+key)){QSignalBlocker guard(field);if(!field->hasFocus())field->setValue(shape.value(key).toDouble());field->setEnabled(!locked&&drawing&&(key==s("strokeWidth")||shape.value(s("pathStyle"))==s("dash")));}
    for(const auto &key:{s("mode"),s("pathStyle"),s("lineCap"),s("closure")})if(auto *field=bar->findChild<QComboBox *>(s("curve-tool-")+key)){QSignalBlocker guard(field);const auto value=key==s("mode")?view->preferredPenTool:shape.value(key).toString();field->setCurrentIndex(std::max(0,field->findData(value)));field->setEnabled(key==s("mode")||(!locked&&(key!=s("lineCap")||(drawing&&!shape.value(s("closed")).toBool()))));}
    if(auto *button=bar->findChild<QPushButton *>(s("curve-tool-stroke"))){button->setToolTip(shape.value(s("stroke")).toString());button->setEnabled(!locked&&drawing);button->setStyleSheet(s("border-bottom:3px solid ")+shape.value(s("stroke")).toString());}
}
}
