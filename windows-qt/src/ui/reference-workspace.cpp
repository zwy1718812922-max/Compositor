#include "editor-number.h"
#include <QApplication>
#include <QKeyEvent>
#include "dock-activation.h"
#include "main-window.h"
#include "editor-icons.h"
#include "editor-theme.h"
#include <cmath>
#include "domain/affine.h"
#include "domain/layer-commands.h"
#include <QAbstractSpinBox>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QEvent>
#include <QFontComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenuBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>
#include <QStatusBar>
#include <QToolBar>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidgetItemIterator>
#include <QWindow>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
static void schedulePaletteSizing(QToolBar *bar){
    if(bar->property("paletteSizingQueued").toBool())return;bar->setProperty("paletteSizingQueued",true);
    QTimer::singleShot(0,bar,[bar]{
        bar->setProperty("paletteSizingQueued",false);if(!bar->isVisible()||bar->orientation()!=Qt::Vertical)return;
        const auto margins=bar->layout()?bar->layout()->contentsMargins():bar->contentsMargins();int reserved=margins.top()+margins.bottom(),items=0;QList<QToolButton *> buttons;
        // Overflow hides action widgets, not the actions themselves. Count all
        // requested items so the color control can return from the overflow.
        for(auto *entry:bar->actions())if(entry->isVisible())if(auto *widget=bar->widgetForAction(entry)){
            ++items;if(auto *button=qobject_cast<QToolButton *>(widget);button&&!entry->isSeparator()&&button->objectName()!=s("qt_toolbar_ext_button"))buttons.append(button);
            else reserved+=widget->minimumHeight()==widget->maximumHeight()?widget->minimumHeight():std::max(widget->minimumHeight(),std::max(0,widget->sizeHint().height()));
        }
        if(buttons.isEmpty())return;int spacing=bar->layout()?bar->layout()->spacing():-1;if(spacing<0)spacing=bar->style()->pixelMetric(QStyle::PM_ToolBarItemSpacing,nullptr,bar);reserved+=std::max(0,items-1)*std::max(0,spacing);
        const int height=std::clamp((bar->height()-reserved)/int(buttons.size()),26,34),icon=std::min(24,height-6);const QSize extent(42,height),iconSize(icon,icon);
        for(auto *button:buttons){if(button->minimumSize()!=extent||button->maximumSize()!=extent)button->setFixedSize(extent);if(button->iconSize()!=iconSize)button->setIconSize(iconSize);}
    });
}
static void labelOption(QToolBar *bar,QWidget *field,const QString &caption,int width,const QString &help){
    if(!field)return;QAction *original=nullptr;for(auto *entry:bar->actions())if(bar->widgetForAction(entry)==field){original=entry;break;}if(!original)return;
    auto *group=new QWidget(bar);group->setObjectName(field->objectName()+s("-group"));group->setProperty("optionField",field->objectName());group->setProperty("toolOptionGroup",true);auto *row=new QHBoxLayout(group);row->setContentsMargins(4,0,7,0);row->setSpacing(6);if(!caption.isEmpty())row->addWidget(new QLabel(caption,group));field->setFixedHeight(26);field->setFixedWidth(width);field->setToolTip(help);field->setAccessibleName(caption.isEmpty()?help:caption);group->setToolTip(help);if(auto *spin=qobject_cast<QDoubleSpinBox *>(field))spin->setPrefix({});if(auto *spin=qobject_cast<QSpinBox *>(field))spin->setPrefix({});bar->insertWidget(original,group);bar->removeAction(original);row->addWidget(field);field->show();
}
void MainWindow::setupReferenceWorkspace(){
    menuBar()->setFixedHeight(32);setMinimumSize(1000,680);setAnimated(false);
    auto *tools=findChild<QToolBar *>(s("tools"));tools->setFixedWidth(52);tools->setIconSize({24,24});for(auto *entry:tools->actions())if(auto *button=qobject_cast<QToolButton *>(tools->widgetForAction(entry))){button->setFixedSize(42,34);button->setIconSize({24,24});}schedulePaletteSizing(tools);
    auto *row=findChild<QToolBar *>(s("workspace-options-row"));row->setFixedHeight(46);auto *scroll=findChild<QScrollArea *>(s("context-options-scroll"));scroll->setFixedHeight(44);scroll->setMinimumWidth(0);scroll->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);scroll->widget()->setObjectName(s("context-options-body"));scroll->widget()->layout()->setContentsMargins(0,0,0,0);
    auto *home=new QToolButton(row);home->setObjectName(s("workspace-home"));home->setIcon(editorIcon(s("home")));home->setIconSize({24,24});home->setFixedSize(48,38);home->setToolTip(QStringLiteral("主页：新建、打开与最近项目；当前文档保持打开"));row->insertWidget(row->actions().front(),home);connect(home,&QToolButton::clicked,this,[this]{setHomeVisible(true);});
    auto *options=findChild<QToolBar *>(s("tool-options"));if(auto *name=findChild<QLabel *>(s("current-tool-name"))){name->hide();for(auto *entry:options->actions())if(options->widgetForAction(entry)==name)entry->setVisible(false);}
    auto *current=new QToolButton(options);current->setObjectName(s("current-tool-button"));current->setIconSize({24,24});current->setFixedSize(44,32);current->setPopupMode(QToolButton::InstantPopup);auto *menu=new QMenu(current);for(auto *entry:tools->actions())if(!entry->isSeparator()&&!entry->text().isEmpty())menu->addAction(entry);current->setMenu(menu);options->insertWidget(options->actions().front(),current);
    const QStringList alignmentNames{QStringLiteral("左对齐"),QStringLiteral("水平居中"),QStringLiteral("右对齐"),QStringLiteral("顶对齐"),QStringLiteral("垂直居中"),QStringLiteral("底对齐"),QStringLiteral("水平分布"),QStringLiteral("垂直分布")};
    auto *alignments=new QWidget(options);alignments->setObjectName(s("move-alignment"));alignments->setProperty("toolOptionGroup",true);auto *alignmentRow=new QHBoxLayout(alignments);alignmentRow->setContentsMargins(12,0,8,0);alignmentRow->setSpacing(4);for(int i=0;i<alignmentNames.size();++i){auto *command=action(s("align-")+QString::number(i),alignmentNames[i],{},[this,i]{alignReferenceLayers(i);});command->setIcon(editorIcon(s("align-")+QString::number(i)));command->setToolTip(alignmentNames[i]+(i<6?QStringLiteral("；单个图层对齐画布，多个图层对齐选择范围"):QStringLiteral("；选择至少三个图层")));auto *button=new QToolButton(alignments);button->setDefaultAction(command);button->setIconSize({20,20});button->setFixedSize(28,28);alignmentRow->addWidget(button);}options->addWidget(alignments);
    auto *more=new QToolButton(options);more->setObjectName(s("move-more"));more->setText(QStringLiteral("···"));more->setFixedSize(30,28);more->setToolTip(QStringLiteral("移动工具选项"));auto *moreMenu=new QMenu(more);moreMenu->addAction(findChild<QAction *>(s("snap")));moreMenu->addAction(findChild<QAction *>(s("showTransform")));more->setMenu(moreMenu);more->setPopupMode(QToolButton::InstantPopup);options->addWidget(more);
    const struct Field{const char *bar;const char *name;QString label;int width;QString help;} fields[]{
        {"tool-options","brush-size",QStringLiteral("大小"),64,QStringLiteral("画笔直径，单位像素；输入数值或拖动数字调整")},
        {"tool-options","brush-hardness",QStringLiteral("硬度"),64,QStringLiteral("画笔边缘硬度，0% 为柔边，100% 为硬边")},
        {"tool-options","brush-opacity",QStringLiteral("不透明度"),66,QStringLiteral("整笔覆盖上限；同一笔重叠不会超过此值")},
        {"tool-options","brush-flow",QStringLiteral("流量"),64,QStringLiteral("每次落点的着色量；低流量可渐进叠色")},
        {"tool-options","move-auto-select-mode",{},78,QStringLiteral("自动选择图层或图层组")},
        {"selection-options","selection-mode",QStringLiteral("选区"),108,QStringLiteral("新建、添加、减去或交叉选区；Shift 添加，Alt 减去")},
        {"selection-options","selection-tolerance",QStringLiteral("容差"),58,QStringLiteral("颜色选择的容差，范围 0–255")},
        {"selection-options","selection-size",QStringLiteral("大小"),58,QStringLiteral("快速选择画笔直径，单位像素")},
        {"eyedropper-options","eyedropper-size",QStringLiteral("取样大小"),108,QStringLiteral("点取样或指定范围的平均颜色")},
        {"eyedropper-options","eyedropper-scope",QStringLiteral("取样"),140,QStringLiteral("从当前图层或全部可见图层取样")},
        {"text-tool-options","type-font",{},172,QStringLiteral("文字字体")},
        {"text-tool-options","type-size",QStringLiteral("字号"),60,QStringLiteral("文字字号，支持小数")},
        {"text-tool-options","type-align",QStringLiteral("对齐"),106,QStringLiteral("文字段落对齐方式")},
        {"gradient-options","tool-gradient-type",QStringLiteral("类型"),100,QStringLiteral("渐变的几何类型")},
        {"gradient-options","tool-gradient-preset",QStringLiteral("预设"),116,QStringLiteral("选择已支持的渐变预设")},
        {"curve-options","curve-degree",QStringLiteral("阶数"),54,QStringLiteral("曲线阶数")},
        {"curve-options","curve-distance",QStringLiteral("距离"),62,QStringLiteral("曲线距离参数")},
        {"artboard-options","artboard-width",QStringLiteral("宽度"),74,QStringLiteral("画板宽度，单位像素")},
        {"artboard-options","artboard-height",QStringLiteral("高度"),74,QStringLiteral("画板高度，单位像素")}
    };
    for(const auto &entry:fields)if(auto *bar=findChild<QToolBar *>(s(entry.bar)))labelOption(bar,bar->findChild<QWidget *>(s(entry.name)),entry.label,entry.width,entry.help);
    for(auto *bar:scroll->findChildren<QToolBar *>()){bar->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);bar->setIconSize({20,20});for(auto *button:bar->findChildren<QToolButton *>()){button->setMinimumHeight(28);if(button->toolTip().isEmpty()){const auto name=button->defaultAction()?button->defaultAction()->text():button->text();button->setToolTip(name);button->setAccessibleName(name);}}for(auto *field:bar->findChildren<QAbstractSpinBox *>())if(field->maximumWidth()>140)field->setFixedWidth(76);for(auto *combo:bar->findChildren<QComboBox *>())if(combo->maximumWidth()>200)combo->setFixedWidth(126);}
    if(auto *snap=findChild<QCheckBox *>(s("move-snap")))snap->setToolTip(QStringLiteral("移动时吸附到图层和参考线；按住 Alt 暂时关闭吸附"));
    auto *stepSlot=new QWidget(row);stepSlot->setObjectName(s("zoom-step-slot"));stepSlot->setFixedWidth(242);auto *stepRow=new QHBoxLayout(stepSlot);stepRow->setContentsMargins(24,0,8,0);stepRow->setSpacing(6);
    auto *stepBody=new QWidget(stepSlot);stepBody->setObjectName(s("zoom-step-body"));auto *stepLayout=new QHBoxLayout(stepBody);stepLayout->setContentsMargins(0,0,0,0);stepLayout->setSpacing(6);auto *stepLabel=new QLabel(QStringLiteral("缩放步进"));stepLayout->addWidget(stepLabel);
    auto *step=new QSlider(Qt::Horizontal,stepBody);step->setObjectName(s("zoom-step"));step->setRange(1,30);step->setValue(qRound((settings_->value(s("zoom/wheelStep"),1.08).toDouble()-1)*100));step->setFixedWidth(96);step->setToolTip(QStringLiteral("Alt＋滚轮每档缩放百分比"));stepLayout->addWidget(step);auto *stepValue=new QLabel(QString::number(step->value())+s("%"));stepValue->setFixedWidth(30);stepLayout->addWidget(stepValue);stepRow->addWidget(stepBody);stepBody->hide();auto *contextLayout=qobject_cast<QHBoxLayout *>(scroll->widget()->layout());stepSlot->setParent(scroll->widget());contextLayout->insertWidget(contextLayout->count()-2,stepSlot);qApp->installEventFilter(this);
    connect(step,&QSlider::valueChanged,this,[this,stepValue](int value){stepValue->setText(QString::number(value)+s("%"));settings_->setValue(s("zoom/wheelStep"),1+value/100.);for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i)))view->wheelZoomStep=1+value/100.;});
    auto *zoom=new QLineEdit(this);zoom->setObjectName(s("workspace-zoom"));zoom->setProperty("numericScrub",true);zoom->setProperty("scrubMinimum",.5);zoom->setProperty("scrubMaximum",3200);zoom->setFixedWidth(84);zoom->setAlignment(Qt::AlignCenter);zoom->setMaxLength(10);zoom->setToolTip(QStringLiteral("画布缩放比例；Alt + 滚轮缩放，滚轮上下滚动，Shift + 滚轮左右滚动"));statusBar()->insertWidget(0,zoom);connect(zoom,&QLineEdit::editingFinished,this,[this,zoom]{if(auto *view=canvas()){auto value=zoom->text().trimmed();value.remove(QLatin1Char('%'));bool valid=false;const double percent=value.toDouble(&valid);if(valid&&std::isfinite(percent))view->setZoom(percent/100,QPointF(view->width()/2.,view->height()/2.));zoom->clearFocus();refreshViewportStatus();}});
    if(auto *layersDock=findChild<QDockWidget *>(s("layers-dock"))){auto *body=layersDock->widget();auto *column=qobject_cast<QVBoxLayout *>(body->layout());auto *search=body->findChild<QLineEdit *>(s("layer-search"));column->removeWidget(search);auto *filters=new QHBoxLayout;filters->setSpacing(4);search->setMaximumWidth(140);search->setPlaceholderText(QStringLiteral("搜索图层"));filters->addWidget(search,1);for(const auto &entry:std::vector<std::tuple<QString,QString,QString>>{{s("raster"),s("photo"),QStringLiteral("像素图层")},{s("adjustment"),s("circle-half-2"),QStringLiteral("调整图层")},{s("text"),s("typography"),QStringLiteral("文字图层")},{s("shape"),s("rectangle"),QStringLiteral("形状图层")},{s("group"),s("folder"),QStringLiteral("图层组")}}){const auto &[kind,icon,label]=entry;auto *button=new QToolButton(body);button->setObjectName(s("layer-filter-")+kind);button->setIcon(editorIcon(icon));button->setIconSize({16,16});button->setFixedSize(24,24);button->setCheckable(true);button->setToolTip(QStringLiteral("筛选")+label+QStringLiteral("；再次点击显示全部"));filters->addWidget(button);connect(button,&QToolButton::clicked,this,[this,kind](bool checked){setProperty("layerTypeFilter",checked?kind:QString());refreshReferenceWorkspace();});}filters->addStretch();column->insertLayout(0,filters);
        auto *locks=new QHBoxLayout;locks->setSpacing(5);locks->addWidget(new QLabel(QStringLiteral("锁定:"),body));auto *lock=new QToolButton(body);lock->setObjectName(s("layer-lock"));lock->setIcon(editorIcon(s("lock")));lock->setIconSize({16,16});lock->setFixedSize(24,24);lock->setCheckable(true);lock->setToolTip(QStringLiteral("锁定或解锁当前选中的图层"));locks->addWidget(lock);locks->addStretch();column->insertLayout(2,locks);connect(lock,&QToolButton::clicked,this,[this](bool checked){run([&]{if(auto *view=canvas())view->document()->edit(checked?QStringLiteral("锁定图层"):QStringLiteral("解锁图层"),[checked](Snapshot &state){auto ids=state.selectedLayers;if(ids.isEmpty())ids.insert(state.activeId());for(const auto &id:ids)if(auto *layer=state.find(id))layer->properties[s("locked")]=checked;});});});
    }
    if(auto *brush=findChild<QDockWidget *>(s("brush-dock"))){auto *body=brush->widget();auto *layout=qobject_cast<QVBoxLayout *>(body->layout());auto *slider=body->findChild<QSlider *>(s("preset-size"));if(layout&&slider){for(auto *label:body->findChildren<QLabel *>(QString(),Qt::FindDirectChildrenOnly))if(label->text()==QStringLiteral("画笔大小")){layout->removeWidget(label);label->hide();}layout->removeWidget(slider);auto *sizeRow=new QHBoxLayout;sizeRow->addWidget(new QLabel(QStringLiteral("大小:"),body));sizeRow->addWidget(slider,1);auto *size=new EditorInteger(body);size->setObjectName(s("brush-panel-size"));size->setRange(1,500);size->setValue(slider->value());size->setSuffix(QStringLiteral(" 像素"));size->setFixedWidth(86);sizeRow->addWidget(size);connect(size,&QSpinBox::valueChanged,slider,&QSlider::setValue);connect(slider,&QSlider::valueChanged,size,&QSpinBox::setValue);layout->insertLayout(0,sizeRow);layout->setSpacing(5);layout->setContentsMargins(8,6,8,4);}}
    for(auto *dock:findChildren<QDockWidget *>())if(dock->objectName()!=s("panel-rail-dock")&&dockWidgetArea(dock)==Qt::RightDockWidgetArea){dock->setMinimumWidth(340);dock->setMaximumWidth(480);}
    activateDock(findChild<QDockWidget *>(s("properties-dock")));resizeDocks({findChild<QDockWidget *>(s("swatches-dock")),findChild<QDockWidget *>(s("brush-dock")),findChild<QDockWidget *>(s("layers-dock"))},{330,230,260},Qt::Vertical);resizeDocks({findChild<QDockWidget *>(s("canvas-dock")),findChild<QDockWidget *>(s("swatches-dock"))},{970,380},Qt::Horizontal);
}
void MainWindow::refreshReferenceWorkspace(){
    auto *view=canvas();if(auto *current=findChild<QToolButton *>(s("current-tool-button"))){auto *entry=view?findChild<QAction *>(s("tool-")+view->tool):nullptr;current->setIcon(entry?entry->icon():editorIcon(s("arrows-move")));current->setToolTip(entry?entry->toolTip():QStringLiteral("选择工具"));}
    if(auto *name=findChild<QLabel *>(s("current-tool-name")))name->hide();
    if(auto *bar=findChild<QToolBar *>(s("tool-options")))for(auto *entry:bar->actions())if(auto *widget=bar->widgetForAction(entry);widget&&widget->objectName()==s("move-snap"))entry->setVisible(false);
    for(int i=0;i<8;++i)if(auto *command=findChild<QAction *>(s("align-")+QString::number(i)))command->setEnabled(view&&!view->document()->inTransaction()&&(i<6||view->document()->snapshot().selectedLayers.size()>=3));
    auto *bar=findChild<QToolBar *>(s("selection-options"));if(bar){const auto tool=view?view->tool:QString();for(auto *entry:bar->actions())if(auto *widget=bar->widgetForAction(entry)){const auto name=widget->objectName();if(name.startsWith(s("selection-tolerance"))||name==s("selection-contiguous"))entry->setVisible(tool==s("wand")||tool==s("quickSelect"));if(name.startsWith(s("selection-size")))entry->setVisible(tool==s("quickSelect"));}if(auto *cancel=findChild<QAction *>(s("cancelSelection")))cancel->setToolTip(QStringLiteral("停止当前正在计算的颜色选择"));}
    const auto filter=property("layerTypeFilter").toString();for(auto *button:findChildren<QToolButton *>())if(button->objectName().startsWith(s("layer-filter-"))){const QSignalBlocker guard(button);button->setChecked(button->objectName()==s("layer-filter-")+filter);}
    if(view){const auto &state=view->document()->snapshot();const auto *active=state.find(state.activeId());if(auto *lock=findChild<QToolButton *>(s("layer-lock"))){const QSignalBlocker guard(lock);lock->setChecked(active&&active->properties.value(s("locked")).toBool());lock->setEnabled(active&&!view->document()->inTransaction());}const auto query=findChild<QLineEdit *>(s("layer-search"))->text();QSet<QTreeWidgetItem *> visible;for(QTreeWidgetItemIterator it(layers_);*it;++it){auto *item=*it;const auto *layer=state.find(item->data(0,Qt::UserRole).toString());bool matches=item->text(0).contains(query,Qt::CaseInsensitive);for(auto *parent=item->parent();parent;parent=parent->parent())matches|=parent->text(0).contains(query,Qt::CaseInsensitive);if(layer&&(filter.isEmpty()||layer->type()==filter)&&matches)for(auto *ancestor=item;ancestor;ancestor=ancestor->parent())visible.insert(ancestor);}for(QTreeWidgetItemIterator it(layers_);*it;++it)(*it)->setHidden(!visible.contains(*it));}else if(auto *lock=findChild<QToolButton *>(s("layer-lock")))lock->setEnabled(false);
    refreshViewportStatus();
}
void MainWindow::alignReferenceLayers(int operation){
    auto *view=canvas();if(!view||view->document()->inTransaction())return;auto document=view->document();document->edit(QStringLiteral("对齐图层"),[operation](Snapshot &state){
        const auto originalSelection=state.selectedLayers;const auto originalActive=state.activeId();auto selected=originalSelection;if(!selected.contains(originalActive))selected={originalActive};QStringList roots;for(const auto &id:selected){const auto *layer=state.find(id);if(!layer)continue;if(layerLocked(state,*layer))throw std::runtime_error("Choose unlocked layers to align");bool nested=false;auto parent=layer->properties.value(s("parentId")).toString();while(!parent.isEmpty()){if(selected.contains(parent)){nested=true;break;}const auto *ancestor=state.find(parent);if(!ancestor)break;parent=ancestor->properties.value(s("parentId")).toString();}if(!nested)roots.append(id);}
        struct Item{QString id;QRectF box;};std::vector<Item> items;QRectF bounds;for(const auto &id:roots){state.selectedLayers={id};state.properties[s("activeId")]=id;const auto frame=transformFrame(state);if(frame){const auto box=frame->transform.mapRect(QRectF({},frame->size));items.push_back({id,box});bounds=bounds.isNull()?box:bounds.united(box);}}
        if(items.size()==1)bounds=QRectF(QPointF(),state.size());if(operation>=6&&items.size()<3)throw std::runtime_error("Select at least three layers to distribute");if(operation>=6)std::sort(items.begin(),items.end(),[operation](const Item &a,const Item &b){return operation==6?a.box.center().x()<b.box.center().x():a.box.center().y()<b.box.center().y();});
        const auto first=items.empty()?QPointF():items.front().box.center(),last=items.empty()?QPointF():items.back().box.center();for(size_t i=0;i<items.size();++i){const auto &item=items[i];QPointF delta;switch(operation){case 0:delta.setX(bounds.left()-item.box.left());break;case 1:delta.setX(bounds.center().x()-item.box.center().x());break;case 2:delta.setX(bounds.right()-item.box.right());break;case 3:delta.setY(bounds.top()-item.box.top());break;case 4:delta.setY(bounds.center().y()-item.box.center().y());break;case 5:delta.setY(bounds.bottom()-item.box.bottom());break;case 6:delta.setX(first.x()+(last.x()-first.x())*i/(items.size()-1)-item.box.center().x());break;case 7:delta.setY(first.y()+(last.y()-first.y())*i/(items.size()-1)-item.box.center().y());break;}state.selectedLayers={item.id};state.properties[s("activeId")]=item.id;translateSelection(state,delta);}
        state.selectedLayers=originalSelection;state.properties[s("activeId")]=originalActive;
    });refresh();
}
void MainWindow::refreshViewportStatus(){
    auto *view=canvas();if(auto *zoom=findChild<QLineEdit *>(s("workspace-zoom"))){const QSignalBlocker guard(zoom);zoom->setEnabled(view);if(view&&!zoom->hasFocus())zoom->setText(QString::number(view->zoom()*100,'f',2)+s("%"));}
    if(view){const auto &snapshot=view->document()->snapshot();documentStatus_->setText(QStringLiteral("%1 × %2 像素  ·  %3 ppi  ·  %4").arg(snapshot.size().width()).arg(snapshot.size().height()).arg(snapshot.properties.value(s("resolution")).toDouble(300)).arg(snapshot.properties.value(s("colorMode")).toString(s("RGB"))));}
}
bool MainWindow::eventFilter(QObject *object,QEvent *event){
    if(event->type()==QEvent::Resize||event->type()==QEvent::Show||event->type()==QEvent::LayoutRequest)if(auto *bar=qobject_cast<QToolBar *>(object);bar&&bar->parentWidget()==this&&bar->objectName()==s("tools"))schedulePaletteSizing(bar);
    if(scrubNumericLineEdit(object,event))return true;if(event->type()==QEvent::KeyPress||event->type()==QEvent::KeyRelease){auto *key=static_cast<QKeyEvent *>(event);if(key->key()==Qt::Key_Alt)if(auto *body=findChild<QWidget *>(s("zoom-step-body")))body->setVisible(event->type()==QEvent::KeyPress);}return QMainWindow::eventFilter(object,event);}
