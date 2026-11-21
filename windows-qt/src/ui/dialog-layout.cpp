#include "editor-theme.h"
#include "dialog-layout.h"
#include <QPainter>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QMessageBox>
#include <QInputDialog>
#include <QEvent>
#include <QPointer>
#include <QProgressBar>
#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QTableWidget>
#include <QProxyStyle>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
class DialogButtonStyle final:public QProxyStyle {
public:
    int styleHint(StyleHint hint,const QStyleOption *option=nullptr,const QWidget *widget=nullptr,QStyleHintReturn *data=nullptr)const override{if(hint==SH_DialogButtonLayout)return QDialogButtonBox::GnomeLayout;return QProxyStyle::styleHint(hint,option,widget,data);}
};
class PromptStyleFilter final:public QObject {
public:using QObject::QObject;
    bool eventFilter(QObject *object,QEvent *event)override{if(event->type()==QEvent::Show&&(qobject_cast<QMessageBox *>(object)||qobject_cast<QInputDialog *>(object)))prepareLegacyDialog(*qobject_cast<QDialog *>(object));return false;}
};
void installLegacyPromptStyle(){static QPointer<PromptStyleFilter> filter;if(filter)return;filter=new PromptStyleFilter(qApp);qApp->installEventFilter(filter);}
void prepareLegacyDialog(QDialog &dialog){
    if(dialog.property("legacyLayoutPrepared").toBool())return;dialog.setProperty("legacyLayoutPrepared",true);
    dialog.setStyleSheet(editorDialogStyle());prepareEditorWindow(dialog);
    for(auto *box:dialog.findChildren<QDialogButtonBox *>()){auto *style=new DialogButtonStyle;style->setParent(box);box->setStyle(style);if(auto *cancel=box->button(QDialogButtonBox::Cancel))cancel->setText(QStringLiteral("取消"));if(auto *reset=box->button(QDialogButtonBox::RestoreDefaults))reset->setText(QStringLiteral("恢复默认"));if(auto *ok=box->button(QDialogButtonBox::Ok)){if(ok->text()==s("OK")||ok->text()==QStringLiteral("确定(&O)"))ok->setText(QStringLiteral("确定"));ok->setDefault(true);}}
    for(auto *form:dialog.findChildren<QFormLayout *>()){form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);form->setHorizontalSpacing(10);form->setVerticalSpacing(6);form->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);}
    const auto name=dialog.objectName();
    if(name==s("new-document-dialog")){
        auto *category=dialog.findChild<QComboBox *>(s("new-category"));auto *list=dialog.findChild<QListWidget *>(s("new-presets"));if(category&&list){auto *column=qobject_cast<QVBoxLayout *>(category->parentWidget()->layout());auto *tabs=new QTabBar(category->parentWidget());tabs->setObjectName(s("new-category-tabs"));tabs->setExpanding(false);tabs->setUsesScrollButtons(true);for(int i=0;i<category->count();++i)tabs->addTab(category->itemText(i));tabs->setCurrentIndex(category->currentIndex());category->hide();if(column)column->insertWidget(0,tabs);QObject::connect(tabs,&QTabBar::currentChanged,category,&QComboBox::setCurrentIndex);QObject::connect(category,&QComboBox::currentIndexChanged,tabs,&QTabBar::setCurrentIndex);list->setViewMode(QListView::IconMode);list->setFlow(QListView::LeftToRight);list->setResizeMode(QListView::Adjust);list->setMovement(QListView::Static);list->setWrapping(true);list->setWordWrap(true);list->setStyleSheet(s("QListWidget::item{border:1px solid #747474;border-radius:6px;padding:8px;margin:4px;}QListWidget::item:selected{border:1px solid #aaaaaa;background:#5c5c5c;}"));}
        auto *title=dialog.findChild<QLineEdit *>(s("new-name"));if(title&&category&&list){title->setFocus();auto *fields=title->parentWidget();auto *form=qobject_cast<QFormLayout *>(fields->layout());auto *buttons=fields->findChild<QDialogButtonBox *>();auto *library=category->parentWidget();auto *tabs=dialog.findChild<QTabBar *>(s("new-category-tabs"));
        if(form){while(form->rowCount()){auto row=form->takeRow(0);if(row.labelItem){delete row.labelItem->widget();delete row.labelItem;}delete row.fieldItem;}delete form;}
        auto *details=new QVBoxLayout(fields);details->setContentsMargins(16,10,0,0);details->setSpacing(12);details->addWidget(new QLabel(QStringLiteral("预设详细信息"),fields));
        auto *values=new QFormLayout;values->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);values->setHorizontalSpacing(10);values->setVerticalSpacing(10);values->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);details->addLayout(values);
        auto *nameRow=new QHBoxLayout;nameRow->addWidget(title,1);auto *save=dialog.findChild<QPushButton *>(s("new-save-preset"));save->setText(QStringLiteral("＋"));save->setFixedWidth(26);save->setToolTip(QStringLiteral("将当前尺寸保存为预设"));nameRow->addWidget(save);values->addRow(QStringLiteral("名称:"),nameRow);
        auto *width=dialog.findChild<QDoubleSpinBox *>(s("new-width")),*height=dialog.findChild<QDoubleSpinBox *>(s("new-height"));auto *unit=dialog.findChild<QComboBox *>(s("new-unit"));auto *widthRow=new QHBoxLayout;widthRow->addWidget(width,1);widthRow->addWidget(unit,1);values->addRow(QStringLiteral("宽度:"),widthRow);auto *heightRow=new QHBoxLayout;heightRow->addWidget(height,1);auto *heightUnit=new QLabel(unit->currentText(),fields);heightUnit->setMinimumWidth(90);heightRow->addWidget(heightUnit,1);values->addRow(QStringLiteral("高度:"),heightRow);QObject::connect(unit,&QComboBox::currentTextChanged,heightUnit,&QLabel::setText);
        auto *orientation=dialog.findChild<QPushButton *>(s("new-orientation"));orientation->hide();auto *directionRow=new QHBoxLayout;for(bool landscape:{false,true}){auto *button=new QToolButton(fields);button->setFixedSize(30,28);button->setCheckable(true);button->setToolTip(landscape?QStringLiteral("横向"):QStringLiteral("纵向"));QPixmap icon(24,24);icon.fill(Qt::transparent);{QPainter painter(&icon);painter.setRenderHint(QPainter::Antialiasing);painter.setPen(QPen(QColor(s("#dddddd")),1.5));painter.drawRoundedRect(landscape?QRectF(3,6,18,12):QRectF(6,3,12,18),2,2);}button->setIcon(QIcon(icon));directionRow->addWidget(button);const auto sync=[=]{button->setChecked(landscape?width->value()>height->value():width->value()<=height->value());};QObject::connect(width,&QDoubleSpinBox::valueChanged,button,sync);QObject::connect(height,&QDoubleSpinBox::valueChanged,button,sync);QObject::connect(button,&QToolButton::clicked,orientation,[=]{if((width->value()>height->value())!=landscape)orientation->click();sync();});sync();}directionRow->addStretch();values->addRow(QStringLiteral("方向:"),directionRow);auto *artboard=dialog.findChild<QCheckBox *>(s("new-artboard"));artboard->setText(QStringLiteral("画板（多画板）"));values->addRow(QString(),artboard);
        auto *resolutionRow=new QHBoxLayout;resolutionRow->addWidget(dialog.findChild<QWidget *>(s("new-resolution")),1);resolutionRow->addWidget(dialog.findChild<QWidget *>(s("new-resolution-unit")),1);values->addRow(QStringLiteral("分辨率:"),resolutionRow);values->addRow(QStringLiteral("颜色模式:"),dialog.findChild<QWidget *>(s("new-color-mode")));auto *depth=new QComboBox(fields);depth->addItem(QStringLiteral("8 位/通道"));depth->setEnabled(false);values->addRow(QStringLiteral("位深度:"),depth);
        auto *backgroundRow=new QHBoxLayout;backgroundRow->addWidget(dialog.findChild<QWidget *>(s("new-background")),1);auto *pick=dialog.findChild<QPushButton *>(s("new-background-color"));pick->setText(QStringLiteral("…"));pick->setFixedSize(30,26);pick->setToolTip(QStringLiteral("选择自定义背景颜色"));backgroundRow->addWidget(pick);values->addRow(QStringLiteral("背景内容:"),backgroundRow);values->addRow(dialog.findChild<QWidget *>(s("new-profile")));details->addStretch();details->addWidget(dialog.findChild<QLabel *>(s("new-size-preview")));details->addWidget(buttons);if(buttons&&buttons->button(QDialogButtonBox::Cancel))buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("关闭"));
        auto *libraryLayout=qobject_cast<QVBoxLayout *>(library->layout());libraryLayout->removeWidget(tabs);auto *search=dialog.findChild<QLineEdit *>(s("new-preset-search"));libraryLayout->removeWidget(search);libraryLayout->addWidget(search);search->setPlaceholderText(QStringLiteral("搜索预设（例如 A4、1920 × 1080）"));auto *remove=dialog.findChild<QPushButton *>(s("new-delete-preset"));const auto syncRemove=[=]{remove->setVisible(category->currentData()==s("saved"));};QObject::connect(category,&QComboBox::currentIndexChanged,remove,syncRemove);syncRemove();
        delete dialog.layout();auto *outer=new QVBoxLayout(&dialog);outer->setContentsMargins(12,8,12,12);outer->setSpacing(12);outer->addWidget(tabs);auto *body=new QHBoxLayout;body->setSpacing(10);outer->addLayout(body,1);body->addWidget(library,3);body->addWidget(fields,2);library->setMinimumWidth(450);fields->setMinimumWidth(300);libraryLayout->setContentsMargins(0,0,0,0);if(list){list->setGridSize({142,128});list->setIconSize({36,42});list->setSpacing(3);}
        const QStringList order{s("recent"),s("saved"),s("photo"),s("print"),s("art"),s("web"),s("mobile"),s("video")};QObject::disconnect(tabs,nullptr,category,nullptr);QObject::disconnect(category,nullptr,tabs,nullptr);while(tabs->count())tabs->removeTab(0);for(const auto &key:order)tabs->addTab(category->itemText(category->findData(key)));tabs->setCurrentIndex(order.indexOf(category->currentData().toString()));QObject::connect(tabs,&QTabBar::currentChanged,category,[=](int index){category->setCurrentIndex(category->findData(order.value(index)));});QObject::connect(category,&QComboBox::currentIndexChanged,tabs,[=]{tabs->setCurrentIndex(order.indexOf(category->currentData().toString()));});dialog.resize(820,600);}
    }
    if(name==s("preferences-dialog"))dialog.resize(650,480);
    if(name==s("quick-adjust-dialog"))dialog.resize(580,400);
    if(name==s("image-size-dialog")||name==s("canvas-size-dialog")){
        const auto prefix=name.startsWith(s("image"))?s("image"):s("canvas");const auto children=dialog.findChildren<QWidget *>(QString(),Qt::FindDirectChildrenOnly);for(auto *child:children)child->hide();delete dialog.layout();auto *outer=new QVBoxLayout(&dialog);auto *row=new QHBoxLayout;outer->addLayout(row);if(auto *preview=dialog.findChild<QLabel *>(prefix+s("-preview"))){row->addWidget(preview,0,Qt::AlignTop);preview->show();}auto *settings=new QFormLayout;row->addLayout(settings,1);const auto add=[&](const QString &key,const QString &caption){if(auto *field=dialog.findChild<QWidget *>(key)){settings->addRow(caption,field);field->show();}};if(prefix==s("image"))add(s("image-preset"),QStringLiteral("调整为"));add(prefix+s("-unit"),QStringLiteral("尺寸单位"));add(prefix+s("-width"),QStringLiteral("宽度"));add(prefix+s("-height"),QStringLiteral("高度"));if(prefix==s("image")){add(s("image-linked"),s(""));add(s("image-resolution"),QStringLiteral("分辨率"));add(s("image-resample"),s(""));add(s("image-method"),s(""));}else if(auto *anchor=dialog.findChild<QComboBox *>(s("canvas-anchor"))){anchor->hide();auto *grid=new QGridLayout;grid->setSpacing(2);const QStringList arrows{QStringLiteral("↖"),QStringLiteral("↑"),QStringLiteral("↗"),QStringLiteral("←"),QStringLiteral("●"),QStringLiteral("→"),QStringLiteral("↙"),QStringLiteral("↓"),QStringLiteral("↘")};for(int i=0;i<9;++i){auto *button=new QToolButton(&dialog);button->setObjectName(s("canvas-anchor-")+QString::number(i));button->setText(arrows[i]);button->setFixedSize(34,32);button->setCheckable(true);button->setChecked(i==anchor->currentIndex());button->setToolTip(anchor->itemText(i));grid->addWidget(button,i/3,i%3);QObject::connect(button,&QToolButton::clicked,anchor,[anchor,i]{anchor->setCurrentIndex(i);});QObject::connect(anchor,&QComboBox::currentIndexChanged,button,[button,i](int selected){button->setChecked(selected==i);});button->show();}auto *anchorRow=new QHBoxLayout;anchorRow->addLayout(grid);anchorRow->addStretch();settings->addRow(QStringLiteral("定位"),anchorRow);}if(auto *message=dialog.findChild<QLabel *>(prefix+s("-message"))){outer->addWidget(message);message->show();}if(auto *buttons=dialog.findChild<QDialogButtonBox *>()){outer->addWidget(buttons);buttons->show();}dialog.resize(650,370);
    }
    if(name==s("subject-dialog")){
        if(auto *form=qobject_cast<QFormLayout *>(dialog.layout())){QHash<QString,QString> labels;while(form->rowCount()){auto row=form->takeRow(0);if(row.labelItem){auto *label=qobject_cast<QLabel *>(row.labelItem->widget());auto *field=row.fieldItem?row.fieldItem->widget():nullptr;if(label&&field)labels[field->objectName()]=label->text();if(label)delete label;delete row.labelItem;}delete row.fieldItem;}delete form;auto *outer=new QVBoxLayout(&dialog);auto *row=new QHBoxLayout;outer->addLayout(row,1);if(auto *preview=dialog.findChild<QLabel *>(s("subject-preview")))row->addWidget(preview,1);auto *options=new QFormLayout;row->addLayout(options);const QStringList keys{s("subject-output"),s("subject-model"),s("subject-npu"),s("subject-prepare"),s("subject-run"),s("subject-feather"),s("subject-edge"),s("subject-combine"),s("subject-preview-enabled"),s("subject-stage")};for(const auto &key:keys)if(auto *field=dialog.findChild<QWidget *>(key))options->addRow(labels.value(key),field);for(auto *progress:dialog.findChildren<QProgressBar *>())options->addRow(progress);auto *footer=new QHBoxLayout;outer->addLayout(footer);if(auto *stop=dialog.findChild<QPushButton *>(s("subject-stop")))footer->addWidget(stop);footer->addStretch();if(auto *buttons=dialog.findChild<QDialogButtonBox *>())footer->addWidget(buttons);dialog.resize(860,520);}
    }
    if(name==s("help-dialog")){
        auto *table=dialog.findChild<QTableWidget *>(s("shortcut-table"));auto *outer=qobject_cast<QVBoxLayout *>(dialog.layout());if(table&&outer){outer->removeWidget(table);auto *row=new QHBoxLayout;outer->insertLayout(1,row,1);auto *navigation=new QListWidget(&dialog);navigation->setObjectName(s("help-navigation"));navigation->addItems({QStringLiteral("入门"),QStringLiteral("文件"),QStringLiteral("编辑"),QStringLiteral("工具"),QStringLiteral("视图")});navigation->setFixedWidth(110);row->addWidget(navigation);row->addWidget(table,1);QObject::connect(navigation,&QListWidget::currentRowChanged,table,[table](int category){for(int i=0;i<table->rowCount();++i){const auto key=table->item(i,0)->data(Qt::UserRole).toString();const bool file=QStringList{s("new"),s("open"),s("import"),s("save"),s("saveAs"),s("export"),s("exportPsd"),s("close"),s("closeDocument")}.contains(key);const bool view=QStringList{s("fit"),s("actual"),s("toggleRulers"),s("toggleGuides"),s("fullscreen"),s("presentation"),s("snap")}.contains(key);const bool tool=key.startsWith(s("tool-"))||QStringList{s("foreground"),s("swapColors"),s("resetColors")}.contains(key);table->setRowHidden(i,category==0?false:category==1?!file:category==3?!tool:category==4?!view:file||view||tool);}});navigation->setCurrentRow(0);}
        if(auto *box=dialog.findChild<QDialogButtonBox *>())if(auto *button=box->button(QDialogButtonBox::Close))button->setText(QStringLiteral("开始创作"));dialog.resize(720,590);
    }
    if(auto *screen=dialog.screen()){const auto available=screen->availableGeometry();dialog.resize(std::min(dialog.width(),available.width()-40),std::min(dialog.height(),available.height()-60));}
}
}
