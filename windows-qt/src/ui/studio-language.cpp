#include "studio-language.h"
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QVariant>
#include <QDialog>
#include <QComboBox>
#include <QInputDialog>
#include <QStyledItemDelegate>
#include <QEvent>
#include <QGroupBox>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QTabWidget>
#include <QToolBar>
#include <QWidget>

namespace compositor {
namespace {
// Only translate known display strings. Never translate model values, layers,
// editable fields, file names or arbitrary document content.
QString label(const QString &source){
    static const QHash<QString,QString> table=[]{
        const auto entries=QStringLiteral(R"labels(
文件(&F)|&File
编辑(&E)|&Edit
图像(&I)|&Image
图层(&L)|&Layer
选择(&S)|&Select
文字(&Y)|T&ype
滤镜(&T)|Fil&ter
视图(&V)|&View
窗口(&W)|&Window
帮助(&H)|&Help
制作与交付|Production and delivery
新建文档    Ctrl N|New document    Ctrl N
打开文件    Ctrl O|Open file    Ctrl O
新建文档|New document
打开文件|Open file
开始创作|Start creating
创建新作品，或继续上次的编辑。|Create a document or continue editing.
最近项目|Recent projects
最近打开|Recently opened
返回正在编辑的文档|Return to document
搜索最近项目|Search recent files
从第一份作品开始|Create your first document
首选项|Preferences
帮助与快捷键|Help and shortcuts
打开诊断文件夹|Open diagnostics folder
帮助|Help
背景|Background
背景颜色|Background color
新建|New
名称|Name
宽度|Width
高度|Height
尺寸单位|Units
分辨率|Resolution
颜色模式|Color mode
创建画板|Create artboard
搜索预设|Find preset
保存当前预设|Save preset
删除所选预设|Delete preset
横竖互换|Swap orientation
选择背景颜色…|Choose background…
印刷|Print
照片|Photo
网页|Web
视频|Video
移动设备|Mobile
插画与设计|Design
最近使用|Recent
已保存|Saved
关闭|Close
取消|Cancel
确定|OK
保存|Save
创建|Create
删除|Delete
是|Yes
否|No
应用|Apply
重置|Reset
还原|Restore
添加|Add
预览|Preview
常规|General
AI 服务|AI services
工作区背景|Workspace background
透明网格大小|Transparency grid
历史记录步数|History states
最近项目数量|Recent files
智能吸附|Smart snapping
恢复常规默认值|Restore defaults
最近项目缩略图|Recent thumbnails
清除最近项目记录|Clear recent files
工具选项|Tool options
画布|Canvas
画板|Artboards
色板|Swatches
前景色|Foreground
背景色|Background
搜索色板|Search swatches
自定义色板|Custom colors
图层|Layers
图层属性|Layer properties
调整属性|Adjustment properties
图层颜色|Layer color
颜色|Color
属性|Properties
历史记录|History
导航器|Navigator
直方图|Histogram
调整|Adjustments
通道|Channels
工具|Tools
常用命令|Quick actions
蒙版|Mask
启用蒙版|Enable mask
链接蒙版|Link mask
蒙版浓度 %|Mask density %
蒙版羽化|Mask feather
蒙版旋转|Mask rotation
蒙版缩放 %|Mask scale %
搜索图层|Search layers
图层不透明度|Layer opacity
创建填充或调整图层|Create fill or adjustment layer
创建填充或调整图层…|Create fill or adjustment layer…
显示变换控件|Show transform controls
变换控件|Transform controls
对齐吸附|Snap
自动选择|Auto-select
选择对象|Select object
可见|Visible
锁定|Lock
混合模式|Blend mode
填充 %|Fill %
不透明度 %|Opacity %
不透明度|Opacity
大小|Size
硬度|Hardness
流量|Flow
模式|Mode
范围|Range
曝光度|Exposure
强度|Strength
比例|Scale
羽化|Feather
容差|Tolerance
连续区域|Contiguous
所有图层取样|Sample all layers
选区操作|Selection mode
选区|Selection
字体|Font
字号|Size
对齐|Align
粗体|Bold
斜体|Italic
完成编辑|Commit
取消编辑|Cancel edit
预设|Preset
形状|Shape
填充|Fill
描边|Stroke
描边位置|Position
圆角|Corner radius
边数|Sides
间距|Spacing
方向|Direction
纸张|Paper
画板数|Artboards
列数|Columns
间距 / px|Gap / px
半径 / px|Radius / px
分类|Collection
收藏|Favorites
添加并应用|Add and apply
创建或套用|Create or apply
样式名称|Style name
查找|Find
后台任务|Background tasks
取消选中任务|Cancel task
重新配置并重试失败或取消的任务|Configure and retry
输入命令名称或快捷键|Search commands and shortcuts
恢复默认快捷键（Photoshop 风格）|Restore Photoshop-style shortcuts
版本管理|Versions
导出图片|Export image
整个文档|Document
当前画板|Current artboard
全部画板|All artboards
仅选中图层（透明切图）|Selected layers
导出范围|Export range
自动裁去四周空白透明边距|Trim transparency
文件格式|File format
品质:|Quality
输出尺寸|Output size
缩放方式:|Sizing
倍率:|Scale
锁定纵横比|Lock aspect ratio
宽:|Width
高:|Height
长边不超过:|Maximum edge
选择保存位置…|Save as…
保存预设|Save preset
删除预设|Delete preset
印刷预设|Print presets
保存印刷预设|Save print preset
PDF/X-4 交付预检|PDF/X-4 preflight
AI 任务队列与生成历史|AI queue and history
加入队列|Queue
取消所选任务|Cancel selected
编辑预设|Edit preset
对比所选|Compare
置入独立图层|Place as layers
打开结果|Open result
复用提示词|Reuse prompt
删除记录及图片|Delete result and history
原工程未变时自动置入独立图层|Place results in unchanged documents
任务串行执行。关闭面板后继续，退出程序将取消未完成任务。|Jobs run in order until the application exits.
本地历史 · 保存结果 PNG 和提示词，不保存密钥。|History stores PNGs and prompts locally.
内存、显存与磁盘缓存|Cache manager
释放内存|Free memory
释放显存|Free GPU memory
整理磁盘|Compact disk cache
清除首屏和解码缓存（256 + 512 MiB）|Clear view and image caches (256 + 512 MiB)
内存 · 像素分页|Memory · pixel pages
显存 · OpenGL 合成|GPU · OpenGL
液化|Liquify
全部重置|Reset all
重建还原|Reconstruct
显示原图|Show original
画笔大小|Brush size
画笔压力|Pressure
画笔密度|Density
重置面板布局|Reset panels
浮动画布|Floating canvas
竖向|Portrait
横向|Landscape
未检测到常见印前问题|No common preflight issues found
未找到可编辑匹配项|No editable matches
＋ 保存可见性、位置、颜色和透明度|+ Save visibility, position, color and opacity
选择或新建|Choose or create
方案名称|Comp name
保持两端固定|Keep endpoints fixed
水平|Horizontal
垂直|Vertical
页眉，留空移除|Header (leave empty to remove)
页脚，可用 {n} 表示页码|Footer ({n} inserts the page number)
重新调整内嵌原图？选择否可更换素材。|Adjust the embedded original? Choose No to replace it.
填充与焦点|Fitting and focal point
适应|Fit
居中填充|Fill from center
靠上填充|Fill from top
靠下填充|Fill from bottom
靠左填充|Fill from left
靠右填充|Fill from right
中文竖排|Vertical text
环形|Circle
沿所选形状路径|Follow selected shape
文字超出路径长度|Text exceeds path length
＋ 保存段落样式|+ Save paragraph style
＋ 保存字符样式|+ Save character style
黑白阈值|Trace threshold
合并|Union
交集|Intersect
减去其他形状|Subtract other shapes
异或|Exclude overlap
复合路径|Compound path
点选区域生成|Build from regions
单击选择或取消区域，确认后合并为新形状。|Click regions to toggle them. Confirm to merge into a new shape.
保留原图层，在上方生成新形状|Keep original layers and create a shape above
每边节点数 · 双击节点改色，拖动调整行列|Nodes per side. Double-click to recolor, drag to move rows and columns
起点宽度|Start width
终点宽度|End width
总数|Count
半径，0 表示水平重复|Radius (0 for horizontal repeat)
＋ 导入图片素材|+ Import image
＋ 保存当前工程模板或选中组件|+ Save project template or selected component
打开模板副本或置入图片|Open a template copy or place an image
模板名，前缀 @ 表示只保存所选独立图层|Template name (prefix with @ for selected independent layers)
置入组件|Place component
＋ 创建品牌|+ Create brand
统一选中文字和形状，未多选时用于整份工程|Apply to selected text and shapes, or the whole project without a multi-selection
品牌名|Brand name
字间距 / px|Tracking / px
套用颜色，其他品牌色将加入色板|Apply a color and add remaining brand colors to swatches
支持 {n} 序号和 {name} 原名|Use {n} for the index and {name} for the original name
PNG 最长边，不放大 / px|PNG long edge, shrink only / px
立即检查|Check now
启动时自动下载并校验更新|Download and verify updates at startup
关闭自动更新|Disable automatic updates
下载并回退到历史版本|Download and roll back
请先切换回原工程。|Switch to the original document first.
暂无后台任务|No background jobs
命令扩展|Command extension
回放动作|Play action
动作|Action
执行以下命令？|Run these commands?
保存动作|Save action
同步外部素材|Sync linked files
链接自动同步|Automatic link sync
＋ 自定义导出|+ Custom export
ICC、出血和分页|ICC, bleed and pagination
选择印厂 CMYK ICC|Choose printer CMYK ICC profile
每个画板单独一页？选择否将合并画布。|One page per artboard? Choose No to export the full canvas.
裁切预设|Trim preset
预设名（留空仅本次使用）|Preset name (leave empty to use once)
导出印刷文件|Export for print
印刷导出|Print export
选择本地背景、材质或贴图|Choose background, material or artwork
确认提交|Confirm submission
工程已修改，结果保留在历史中，可手动置入。|Project changed. Place the result manually from history.
OpenAI 生图|OpenAI generation
OpenAI 编辑活动层|OpenAI edit active layer
本地抠图|Local cutout
本地美颜 · 首张人脸|Local retouch, first face
本地 2× 自学习超分辨率|Local 2× adaptive super-resolution
本地 AI 背景替换|Local AI background replacement
本地 AI 光影与投影|Local AI light and shadow
本地 AI 材质替换|Local AI material replacement
本地 AI 样机贴图|Local AI mockup
选择编辑目标|Choose editing goal
作为提示词起点，可修改后再加入队列|Edit the suggested prompt before adding to the queue
请选择 2～4 个结果|Select 2 to 4 results
请先打开目标工程|Open the target document first
永久删除这条历史和对应 PNG？|Permanently delete this record and its PNG?
版本管理|Version management
版本回退|Rollback
选择历史版本|Choose previous version
导出范围|Export range
设计中已含的出血 / mm（画布内绘制裁切线，0 关闭）|Bleed included in artwork / mm (0 disables crop marks)
PDF/X-4 交付预检|PDF/X-4 preflight
下载并校验 Windows 安装包|Downloading and verifying the Windows installer
下载或校验失败，未更改当前安装。|Download or verification failed. Installation unchanged.
校验通过|Verified
无法启动安装器。|Could not launch the installer.
未取得发布列表。|Could not retrieve releases.
未找到带可验证摘要的目标版本。|No matching releases with a verified digest.
更新|Update
下载并校验 %1？|Download and verify %1?
安装 %1 并退出？请先保存工作。旧版本可能无法读取新工程。|Install %1 and exit? Save first. Older versions may not open newer projects.
已取消|Canceled
失败|Failed
取消中|Canceling
运行中|Running
排队中|Queued
替换 %1 处，留空删除|Replace %1 occurrences (leave empty to delete)
间距 %1 px|Gap %1 px
等待  |Queued␠␠
执行中  |Running␠␠
  已完成|  Completed
  失败  |  Failed␠␠
  已取消|  Canceled
云端结果 %1 项 · 已知用量 %2 tokens · %3 项未返回用量|%1 cloud results · %2 reported tokens · %3 unknown
本地效果强度 |Effect strength␠
本地保留 %1 条云端成功记录，另有 %2 项队列任务。每次请求可能产生费用，实际账单以服务商为准。|%1 saved cloud results and %2 queued tasks. Each request may incur provider charges.
发送以下提示和完整活动层原始像素（不含蒙版，隐藏区域也会发送）到 OpenAI？|Send the prompt and the entire unmasked layer to OpenAI, including hidden pixels?
正在录制可回放命令，再次选择录制结束。|Recording supported commands. Choose Record again to finish.
已停用链接同步|Link sync disabled
已开启链接自动同步|Link sync enabled
已清除 %1 首屏和解码缓存。|Cleared %1 of view and image caches.
保存用压缩图层缓存  %1 / 64 MiB|Compressed layers for saving  %1 / 64 MiB
已释放 %1 %2。|Released %1 %2.
已导出 PDF/X-4  |Exported PDF/X-4␠␠
)labels");
        QHash<QString,QString> result;
        for(auto line:entries.split(u'\n',Qt::SkipEmptyParts))result.insert(line.section(u'|',0,0).replace(u'␠',u' '),line.section(u'|',1).replace(u'␠',u' '));
        return result;
    }();
    return table.value(source,source);
}
// Keep the original option values intact. Several dialogs use them as keys.
class OptionDelegate final:public QStyledItemDelegate{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QString displayText(const QVariant &value,const QLocale &locale)const override{
        return label(QStyledItemDelegate::displayText(value,locale));
    }
};
class LanguageFilter final:public QObject{
    QPointer<QWidget> owner;
    void translate(QWidget *widget){
        if(!widget)return;
        QObject *ancestor=widget;
        while(ancestor&&ancestor!=owner)ancestor=ancestor->parent();
        if(!ancestor)return;
        const bool en=owner->property("studioEnglish").toBool();
        auto change=[&](QObject *object,const char *key,const QString &original,auto set){
            auto value=object->property(key);
            if(value.isValid()&&label(value.toString())!=original&&value.toString()!=original){object->setProperty(key,{});value={};}
            if(!en){if(value.isValid()){object->setProperty(key,{});set(value.toString());}return;}
            if(value.isValid())return;
            auto translated=label(original);
            if(translated==original)return;
            object->setProperty(key,original);set(translated);
        };
        if(auto *box=qobject_cast<QComboBox*>(widget);box&&!box->isEditable()&&
           (box->objectName()==QStringLiteral("queue-mode")||qobject_cast<QInputDialog*>(box->window()))){
            auto *delegate=box->findChild<QStyledItemDelegate*>(QStringLiteral("option-translations"),Qt::FindDirectChildrenOnly);
            if(en&&!delegate){
                delegate=new OptionDelegate(box);delegate->setObjectName(QStringLiteral("option-translations"));
                delegate->setProperty("previous",QVariant::fromValue(QPointer<QAbstractItemDelegate>(box->itemDelegate())));
                box->setItemDelegate(delegate);box->setLabelDrawingMode(QComboBox::LabelDrawingMode::UseDelegate);
            }else if(!en&&delegate){
                auto *previous=delegate->property("previous").value<QPointer<QAbstractItemDelegate>>().data();
                box->setItemDelegate(previous?previous:new QStyledItemDelegate(box));
                box->setLabelDrawingMode(QComboBox::LabelDrawingMode::UseStyle);
                delete delegate;
            }
        }else if(auto *menu=qobject_cast<QMenu*>(widget)){
            change(menu,"originalTitle",menu->title(),[&](auto text){menu->setTitle(text);});
        }else if(auto *b=qobject_cast<QAbstractButton*>(widget)){
            change(b,"originalLabel",b->text(),[&](auto text){b->setText(text);});
        }else if(auto *l=qobject_cast<QLabel*>(widget)){
            change(l,"originalLabel",l->text(),[&](auto text){l->setText(text);});
        }else if(auto *group=qobject_cast<QGroupBox*>(widget)){
            change(group,"originalTitle",group->title(),[&](auto text){group->setTitle(text);});
        }else if(auto *edit=qobject_cast<QLineEdit*>(widget)){
            change(edit,"originalPlaceholder",edit->placeholderText(),[&](auto text){edit->setPlaceholderText(text);});
        }else if(auto *tabs=qobject_cast<QTabWidget*>(widget)){
            for(int i=0;i<tabs->count();++i)if(auto *page=tabs->widget(i))
                if(qobject_cast<QDialog*>(tabs->window()))change(page,"originalTab",tabs->tabText(i),[&](auto text){tabs->setTabText(i,text);});
        }
        if(qobject_cast<QDialog*>(widget)||qobject_cast<QToolBar*>(widget))
            change(widget,"originalWindowTitle",widget->windowTitle(),[&](auto text){widget->setWindowTitle(text);});
        change(widget,"originalHint",widget->toolTip(),[&](auto text){widget->setToolTip(text);});
    }
public:
    explicit LanguageFilter(QWidget *w):QObject(w),owner(w){setObjectName(QStringLiteral("studio-translations"));qApp->installEventFilter(this);}
    void refresh(){
        for(auto *w:owner->findChildren<QWidget*>())translate(w);
        for(auto *m:owner->findChildren<QMenu*>()){
            auto *action=m->menuAction();
            if(owner->property("studioEnglish").toBool()){
                auto translated=label(action->text());
                if(translated!=action->text()){action->setProperty("menuChinese",action->text());action->setText(translated);}
            }else if(action->property("menuChinese").isValid()){
                action->setText(action->property("menuChinese").toString());action->setProperty("menuChinese",{});
            }
        }
    }
    bool eventFilter(QObject *obj,QEvent *event)override{
        if(event->type()==QEvent::Show&&owner&&owner->property("studioEnglish").toBool())
            if(auto *w=qobject_cast<QWidget*>(obj))translate(w);
        return false;
    }
};
}
QString studioLabel(const QWidget *owner,const QString &text){
    for(auto *parent=owner;parent;parent=parent->parentWidget()){
        const auto lang=parent->property("studioEnglish");
        if(lang.isValid())return lang.toBool()?label(text):text;
    }
    return text;
}
void installStudioLanguage(QWidget *owner,bool english){
    auto *filter=static_cast<LanguageFilter*>(owner->findChild<QObject*>(QStringLiteral("studio-translations"),Qt::FindDirectChildrenOnly));
    if(!filter&&!english)return;
    if(!filter)filter=new LanguageFilter(owner);
    owner->setProperty("studioEnglish",english);filter->refresh();
}
}
