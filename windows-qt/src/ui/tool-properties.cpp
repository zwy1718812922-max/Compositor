#include "main-window.h"
#include "editor-number.h"
#include "compact-property-row.h"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>
#include <QScrollBar>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
class ToolProperties final:public QWidget {
    MainWindow *window_;
    QWidget *fields_=nullptr;
    QVBoxLayout *layout_;
    QFormLayout *form_=nullptr;
    QLabel *title_,*context_;
    QString tool_;
    std::vector<std::function<void()>> sync_;
    QWidget *makeField(const QString &name){
        auto *source=window_->findChild<QWidget *>(name);if(!source)return nullptr;QWidget *mirror=nullptr;std::function<void()> sync;
        if(auto *value=qobject_cast<QDoubleSpinBox *>(source)){
            auto *box=new EditorNumber;box->setRange(value->minimum(),value->maximum());box->setDecimals(value->decimals());box->setSingleStep(value->singleStep());box->setSuffix(value->suffix());mirror=box;
            sync=[value,box]{QSignalBlocker guard(box);if(!box->hasFocus())box->setValue(value->value());box->setEnabled(value->isEnabled());};
            connect(value,&QDoubleSpinBox::valueChanged,box,[sync]{sync();});connect(box,&QDoubleSpinBox::editingFinished,box,[window=window_,value,box]{value->setValue(box->value());QMetaObject::invokeMethod(value,"editingFinished",Qt::DirectConnection);QTimer::singleShot(0,window,[window]{window->refresh();});});
        }else if(auto *value=qobject_cast<QSpinBox *>(source)){
            auto *box=new EditorInteger;box->setRange(value->minimum(),value->maximum());box->setSingleStep(value->singleStep());box->setSuffix(value->suffix());mirror=box;
            sync=[value,box]{QSignalBlocker guard(box);if(!box->hasFocus())box->setValue(value->value());box->setEnabled(value->isEnabled());};
            connect(value,&QSpinBox::valueChanged,box,[sync]{sync();});connect(box,&QSpinBox::editingFinished,box,[window=window_,value,box]{value->setValue(box->value());QMetaObject::invokeMethod(value,"editingFinished",Qt::DirectConnection);QTimer::singleShot(0,window,[window]{window->refresh();});});
        }else if(auto *value=qobject_cast<QComboBox *>(source)){
            auto *box=new QComboBox;box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);box->setMinimumContentsLength(5);mirror=box;
            sync=[value,box]{QSignalBlocker guard(box);if(box->count()!=value->count()){box->clear();for(int i=0;i<value->count();++i)box->addItem(value->itemIcon(i),value->itemText(i),value->itemData(i));}box->setCurrentIndex(value->currentIndex());box->setEnabled(value->isEnabled());};
            connect(value,&QComboBox::currentIndexChanged,box,[sync]{sync();});connect(box,&QComboBox::activated,box,[window=window_,value](int index){value->setCurrentIndex(index);QMetaObject::invokeMethod(value,"activated",Qt::DirectConnection,Q_ARG(int,index));QTimer::singleShot(0,window,[window]{window->refresh();});});
        }else if(auto *value=qobject_cast<QCheckBox *>(source)){
            auto *box=new QCheckBox;mirror=box;sync=[value,box]{QSignalBlocker guard(box);box->setChecked(value->isChecked());box->setEnabled(value->isEnabled());};connect(value,&QCheckBox::toggled,box,[sync]{sync();});connect(box,&QCheckBox::toggled,box,[window=window_,value](bool checked){if(value->isChecked()!=checked)value->click();QTimer::singleShot(0,window,[window]{window->refresh();});});
        }else if(auto *value=qobject_cast<QAbstractButton *>(source)){
            auto *box=new QPushButton;mirror=box;sync=[value,box]{QSignalBlocker guard(box);box->setText(value->text());box->setIcon(value->icon());box->setCheckable(value->isCheckable());box->setChecked(value->isChecked());box->setStyleSheet(value->styleSheet());box->setEnabled(value->isEnabled());};connect(box,&QPushButton::clicked,value,[value]{value->click();});
        }
        if(!mirror)return nullptr;mirror->setObjectName(s("tool-property-")+name);mirror->setMinimumWidth(0);mirror->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);mirror->setToolTip(source->toolTip());sync_.push_back(sync);sync();
        if(qobject_cast<QAbstractSpinBox *>(mirror)){mirror->setMinimumWidth(64);mirror->setMaximumWidth(104);mirror->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);}
        if(auto *combo=qobject_cast<QComboBox *>(mirror)){combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);combo->setMinimumWidth(combo->sizeHint().width());combo->setMaximumWidth(std::max(180,combo->minimumWidth()));combo->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);}
        return mirror;
    }
    void field(const QString &name,const QString &caption){if(auto *mirror=makeField(name))form_->addRow(caption,mirror);}
    void pair(const char *first,const QString &firstLabel,const char *second,const QString &secondLabel){form_->addRow(new CompactPropertyRow(firstLabel,makeField(s(first)),secondLabel,makeField(s(second))));}
    void command(const char *name){if(auto *action=window_->findChild<QAction *>(s(name))){auto *button=new QToolButton;button->setObjectName(s("tool-property-action-")+s(name));button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);button->setDefaultAction(action);button->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);form_->addRow(button);}}
    void hint(const QString &text){auto *label=new QLabel(text);label->setWordWrap(true);form_->addRow(label);}