void MainWindow::constrainWorkspace(){
    if(isMaximized()||isMinimized()||isFullScreen())return;auto *display=screen();if(!display)return;const auto available=display->availableGeometry().adjusted(6,6,-6,-6);const auto margins=windowHandle()?windowHandle()->frameMargins():QMargins();const QSize limit(available.width()-margins.left()-margins.right(),available.height()-margins.top()-margins.bottom());setMinimumSize(std::min(1000,limit.width()),std::min(680,limit.height()));resize(size().boundedTo(limit));const auto frame=frameGeometry();move(pos()+QPoint(std::clamp(frame.left(),available.left(),std::max(available.left(),available.right()-frame.width()+1))-frame.left(),std::clamp(frame.top(),available.top(),std::max(available.top(),available.bottom()-frame.height()+1))-frame.top()));
}
void MainWindow::showEvent(QShowEvent *event){QMainWindow::showEvent(event);QTimer::singleShot(0,this,[this]{constrainWorkspace();prepareEditorWindow(*this);if(!property("referenceLayoutShown").toBool()){setProperty("referenceLayoutShown",true);}});}
void MainWindow::changeEvent(QEvent *event){QMainWindow::changeEvent(event);if(event->type()==QEvent::WindowStateChange)QTimer::singleShot(0,this,[this]{constrainWorkspace();prepareEditorWindow(*this);});}
}
