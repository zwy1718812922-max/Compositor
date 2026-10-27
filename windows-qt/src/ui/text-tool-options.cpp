#include "editor-number.h"
#include "main-window.h"
#include "color-picker.h"
#include "domain/layer-commands.h"
#include "render/text-layout.h"
#include <QFontComboBox>
#include <QToolBar>
#include <QToolButton>
#include <QPushButton>
#include <QComboBox>
#include <QJsonDocument>
#include <QSignalBlocker>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
void MainWindow::changeTextToolProperty(const QString &key,const QJsonValue &value){
    auto *view=canvas();if(!view)return;const auto doc=view->document();const auto *layer=doc->snapshot().find(doc->snapshot().activeId());if(layer&&layer->type()==s("text")){const auto update=[&](Snapshot &state){auto *target=state.find(state.activeId());if(!target||layerLocked(state,*target))return;target->properties[key]=value;clearTextCache(*target);};if(doc->inTransaction()&&view->textEditor())doc->preview(update);else if(!doc->inTransaction())doc->edit(QStringLiteral("文字属性"),update);}else{auto properties=layerDefaults_.apply(baseLayer(s("text"),s("Text")));properties[key]=value;layerDefaults_.remember(properties);settings_->setValue(s("layerDefaults"),QJsonDocument(layerDefaults_.values()).toJson(QJsonDocument::Compact));}refresh();
}
void MainWindow::setupTextToolOptions(){
    auto *bar=addToolBar(QStringLiteral("文字选项"));bar->setObjectName(s("text-tool-options"));auto *font=new QFontComboBox(bar);font->setObjectName(s("type-font"));font->setFixedWidth(180);bar->addWidget(font);auto *size=new EditorNumber(bar);size->setObjectName(s("type-size"));size->setRange(1,1000);size->setDecimals(2);size->setFixedWidth(70);bar->addWidget(size);auto *bold=new QToolButton(bar);bold->setObjectName(s("type-bold"));bold->setText(s("B"));bold->setCheckable(true);bold->setToolTip(QStringLiteral("粗体"));bar->addWidget(bold);auto *color=new QPushButton(bar);color->setObjectName(s("type-color"));color->setFixedSize(30,24);color->setToolTip(QStringLiteral("文字颜色"));bar->addWidget(color);auto *align=new QComboBox(bar);align->setObjectName(s("type-align"));const QStringList keys{s("left"),s("center"),s("right"),s("justify-left"),s("justify-center"),s("justify-right"),s("justify-all")},labels{QStringLiteral("左对齐"),QStringLiteral("居中对齐"),QStringLiteral("右对齐"),QStringLiteral("末行左对齐"),QStringLiteral("末行居中对齐"),QStringLiteral("末行右对齐"),QStringLiteral("全部两端对齐")};for(int i=0;i<keys.size();++i)align->addItem(labels[i],keys[i]);bar->addWidget(align);for(bool accept:{false,true}){auto *button=new QPushButton(accept?QStringLiteral("完成 ✓"):QStringLiteral("取消"),bar);button->setObjectName(accept?s("type-commit"):s("type-cancel"));bar->addWidget(button);connect(button,&QPushButton::clicked,this,[this,accept]{if(canvas())canvas()->finishText(accept);refresh();});}
    connect(font,&QFontComboBox::currentFontChanged,this,[this](const QFont &font){changeTextToolProperty(s("font"),font.family());});connect(size,&QDoubleSpinBox::editingFinished,this,[this,size]{changeTextToolProperty(s("fontSize"),size->value());});connect(bold,&QToolButton::clicked,this,[this](bool checked){changeTextToolProperty(s("bold"),checked);});connect(align,&QComboBox::activated,this,[this,align]{changeTextToolProperty(s("align"),align->currentData().toString());});connect(color,&QPushButton::clicked,this,[this,color]{if(!canvas())return;const auto *layer=canvas()->document()->snapshot().find(canvas()->document()->snapshot().activeId());if(layer&&layer->type()==s("text")){if(auto *button=inspector_->findChild<QPushButton *>(s("property-color")))button->click();}else{const auto selected=chooseNativeColor(lastTextColor(),color,QStringLiteral("文字颜色"),s("text"));if(selected.isValid())changeTextToolProperty(s("color"),selected.name());}refresh();});
}
void MainWindow::refreshTextToolOptions(){
    auto *bar=findChild<QToolBar *>(s("text-tool-options"));if(!bar)return;auto *view=canvas();bar->setVisible(view&&view->tool==s("text"));if(!view)return;const auto *layer=view->document()->snapshot().find(view->document()->snapshot().activeId());const auto properties=layer&&layer->type()==s("text")?layer->properties:layerDefaults_.apply(baseLayer(s("text"),s("Text")));auto *font=bar->findChild<QFontComboBox *>(s("type-font"));auto *size=bar->findChild<QDoubleSpinBox *>(s("type-size"));auto *bold=bar->findChild<QToolButton *>(s("type-bold"));auto *align=bar->findChild<QComboBox *>(s("type-align"));const QSignalBlocker f(font),z(size),b(bold),a(align);if(!font->hasFocus())font->setCurrentFont(QFont(properties.value(s("font")).toString(s("Microsoft YaHei"))));if(!size->hasFocus())size->setValue(properties.value(s("fontSize")).toDouble(64));bold->setChecked(properties.value(s("bold")).toBool());align->setCurrentIndex(align->findData(properties.value(s("align")).toString(s("left"))));bar->findChild<QPushButton *>(s("type-color"))->setStyleSheet(s("background:")+properties.value(s("color")).toString(lastTextColor().name())+s(";border:1px solid #aaa;border-radius:4px;"));for(auto *action:bar->actions())if(auto *widget=bar->widgetForAction(action);widget&&(widget->objectName()==s("type-commit")||widget->objectName()==s("type-cancel")))action->setVisible(view->textEditor()!=nullptr);
}
}