public:
    explicit ToolProperties(MainWindow *window):window_(window){setObjectName(s("tool-properties"));layout_=new QVBoxLayout(this);layout_->setContentsMargins(0,2,0,8);layout_->setSpacing(5);title_=new QLabel;title_->setWordWrap(true);title_->setObjectName(s("tool-properties-title"));context_=new QLabel;context_->setWordWrap(true);context_->setObjectName(s("tool-properties-context"));layout_->addWidget(title_);layout_->addWidget(context_);}
    void refresh(CanvasView *view){
        if(!view){hide();return;}show();const auto tool=view->tool;auto *action=window_->findChild<QAction *>(s("tool-")+tool);title_->setText(QStringLiteral("工具 · %1").arg(action?action->text():tool));setProperty("tool",tool);
        const auto *layer=view->document()->snapshot().find(view->document()->snapshot().activeId());const bool curve=tool==s("penControl")||tool==s("penInterpolate"),selectedCurve=layer&&layer->properties.value(s("shape")).toObject().value(s("kind"))==s("path");
        context_->setText(curve?(view->curveDrawing()?QStringLiteral("正在绘制 · 当前曲线参数"):selectedCurve?QStringLiteral("当前曲线参数 · 空白处落点新建曲线"):QStringLiteral("新建曲线参数")):QStringLiteral("当前工具参数 · 下方为所选对象属性"));
        if(tool_!=tool||!fields_){tool_=tool;sync_.clear();if(fields_){fields_->hide();layout_->removeWidget(fields_);fields_->deleteLater();}fields_=new QWidget(this);form_=new QFormLayout(fields_);form_->setContentsMargins(0,0,0,0);form_->setSpacing(5);form_->setRowWrapPolicy(QFormLayout::WrapLongRows);form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);layout_->addWidget(fields_);
            if(curve){field(s("curve-tool-mode"),QStringLiteral("绘制模式"));
                pair("curve-degree",QStringLiteral("阶数"),"curve-tool-strokeWidth",QStringLiteral("线宽"));
                pair("curve-tool-pathStyle",QStringLiteral("线型"),"curve-tool-lineCap",QStringLiteral("端点"));
                field(s("curve-tool-stroke"),QStringLiteral("颜色"));
                pair("curve-tool-dashLength",QStringLiteral("虚线长度"),"curve-tool-dashGap",QStringLiteral("间距"));
                field(s("curve-tool-closure"),QStringLiteral("闭合方式"));field(s("curve-snap"),QStringLiteral("点吸附"));
                hint(QStringLiteral("单击落点，移动鼠标预览；Enter 完成，Esc 取消。移动工具双击曲线编辑节点。"));}
            else if(tool==s("brush")||tool==s("eraser")||tool==s("clone")||tool==s("heal")||tool==s("spotHeal")){pair("brush-size",QStringLiteral("大小"),"brush-hardness",QStringLiteral("硬度"));pair("brush-opacity",QStringLiteral("不透明度"),"brush-flow",QStringLiteral("流量"));if(tool==s("brush")||tool==s("eraser")){field(s("brush-symmetry-mode"),QStringLiteral("对称绘制"));field(s("brush-symmetry-segments"),QStringLiteral("径向瓣数"));}if(tool==s("brush"))command("foreground");}
            else if(tool==s("dodge")||tool==s("burn")||tool==s("sponge")){pair("brush-size",QStringLiteral("大小"),"brush-hardness",QStringLiteral("硬度"));if(tool==s("sponge"))field(s("sponge-mode"),QStringLiteral("模式"));else field(s("tone-range"),QStringLiteral("范围"));field(s("tone-exposure"),tool==s("sponge")?QStringLiteral("流量"):QStringLiteral("曝光度"));}
            else if(tool==s("smudge")){pair("brush-size",QStringLiteral("大小"),"brush-hardness",QStringLiteral("硬度"));field(s("smudge-mode"),QStringLiteral("模式"));field(s("smudge-strength"),QStringLiteral("强度"));}
            else if(QStringList{s("select"),s("ellipseSelect"),s("lasso"),s("polygonLasso"),s("selectionBrush"),s("objectSelect"),s("quickSelect"),s("wand")}.contains(tool)){field(s("selection-mode"),QStringLiteral("选区操作"));if(tool==s("select")||tool==s("ellipseSelect"))field(s("selection-ratio"),QStringLiteral("比例"));field(s("selection-feather"),QStringLiteral("羽化"));if(tool==s("selectionBrush")){pair("selection-hardness",QStringLiteral("硬度"),"selection-opacity",QStringLiteral("强度"));}if(tool==s("objectSelect")||tool==s("wand"))field(s("selection-tolerance"),QStringLiteral("容差"));if(tool==s("quickSelect")||tool==s("objectSelect")||tool==s("selectionBrush"))field(s("selection-size"),QStringLiteral("选择大小"));if(tool==s("wand")||tool==s("quickSelect")||tool==s("objectSelect")){field(s("selection-contiguous"),QStringLiteral("连续区域"));field(s("selection-all-layers"),QStringLiteral("所有图层取样"));}command("cancelSelection");}
            else if(tool==s("move")){field(s("move-auto-select"),QStringLiteral("自动选择"));field(s("move-auto-select-mode"),QStringLiteral("选择对象"));field(s("move-show-transform"),QStringLiteral("变换控件"));command("snap");}
            else if(tool==s("text")){field(s("type-font"),QStringLiteral("字体"));field(s("type-size"),QStringLiteral("字号"));field(s("type-align"),QStringLiteral("对齐"));field(s("type-bold"),QStringLiteral("粗体"));field(s("type-color"),QStringLiteral("颜色"));field(s("type-commit"),QStringLiteral("完成编辑"));field(s("type-cancel"),QStringLiteral("取消编辑"));}
            else if(tool==s("eyedropper")){field(s("eyedropper-size"),QStringLiteral("采样范围"));field(s("eyedropper-scope"),QStringLiteral("采样图层"));field(s("eyedropper-feedback"),QStringLiteral("显示反馈"));field(s("eyedropper-screen"),QStringLiteral("全屏取色"));}
            else if(tool==s("gradient")){field(s("tool-gradient-type"),QStringLiteral("渐变类型"));field(s("tool-gradient-preset"),QStringLiteral("预设"));command("gradientEdit");hint(QStringLiteral("在画布上拖动创建，拖动渐变控制点调整。"));}
            else if(tool==s("artboard")){field(s("artboard-preset"),QStringLiteral("预设"));field(s("artboard-width"),QStringLiteral("宽度"));field(s("artboard-height"),QStringLiteral("高度"));command("artboardSwap");command("newArtboard");}
            else if(QStringList{s("rect"),s("ellipse"),s("triangle"),s("polygon"),s("line")}.contains(tool)){for(const auto &[name,label]:std::vector<std::pair<QString,QString>>{{s("kind"),QStringLiteral("形状")},{s("fill"),QStringLiteral("填充")},{s("stroke"),QStringLiteral("描边")},{s("strokeWidth"),QStringLiteral("线宽")},{s("strokeAlign"),QStringLiteral("描边位置")},{s("radius"),QStringLiteral("圆角")},{s("sides"),QStringLiteral("边数")}})field(s("shape-tool-")+name,label);command("shapeToolNew");}
            else if(tool==s("hand")||tool==s("zoom")){command("fit");command("actual");hint(QStringLiteral("空格拖动平移，Alt + 滚轮缩放。"));}
            else if(tool==s("crop")){command("cropSelection");hint(QStringLiteral("拖动框选裁剪区域，Enter 应用，Esc 取消。"));}
        }
        for(const auto &sync:sync_)sync();
    }
};
void MainWindow::refreshToolProperties(){
    if(!inspector_)return;if(!toolProperties_)toolProperties_=new ToolProperties(this);const bool changed=canvas()&&toolProperties_->property("tool").toString()!=canvas()->tool;inspector_->setToolPanel(toolProperties_);static_cast<ToolProperties *>(toolProperties_.data())->refresh(canvas());if(changed)inspector_->verticalScrollBar()->setValue(0);
}
}
