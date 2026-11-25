#include "adjustment-panel.h"
#include "filter-dialog.h"
#include "editor-icons.h"
#include "editor-number.h"
#include "domain/generated/parameter-schema.h"
#include "domain/layer-commands.h"
#include "persistence/project-store.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHideEvent>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static QJsonObject definitions(){static const auto d=QJsonDocument::fromJson(CompositorParameterSchema).object().value(s("adjustments")).toObject();return d;}
AdjustmentPanel::AdjustmentPanel(QWidget *parent):QWidget(parent){
    setObjectName(s("adjustment-panel"));auto *layout=new QVBoxLayout(this);layout->setContentsMargins(10,10,10,8);layout->setSpacing(9);
    tabs_=new QTabBar;tabs_->setObjectName(s("adjustment-categories"));tabs_->setExpanding(true);tabs_->setDrawBase(false);for(const auto &text:{QStringLiteral("明暗"),QStringLiteral("色彩"),QStringLiteral("风格")})tabs_->addTab(text);layout->addWidget(tabs_);
    tabs_->setStyleSheet(s("QTabBar::tab{background:#484848;padding:7px 8px;border:1px solid #666;}QTabBar::tab:selected{background:#526172;border-color:#9dbddd;}QTabBar::tab:hover{background:#606872;}"));
    pages_=new QStackedWidget;pages_->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);layout->addWidget(pages_);
    const QList<QStringList> groups{{s("brightness"),s("exposure"),s("levels"),s("curves")},{s("hue"),s("whiteBalance"),s("hslMixer"),s("colorGrading"),s("vibrance"),s("balance"),s("selective"),s("mixer"),s("photo")},{s("bw"),s("gradientMap"),s("lookup"),s("invert"),s("posterize"),s("threshold")}};
    const QHash<QString,QString> icons{{s("curves"),s("pen-curve")},{s("levels"),s("adjustments")},{s("exposure"),s("circle")},{s("hue"),s("color-picker")},{s("whiteBalance"),s("color-picker")},{s("hslMixer"),s("color-picker")},{s("colorGrading"),s("circle-half-2")},{s("vibrance"),s("photo")},{s("gradientMap"),s("gradienter")},{s("lookup"),s("photo")},{s("mixer"),s("adjustments")}};
    for(const auto &group:groups){auto *page=new QWidget;auto *grid=new QGridLayout(page);grid->setContentsMargins(0,0,0,0);grid->setSpacing(6);int index=0;for(const auto &kind:group){auto *button=new QToolButton;button->setObjectName(s("adjustment-tile-")+kind);button->setProperty("kind",kind);button->setText(definitions().value(kind).toObject().value(s("name")).toString());button->setIcon(editorIcon(icons.value(kind,s("circle-half-2"))));button->setIconSize({20,20});button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);button->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);button->setMinimumHeight(44);button->setCheckable(true);button->setStyleSheet(s("QToolButton{background:#494949;border:1px solid #656565;padding:5px 4px;text-align:left;}QToolButton:hover{background:#606060;border-color:#959595;}QToolButton:checked{background:#526172;border-color:#a3c4e5;}QToolButton:focus{border-color:#b9d5ef;}"));button->setToolTip(QStringLiteral("创建%1调整图层；已选中同类型时编辑当前图层").arg(button->text()));grid->addWidget(button,index/2,index%2);++index;connect(button,&QToolButton::clicked,this,[this,kind]{finish();if(kind_==kind){rebuild();if(fields_)fields_->setFocus();return;}if(create)create(kind);});}pages_->addWidget(page);}
    connect(tabs_,&QTabBar::currentChanged,this,[this](int index){pages_->setCurrentIndex(index);pages_->setFixedHeight(pages_->currentWidget()->sizeHint().height());});pages_->setFixedHeight(pages_->currentWidget()->sizeHint().height());
    hint_=new QLabel(QStringLiteral("选择调整，在下方编辑"));hint_->setObjectName(s("adjustment-hint"));hint_->setWordWrap(true);hint_->setStyleSheet(s("color:#c6c6c6;font-size:12px;"));layout->addWidget(hint_);
    auto *line=new QFrame;line->setFrameShape(QFrame::HLine);layout->addWidget(line);auto *head=new QHBoxLayout;title_=new QLabel(QStringLiteral("调整参数"));title_->setStyleSheet(s("font-weight:600;"));head->addWidget(title_,1);reset_=new QPushButton(QStringLiteral("重置"));reset_->setObjectName(s("adjustment-reset"));head->addWidget(reset_);layout->addLayout(head);
    auto *scroll=new QScrollArea;scroll->setFrameShape(QFrame::NoFrame);scroll->setWidgetResizable(true);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);body_=new QWidget;bodyLayout_=new QVBoxLayout(body_);bodyLayout_->setContentsMargins(0,2,0,2);bodyLayout_->setAlignment(Qt::AlignTop);scroll->setWidget(body_);layout->addWidget(scroll,1);
    auto *footer=new QHBoxLayout;visible_=new QCheckBox(QStringLiteral("预览"));visible_->setObjectName(s("adjustment-preview"));visible_->setToolTip(QStringLiteral("启用或停用当前调整图层，可撤销；随项目保存"));compare_=new QPushButton(QStringLiteral("按住对比"));compare_->setIcon(editorIcon(s("eye")));compare_->setObjectName(s("adjustment-compare"));compare_->setToolTip(QStringLiteral("暂时隐藏当前调整，松开恢复；不写入历史或保存"));footer->addWidget(visible_);footer->addStretch();footer->addWidget(compare_);layout->addLayout(footer);
    connect(reset_,&QPushButton::clicked,this,[this]{finish();changeValues(editableAdjustmentValues(kind_,definitions().value(kind_).toObject().value(s("defaults")).toObject()));finish();rebuild();});
    connect(visible_,&QCheckBox::clicked,this,[this](bool checked){finish();if(!document_||document_->inTransaction())return;document_->edit(QStringLiteral("切换调整预览"),[&](Snapshot &state){if(auto *l=state.find(layer_))l->properties[s("visible")]=checked;});if(changed)changed();});
    connect(compare_,&QPushButton::pressed,this,[this]{compare(true);});connect(compare_,&QPushButton::released,this,[this]{compare(false);});
    settle_.setSingleShot(true);settle_.setInterval(350);connect(&settle_,&QTimer::timeout,this,[this]{if(QApplication::mouseButtons()!=Qt::NoButton){settle_.start();return;}finish();});qApp->installEventFilter(this);setDocument({});
}
AdjustmentPanel::~AdjustmentPanel(){qApp->removeEventFilter(this);if(ownsTransaction())document_->cancel();}
bool AdjustmentPanel::ownsTransaction()const{return document_&&document_->inTransaction()&&document_->transactionSerial()==serial_&&(editing_||comparing_);}
void AdjustmentPanel::finish(bool cancel){settle_.stop();if(comparing_){compare(false);return;}const bool own=ownsTransaction();editing_=false;if(!own)return;try{if(cancel)document_->cancel();else{validateMetadata(ProjectStore::metadata(document_->snapshot()));document_->commit();}}catch(const std::exception &e){document_->cancel();if(error)error(QString::fromUtf8(e.what()));}if(changed)changed();}
void AdjustmentPanel::compare(bool active){if(active){finish();if(!document_||document_->inTransaction()||kind_.isEmpty())return;document_->begin(QStringLiteral("临时对比"));serial_=document_->transactionSerial();comparing_=true;document_->preview([&](Snapshot &state){if(auto *l=state.find(layer_))l->properties[s("visible")]=false;});}else{if(!comparing_)return;if(ownsTransaction())document_->cancel();comparing_=false;if(changed)changed();}if(previewChanged)previewChanged();}
void AdjustmentPanel::setDocument(std::shared_ptr<Document> document){
    if(updating_)return;if(document_!=document){finish();document_=std::move(document);layer_.clear();values_={};}
    const auto *layer=document_?document_->snapshot().find(document_->snapshot().activeId()):nullptr;const auto adjustment=layer&&layer->type()==s("adjustment")?layer->properties.value(s("adjustment")).toObject():QJsonObject();const auto kind=adjustment.value(s("kind")).toString();const auto values=editableAdjustmentValues(kind,adjustment.value(s("values")).toObject());
    const bool rebuildNeeded=layer_!=(layer?layer->id():QString())||kind_!=kind||values_!=values;layer_=layer?layer->id():QString();kind_=kind;values_=values;
    const bool writable=layer&&!layerLocked(document_->snapshot(),*layer)&&(!document_->inTransaction()||ownsTransaction());pages_->setEnabled(document_&&!document_->inTransaction());reset_->setEnabled(writable&&!kind.isEmpty());visible_->setEnabled(writable&&!kind.isEmpty());compare_->setEnabled(writable&&!kind.isEmpty());{QSignalBlocker guard(visible_);visible_->setChecked(layer&&layer->properties.value(s("visible")).toBool(true));}
    for(auto *button:pages_->findChildren<QToolButton *>())button->setChecked(button->property("kind").toString()==kind);
    hint_->setText(!document_?QStringLiteral("打开或新建文档后添加调整"):layer&&layerLocked(document_->snapshot(),*layer)?QStringLiteral("当前图层已锁定，解锁后可编辑"):kind.isEmpty()?QStringLiteral("选择调整，在下方编辑"):QStringLiteral("正在编辑：")+layer->properties.value(s("name")).toString());
    if(rebuildNeeded&&!ownsTransaction())rebuild();if(fields_)fields_->setEnabled(writable&&!kind.isEmpty());
}
void AdjustmentPanel::rebuild(){
    if(fields_){bodyLayout_->removeWidget(fields_);fields_->hide();fields_->setEnabled(false);for(auto *child:fields_->findChildren<QWidget *>())child->setObjectName(QString());fields_->deleteLater();}fields_=new QWidget;fields_->setFocusPolicy(Qt::StrongFocus);bodyLayout_->addWidget(fields_);auto *form=new QFormLayout(fields_);form->setContentsMargins(0,0,0,0);form->setSpacing(8);form->setRowWrapPolicy(QFormLayout::WrapLongRows);title_->setText(definitions().value(kind_).toObject().value(s("name")).toString(QStringLiteral("调整参数")));
    if(kind_.isEmpty()){auto *empty=new QLabel(QStringLiteral("选择上方调整，或在图层列表中选择已有调整图层。"));empty->setWordWrap(true);form->addRow(empty);return;}
    adjustmentFields(form,definitions().value(kind_).toObject(),values_,[this,owner=document_,id=layer_](QJsonObject values){if(document_==owner&&layer_==id)changeValues(std::move(values));},kind_);
    if(kind_==s("curves")){auto *channel=fields_->findChild<QComboBox *>(s("parameter-channel"));auto *preset=fields_->findChild<QComboBox *>(s("parameter-curve-preset"));if(channel&&preset){for(auto *combo:{channel,preset}){auto row=form->takeRow(combo);if(row.labelItem){delete row.labelItem->widget();delete row.labelItem;}delete row.fieldItem;}auto *selectors=new QWidget;auto *row=new QHBoxLayout(selectors);row->setContentsMargins(0,0,0,0);channel->setMinimumWidth(0);preset->setMinimumWidth(0);channel->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);preset->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);channel->setAccessibleName(QStringLiteral("曲线通道"));preset->setAccessibleName(QStringLiteral("曲线预设"));row->addWidget(channel,1);row->addWidget(preset,1);form->insertRow(0,selectors);}}
    // Put a full-width slider below each numeric field while preserving schema bindings.
    const auto boxes=fields_->findChildren<QDoubleSpinBox *>();for(auto *box:boxes){int row;QFormLayout::ItemRole role;form->getWidgetPosition(box,&row,&role);if(row<0)continue;box->setMaximumWidth(86);box->setKeyboardTracking(false);const double step=box->singleStep();auto *slider=new QSlider(Qt::Horizontal);slider->setObjectName(s("adjustment-slider-")+box->objectName());slider->setRange(qRound(box->minimum()/step),qRound(box->maximum()/step));slider->setValue(qRound(box->value()/step));form->insertRow(row+1,slider);connect(slider,&QSlider::valueChanged,box,[box,step](int value){box->setValue(value*step);});connect(box,&QDoubleSpinBox::valueChanged,slider,[slider,step](double value){QSignalBlocker guard(slider);slider->setValue(qRound(value/step));});connect(slider,&QSlider::sliderReleased,this,[this]{finish();});connect(box,&QDoubleSpinBox::editingFinished,this,[this]{finish();});}
}
void AdjustmentPanel::changeValues(QJsonObject values){
    if(!document_||comparing_||kind_.isEmpty())return;const auto *layer=document_->snapshot().find(layer_);if(!layer||layerLocked(document_->snapshot(),*layer))return;
    if(!editing_){if(document_->inTransaction())return;document_->begin(QStringLiteral("调整")+title_->text());serial_=document_->transactionSerial();editing_=true;}if(!ownsTransaction())return;
    try{document_->preview([&](Snapshot &state){auto *l=state.find(layer_);auto adjustment=l->properties.value(s("adjustment")).toObject();adjustment[s("values")]=values;l->properties[s("adjustment")]=adjustment;validateMetadata(ProjectStore::metadata(state));});values_=std::move(values);settle_.start();if(previewChanged)previewChanged();}catch(const std::exception &e){finish(true);if(error)error(QString::fromUtf8(e.what()));}
}
bool AdjustmentPanel::eventFilter(QObject *target,QEvent *event){
    if(comparing_&&(event->type()==QEvent::ApplicationDeactivate||event->type()==QEvent::WindowDeactivate||event->type()==QEvent::MouseButtonRelease)){compare(false);}
    if(editing_){if(event->type()==QEvent::KeyPress){auto *key=static_cast<QKeyEvent *>(event);if(key->key()==Qt::Key_Escape){finish(true);return true;}if(key->modifiers().testFlag(Qt::ControlModifier))finish();}else if(event->type()==QEvent::MouseButtonPress){auto *widget=qobject_cast<QWidget *>(target);if(widget&&fields_&&!fields_->isAncestorOf(widget)&&widget!=fields_)finish();}else if(event->type()==QEvent::ApplicationDeactivate)finish();}
    return QWidget::eventFilter(target,event);
}
void AdjustmentPanel::hideEvent(QHideEvent *event){finish();QWidget::hideEvent(event);}
}
