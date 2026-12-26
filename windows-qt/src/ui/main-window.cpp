#include "dock-activation.h"
#include "brush-library.h"
#include "editor-number.h"
#include "editor-icons.h"
#include <QProgressBar>
#include "dialog-layout.h"
#include "render/cancellation.h"
#include "color-picker.h"
#include "color-range-dialog.h"
#include "select-mask-dialog.h"
#include "liquify-dialog.h"
#include "interop/png-reader.h"
#include "persistence/project-cache.h"
#include "interop/png-stream.h"
#include <QScopeGuard>
#include <QBuffer>
#include <QCryptographicHash>
#include "main-window.h"
#include "cloud-ai-panel.h"
#include "histogram-panel.h"
#include "navigator-panel.h"
#include "platform/runtime-diagnostics.h"
#include <QDesktopServices>
#include <QUrl>
#include <QTreeWidgetItemIterator>
#include "persistence/project-store.h"
#include "render/compositor.h"
#include "render/filters.h"
#include "interop/png-stream.h"
#include "interop/image-export.h"
#include "interop/psd-store.h"
#include "filter-dialog.h"
#include "domain/generated/parameter-schema.h"
#include "domain/layer-commands.h"
#include "domain/layer-flatten.h"
#include "domain/pixel-commands.h"
#include "raster/spot-heal.h"
#include "domain/document-geometry.h"
#include "domain/image-resize.h"
#include "domain/guides.h"
#include "domain/artboards.h"
#include "geometry-dialog.h"
#include "fill-dialog.h"
#include "quick-adjust-dialog.h"
#include "tool-group-button.h"
#include "domain/schema.h"
#include <QJsonDocument>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QClipboard>
#include <QColorSpace>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QImageReader>
#include <QKeyEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QDockWidget>
#include <QDropEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include "raster/resample.h"
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QDir>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QLineEdit>
#include <QSlider>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <algorithm>

namespace compositor {
static QString s(const char *v) { return QString::fromLatin1(v); }
// Small previews are immediate. A large scene must keep pumping paint and input
// while the worker prepares a bounded preview, even when it has layer effects.
static QByteArray liquifyFingerprint(const TiledImage &image,const std::function<bool()> &stop){
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for(int y=0;y<image.height();y+=64){
        if(stop&&stop())throw std::runtime_error("Cancelled");
        auto pixels=image.region(QRect(0,y,image.width(),std::min(64,image.height()-y))).convertToFormat(QImage::Format_RGBA8888);
        hash.addData(QByteArrayView(reinterpret_cast<const char*>(pixels.constBits()),pixels.sizeInBytes()));
    }
    return hash.result().toHex();
}
static void prepareToolPreview(MainWindow *window,Scheduler &jobs,QPointer<CanvasView> view,
                               const QString &operation,bool background,
                               std::function<QImage(const std::function<bool()> &)> make,
                               std::function<void(const QImage &)> show){
    const auto doc=view->document();
    const auto rev=doc->revision(),selection=doc->selectionRevision();
    const auto current=[window,view,doc,rev,selection]{
        return view&&window->canvas()==view&&doc->revision()==rev&&doc->selectionRevision()==selection&&!doc->inTransaction();
    };
    if(!background){const auto image=make({});if(current())show(image);return;}
    auto result=std::make_shared<QImage>();
    window->statusBar()->showMessage(operation,10000);
    jobs.submit(doc->id(),operation,192LL*1024*1024,[make,result](const Scheduler::Cancellation &cancel)->QVariant{
        const auto cancelled=[cancel]{return cancel->load();};
        const RenderCancellationScope scope(cancelled);
        *result=make(cancelled);return true;
    },[window,current,show,result,operation](const Scheduler::Result &outcome){
        if(window->statusBar()->currentMessage()==operation)window->statusBar()->clearMessage();
        if(outcome.cancelled||!current())return;
        if(!outcome.error.isEmpty()){window->statusBar()->showMessage(outcome.error,12000);return;}
        if(QApplication::activeModalWidget()){window->statusBar()->showMessage(QStringLiteral("预览已取消，请关闭当前对话框再试。"),6000);return;}
        try{show(*result);}catch(const std::exception &error){window->statusBar()->showMessage(QString::fromUtf8(error.what()),12000);}
    },Scheduler::Priority::Interactive);
}
static bool expensivePreview(const Snapshot &snapshot){
    const auto size=snapshot.size();
    return qint64(size.width())*size.height()*qint64(snapshot.layers.size())>1024*1024||hasLayerEffects(snapshot);
}
class LayerTree final:public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;
    std::function<void(const QSet<QString> &,const QString &,const QString &,int)> dropped;
protected:
    QSet<QString> dragged_;QString active_;
    void mousePressEvent(QMouseEvent *event)override{if(event->button()==Qt::RightButton){event->accept();return;}QTreeWidget::mousePressEvent(event);}
    void startDrag(Qt::DropActions actions)override{dragged_.clear();for(const auto *item:selectedItems())dragged_.insert(item->data(0,Qt::UserRole).toString());active_=currentItem()?currentItem()->data(0,Qt::UserRole).toString():QString();QTreeWidget::startDrag(actions);dragged_.clear();}
    void dropEvent(QDropEvent *event)override{if(event->source()!=this||dragged_.isEmpty()){event->ignore();return;}const auto *target=itemAt(event->position().toPoint());const int position=dropIndicatorPosition()==QAbstractItemView::OnItem?0:dropIndicatorPosition()==QAbstractItemView::AboveItem?1:2;if(dropped)dropped(dragged_,active_,target?target->data(0,Qt::UserRole).toString():QString(),position);event->acceptProposedAction();}
};
struct MainWindow::ClipboardTransfer {quint64 serial=0;QImage image;std::vector<QPointer<CanvasView>> pasteTargets;};
MainWindow::~MainWindow(){
    if(cloudAiPanel_)cloudAiPanel_->shutdown();
    if(histogramPanel_)histogramPanel_->shutdown();
    if(navigatorPanel_)navigatorPanel_->shutdown();
    refreshing_=true;thumbnailsRefreshing_=true;
    for(auto *root:panelContentRoots()){QObject::disconnect(root,nullptr,this,nullptr);for(auto *child:root->findChildren<QObject *>())QObject::disconnect(child,nullptr,this,nullptr);}
    for(auto *child:findChildren<QObject *>())QObject::disconnect(child,nullptr,this,nullptr);
    recoveryTimer_.stop();jobs_.changed={};jobs_.completionError={};automationPipe_.reset();jobs_.cancelOwner(s("workspace"));
    if(inspector_){inspector_->changed={};inspector_->scrubChanged={};inspector_->error={};inspector_->coordinatesShifted={};inspector_->foreground={};inspector_->resetDefaults={};delete inspector_;inspector_=nullptr;}
    if(maskInspector_){maskInspector_->changed={};maskInspector_->error={};delete maskInspector_;maskInspector_=nullptr;}
    if(tabs_){QObject::disconnect(tabs_,nullptr,this,nullptr);for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i))){view->changed={};view->viewportChanged={};view->colorChosen={};view->toolColorsCommitted={};view->scheduler=nullptr;closingDocuments_.insert(view->document()->id());jobs_.cancelOwner(view->document()->id());}if(centralWidget()==tabs_)takeCentralWidget();delete tabs_;tabs_=nullptr;}
    clearEffectCache();
}
CanvasView *MainWindow::canvas() const { return tabs_?dynamic_cast<CanvasView *>(tabs_->currentWidget()):nullptr; }
void MainWindow::run(const std::function<void()> &callback) {
    try { callback(); refresh(); }
    catch (const std::exception &e) { RuntimeDiagnostics::record("error","ui.operation_failed",QString::fromUtf8(e.what()));QMessageBox::warning(this,QStringLiteral("操作未完成"),QString::fromUtf8(e.what())); }
}
QAction *MainWindow::action(const QString &name,const QString &label,const QKeySequence &shortcut,const std::function<void()> &callback) {
    auto *result = new QAction(label,this); result->setObjectName(name); result->setShortcut(shortcut); addAction(result);
    connect(result,&QAction::triggered,this,[this,callback,name] { if(homeVisible_&&!QStringList{s("new"),s("open"),s("preferences"),s("cacheManager"),s("aiQueue"),s("snapshots"),s("commandPalette"),s("shortcuts"),s("tasks"),s("updates"),s("language"),s("templates"),s("assetLibrary"),s("help"),s("about"),s("licenses")}.contains(name))return;
        if(canvas()&&canvas()->finishingRetouch()&&!name.startsWith(s("tool-"))&&!QStringList{s("close"),s("closeDocument"),s("save"),s("saveAs")}.contains(name)){
            statusBar()->showMessage(QStringLiteral("正在完成上一笔修复，请稍候。"),3000);return;
        }if(QStringList{s("new"),s("open"),s("save"),s("saveAs"),s("import"),s("export"),s("exportPsd"),s("closeDocument")}.contains(name))RuntimeDiagnostics::record("info","ui.command",name);run([&]{if(canvas()&&canvas()->curveDrawing()&&!name.startsWith(s("tool-"))&&!name.startsWith(s("curve"))&&!QStringList{s("undo"),s("redo"),s("close"),s("closeDocument"),s("foreground"),s("clearSelection"),s("cacheManager")}.contains(name))canvas()->finishCurve();if(canvas()&&canvas()->curveDrawing()&&(name==s("curveRebuild")||name==s("curveConnect")))canvas()->finishCurve();callback();}); }); return result;
}
MainWindow::MainWindow(QWidget *parent,const QString &profile) : QMainWindow(parent) {
    setWindowIcon(applicationIcon());
    imageClipboard.read=[]{return QApplication::clipboard()->image(QClipboard::Clipboard);};imageClipboard.write=[](const QImage &image){QApplication::clipboard()->setImage(image,QClipboard::Clipboard);};setAcceptDrops(true);
    QString isolated=profile;if(isolated.isEmpty()){ephemeralProfile_=std::make_unique<QTemporaryDir>();if(!ephemeralProfile_->isValid())throw std::runtime_error("Cannot create isolated development profile");isolated=ephemeralProfile_->path();}
    settings_=std::make_unique<QSettings>(QDir(isolated).filePath(s("native-settings.ini")),QSettings::IniFormat);settings_->setAtomicSyncRequired(true);lastColor_=QColor(settings_->value(s("colorHistory/last"),settings_->value(s("foreground"),s("#000000"))).toString());lastTextColor_=QColor(settings_->value(s("colorHistory/text")).toString());const auto savedDefaults=settings_->value(s("layerDefaults")).toByteArray();if(savedDefaults.size()<=32*1024*1024)layerDefaults_=LayerDefaults(QJsonDocument::fromJson(savedDefaults).object());const auto background=settings_->value(s("canvasBackground"),s("#262626")).toString();if(QStringList{s("#262626"),s("#404040"),s("#606060")}.contains(background))workspaceBackground_=QColor(background);const int checker=settings_->value(s("checkerSize"),16).toInt(),history=settings_->value(s("historySteps"),25).toInt(),recent=settings_->value(s("recentLimit"),20).toInt();if(QList<int>{8,16,32}.contains(checker))checkerSize_=checker;if(QList<int>{5,10,25,50}.contains(history))historySteps_=history;if(QList<int>{5,10,20}.contains(recent))recentLimit_=recent;snappingEnabled_=settings_->value(s("snapping"),true).toBool();showTransform_=settings_->value(s("showTransform"),true).toBool();
    recovery_=std::make_shared<RecoveryStore>(isolated);recoveryTimer_.setSingleShot(true);recoveryTimer_.setInterval(2000);connect(&recoveryTimer_,&QTimer::timeout,this,[this]{checkpoint();});
    setObjectName(s("main-window")); setWindowTitle(QStringLiteral("Prism Photo Studio")); resize(1440,920);
    documentStatus_=new QLabel(this);documentStatus_->setObjectName(s("document-status"));statusBar()->addPermanentWidget(documentStatus_);
    tabs_ = new QTabWidget(this); tabs_->setObjectName(s("document-tabs")); tabs_->setTabsClosable(true); tabs_->setMovable(true); setCentralWidget(tabs_);
    connect(tabs_,&QTabWidget::currentChanged,this,[this] { refresh(); }); connect(tabs_,&QTabWidget::tabCloseRequested,this,[this](int index) { closeDocument(index); });
    auto *file = menuBar()->addMenu(QStringLiteral("文件"));
    recentMenu_=file->addMenu(QStringLiteral("最近项目"));recentMenu_->setObjectName(s("recent-projects"));refreshRecents();
    file->addAction(action(s("cacheManager"),QStringLiteral("内存、显存与磁盘缓存…"),{},[this]{cacheManager();}));
    file->addAction(action(s("preferences"),QStringLiteral("首选项…"),QKeySequence(s("Ctrl+K")),[this]{preferencesDialog();}));
    file->addAction(action(s("new"),QStringLiteral("新建…"),QKeySequence::New,[this] { newDocument(); }));
    file->addAction(action(s("open"),QStringLiteral("打开项目 / PSD…"),QKeySequence::Open,[this] { open(); }));
    file->addAction(action(s("import"),QStringLiteral("导入图片…"),QKeySequence(s("Ctrl+I")),[this] { importImage(); }));
    file->addSeparator(); file->addAction(action(s("save"),QStringLiteral("保存"),QKeySequence::Save,[this] { save(); }));
    file->addAction(action(s("saveAs"),QStringLiteral("另存为…"),QKeySequence::SaveAs,[this] { save(true); }));
    file->addAction(action(s("export"),QStringLiteral("导出图片…"),QKeySequence(s("Ctrl+Shift+E")),[this] { exportDialog(); }));
    file->addAction(action(s("batchExport"),QStringLiteral("批量导出…"),QKeySequence(s("Ctrl+Alt+Shift+S")),[this] { batchExportDialog(); }));
    file->addAction(action(s("exportPsd"),QStringLiteral("导出 PSD…"),{},[this]{exportPsd();}));
    file->addAction(action(s("closeDocument"),QStringLiteral("关闭文档"),QKeySequence::Close,[this] { closeDocument(tabs_->currentIndex()); }));
    auto *edit = menuBar()->addMenu(QStringLiteral("编辑"));
    edit->addAction(action(s("undo"),QStringLiteral("撤销"),QKeySequence::Undo,[this] { if (canvas()) { if(canvas()->curveDrawing())canvas()->undoCurvePoint();else{canvas()->finishText(true);canvas()->setMaskTarget(false);canvas()->document()->undo();} } }));
    edit->addAction(action(s("redo"),QStringLiteral("重做"),QKeySequence(s("Ctrl+Shift+Z")),[this] { if(canvas()&&!canvas()->curveDrawing()){canvas()->setMaskTarget(false);canvas()->document()->redo();} }));
    edit->addAction(action(s("deselect"),QStringLiteral("取消选区"),QKeySequence(s("Ctrl+D")),[this] { if (canvas()) canvas()->setSelection({}); }));
    edit->addAction(action(s("selectAll"),QStringLiteral("全选画布"),QKeySequence::SelectAll,[this]{if(canvas())canvas()->setSelection(Selection(QRect({},canvas()->document()->snapshot().size())));}));
    edit->addAction(action(s("fillSelection"),QStringLiteral("填充前景色"),QKeySequence(s("Shift+F5")),[this]{editPixels(s("fillSelection"));}));
    edit->addAction(action(s("contentAwareFill"),QStringLiteral("内容识别填充…"),QKeySequence(s("Shift+Backspace")),[this]{
        if(!canvas())return;
        QPointer<CanvasView> view=canvas();
        view->finishText(true);view->cancelGesture();
        if(view->selection.isEmpty()){statusBar()->showMessage(QStringLiteral("请先创建选区，再执行内容识别填充"),5000);return;}
        if(view->maskTarget){statusBar()->showMessage(QStringLiteral("请选择像素图层（而非蒙版）再执行内容识别填充"),5000);return;}
        const auto doc=view->document();
        const auto snapshot=doc->snapshot();
        const auto *layer=snapshot.find(snapshot.activeId());
        if(!layer||layerLocked(snapshot,*layer)||!layerVisible(snapshot,*layer)){statusBar()->showMessage(QStringLiteral("请选择可见且未锁定的像素图层"),5000);return;}
        if(layer->type()!=s("raster")||layer->properties.contains(s("smartObject"))||layer->pixels.isNull()){statusBar()->showMessage(QStringLiteral("请先栅格化图层再执行内容识别填充"),5000);return;}
        const auto rev=doc->revision();
        const QString targetId=layer->id();
        const auto sourcePixels=layer->pixels;
        const auto sel=view->selection;
        const auto transform=layerTransform(layer->properties);
        const qint64 reservation=std::clamp(qint64(sourcePixels.size().width())*sourcePixels.size().height()*8,16LL*1024*1024,256LL*1024*1024);
        auto outPixels=std::make_shared<TiledImage>();
        jobs_.submit(doc->id(),QStringLiteral("内容识别填充"),reservation,[sourcePixels,sel,transform,outPixels](const Scheduler::Cancellation &cancel)->QVariant{
            *outPixels=contentAwareFill(sourcePixels,sel,transform,[cancel]{return cancel->load();});
            return true;
        },[this,view,doc,rev,targetId,outPixels](const Scheduler::Result &res){
            if(res.cancelled||!view||closingDocuments_.contains(doc->id()))return;
            if(!res.error.isEmpty()){statusBar()->showMessage(res.error,10000);return;}
            if(doc->revision()!=rev||doc->inTransaction()){statusBar()->showMessage(QStringLiteral("填充期间文档已更改，请重试。"),8000);return;}
            doc->edit(QStringLiteral("内容识别填充"),[&](Snapshot &state){if(auto *l=state.find(targetId))l->pixels=*outPixels;});
            view->refreshPreview();
            refresh();
            statusBar()->showMessage(QStringLiteral("已完成本地内容识别填充，可单步撤销。"),6000);
        });
    }));
    edit->addAction(action(s("clearSelection"),QStringLiteral("清除所选像素"),QKeySequence(s("Backspace")),[this]{if(canvas()&&(canvas()->tool==s("penControl")||canvas()->tool==s("penInterpolate")))canvas()->deleteCurvePoints();else editPixels(s("clearSelection"));}));
    edit->addAction(action(s("cancelPixelOperation"),QStringLiteral("停止当前像素操作"),{},[this]{if(canvas()){const auto id=pixelJobs_.value(canvas()->document()->id());if(id)jobs_.cancel(id);}}));
    edit->addAction(action(s("copyMerged"),QStringLiteral("拷贝合并画面"),QKeySequence(s("Ctrl+Shift+C")),[this]{copyMerged();}));
    edit->addAction(action(s("pasteImage"),QStringLiteral("粘贴图片"),QKeySequence(s("Ctrl+Shift+V")),[this]{pasteImage();}));
    file->addAction(action(s("exportArtboardImage"),QStringLiteral("导出当前画板为 PNG / JPEG…"),{},[this]{exportImage(true);}));file->addAction(action(s("exportArtboardPsd"),QStringLiteral("导出当前画板为 PSD…"),{},[this]{exportPsd(true);}));file->addAction(action(s("exportArtboardProject"),QStringLiteral("导出当前画板为工程…"),{},[this]{exportArtboardProject();}));
    auto *imageMenu=menuBar()->addMenu(QStringLiteral("图像"));imageMenu->addAction(action(s("imageSize"),QStringLiteral("图像大小…"),QKeySequence(s("Ctrl+Alt+I")),[this]{resizeCanvasDialog(true);}));imageMenu->addAction(action(s("canvasSize"),QStringLiteral("画布大小…"),QKeySequence(s("Ctrl+Alt+C")),[this]{resizeCanvasDialog();}));imageMenu->addAction(action(s("cropSelection"),QStringLiteral("裁剪到选区"),{},[this]{if(canvas())applyCrop(canvas(),canvas()->cropRectangle.isEmpty()?canvas()->selection.bounds():canvas()->cropRectangle);}));
    file->addSeparator();file->addAction(action(s("close"),QStringLiteral("退出"),QKeySequence(s("Ctrl+Q")),[this]{close();}));
    imageMenu->addAction(action(s("adjust"),QStringLiteral("图像调整…"),{},[this]{if(!canvas())return;if(canvas()->maskTarget){statusBar()->showMessage(QStringLiteral("蒙版请使用反相、浓度和羽化控件。"),12000);return;}canvas()->finishText(true);canvas()->cancelGesture();editQuickAdjustment(this,canvas()->document(),canvas()->selection,jobs_,[this]{refresh();});}));
    auto runAutoAdjustment=[this](const QString &mode,const QString &title){
        if(!canvas())return;
        QPointer<CanvasView> view=canvas();
        view->finishText(true);view->cancelGesture();
        const auto doc=view->document();
        const auto snapshot=doc->snapshot();
        const QSize sz=snapshot.size();
        const double scale=std::min(1.,1024./std::max(1,std::max(sz.width(),sz.height())));
        prepareToolPreview(this,jobs_,view,QStringLiteral("正在分析图像…"),expensivePreview(snapshot),
            [snapshot,sz,scale](const auto &){return compositor::render(snapshot,QRect({},sz),scale,false,false,true);},
            [this,view,doc,mode,title](const QImage &sampled){
        const auto analysis=analyzeAutoColor(sampled);
        QString kind;QJsonObject values;QString layerName;
        if(mode==s("contrast")){
            kind=s("levels");
            values=QJsonObject{{s("black"),std::clamp(analysis.black,0,254)},{s("white"),std::clamp(std::max(analysis.white,analysis.black+1),1,255)},{s("gamma"),1.}};
            layerName=QStringLiteral("自动对比度（色阶）");
        }else if(mode==s("levels")){
            kind=s("curves");
            auto channelCurve=[](int lo,int hi){
                QJsonArray pts;
                pts.append(QJsonArray{0,0});
                if(lo>0&&lo<255)pts.append(QJsonArray{lo,0});
                if(hi>lo&&hi<255)pts.append(QJsonArray{hi,255});
                pts.append(QJsonArray{255,255});
                return pts;
            };
            QJsonObject pts{{s("rgb"),QJsonArray{QJsonArray{0,0},QJsonArray{255,255}}},{s("red"),channelCurve(analysis.rBlack,analysis.rWhite)},{s("green"),channelCurve(analysis.gBlack,analysis.gWhite)},{s("blue"),channelCurve(analysis.bBlack,analysis.bWhite)}};
            values=QJsonObject{{s("amount"),0},{s("interpolation"),s("linear")},{s("points"),pts}};
            layerName=QStringLiteral("自动色调（分通道曲线）");
        }else{
            kind=s("whiteBalance");
            values=QJsonObject{{s("temperature"),analysis.temperature},{s("tint"),analysis.tint}};
            layerName=QStringLiteral("自动白平衡");
        }
        doc->edit(title,[&](Snapshot &state){
            Layer layer{baseLayer(s("adjustment"),layerName),{},{}};
            layer.properties[s("adjustment")]=QJsonObject{{s("kind"),kind},{s("values"),values}};
            const QString activeId=state.activeId();
            if(const auto *active=state.find(activeId);active&&active->properties.contains(s("parentId")))layer.properties[s("parentId")]=active->properties.value(s("parentId"));
            const QString newId=layer.id();
            auto where=std::find_if(state.layers.begin(),state.layers.end(),[&](const Layer &l){return l.id()==activeId;});
            if(where!=state.layers.end())state.layers.insert(where+1,std::move(layer));
            else state.layers.push_back(std::move(layer));
            state.properties[s("activeId")]=newId;
            state.selectedLayers={newId};
            canonicalizeLayers(state);
            validateMetadata(ProjectStore::metadata(state));
        });
        view->refreshPreview();refresh();
        statusBar()->showMessage(QStringLiteral("已创建非破坏性「%1」调整图层，可继续微调或单步撤销。").arg(layerName),6000);
        });
    };
    imageMenu->addAction(action(s("autoLevels"),QStringLiteral("自动色调 / 自动色阶"),QKeySequence(s("Ctrl+Shift+L")),[runAutoAdjustment]{runAutoAdjustment(s("levels"),QStringLiteral("自动色调"));}));
    imageMenu->addAction(action(s("autoContrast"),QStringLiteral("自动对比度"),QKeySequence(s("Ctrl+Alt+Shift+L")),[runAutoAdjustment]{runAutoAdjustment(s("contrast"),QStringLiteral("自动对比度"));}));
    imageMenu->addAction(action(s("autoWhiteBalance"),QStringLiteral("自动白平衡"),QKeySequence(s("Ctrl+Shift+B")),[runAutoAdjustment]{runAutoAdjustment(s("whiteBalance"),QStringLiteral("自动白平衡"));}));
    auto *layerMenu = menuBar()->addMenu(QStringLiteral("图层"));
    for(const auto &[command,label,key]:std::vector<std::tuple<QString,QString,QString>>{{s("rasterize"),QStringLiteral("栅格化图层"),{}},{s("mergeDown"),QStringLiteral("向下合并"),s("Ctrl+E")},{s("mergeVisible"),QStringLiteral("合并可见图层"),s("Ctrl+Shift+M")},{s("stampVisible"),QStringLiteral("盖印可见图层"),s("Ctrl+Alt+Shift+E")}})layerMenu->addAction(action(command,label,QKeySequence(key),[this,command]{editPixels(command);}));
    auto *smartMenu=layerMenu->addMenu(QStringLiteral("智能对象"));smartMenu->addAction(action(s("editSmartObject"),QStringLiteral("编辑内容…"),{},[this]{editSmartObject();}));smartMenu->addAction(action(s("replaceSmartObject"),QStringLiteral("替换内容…"),{},[this]{replaceSmartObjectFile();}));
    smartMenu->addAction(action(s("newSmartObjectCopy"),QStringLiteral("通过拷贝新建独立智能对象"),{},[this]{if(!canvas())return;canvas()->finishText(true);auto document=canvas()->document();const auto *source=document->snapshot().find(document->snapshot().activeId());if(!source||!source->properties.contains(s("smartObject"))||layerLocked(document->snapshot(),*source))throw std::runtime_error("Choose an unlocked smart object");const auto original=*source;document->edit(QStringLiteral("新建独立智能对象"),[&](Snapshot &state){auto copy=original;const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces),sourceId=QUuid::createUuid().toString(QUuid::WithoutBraces);copy.properties[s("id")]=id;copy.properties[s("name")]=copy.properties.value(s("name")).toString().left(197)+QStringLiteral(" 副本");auto object=copy.properties.value(s("smartObject")).toObject(),descriptor=object.value(s("descriptor")).toObject();object[s("id")]=sourceId;descriptor[s("Idnt")]=sourceId;descriptor[s("placed")]=id;object[s("descriptor")]=descriptor;copy.properties[s("smartObject")]=object;const auto at=std::find_if(state.layers.begin(),state.layers.end(),[&](const Layer &layer){return layer.id()==original.id();});state.layers.insert(at+1,std::move(copy));state.properties[s("activeId")]=id;state.selectedLayers={id};canonicalizeLayers(state);});}));
    layerMenu->addAction(action(s("newLayer"),QStringLiteral("新建像素图层"),QKeySequence(s("Ctrl+Shift+N")),[this] { addLayer(s("raster")); }));
    layerMenu->addAction(action(s("newGroup"),QStringLiteral("新建图层组"),{},[this] { addLayer(s("group")); }));
    layerMenu->addAction(action(s("newShape"),QStringLiteral("新建形状…"),{},[this] { addLayer(s("shape")); }));
    layerMenu->addAction(action(s("newFill"),QStringLiteral("新建纯色填充…"),{},[this] { createParameterLayer(s("fill"),s("solid")); }));
    layerMenu->addAction(action(s("newGradientFill"),QStringLiteral("新建渐变填充…"),{},[this]{createParameterLayer(s("fill"),s("gradient"));}));layerMenu->addAction(action(s("newPatternFill"),QStringLiteral("新建图案填充…"),{},[this]{createParameterLayer(s("fill"),s("pattern"));}));
    for(const auto &[command,label,shortcut]:std::vector<std::tuple<QString,QString,QString>>{
        {s("duplicate"),QStringLiteral("复制所选图层"),s("Ctrl+J")},{s("deleteLayer"),QStringLiteral("删除所选图层"),{}},
        {s("raise"),QStringLiteral("向上移动"),{}},{s("lower"),QStringLiteral("向下移动"),{}},
        {s("group"),QStringLiteral("创建图层组"),s("Ctrl+G")},{s("ungroup"),QStringLiteral("取消图层分组"),s("Ctrl+Shift+G")},{s("clipping"),QStringLiteral("创建 / 释放剪贴蒙版"),s("Ctrl+Alt+G")}})
        layerMenu->addAction(action(command,label,QKeySequence(shortcut),[this,command]{if(canvas()){canvas()->finishText(true);if(command==s("duplicate")&&!canvas()->selection.isEmpty())editPixels(s("copySelection"));else applyLayerCommand(*canvas()->document(),command);}}));
    layerMenu->addAction(action(s("moveToGroup"),QStringLiteral("移动到图层组…"),{},[this]{if(!canvas())return;QPointer<CanvasView> view(canvas());QStringList labels{QStringLiteral("文档根级")},ids{QString()};for(const auto &layer:view->document()->snapshot().layers)if(layer.type()==s("group")){labels.append(layer.properties.value(s("name")).toString()+s(" [")+layer.id().left(8)+s("]"));ids.append(layer.id());}bool ok=false;const auto choice=QInputDialog::getItem(this,QStringLiteral("移动所选图层"),QStringLiteral("目标图层组"),labels,0,false,&ok);if(ok&&view)applyLayerCommand(*view->document(),s("reparent"),ids.value(labels.indexOf(choice)));}));
    for(const auto &[command,label]:std::vector<std::pair<QString,QString>>{{s("addMask"),QStringLiteral("添加显示蒙版")},{s("hideMask"),QStringLiteral("添加隐藏蒙版")},{s("toggleMask"),QStringLiteral("启用 / 停用蒙版")},{s("linkMask"),QStringLiteral("链接 / 取消链接蒙版")},{s("invertMask"),QStringLiteral("反相蒙版")},{s("expandMask"),QStringLiteral("扩展蒙版到画布")},{s("applyMask"),QStringLiteral("应用蒙版为像素")},{s("deleteMask"),QStringLiteral("删除蒙版")}})layerMenu->addAction(action(command,label,{},[this,command]{editPixels(command);}));
    layerMenu->addAction(action(s("toggleMaskTarget"),QStringLiteral("切换绘制图层 / 蒙版"),{},[this] { if(canvas()){canvas()->finishText(true);canvas()->cancelGesture();if(canvas()->setMaskTarget(!canvas()->maskTarget)){showPanel(s("mask-dock"));}} }));
    layerMenu->addAction(action(s("layerStyles"),QStringLiteral("图层样式…"),{},[this]{if(canvas()){const auto previous=settings_->value(s("gradient/defaults"));editStyles(this,*canvas()->document(),[this]{refresh();},*settings_,jobs_,canvas()->color);if(settings_->value(s("gradient/defaults"))!=previous){const auto gradient=QJsonDocument::fromJson(settings_->value(s("gradient/defaults")).toByteArray()).object();const double opacity=settings_->value(s("gradient/opacity"),1).toDouble();for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i))){view->gradientDefaults=gradient;view->gradientColorSource=s("custom");view->gradientOpacity=opacity;}refresh();}}}));
    layerMenu->addAction(action(s("copyLayerStyle"),QStringLiteral("拷贝图层样式"),{},[this]{if(!canvas())return;copiedLayerStyle_=copyLayerStyle(canvas()->document()->snapshot(),canvas()->document()->snapshot().activeId());statusBar()->showMessage(QStringLiteral("已拷贝图层样式。"),6000);}));
    layerMenu->addAction(action(s("pasteLayerStyle"),QStringLiteral("粘贴图层样式"),{},[this]{if(!canvas())return;if(pasteLayerStyle(*canvas()->document(),copiedLayerStyle_))statusBar()->showMessage(QStringLiteral("已粘贴图层样式。"),6000);}));
    layerMenu->addAction(action(s("clearStyles"),QStringLiteral("清除图层样式"),{},[this]{editActive(QStringLiteral("清除图层样式"),[](Layer &layer){layer.properties.remove(s("styles"));layer.properties.remove(s("psdEffects"));layer.properties[s("stylesModified")]=true;});}));
    auto *view = menuBar()->addMenu(QStringLiteral("视图")); view->addAction(action(s("fit"),QStringLiteral("适合窗口"),QKeySequence(s("Ctrl+0")),[this] { if (canvas()) canvas()->fit(); }));
    auto *filters=menuBar()->addMenu(QStringLiteral("滤镜"));const auto definitions=QJsonDocument::fromJson(CompositorParameterSchema).object();
    filters->addAction(action(s("filterStack"),QStringLiteral("编辑滤镜栈…"),{},[this]{editFilterStack();}));
    filters->addAction(action(s("filterLiquify"),QStringLiteral("液化…"),QKeySequence(s("Ctrl+Shift+X")),[this]{
        if(!canvas())return;
        QPointer<CanvasView> view=canvas();
        view->finishText(true);view->cancelGesture();
        if(view->maskTarget)throw std::runtime_error("Choose the pixel layer instead of its mask");
        const auto doc=view->document();
        const auto snapshot=doc->snapshot();
        const auto *layer=snapshot.find(snapshot.activeId());
        if(!layer||layerLocked(snapshot,*layer)||!layerVisible(snapshot,*layer))throw std::runtime_error("Choose a visible unlocked pixel layer");
        if(layer->type()!=s("raster")||layer->properties.contains(s("smartObject"))||layer->pixels.isNull())throw std::runtime_error("Rasterize this layer before using Liquify");
        const QSize fullSize=layer->pixels.size();
        const int longEdge=std::max(fullSize.width(),fullSize.height());
        const auto previewSize=longEdge>640?fullSize.scaled(640,640,Qt::KeepAspectRatio).expandedTo(QSize(1,1)):fullSize;
        const auto sourcePixels=layer->pixels;
        const auto revision=doc->revision(),selectionRev=doc->selectionRevision();
        const QString targetId=layer->id();
        const auto transform=layerTransform(layer->properties);
        const auto original=std::make_shared<TiledImage>(sourcePixels);
        const auto prior=std::make_shared<QByteArray>();
        const auto storedSelection=std::make_shared<Selection>();
        const auto unmasked=view->selection.isEmpty();
        prepareToolPreview(this,jobs_,view,QStringLiteral("正在生成液化预览…"),longEdge>1024,
            [sourcePixels,previewSize,longEdge,original,prior,unmasked,storedSelection,saved=*layer](const auto &cancelled){
                if(unmasked&&saved.properties.contains(s("liveLiquify"))&&
                    liquifyFingerprint(sourcePixels,cancelled)==saved.properties.value(s("liveLiquify")).toString().toLatin1()){
                    auto bytes=saved.attachments.value(s("liquifySource"));
                    QBuffer buffer(&bytes);buffer.open(QIODevice::ReadOnly);
                    *original=readPng(buffer,0,bytes.size(),sourcePixels.size(),sourcePixels.pool(),cancelled);
                    *prior=saved.attachments.value(s("liquifyGrid"));
                    if(saved.attachments.contains(s("liquifySelection"))){
                        auto mask=saved.attachments.value(s("liquifySelection"));
                        QBuffer mb(&mask);mb.open(QIODevice::ReadOnly);
                        *storedSelection=Selection::fromAlpha(readPng(mb,0,mask.size(),sourcePixels.size(),sourcePixels.pool(),cancelled));
                        if(storedSelection->isEmpty())throw std::runtime_error("Empty liquify mask");
                    }
                    LiquifyField verify(sourcePixels.size());verify.restore(*prior);
                }
                const auto pixels=longEdge>640?resample(*original,previewSize,s("bilinear"),cancelled):*original;
                return pixels.region(QRect({},previewSize));
            },[this,view,doc,revision,selectionRev,targetId,transform,fullSize,original,prior,storedSelection](const QImage &preview){
        const auto selection=storedSelection->isEmpty()?view->selection:*storedSelection;
        const auto localTransform=storedSelection->isEmpty()?transform:QTransform{};
        const auto chosen=editLiquify(this,preview,fullSize,*prior);
        const auto source=*original;
        if(!chosen||!view||canvas()!=view||doc->revision()!=revision||doc->inTransaction())return;
        if(doc->selectionRevision()!=selectionRev)return;
        const auto field=*chosen;
        const qint64 reservation=std::clamp(qint64(fullSize.width())*fullSize.height()*8,16LL*1024*1024,256LL*1024*1024);
        auto outPixels=std::make_shared<TiledImage>();
        auto backup=std::make_shared<Layer>();
        jobs_.submit(doc->id(),QStringLiteral("应用液化"),reservation,[source,field,selection,transform=localTransform,outPixels,backup](const Scheduler::Cancellation &cancel)->QVariant{
            auto stop=[cancel]{return cancel->load();};
            *outPixels=field.apply(source,selection,transform,stop);
            if(field.isModified()){
                if(!selection.isEmpty()){
                    QByteArray mask;QBuffer target(&mask);target.open(QIODevice::WriteOnly);
                    bool any=false;
                    writePng(target,source.size(),[&](int y){
                        auto row=selection.localRegion(QRect(0,y,source.width(),1),transform);
                        for(int x=0;!any&&x<row.width();++x)any=qAlpha(row.pixel(x,0))>0;
                        return row;
                    },300,{},stop,2);
                    if(!any)throw std::runtime_error("Selection does not overlap layer");
                    setLayerAttachment(*backup,s("liquifySelection"),mask);
                }
                QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);
                writePng(buffer,source.size(),[&](int y){return source.region(QRect(0,y,source.width(),1));},300,{},stop,2);
                setLayerAttachment(*backup,s("liquifySource"),bytes);
                setLayerAttachment(*backup,s("liquifyGrid"),field.serialize());
                backup->properties[s("liveLiquify")]=QString::fromLatin1(liquifyFingerprint(*outPixels,stop));
            }
            return true;
        },[this,view,doc,revision,selectionRev,targetId,outPixels,backup](const Scheduler::Result &res){
            if(res.cancelled||!view||closingDocuments_.contains(doc->id()))return;
            if(!res.error.isEmpty()){statusBar()->showMessage(res.error,15000);return;}
            if(doc->revision()!=revision||doc->selectionRevision()!=selectionRev||doc->inTransaction()){statusBar()->showMessage(QStringLiteral("液化期间文档已更改，请重试。"),10000);return;}
            doc->edit(QStringLiteral("液化"),[&](Snapshot &state){
                auto *l=state.find(targetId);if(!l)return;
                l->pixels=*outPixels;
                for(auto k:{s("liquifyGrid"),s("liquifySource"),s("liquifySelection")}){l->attachments.remove(k);l->attachmentStorage.remove(k);}
                l->properties[s("liveLiquify")]=backup->properties.value(s("liveLiquify"));
                l->attachments.insert(backup->attachments);l->attachmentStorage.insert(backup->attachmentStorage);
            });
            refresh();
            statusBar()->showMessage(QStringLiteral("已应用液化变形，可单步撤销。"),6000);
        });
        });
    }));
    filters->addAction(action(s("frequencySeparation"),QStringLiteral("高低频磨皮（一键搭建）…"),{},[this]{
        if(!canvas())return;
        QPointer<CanvasView> view=canvas();
        view->finishText(true);view->cancelGesture();
        const auto doc=view->document();
        const auto snapshot=doc->snapshot();
        const auto *layer=snapshot.find(snapshot.activeId());
        if(!layer||layerLocked(snapshot,*layer)||!layerVisible(snapshot,*layer)){statusBar()->showMessage(QStringLiteral("请选择可见且未锁定的像素图层"),5000);return;}
        if(layer->type()!=s("raster")||layer->properties.contains(s("smartObject"))||layer->pixels.isNull()){statusBar()->showMessage(QStringLiteral("请先栅格化图层再搭建高低频磨皮"),5000);return;}
        const auto rev=doc->revision(),selectionRev=doc->selectionRevision();
        QDialog dialog(this);
        dialog.setObjectName(s("frequency-separation-dialog"));
        dialog.setWindowTitle(QStringLiteral("高低频磨皮（一键搭建）"));
        auto *lay=new QVBoxLayout(&dialog);
        auto *form=new QFormLayout;
        auto *radiusBox=new QDoubleSpinBox(&dialog);
        radiusBox->setObjectName(s("freq-sep-radius"));
        radiusBox->setRange(0.5,50.0);radiusBox->setSingleStep(0.5);radiusBox->setDecimals(1);radiusBox->setValue(4.0);radiusBox->setSuffix(QStringLiteral(" px"));
        form->addRow(QStringLiteral("低频高斯模糊半径"),radiusBox);
        auto *hint=new QLabel(QStringLiteral("将自动创建「高低频磨皮」图层组：\n• 低频 · 光影与色彩（磨皮、均匀肤色）\n• 高频 · 纹理与细节（线性光无损重建，可用修补/图章去瑕疵）"),&dialog);
        hint->setWordWrap(true);
        lay->addLayout(form);lay->addWidget(hint);
        auto *btns=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        btns->button(QDialogButtonBox::Ok)->setText(QStringLiteral("一键搭建"));
        btns->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(btns,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(btns,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        lay->addWidget(btns);
        if(dialog.exec()!=QDialog::Accepted||!view||canvas()!=view)return;
        const double radius=radiusBox->value();
        if(doc->revision()!=rev||doc->selectionRevision()!=selectionRev||doc->inTransaction()){statusBar()->showMessage(QStringLiteral("文档已更改，请重新打开磨皮对话框。"),8000);return;}
        const auto pool=pool_;
        const QSize sz=layer->pixels.size();
        const qint64 reservation=std::clamp(qint64(sz.width())*sz.height()*12,16LL*1024*1024,256LL*1024*1024);
        auto outSnap=std::make_shared<Snapshot>();
        jobs_.submit(doc->id(),QStringLiteral("高低频磨皮"),reservation,[snapshot,radius,pool,outSnap](const Scheduler::Cancellation &cancel)->QVariant{
            *outSnap=buildFrequencySeparation(snapshot,radius,pool,[cancel]{return cancel->load();});
            return true;
        },[this,view,doc,rev,selectionRev,outSnap](const Scheduler::Result &res){
            if(res.cancelled||!view||closingDocuments_.contains(doc->id()))return;
            if(!res.error.isEmpty()){statusBar()->showMessage(res.error,10000);return;}
            if(doc->revision()!=rev||doc->selectionRevision()!=selectionRev||doc->inTransaction()){statusBar()->showMessage(QStringLiteral("搭建期间文档已更改，请重试。"),8000);return;}
            Snapshot next=std::move(*outSnap);
            doc->edit(QStringLiteral("一键高低频磨皮"),[&](Snapshot &state){state=std::move(next);});
            view->refreshPreview();
            refresh();
            statusBar()->showMessage(QStringLiteral("已搭建「高低频磨皮」图层组，可单步撤销。"),6000);
        });
    }));
    filters->addAction(action(s("removeBackground"),QStringLiteral("AI 移除背景…"),{},[this]{subjectDialog();}));filters->addAction(action(s("selectSubject"),QStringLiteral("AI 选择主体…"),{},[this]{subjectDialog(true);}));
    const auto filterDefinitions=definitions.value(s("filters")).toObject();for(auto it=filterDefinitions.begin();it!=filterDefinitions.end();++it){const auto kind=it.key();filters->addAction(action(s("filter:")+kind,it.value().toObject().value(s("name")).toString()+QStringLiteral("…"),{},[this,kind]{editFilterStack(kind);}));}
    auto *adjustments=menuBar()->addMenu(QStringLiteral("图像调整"));auto *newAdjustments=layerMenu->addMenu(QStringLiteral("新建调整图层"));const auto adjustmentDefinitions=definitions.value(s("adjustments")).toObject();
    for(auto it=adjustmentDefinitions.begin();it!=adjustmentDefinitions.end();++it){const auto kind=it.key(),name=it.value().toObject().value(s("name")).toString();adjustments->addAction(action(s("adjust:")+kind,name+QStringLiteral("…"),{},[this,kind,definition=it.value().toObject()]{if(!canvas())return;QPointer<CanvasView> view=canvas();view->finishText(true);view->cancelGesture();if(view->maskTarget)throw std::runtime_error("Choose the pixel layer instead of its mask");const auto selectionRevision=view->selectionRevision();editRasterAdjustment(this,view->document(),view->selection,jobs_,kind,definition,[this]{refresh();},[this,view,selectionRevision]{return view&&canvas()==view&&view->selectionRevision()==selectionRevision;});}));newAdjustments->addAction(action(s("adjustment:")+kind,name+QStringLiteral("…"),{},[this,kind]{createParameterLayer(s("adjustment"),kind);}));}
    view->addAction(action(s("freeTransform"),QStringLiteral("自由变换"),QKeySequence(s("Ctrl+T")),[this]{if(!canvas())return;canvas()->beginTransformSession();}));
    auto *transformToggle=action(s("showTransform"),QStringLiteral("显示变换控件"),{},[this]{showTransform_=!showTransform_;for(int i=0;i<tabs_->count();++i)if(auto *page=dynamic_cast<CanvasView *>(tabs_->widget(i))){page->cancelGesture();page->showTransform=showTransform_;page->update();}});transformToggle->setCheckable(true);transformToggle->setChecked(showTransform_);view->addAction(transformToggle);
    auto *snapToggle=action(s("snap"),QStringLiteral("智能吸附"),{},[this]{snappingEnabled_=!snappingEnabled_;for(int i=0;i<tabs_->count();++i)if(auto *page=dynamic_cast<CanvasView *>(tabs_->widget(i))){page->snappingEnabled=snappingEnabled_;page->update();}});snapToggle->setCheckable(true);snapToggle->setChecked(snappingEnabled_);view->addAction(snapToggle);
    for(const auto &[command,label]:std::vector<std::pair<QString,QString>>{{s("toggleRulers"),QStringLiteral("显示标尺")},{s("toggleGuides"),QStringLiteral("显示参考线")},{s("lockGuides"),QStringLiteral("锁定参考线")},{s("clearGuides"),QStringLiteral("清除参考线")},{s("resetRulerOrigin"),QStringLiteral("重置标尺原点")}}){auto *item=action(command,label,command==s("toggleRulers")?QKeySequence(s("Ctrl+R")):QKeySequence(),[this,command]{if(!canvas())return;canvas()->finishText(true);canvas()->cancelGesture();canvas()->document()->edit(QStringLiteral("标尺 / 参考线"),[&](Snapshot &state){guideCommand(state,command);});});if(command==s("toggleRulers")||command==s("toggleGuides")||command==s("lockGuides"))item->setCheckable(true);view->addAction(item);}
    view->addAction(action(s("guideLayout"),QStringLiteral("新建参考线布局…"),{},[this]{
        if(!canvas())return;
        QPointer<CanvasView> view=canvas();
        view->finishText(true);view->cancelGesture();
        QDialog dialog(this);dialog.setObjectName(s("guide-layout-dialog"));dialog.setWindowTitle(QStringLiteral("新建参考线布局"));
        auto *layout=new QVBoxLayout(&dialog);auto *form=new QFormLayout;
        auto makeInt=[&](const char *name,int min,int max,int val,const QString &suffix={}){auto *sp=new QSpinBox(&dialog);sp->setObjectName(s(name));sp->setRange(min,max);sp->setValue(val);if(!suffix.isEmpty())sp->setSuffix(suffix);return sp;};
        auto *cols=makeInt("guide-layout-cols",0,64,3);
        auto *rows=makeInt("guide-layout-rows",0,64,2);
        auto *gutX=makeInt("guide-layout-gutter-x",0,2000,20,QStringLiteral(" px"));
        auto *gutY=makeInt("guide-layout-gutter-y",0,2000,20,QStringLiteral(" px"));
        auto *mTop=makeInt("guide-layout-margin-top",0,4000,40,QStringLiteral(" px"));
        auto *mBottom=makeInt("guide-layout-margin-bottom",0,4000,40,QStringLiteral(" px"));
        auto *mLeft=makeInt("guide-layout-margin-left",0,4000,40,QStringLiteral(" px"));
        auto *mRight=makeInt("guide-layout-margin-right",0,4000,40,QStringLiteral(" px"));
        auto *clearExisting=new QCheckBox(QStringLiteral("清除现有参考线"),&dialog);clearExisting->setObjectName(s("guide-layout-clear"));clearExisting->setChecked(true);
        form->addRow(QStringLiteral("列数"),cols);form->addRow(QStringLiteral("列间距（槽宽）"),gutX);
        form->addRow(QStringLiteral("行数"),rows);form->addRow(QStringLiteral("行间距"),gutY);
        form->addRow(QStringLiteral("上边距"),mTop);form->addRow(QStringLiteral("下边距"),mBottom);
        form->addRow(QStringLiteral("左边距"),mLeft);form->addRow(QStringLiteral("右边距"),mRight);
        form->addRow(clearExisting);
        layout->addLayout(form);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("生成参考线"));
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        layout->addWidget(buttons);
        prepareLegacyDialog(dialog);
        if(dialog.exec()!=QDialog::Accepted||!view)return;
        GuideLayoutOptions opts;
        opts.columns=cols->value();opts.rows=rows->value();
        opts.gutterX=gutX->value();opts.gutterY=gutY->value();
        opts.marginTop=mTop->value();opts.marginBottom=mBottom->value();
        opts.marginLeft=mLeft->value();opts.marginRight=mRight->value();
        opts.clearExisting=clearExisting->isChecked();
        int count=0;
        view->document()->edit(QStringLiteral("新建参考线布局"),[&](Snapshot &state){count=applyGuideLayout(state,opts);});
        refresh();
        statusBar()->showMessage(QStringLiteral("已生成 %1 条参考线，可单步撤销。").arg(count),6000);
    }));
    gridSpacing_=std::clamp(settings_->value(s("view/gridSpacing"),64).toInt(),4,512);
    gridSubdivisions_=std::clamp(settings_->value(s("view/gridSubdivisions"),4).toInt(),1,8);
    auto *gridToggle=action(s("toggleGrid"),QStringLiteral("显示网格"),QKeySequence(s("Ctrl+'")),[this]{
        gridVisible_=!gridVisible_;
        for(int i=0;i<tabs_->count();++i)if(auto *page=dynamic_cast<CanvasView *>(tabs_->widget(i))){page->gridVisible=gridVisible_;page->update();}
    });
    gridToggle->setCheckable(true);gridToggle->setChecked(gridVisible_);view->addAction(gridToggle);
    view->addAction(action(s("gridSettings"),QStringLiteral("网格设置…"),{},[this]{
        QDialog dialog(this);dialog.setObjectName(s("grid-settings-dialog"));dialog.setWindowTitle(QStringLiteral("网格设置"));
        auto *layout=new QVBoxLayout(&dialog);auto *form=new QFormLayout;
        auto *sp=new QSpinBox(&dialog);sp->setObjectName(s("grid-spacing"));sp->setRange(4,512);sp->setValue(gridSpacing_);sp->setSuffix(QStringLiteral(" px"));
        auto *sub=new QSpinBox(&dialog);sub->setObjectName(s("grid-subdivisions"));sub->setRange(1,8);sub->setValue(gridSubdivisions_);
        form->addRow(QStringLiteral("主网格间距"),sp);form->addRow(QStringLiteral("子网格细分"),sub);
        layout->addLayout(form);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        layout->addWidget(buttons);
        prepareLegacyDialog(dialog);
        if(dialog.exec()!=QDialog::Accepted)return;
        gridSpacing_=sp->value();gridSubdivisions_=sub->value();
        settings_->setValue(s("view/gridSpacing"),gridSpacing_);settings_->setValue(s("view/gridSubdivisions"),gridSubdivisions_);
        for(int i=0;i<tabs_->count();++i)if(auto *page=dynamic_cast<CanvasView *>(tabs_->widget(i))){page->gridSpacing=gridSpacing_;page->gridSubdivisions=gridSubdivisions_;page->update();}
    }));
    view->addAction(action(s("actual"),QStringLiteral("实际像素"),QKeySequence(s("Ctrl+1")),[this] { if (canvas()) canvas()->actualSize(); }));
    view->addSeparator();
    auto *flipView=action(s("flipViewHorizontal"),QStringLiteral("水平翻转预览"),QKeySequence(s("Shift+H")),[this]{if(canvas())canvas()->setViewFlipped(!canvas()->viewFlipped());});
    flipView->setCheckable(true);view->addAction(flipView);
    view->addAction(action(s("rotateViewCW"),QStringLiteral("顺时针旋转视图 15°"),{},[this]{if(canvas())canvas()->setViewRotation(canvas()->viewRotation()+15.);}));
    view->addAction(action(s("rotateViewCCW"),QStringLiteral("逆时针旋转视图 15°"),{},[this]{if(canvas())canvas()->setViewRotation(canvas()->viewRotation()-15.);}));
    view->addAction(action(s("resetViewOrientation"),QStringLiteral("重置视图方向"),QKeySequence(s("Ctrl+Shift+0")),[this]{if(canvas())canvas()->resetViewOrientation();}));
    auto *tools = new QToolBar(QStringLiteral("工具"),this); tools->setObjectName(s("tools")); tools->setMovable(false); addToolBar(Qt::LeftToolBarArea,tools);
    const std::vector<std::tuple<QString,QString,QString>> toolItems{{s("move"),QStringLiteral("移动"),s("V")},{s("artboard"),QStringLiteral("画板"),s("Shift+V")},{s("select"),QStringLiteral("选区"),s("M")},{s("ellipseSelect"),QStringLiteral("椭圆选框"),{}},{s("lasso"),QStringLiteral("套索"),s("L")},{s("polygonLasso"),QStringLiteral("多边形套索"),{}},{s("selectionBrush"),QStringLiteral("选区画笔"),{}},{s("objectSelect"),QStringLiteral("对象选择"),s("W")},{s("wand"),QStringLiteral("魔棒"),{}},{s("quickSelect"),QStringLiteral("快速选择"),{}},{s("clone"),QStringLiteral("仿制图章"),s("S")},{s("spotHeal"),QStringLiteral("污点修复"),s("J")},{s("heal"),QStringLiteral("修复画笔"),{}},{s("dodge"),QStringLiteral("减淡"),s("K")},{s("burn"),QStringLiteral("加深"),{}},{s("sponge"),QStringLiteral("海绵"),{}},{s("smudge"),QStringLiteral("涂抹"),s("N")},{s("crop"),QStringLiteral("裁剪"),s("C")},{s("brush"),QStringLiteral("画笔"),s("B")},{s("eraser"),QStringLiteral("橡皮"),s("E")},{s("gradient"),QStringLiteral("渐变"),s("G")},{s("penInterpolate"),QStringLiteral("内插曲线"),s("P")},{s("penControl"),QStringLiteral("控制曲线"),s("Shift+P")},{s("rect"),QStringLiteral("矩形"),s("U")},{s("ellipse"),QStringLiteral("椭圆"),s("O")},{s("triangle"),QStringLiteral("三角形"),{}},{s("polygon"),QStringLiteral("多边形"),{}},{s("line"),QStringLiteral("直线"),{}},{s("text"),QStringLiteral("文字"),s("T")},{s("eyedropper"),QStringLiteral("吸管"),s("I")},{s("measure"),QStringLiteral("标尺测距"),{}},{s("hand"),QStringLiteral("抓手"),s("H")}};
    const std::vector<QStringList> groups{{s("spotHeal"),s("heal")},{s("dodge"),s("burn"),s("sponge")},{s("select"),s("ellipseSelect")},{s("lasso"),s("polygonLasso"),s("selectionBrush")},{s("objectSelect"),s("quickSelect"),s("wand")},{s("move"),s("artboard")},{s("penInterpolate"),s("penControl")},{s("rect"),s("ellipse"),s("triangle"),s("polygon"),s("line")},{s("eyedropper"),s("measure")}};
    for(const auto &[id,label,key]:toolItems){const auto shortcut=id==s("artboard")||id==s("penControl")||id==s("penInterpolate")||id==s("select")||id==s("lasso")||id==s("objectSelect")||id==s("spotHeal")||id==s("dodge")?QString():key;auto *item=action(s("tool-")+id,label,QKeySequence(shortcut),[this,id]{if(canvas()){canvas()->changeTool(id);canvas()->setFocus();}});item->setCheckable(true);addAction(item);}
    for(const auto &[id,label,key]:toolItems){const QStringList *members=nullptr;for(const auto &group:groups)if(group.contains(id)){members=&group;break;}if(!members){tools->addAction(findChild<QAction *>(s("tool-")+id));continue;}if(id!=members->front())continue;auto *button=new ToolGroupButton(tools);button->setObjectName(s("tool-group-")+id);button->setToolButtonStyle(Qt::ToolButtonTextOnly);auto *menu=new QMenu(button);for(const auto &name:*members)menu->addAction(findChild<QAction *>(s("tool-")+name));button->setMenu(menu);button->setDefaultAction(menu->actions().front());button->setContextMenuPolicy(Qt::CustomContextMenu);connect(button,&QWidget::customContextMenuRequested,button,[button]{button->showMenu();});tools->addWidget(button);}
    for(const auto &[key,label]:std::vector<std::pair<int,QString>>{{Qt::Key_M,QStringLiteral("选框工具")},{Qt::Key_L,QStringLiteral("套索工具")},{Qt::Key_W,QStringLiteral("自动选择工具")},{Qt::Key_J,QStringLiteral("修复工具")},{Qt::Key_K,QStringLiteral("减淡 / 加深 / 海绵工具")}})addAction(action(s("tool-groupShortcut-")+QString::number(key),label,QKeySequence(key),[this,key]{if(canvas()){canvas()->changeTool(canvas()->toolShortcutTarget(key));canvas()->setFocus();}}));
    addAction(action(s("tool-penShortcut"),QStringLiteral("曲线工具"),QKeySequence(s("P")),[this]{if(canvas()){canvas()->changeTool(canvas()->preferredPenTool);canvas()->setFocus();}}));
    for(const auto &[key,name]:std::vector<std::pair<int,QString>>{{Qt::Key_P,s("pen")},{Qt::Key_V,s("move")},{Qt::Key_U,s("shape")},{Qt::Key_M,s("marquee")},{Qt::Key_L,s("lasso")},{Qt::Key_W,s("selection")},{Qt::Key_J,s("repair")},{Qt::Key_K,s("tone")}})addAction(action(s("tool-cycle-")+name,QStringLiteral("切换工具组 ")+name,QKeySequence(Qt::SHIFT|key),[this,key]{if(canvas()){canvas()->changeTool(canvas()->toolShortcutTarget(key,true));canvas()->setFocus();}}));
    for(const auto &name:{s("pen"),s("move"),s("shape"),s("marquee"),s("lasso"),s("selection"),s("repair"),s("tone")})findChild<QAction *>(s("tool-cycle-")+name)->setAutoRepeat(false);
    auto *options = addToolBar(QStringLiteral("工具选项")); options->setObjectName(s("tool-options"));
    auto *gradientOptions=addToolBar(QStringLiteral("渐变选项"));gradientOptions->setObjectName(s("gradient-options"));auto *gradientType=new QComboBox(gradientOptions);gradientType->setObjectName(s("tool-gradient-type"));for(const auto &[value,label]:std::vector<std::pair<QString,QString>>{{s("linear"),QStringLiteral("线性")},{s("radial"),QStringLiteral("径向")},{s("angle"),QStringLiteral("角度")},{s("reflected"),QStringLiteral("对称")},{s("diamond"),QStringLiteral("菱形")}})gradientType->addItem(label,value);gradientOptions->addWidget(gradientType);connect(gradientType,&QComboBox::activated,this,[this,gradientType]{run([&]{if(canvas()){auto gradient=canvas()->currentGradient();gradient[s("type")]=gradientType->currentData().toString();const auto source=canvas()->gradientDefaults.isEmpty()?s("foreground-background"):canvas()->gradientColorSource;canvas()->applyGradientSettings(gradient,canvas()->currentGradientOpacity());canvas()->gradientColorSource=source;}});});
    auto *gradientPreset=new QComboBox(gradientOptions);gradientPreset->setObjectName(s("tool-gradient-preset"));gradientPreset->addItems({QStringLiteral("常用预设…"),QStringLiteral("前景到背景"),QStringLiteral("前景到透明"),QStringLiteral("黑白")});gradientOptions->addWidget(gradientPreset);connect(gradientPreset,&QComboBox::activated,this,[this](int index){if(!index||!canvas())return;run([&]{auto *view=canvas();auto gradient=view->currentGradient();const auto a=index==3?s("#000000"):view->color.name(),b=index==2?a:index==3?s("#ffffff"):view->backgroundColor.name();gradient[s("stops")]=QJsonArray{QJsonObject{{s("position"),0},{s("color"),a},{s("opacity"),1}},QJsonObject{{s("position"),1},{s("color"),b},{s("opacity"),index==2?0:1}}};view->applyGradientSettings(gradient,view->currentGradientOpacity());view->gradientColorSource=index==1?s("foreground-background"):index==2?s("foreground-transparent"):s("custom");});});
    gradientOptions->addAction(action(s("gradientEdit"),QStringLiteral("编辑渐变…"),{},[this]{auto *view=canvas();if(!view)return;const auto document=view->document();const auto revision=document->revision();auto gradient=view->currentGradient();const auto *active=document->snapshot().find(document->snapshot().activeId());const bool existing=!view->gradientForceNew&&!view->maskTarget&&active&&active->type()==s("fill")&&active->properties.value(s("fill")).toObject().value(s("kind"))==s("gradient");QString colorSource=existing?s("custom"):view->gradientDefaults.isEmpty()?s("foreground-background"):view->gradientColorSource;if(!gradient.contains(s("start"))){gradient[s("start")]=QJsonObject{{s("x"),0},{s("y"),document->snapshot().size().height()/2.}};gradient[s("end")]=QJsonObject{{s("x"),document->snapshot().size().width()},{s("y"),document->snapshot().size().height()/2.}};}const auto stops=gradient.value(s("stops")).toArray();const auto result=editFill(this,{{s("kind"),s("gradient")},{s("gradient"),gradient},{s("color"),stops.first().toObject().value(s("color"))},{s("color2"),stops.last().toObject().value(s("color"))},{s("alpha"),view->currentGradientOpacity()}},document->snapshot().size(),false,{},view->color,true,&colorSource);if(!result)return;if(canvas()!=view||document->revision()!=revision||document->inTransaction())throw std::runtime_error("The document changed during gradient editing");if(result->value(s("kind"))!=s("gradient"))throw std::runtime_error("Choose a gradient for the gradient tool");view->applyGradientSettings(result->value(s("gradient")).toObject(),result->value(s("alpha")).toDouble(1));view->gradientColorSource=colorSource;settings_->setValue(s("gradient/defaults"),QJsonDocument(view->gradientDefaults).toJson(QJsonDocument::Compact));settings_->setValue(s("gradient/colorSource"),colorSource);settings_->setValue(s("gradient/opacity"),view->gradientOpacity);}));gradientOptions->addAction(action(s("gradientNew"),QStringLiteral("新建渐变"),{},[this]{if(canvas()){canvas()->cancelGesture();canvas()->gradientForceNew=true;canvas()->update();}}));
    auto *curveOptions=addToolBar(QStringLiteral("曲线选项"));curveOptions->setObjectName(s("curve-options"));auto *degree=new EditorInteger(curveOptions);degree->setObjectName(s("curve-degree"));degree->setRange(1,11);degree->setValue(3);degree->setPrefix(QStringLiteral("阶数 "));curveOptions->addWidget(degree);connect(degree,&QSpinBox::valueChanged,this,[this](int value){run([&]{if(canvas())canvas()->setCurveOption(s("degree"),value);});});setupCurveAppearance();
    curveOptions->addAction(action(s("curveFinish"),QStringLiteral("完成曲线"),{},[this]{if(canvas())canvas()->finishCurve();}));curveOptions->addAction(action(s("curveClose"),QStringLiteral("闭合曲线"),{},[this]{if(canvas())canvas()->finishCurve(true);}));curveOptions->addAction(action(s("curveUndoPoint"),QStringLiteral("撤点"),{},[this]{if(canvas())canvas()->undoCurvePoint();}));curveOptions->addAction(action(s("curveCancel"),QStringLiteral("取消曲线"),{},[this]{if(canvas())canvas()->cancelGesture();}));curveOptions->addAction(action(s("curveDeletePoints"),QStringLiteral("删除节点"),{},[this]{if(canvas())canvas()->deleteCurvePoints();}));curveOptions->addAction(action(s("curveContinueStart"),QStringLiteral("延长起点"),{},[this]{if(canvas())canvas()->continueCurve(true);}));curveOptions->addAction(action(s("curveContinueEnd"),QStringLiteral("延长终点"),{},[this]{if(canvas())canvas()->continueCurve();}));
    auto *insertPoint=action(s("curveInsert"),QStringLiteral("插入节点"),{},[this]{if(canvas())canvas()->curveInsert=!canvas()->curveInsert;});insertPoint->setCheckable(true);curveOptions->addAction(insertPoint);
    curveOptions->addAction(action(s("curveRebuild"),QStringLiteral("重建曲线…"),{},[this]{curveOperation(false);}));curveOptions->addAction(action(s("curveConnect"),QStringLiteral("连接曲线…"),{},[this]{curveOperation(true);}));
    curveOptions->addAction(action(s("curveCoordinates"),QStringLiteral("节点坐标…"),{},[this]{curveCoordinates(false);}));curveOptions->addAction(action(s("curveAddCoordinate"),QStringLiteral("添加坐标点…"),{},[this]{curveCoordinates(true);}));auto *curveSnap=new QCheckBox(QStringLiteral("点吸附"),curveOptions);curveSnap->setObjectName(s("curve-snap"));curveSnap->setChecked(true);curveOptions->addWidget(curveSnap);connect(curveSnap,&QCheckBox::toggled,this,[this](bool value){if(canvas())canvas()->curveSnapping=value;});auto *curveReference=new QCheckBox(QStringLiteral("参考曲线"),curveOptions);curveReference->setObjectName(s("curve-reference"));curveReference->setChecked(true);curveOptions->addWidget(curveReference);connect(curveReference,&QCheckBox::toggled,this,[this](bool value){if(canvas()){canvas()->curveReference=value;canvas()->update();}});auto *curveDistance=new EditorNumber(curveOptions);curveDistance->setObjectName(s("curve-distance"));curveDistance->setRange(0,100000);curveDistance->setDecimals(3);curveDistance->setPrefix(QStringLiteral("定距 "));curveDistance->setSpecialValueText(QStringLiteral("自由长度"));curveOptions->addWidget(curveDistance);connect(curveDistance,&QDoubleSpinBox::valueChanged,this,[this](double value){if(canvas())canvas()->curveDistance=value;});
    auto *retouchOptions=addToolBar(QStringLiteral("修复选项"));retouchOptions->setObjectName(s("retouch-options"));
    auto *retouchScope=new QComboBox;retouchScope->addItem(QStringLiteral("当前图层"),s("current"));retouchScope->addItem(QStringLiteral("当前及下方"),s("below"));retouchScope->addItem(QStringLiteral("所有可见图层"),s("visible"));retouchScope->setObjectName(s("retouch-scope"));retouchScope->setCurrentIndex(1);retouchOptions->addWidget(retouchScope);connect(retouchScope,&QComboBox::activated,this,[this,retouchScope]{if(canvas())canvas()->retouchScope=retouchScope->currentData().toString();settings_->setValue(s("retouch/scope"),retouchScope->currentData());});
    auto *aligned=new QCheckBox(QStringLiteral("对齐"));aligned->setObjectName(s("retouch-aligned"));aligned->setChecked(true);retouchOptions->addWidget(aligned);connect(aligned,&QCheckBox::toggled,this,[this](bool value){if(canvas())canvas()->retouchAligned=value;settings_->setValue(s("retouch/aligned"),value);});
    auto *separate=new QCheckBox(QStringLiteral("新建修复图层"));separate->setObjectName(s("retouch-separate"));separate->setChecked(true);retouchOptions->addWidget(separate);connect(separate,&QCheckBox::toggled,this,[this](bool value){if(canvas())canvas()->retouchNewLayer=value;settings_->setValue(s("retouch/separate"),value);});
    auto *toneOptions=addToolBar(QStringLiteral("精修画笔选项"));toneOptions->setObjectName(s("tone-options"));
    auto *toneRange=new QComboBox;toneRange->setObjectName(s("tone-range"));toneRange->addItem(QStringLiteral("阴影"),s("shadows"));toneRange->addItem(QStringLiteral("中间调"),s("midtones"));toneRange->addItem(QStringLiteral("高光"),s("highlights"));toneRange->setCurrentIndex(1);toneOptions->addWidget(toneRange);connect(toneRange,&QComboBox::activated,this,[this,toneRange]{if(canvas())canvas()->toneRange=toneRange->currentData().toString();});
    auto *spongeMode=new QComboBox;spongeMode->setObjectName(s("sponge-mode"));spongeMode->addItem(QStringLiteral("加色（提高饱和度）"),s("saturate"));spongeMode->addItem(QStringLiteral("去色（降低饱和度）"),s("desaturate"));toneOptions->addWidget(spongeMode);connect(spongeMode,&QComboBox::activated,this,[this,spongeMode]{if(canvas())canvas()->spongeMode=spongeMode->currentData().toString();});
    auto *toneExposure=new EditorNumber;toneExposure->setObjectName(s("tone-exposure"));toneExposure->setRange(1,100);toneExposure->setDecimals(0);toneExposure->setValue(50);toneExposure->setPrefix(QStringLiteral("曝光度 "));toneExposure->setSuffix(s("%"));toneOptions->addWidget(toneExposure);connect(toneExposure,&QDoubleSpinBox::valueChanged,this,[this](double value){if(canvas())canvas()->toneExposure=value/100.;});
    auto *smudgeOptions=addToolBar(QStringLiteral("涂抹画笔选项"));smudgeOptions->setObjectName(s("smudge-options"));
    auto *smudgeMode=new QComboBox;smudgeMode->setObjectName(s("smudge-mode"));smudgeMode->addItem(QStringLiteral("涂抹"),s("smudge"));smudgeMode->addItem(QStringLiteral("局部模糊"),s("blur"));smudgeOptions->addWidget(smudgeMode);connect(smudgeMode,&QComboBox::activated,this,[this,smudgeMode]{if(canvas())canvas()->smudgeMode=smudgeMode->currentData().toString();});
    auto *smudgeStrength=new EditorNumber;smudgeStrength->setObjectName(s("smudge-strength"));smudgeStrength->setRange(1,100);smudgeStrength->setDecimals(0);smudgeStrength->setValue(50);smudgeStrength->setPrefix(QStringLiteral("强度 "));smudgeStrength->setSuffix(s("%"));smudgeOptions->addWidget(smudgeStrength);connect(smudgeStrength,&QDoubleSpinBox::valueChanged,this,[this](double value){if(canvas())canvas()->smudgeStrength=value/100.;});
    auto *symmetryOptions=addToolBar(QStringLiteral("对称绘制选项"));symmetryOptions->setObjectName(s("symmetry-options"));
    auto *symMode=new QComboBox;symMode->setObjectName(s("brush-symmetry-mode"));
    symMode->addItem(QStringLiteral("对称: 关"),s("off"));
    symMode->addItem(QStringLiteral("垂直对称"),s("vertical"));
    symMode->addItem(QStringLiteral("水平对称"),s("horizontal"));
    symMode->addItem(QStringLiteral("双轴对称"),s("dual"));
    symMode->addItem(QStringLiteral("径向对称"),s("radial"));
    symmetryOptions->addWidget(symMode);
    connect(symMode,&QComboBox::activated,this,[this,symMode]{if(canvas()){canvas()->symmetryMode=symMode->currentData().toString();canvas()->update();refresh();}});
    auto *symSeg=new EditorInteger;symSeg->setObjectName(s("brush-symmetry-segments"));symSeg->setRange(3,12);symSeg->setValue(6);symSeg->setPrefix(QStringLiteral("瓣数 "));symmetryOptions->addWidget(symSeg);
    connect(symSeg,&QSpinBox::valueChanged,this,[this](int value){if(canvas()){canvas()->symmetrySegments=value;canvas()->update();}});
    auto *symReset=new QPushButton(QStringLiteral("居中对称轴"));symReset->setObjectName(s("brush-symmetry-reset"));symmetryOptions->addWidget(symReset);
    connect(symReset,&QPushButton::clicked,this,[this]{if(canvas()){canvas()->symmetryCenter.reset();canvas()->update();}});
    auto *transformOptions=addToolBar(QStringLiteral("变换选项"));transformOptions->setObjectName(s("transform-options"));
    auto *cropOptions=addToolBar(QStringLiteral("裁剪选项"));cropOptions->setObjectName(s("crop-options"));
    auto *cropModeCombo=new QComboBox(cropOptions);cropModeCombo->setObjectName(s("crop-mode"));
    cropModeCombo->addItem(QStringLiteral("普通裁剪"),s("normal"));
    cropModeCombo->addItem(QStringLiteral("一键拉直（拖参考线）"),s("straighten"));
    cropModeCombo->addItem(QStringLiteral("透视裁剪（拖四角）"),s("perspective"));
    cropOptions->addWidget(cropModeCombo);
    connect(cropModeCombo,&QComboBox::currentIndexChanged,this,[this,cropModeCombo]{if(canvas())canvas()->setCropMode(cropModeCombo->currentData().toString());});
    auto *cropApplyBtn=new QPushButton(QStringLiteral("应用裁剪"),cropOptions);cropApplyBtn->setObjectName(s("crop-apply"));cropOptions->addWidget(cropApplyBtn);
    connect(cropApplyBtn,&QPushButton::clicked,this,[this]{if(canvas())canvas()->commitCropTool();});
    auto *cropCancelBtn=new QPushButton(QStringLiteral("取消"),cropOptions);cropCancelBtn->setObjectName(s("crop-cancel"));cropOptions->addWidget(cropCancelBtn);
    connect(cropCancelBtn,&QPushButton::clicked,this,[this]{if(canvas()){canvas()->cropRectangle={};canvas()->setCropMode(s("normal"));canvas()->update();refresh();}});
    auto *measureOptions=addToolBar(QStringLiteral("标尺测量选项"));measureOptions->setObjectName(s("measure-options"));
    auto *measureReadout=new QLabel(QStringLiteral("拖动测量距离与角度"),measureOptions);measureReadout->setObjectName(s("measure-readout"));measureReadout->setMinimumWidth(240);measureOptions->addWidget(measureReadout);
    auto *measureStraighten=new QPushButton(QStringLiteral("按此角度拉直"),measureOptions);measureStraighten->setObjectName(s("measure-straighten"));measureOptions->addWidget(measureStraighten);
    connect(measureStraighten,&QPushButton::clicked,this,[this]{if(auto *view=canvas();view&&view->measureActive&&view->straightenRequested){const double deg=computeStraightenAngle(view->measureStart,view->measureEnd);if(std::abs(deg)>=0.05){view->clearMeasurement();view->straightenRequested(deg);}}});
    auto *measureClear=new QPushButton(QStringLiteral("清除"),measureOptions);measureClear->setObjectName(s("measure-clear"));measureOptions->addWidget(measureClear);
    connect(measureClear,&QPushButton::clicked,this,[this]{if(canvas())canvas()->clearMeasurement();});
    auto makeTransformField=[&](const char *id,const QString &prefix,double initial,double minimum,double maximum){auto *field=new QDoubleSpinBox;field->setObjectName(s(id));field->setRange(minimum,maximum);field->setDecimals(2);field->setValue(initial);field->setPrefix(prefix);field->setMaximumWidth(110);transformOptions->addWidget(field);return field;};
    auto *tx=makeTransformField("transform-x",QStringLiteral("X "),0,-100000,100000),*ty=makeTransformField("transform-y",QStringLiteral("Y "),0,-100000,100000),*tw=makeTransformField("transform-width",QStringLiteral("宽% "),100,1,10000),*th=makeTransformField("transform-height",QStringLiteral("高% "),100,1,10000),*ta=makeTransformField("transform-angle",QStringLiteral("角度 "),0,-360,360);
    tx->setToolTip(QStringLiteral("相对当前位置的水平位移（像素）"));ty->setToolTip(QStringLiteral("相对当前位置的垂直位移（像素）"));
    auto *proportional=new QCheckBox(QStringLiteral("等比"));proportional->setChecked(true);transformOptions->addWidget(proportional);connect(tw,&QDoubleSpinBox::valueChanged,this,[th,proportional](double value){if(proportional->isChecked()){QSignalBlocker blocker(th);th->setValue(value);}});connect(th,&QDoubleSpinBox::valueChanged,this,[tw,proportional](double value){if(proportional->isChecked()){QSignalBlocker blocker(tw);tw->setValue(value);}});
    transformOptions->addAction(QStringLiteral("应用数值"),this,[this,tx,ty,tw,th,ta]{run([&]{if(canvas())canvas()->applyTransformValues(tx->value(),ty->value(),tw->value(),th->value(),ta->value());tx->setValue(0);ty->setValue(0);tw->setValue(100);th->setValue(100);ta->setValue(0);});});
    transformOptions->addAction(QStringLiteral("完成"),this,[this]{if(canvas())canvas()->finishTransformSession();});transformOptions->addAction(QStringLiteral("取消"),this,[this]{if(canvas())canvas()->cancelGesture();});
    auto *selectionMenu=menuBar()->addMenu(QStringLiteral("选择"));
    selectionMenu->addAction(action(s("selectColorRange"),QStringLiteral("色彩范围…"),{},[this]{
        if(!canvas())return;
        QPointer<CanvasView> view=canvas();
        view->finishText(true);view->cancelGesture();
        const auto snapshot=view->document()->snapshot();
        const QSize docSize=snapshot.size();
        const double previewScale=std::min(1.,480./std::max(1,std::max(docSize.width(),docSize.height())));
        const auto revision=view->document()->revision();
        prepareToolPreview(this,jobs_,view,QStringLiteral("正在准备色彩范围…"),expensivePreview(snapshot),
            [snapshot,docSize,previewScale](const auto &){return compositor::render(snapshot,QRect({},docSize),previewScale,false,false,true);},
            [this,view,revision](const QImage &preview){
        const auto chosen=editColorRange(this,preview,view->color);
        if(!chosen||!view||canvas()!=view)return;
        if(view->document()->revision()==revision)view->selectColorRange(*chosen);
        });
    }));
    selectionMenu->addAction(action(s("selectRefineEdge"),QStringLiteral("选择并遮住 / 调整边缘…"),{},[this]{
        if(!canvas())return;
        QPointer<CanvasView> view=canvas();
        view->finishText(true);view->cancelGesture();
        if(view->selection.isEmpty()){statusBar()->showMessage(QStringLiteral("请先创建选区，再使用选择并遮住 / 调整边缘"),5000);return;}
        const auto doc=view->document();
        const auto snapshot=doc->snapshot();
        const QSize docSize=snapshot.size();
        const double scale=std::min(1.,720./std::max(1,std::max(docSize.width(),docSize.height())));
        const auto rev=doc->revision(),selectionRev=doc->selectionRevision();
        const auto baseSel=view->selection;
        prepareToolPreview(this,jobs_,view,QStringLiteral("正在准备边缘预览…"),expensivePreview(snapshot),
            [snapshot,docSize,scale](const auto &){return compositor::render(snapshot,QRect({},docSize),scale,false,false,true);},
            [this,view,doc,snapshot,docSize,rev,selectionRev,baseSel](const QImage &previewLayer){
        const auto previewSize=previewLayer.size();
        const auto previewMask=baseSel.localRegion(QRect({},previewSize),QTransform::fromScale(double(docSize.width())/previewSize.width(),double(docSize.height())/previewSize.height()));
        const auto chosen=editSelectAndMask(this,previewLayer,previewMask);
        if(!chosen||!view||canvas()!=view)return;
        const auto opt=*chosen;
        if(doc->revision()!=rev||doc->selectionRevision()!=selectionRev||doc->inTransaction()){statusBar()->showMessage(QStringLiteral("文档已更改，请重新调整边缘。"),8000);return;}
        const auto *source=snapshot.find(snapshot.activeId());
        if(opt.outputMode!=s("selection")&&(!source||layerLocked(snapshot,*source))){statusBar()->showMessage(QStringLiteral("图层或父组已锁定，请解锁或仅输出选区。"),7000);return;}
        if(opt.outputMode==s("mask")&&opt.decontaminate&&source->properties.contains(s("smartObject")))throw std::runtime_error("请先栅格化智能对象再净化颜色。");
        const auto pool=pool_;
        const auto activeId=snapshot.activeId();
        const qint64 reservation=std::clamp(qint64(docSize.width())*docSize.height()*8,16LL*1024*1024,256LL*1024*1024);
        auto outResult=std::make_shared<std::pair<Selection,std::optional<Snapshot>>>();
        jobs_.submit(doc->id(),QStringLiteral("调整边缘"),reservation,[snapshot,docSize,baseSel,opt,pool,activeId,outResult](const Scheduler::Cancellation &cancel)->QVariant{
            const auto cancelled=[cancel]{return cancel->load();};
            const Selection refined=refineSelectionMask(baseSel,docSize,opt,pool,cancelled);
            if(opt.outputMode==s("selection")){*outResult={refined,std::nullopt};return true;}
            Snapshot next=snapshot;
            const auto cleanEdges=[&](const TiledImage &source,const QTransform &transform){
                auto output=source;
                const auto area=transform.inverted().mapRect(QRectF(refined.bounds())).toAlignedRect().adjusted(-1,-1,1,1).intersected(QRect({},source.size()));
                for(int y=area.top();y<=area.bottom();y+=512)for(int x=area.left();x<=area.right();x+=512){
                    if(cancelled())throw std::runtime_error("Cancelled");
                    const auto tile=QRect(x,y,512,512).intersected(area);
                    const auto padded=tile.adjusted(-6,-6,6,6).intersected(QRect({},source.size()));
                    const auto localMask=refined.localRegion(padded,transform);
                    const auto cleaned=decontaminateEdgePixels(source.region(padded),localMask,opt.decontaminateAmount,cancelled);
                    output.replaceRegion(tile.topLeft(),cleaned.copy(tile.translated(-padded.topLeft())));
                }
                return output;
            };
            const auto area=refined.bounds().intersected(QRect({},docSize));
            if(area.isEmpty())throw std::runtime_error("调整后选区为空。");
            TiledImage maskTiles(area.width(),area.height(),pool);
            for(int y=0;y<area.height();y+=512)for(int x=0;x<area.width();x+=512){
                if(cancelled())throw std::runtime_error("Cancelled");
                const auto tile=QRect(x,y,512,512).intersected(QRect({},area.size()));
                auto part=refined.region(tile.translated(area.topLeft()));
                for(int row=0;row<part.height();++row){
                    auto *dst=part.scanLine(row);
                    for(int col=0;col<part.width();++col,dst+=4){dst[0]=dst[1]=dst[2]=dst[3];dst[3]=255;}
                }
                maskTiles.replaceRegion(tile.topLeft(),part);
            }
            const QJsonObject maskProps{{s("x"),area.x()},{s("y"),area.y()},{s("scale"),1},{s("scaleY"),1},{s("rotation"),0},{s("skew"),0},{s("flipX"),false},{s("flipY"),false},{s("defaultColor"),0},{s("density"),1},{s("feather"),0},{s("enabled"),true},{s("linked"),true}};
            if(opt.outputMode==s("mask")){
                auto *target=next.find(activeId);
                if(!target)throw std::runtime_error("No active layer");
                if(opt.decontaminate&&target->type()==s("raster")&&!target->pixels.isNull()){
                    target->pixels=cleanEdges(target->pixels,layerTransform(target->properties));
                }
                target->mask=std::move(maskTiles);
                target->properties[s("mask")]=maskProps;
                *outResult={Selection(),next};
                return true;
            }
            const auto *orig=next.find(activeId);
            TiledImage basePixels;
            QString newName=QStringLiteral("精细抠图");
            if(orig&&orig->type()==s("raster")&&!orig->pixels.isNull()&&orig->pixels.size()==docSize&&layerTransform(orig->properties).isIdentity()){
                basePixels=orig->pixels;
                newName=orig->properties.value(s("name")).toString(QStringLiteral("图层"))+QStringLiteral(" · 精细抠图");
            }else{
                basePixels=renderTiled(snapshot,QRect({},docSize),pool,false,cancelled);
                if(orig)newName=orig->properties.value(s("name")).toString(QStringLiteral("图层"))+QStringLiteral(" · 精细抠图");
            }
            if(opt.decontaminate)basePixels=cleanEdges(basePixels,{});
            Layer cutout{baseLayer(s("raster"),newName),std::move(basePixels),std::move(maskTiles)};
            cutout.properties[s("mask")]=maskProps;
            if(orig){
                if(orig->properties.contains(s("parentId")))cutout.properties[s("parentId")]=orig->properties.value(s("parentId"));
                if(auto *origMut=next.find(activeId);origMut&&origMut->type()==s("raster"))origMut->properties[s("visible")]=false;
            }
            const QString newId=cutout.id();
            auto where=std::find_if(next.layers.begin(),next.layers.end(),[&](const Layer &l){return l.id()==activeId;});
            if(where!=next.layers.end())next.layers.insert(where+1,std::move(cutout));
            else next.layers.push_back(std::move(cutout));
            next.properties[s("activeId")]=newId;
            next.selectedLayers={newId};
            canonicalizeLayers(next);
            validateMetadata(ProjectStore::metadata(next));
            *outResult={Selection(),next};
            return true;
        },[this,view,doc,rev,selectionRev,opt,outResult](const Scheduler::Result &res){
            if(res.cancelled||!view||closingDocuments_.contains(doc->id()))return;
            if(!res.error.isEmpty()){statusBar()->showMessage(res.error,10000);return;}
            if(doc->revision()!=rev||doc->selectionRevision()!=selectionRev||doc->inTransaction())return;
            if(outResult->second){
                const auto *target=doc->snapshot().find(doc->snapshot().activeId());
                if(!target||layerLocked(doc->snapshot(),*target))return;
                Snapshot next=std::move(*outResult->second);
                doc->edit(opt.outputMode==s("mask")?QStringLiteral("调整边缘 · 图层蒙版"):QStringLiteral("调整边缘 · 新建抠图图层"),[&](Snapshot &state){state=std::move(next);doc->sessionSelection={};});
            }else{
                view->setSelection(std::move(outResult->first));
            }
            view->refreshPreview();
            refresh();
        });
        });
    }));
    selectionMenu->addAction(action(s("saveSelection"),QStringLiteral("存储选区…"),{},[this]{
        if(!canvas())return;
        QPointer<CanvasView> view=canvas();
        if(view->selection.isEmpty()){statusBar()->showMessage(QStringLiteral("当前没有选区可存储"),5000);return;}
        const auto doc=view->document();
        const auto existing=doc->snapshot().properties.value(s("savedSelections")).toArray();
        const auto savedRev=doc->revision();
        QDialog dialog(this);
        dialog.setObjectName(s("save-selection-dialog"));
        dialog.setWindowTitle(QStringLiteral("存储选区"));
        auto *lay=new QVBoxLayout(&dialog);
        auto *form=new QFormLayout;
        QSet<QString> occupied;
        for(const auto &entry:existing)occupied.insert(entry.toObject().value(s("name")).toString());
        int number=1;while(occupied.contains(QStringLiteral("选区 %1").arg(number)))++number;
        auto *nameEdit=new QLineEdit(QStringLiteral("选区 %1").arg(number),&dialog);
        nameEdit->setMaxLength(120);
        nameEdit->setObjectName(s("save-selection-name"));
        form->addRow(QStringLiteral("选区名称"),nameEdit);
        lay->addLayout(form);
        auto *btns=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        btns->button(QDialogButtonBox::Ok)->setText(QStringLiteral("存储"));
        btns->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(btns,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(btns,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        lay->addWidget(btns);
        if(dialog.exec()!=QDialog::Accepted||!view||canvas()!=view)return;
        const QString name=nameEdit->text().trimmed().left(120);
        if(name.isEmpty())return;
        if(occupied.contains(name)&&QMessageBox::question(this,QStringLiteral("替换选区"),QStringLiteral("已存在同名选区，是否替换？"),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        if(!view||canvas()!=view||doc->inTransaction()||doc->revision()!=savedRev){statusBar()->showMessage(QStringLiteral("选区已更改，请重新存储。"),6000);return;}
        run([this,doc,view,name]{
            const QJsonObject encoded=encodeSavedSelection(name,view->selection);
            doc->edit(QStringLiteral("存储选区"),[&](Snapshot &state){
                auto arr=state.properties.value(s("savedSelections")).toArray();
                bool replaced=false;
                for(int i=0;i<arr.size();++i){
                    if(arr[i].toObject().value(s("name")).toString()==name){arr[i]=encoded;replaced=true;break;}
                }
                if(!replaced){
                    if(arr.size()>=64)throw std::runtime_error("At most 64 saved selections per document");
                    arr.append(encoded);
                }
                state.properties[s("savedSelections")]=arr;
                validateMetadata(ProjectStore::metadata(state));
            });
            statusBar()->showMessage(QStringLiteral("已存储选区「%1」（随 .ccompx 工程保存）。").arg(name),5000);
        });
    }));
    selectionMenu->addAction(action(s("loadSelection"),QStringLiteral("载入选区…"),{},[this]{
        if(!canvas())return;
        QPointer<CanvasView> view=canvas();
        const auto doc=view->document();
        const auto saved=doc->snapshot().properties.value(s("savedSelections")).toArray();
        if(saved.isEmpty()){statusBar()->showMessage(QStringLiteral("当前文档尚未存储任何命名选区"),5000);return;}
        QDialog dialog(this);
        dialog.setObjectName(s("load-selection-dialog"));
        dialog.setWindowTitle(QStringLiteral("载入选区"));
        auto *lay=new QVBoxLayout(&dialog);
        auto *form=new QFormLayout;
        auto *nameCombo=new QComboBox(&dialog);
        nameCombo->setObjectName(s("load-selection-name"));
        for(const auto &v:saved)nameCombo->addItem(v.toObject().value(s("name")).toString());
        auto *modeCombo=new QComboBox(&dialog);
        modeCombo->setObjectName(s("load-selection-mode"));
        modeCombo->addItem(QStringLiteral("替换当前选区"),s("replace"));
        modeCombo->addItem(QStringLiteral("添加到选区（加选）"),s("add"));
        modeCombo->addItem(QStringLiteral("从选区减去（减选）"),s("subtract"));
        modeCombo->addItem(QStringLiteral("与选区交叉"),s("intersect"));
        form->addRow(QStringLiteral("已存选区"),nameCombo);
        form->addRow(QStringLiteral("组合方式"),modeCombo);
        auto *delBtn=new QPushButton(QStringLiteral("删除此选区"),&dialog);
        delBtn->setObjectName(s("load-selection-delete"));
        form->addRow(QString(),delBtn);
        lay->addLayout(form);
        auto *btns=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        btns->button(QDialogButtonBox::Ok)->setText(QStringLiteral("载入"));
        btns->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(btns,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(btns,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        lay->addWidget(btns);
        connect(delBtn,&QPushButton::clicked,&dialog,[this,doc,nameCombo,&dialog]{
            const QString target=nameCombo->currentText();
            if(target.isEmpty())return;
            doc->edit(QStringLiteral("删除已存选区"),[&](Snapshot &state){
                const auto arr=state.properties.value(s("savedSelections")).toArray();
                auto next=arr;
                const int index=nameCombo->currentIndex();
                if(index<0||index>=arr.size()||arr.at(index).toObject().value(s("name")).toString()!=target)return;
                next.removeAt(index);
                if(next.isEmpty())state.properties.remove(s("savedSelections"));
                else state.properties[s("savedSelections")]=next;
                validateMetadata(ProjectStore::metadata(state));
            });
            nameCombo->removeItem(nameCombo->currentIndex());
            if(nameCombo->count()==0)dialog.reject();
        });
        if(dialog.exec()!=QDialog::Accepted||!view||canvas()!=view)return;
        const QString target=nameCombo->currentText();
        const QString mode=modeCombo->currentData().toString();
        run([this,doc,view,target,mode,index=nameCombo->currentIndex()]{
            const auto arr=doc->snapshot().properties.value(s("savedSelections")).toArray();
            if(index>=0&&index<arr.size()){
                const auto o=arr.at(index).toObject();
                if(o.value(s("name")).toString()==target){
                    const Selection loaded=decodeSavedSelection(o,pool_);
                    const Selection combined=mode==s("replace")?loaded:view->selection.combined(loaded,mode,doc->snapshot().size(),pool_);
                    view->setSelection(combined);
                    statusBar()->showMessage(QStringLiteral("已载入选区「%1」。").arg(target),5000);
                    return;
                }
            }
        });
    }));
    for(const auto &[id,actionName,label,shortcut,maxRadius]:std::vector<std::tuple<QString,QString,QString,QString,int>>{
        {s("invert"),s("selectInvert"),QStringLiteral("反选"),s("Ctrl+Shift+I"),1},
        {s("feather"),s("selectFeather"),QStringLiteral("羽化…"),s("Shift+F6"),250},
        {s("expand"),s("selectExpand"),QStringLiteral("扩展…"),{},250},
        {s("contract"),s("selectContract"),QStringLiteral("收缩…"),{},250},
        {s("smooth"),s("selectSmooth"),QStringLiteral("平滑…"),{},64},
        {s("border"),s("selectBorder"),QStringLiteral("边界…"),{},250}}){
        selectionMenu->addAction(action(actionName,label,QKeySequence(shortcut),[this,id,maxRadius]{
            if(!canvas())return;
            int radius=1;
            if(id!=s("invert")){
                bool ok=false;
                radius=QInputDialog::getInt(this,QStringLiteral("调整选区"),id==s("border")?QStringLiteral("边界宽度（像素）"):QStringLiteral("半径（像素）"),3,1,maxRadius,1,&ok);
                if(!ok)return;
            }
            canvas()->modifySelection(id,radius);
        }));
    }
    selectionMenu->addSeparator();
    selectionMenu->addAction(action(s("loadLayerSelection"),QStringLiteral("载入图层选区"),{},[this]{if(!canvas())return;const auto active=canvas()->document()->snapshot().activeId();if(!active.isEmpty())canvas()->loadLayerSelection(active,false,s("replace"));}));
    selectionMenu->addAction(action(s("loadMaskSelection"),QStringLiteral("载入图层蒙版选区"),{},[this]{if(!canvas())return;const auto active=canvas()->document()->snapshot().activeId();if(!active.isEmpty())canvas()->loadLayerSelection(active,true,s("replace"));}));
    selectionMenu->addSeparator();
    auto *selectionOptions=addToolBar(QStringLiteral("选区选项"));selectionOptions->setObjectName(s("selection-options"));
    auto *boardOptions=addToolBar(QStringLiteral("画板选项"));boardOptions->setObjectName(s("artboard-options"));auto *boardPreset=new QComboBox(boardOptions);boardPreset->setObjectName(s("artboard-preset"));boardPreset->addItem(QStringLiteral("自定义"),QSize());for(const auto &[size,label]:std::vector<std::pair<QSize,QString>>{{{1920,1080},QStringLiteral("1920 × 1080")},{{1080,1920},QStringLiteral("1080 × 1920")},{{1080,1080},QStringLiteral("1080 × 1080")},{{3508,4961},QStringLiteral("A3 竖版 · 300 ppi")}})boardPreset->addItem(label,size);boardOptions->addWidget(boardPreset);auto *boardWidth=new EditorInteger(boardOptions),*boardHeight=new EditorInteger(boardOptions);boardWidth->setObjectName(s("artboard-width"));boardHeight->setObjectName(s("artboard-height"));for(auto *field:{boardWidth,boardHeight}){field->setRange(1,16384);boardOptions->addWidget(field);}boardWidth->setPrefix(QStringLiteral("宽 "));boardHeight->setPrefix(QStringLiteral("高 "));const auto boardDimensions=[this,boardWidth,boardHeight]{run([&]{if(canvas())canvas()->resizeActiveArtboard({boardWidth->value(),boardHeight->value()});});};connect(boardWidth,&QSpinBox::editingFinished,this,boardDimensions);connect(boardHeight,&QSpinBox::editingFinished,this,boardDimensions);connect(boardPreset,&QComboBox::activated,this,[this,boardPreset](int){const auto size=boardPreset->currentData().toSize();if(size.isValid())run([&]{if(canvas())canvas()->resizeActiveArtboard(size);});});boardOptions->addAction(action(s("artboardSwap"),QStringLiteral("横竖互换"),{},[this,boardWidth,boardHeight]{if(canvas())canvas()->resizeActiveArtboard({boardHeight->value(),boardWidth->value()});}));boardOptions->addAction(action(s("newArtboard"),QStringLiteral("新建画板"),{},[this]{if(canvas())canvas()->newArtboard();}));boardOptions->addAction(action(s("copyArtboard"),QStringLiteral("复制画板及内容"),{},[this]{if(canvas())canvas()->newArtboard(s("right"),true);}));boardOptions->addAction(action(s("deleteArtboard"),QStringLiteral("删除画板及内容"),{},[this]{if(!canvas())return;const auto *active=canvas()->document()->snapshot().find(canvas()->document()->snapshot().activeId());if(!active||!isArtboard(*active))throw std::runtime_error("Select an artboard first");canvas()->cancelGesture();applyLayerCommand(*canvas()->document(),s("deleteLayer"));}));
    auto *ratio=new QComboBox;ratio->setObjectName(s("selection-ratio"));ratio->addItem(QStringLiteral("自由比例"),0.);ratio->addItem(s("1 : 1"),1.);ratio->addItem(s("4 : 3"),4./3);ratio->addItem(s("16 : 9"),16./9);selectionOptions->addWidget(ratio);connect(ratio,&QComboBox::activated,this,[this,ratio]{if(canvas())canvas()->selectionRatio=ratio->currentData().toDouble();});
    auto *feather=new QSpinBox;feather->setObjectName(s("selection-feather"));feather->setRange(0,64);feather->setPrefix(QStringLiteral("羽化 "));feather->setSuffix(s(" px"));feather->setMaximumWidth(110);selectionOptions->addWidget(feather);connect(feather,&QSpinBox::valueChanged,this,[this](int value){if(canvas())canvas()->selectionFeather=value;});
    selectionMenu->addAction(QStringLiteral("快速蒙版 (Q)"),this,[this]{if(canvas())canvas()->toggleQuickMask();});selectionMenu->addAction(QStringLiteral("选区转图层蒙版"),this,[this]{if(canvas()&&!canvas()->selection.isEmpty())editPixels(s("addMask"));});selectionMenu->addAction(QStringLiteral("变换选区边界"),this,[this]{if(canvas())canvas()->beginSelectionTransform();});
    auto *selectionMode=new QComboBox(selectionOptions);selectionMode->setObjectName(s("selection-mode"));for(const auto &[value,label]:std::vector<std::pair<QString,QString>>{{s("replace"),QStringLiteral("新选区")},{s("add"),QStringLiteral("添加到选区")},{s("subtract"),QStringLiteral("从选区减去")},{s("intersect"),QStringLiteral("与选区交叉")}})selectionMode->addItem(label,value);selectionMode->setToolTip(QStringLiteral("选区操作；Shift 添加，Alt 减去，Esc 取消本次选择"));selectionOptions->addWidget(selectionMode);connect(selectionMode,&QComboBox::currentIndexChanged,this,[this,selectionMode]{if(canvas())canvas()->selectionMode=selectionMode->currentData().toString();});
    auto *tolerance=new EditorInteger(selectionOptions);tolerance->setObjectName(s("selection-tolerance"));tolerance->setRange(0,255);tolerance->setValue(32);tolerance->setPrefix(QStringLiteral("容差 "));selectionOptions->addWidget(tolerance);connect(tolerance,&QSpinBox::valueChanged,this,[this](int value){if(canvas())canvas()->selectionTolerance=value;});
    auto *selectionHardness=new QSpinBox;selectionHardness->setObjectName(s("selection-hardness"));selectionHardness->setRange(0,100);selectionHardness->setValue(80);selectionHardness->setPrefix(QStringLiteral("硬度% "));selectionHardness->setMaximumWidth(100);selectionOptions->addWidget(selectionHardness);connect(selectionHardness,&QSpinBox::valueChanged,this,[this](int value){if(canvas())canvas()->selectionHardness=value/100.;});
    auto *selectionOpacity=new QSpinBox;selectionOpacity->setObjectName(s("selection-opacity"));selectionOpacity->setRange(1,100);selectionOpacity->setValue(100);selectionOpacity->setPrefix(QStringLiteral("强度% "));selectionOpacity->setMaximumWidth(100);selectionOptions->addWidget(selectionOpacity);connect(selectionOpacity,&QSpinBox::valueChanged,this,[this](int value){if(canvas())canvas()->selectionOpacity=value/100.;});
    auto *selectSize=new EditorInteger(selectionOptions);selectSize->setObjectName(s("selection-size"));selectSize->setRange(1,500);selectSize->setValue(30);selectSize->setPrefix(QStringLiteral("选择大小 "));selectionOptions->addWidget(selectSize);connect(selectSize,&QSpinBox::valueChanged,this,[this](int value){if(canvas())canvas()->selectionDiameter=value;});
    auto *contiguous=new QCheckBox(QStringLiteral("连续"),selectionOptions);contiguous->setObjectName(s("selection-contiguous"));contiguous->setChecked(true);selectionOptions->addWidget(contiguous);connect(contiguous,&QCheckBox::toggled,this,[this](bool value){if(canvas())canvas()->selectionContiguous=value;});
    auto *allLayers=new QCheckBox(QStringLiteral("取样所有图层"),selectionOptions);allLayers->setObjectName(s("selection-all-layers"));selectionOptions->addWidget(allLayers);connect(allLayers,&QCheckBox::toggled,this,[this](bool value){if(canvas())canvas()->selectionAllLayers=value;});
    selectionOptions->addAction(action(s("cancelSelection"),QStringLiteral("停止选择"),{},[this]{if(canvas())canvas()->cancelSelection();}));
    options->addAction(action(s("foreground"),QStringLiteral("前景色…"),{},[this] { if (!canvas()) return; const QPointer<CanvasView> view=canvas();const auto chosen=chooseNativeColor(view->color,this,QStringLiteral("前景色"),s("foreground"),[view](QColor color){if(view){if(view->maskTarget){const int gray=qRound(color.red()*.2126+color.green()*.7152+color.blue()*.0722);color=QColor(gray,gray,gray);}view->setToolColors(color,view->backgroundColor,false);}});if(view&&chosen.isValid())view->setToolColors(view->color,view->backgroundColor); }));
    auto *diameter = new EditorNumber; diameter->setObjectName(s("brush-size")); diameter->setRange(1,1000); diameter->setValue(20); diameter->setPrefix(QStringLiteral("大小 ")); options->addWidget(diameter);
    connect(diameter,&QDoubleSpinBox::valueChanged,this,[this](double value) { if (canvas()) {canvas()->diameter = value;if(brushLibrary_)brushLibrary_->sync(canvas());} });
    auto *hardness = new EditorNumber; hardness->setObjectName(s("brush-hardness")); hardness->setRange(0,100); hardness->setValue(100); hardness->setPrefix(QStringLiteral("硬度 ")); hardness->setSuffix(s("%")); options->addWidget(hardness);
    connect(hardness,&QDoubleSpinBox::valueChanged,this,[this](double value) { if (canvas()) {canvas()->hardness = value/100;if(brushLibrary_)brushLibrary_->sync(canvas());} });
    auto *opacity=new EditorNumber;opacity->setObjectName(s("brush-opacity"));opacity->setRange(0,100);opacity->setDecimals(0);opacity->setValue(100);opacity->setPrefix(QStringLiteral("不透明度 "));opacity->setSuffix(s("%"));options->addWidget(opacity);connect(opacity,&QDoubleSpinBox::valueChanged,this,[this](double value){if(canvas()){canvas()->opacity=value/100;if(brushLibrary_)brushLibrary_->sync(canvas());}});
    auto *flow=new EditorNumber;flow->setObjectName(s("brush-flow"));flow->setRange(0,100);flow->setDecimals(0);flow->setValue(100);flow->setPrefix(QStringLiteral("流量 "));flow->setSuffix(s("%"));flow->setToolTip(QStringLiteral("每次笔尖落点的着色量；低流量可逐渐叠色"));options->addWidget(flow);
    connect(flow,&QDoubleSpinBox::valueChanged,this,[this](double value){if(brushLibrary_){auto p=brushLibrary_->current();p.flow=value/100;brushLibrary_->storeCurrent(p);}});
    auto *brushes=new QDockWidget(QStringLiteral("画笔"),this);brushes->setObjectName(s("brush-dock"));brushLibrary_=new BrushLibrary(settings_.get(),brushes);brushLibrary_->changed=[this]{refresh();};brushes->setWidget(brushLibrary_);addDockWidget(Qt::LeftDockWidgetArea,brushes);
    auto *dock = new QDockWidget(QStringLiteral("图层"),this); dock->setObjectName(s("layers-dock")); auto *layerTree=new LayerTree(dock);layers_=layerTree; layers_->setObjectName(s("layer-tree")); layers_->setHeaderHidden(true);layers_->setSelectionMode(QAbstractItemView::ExtendedSelection);layers_->setDragDropMode(QAbstractItemView::InternalMove);layers_->setDefaultDropAction(Qt::MoveAction);dock->setWidget(layers_); addDockWidget(Qt::RightDockWidgetArea,dock); dock->setMinimumWidth(250);
    layerTree->dropped=[this](const QSet<QString> &ids,const QString &active,const QString &target,int position){run([&]{if(!canvas())return;auto document=canvas()->document();document->selectLayers(ids,active);const auto &snapshot=document->snapshot();const auto *layer=snapshot.find(target);QString parent,before;if(layer){if(position==0&&layer->type()==s("group"))parent=target;else{parent=layer->properties.value(s("parentId")).toString();if(position!=1&&!ids.contains(target))before=target;else{bool after=false;for(const auto &candidate:snapshot.layers){if(after&&candidate.properties.value(s("parentId")).toString()==parent&&!ids.contains(candidate.id())){before=candidate.id();break;}if(candidate.id()==target)after=true;}}}}applyLayerCommand(*document,s("relocate"),parent,before);});};
    connect(layers_,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item){if(refreshing_||!canvas()||!item)return;QSet<QString> selected;for(const auto *entry:layers_->selectedItems())selected.insert(entry->data(0,Qt::UserRole).toString());canvas()->document()->selectLayers(selected,item->data(0,Qt::UserRole).toString());canvas()->setMaskTarget(false,false);refreshWorkspacePanels();inspector_->setDocument(canvas()->document());canvas()->update();});
    connect(layers_,&QTreeWidget::itemSelectionChanged,this,[this]{if(refreshing_||!canvas()||!layers_->currentItem())return;QSet<QString> selection;for(const auto *item:layers_->selectedItems())selection.insert(item->data(0,Qt::UserRole).toString());canvas()->document()->selectLayers(selection,layers_->currentItem()->data(0,Qt::UserRole).toString());canvas()->setMaskTarget(false,false);refreshWorkspacePanels();inspector_->setDocument(canvas()->document());canvas()->update();});
    connect(layers_,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem *item) { if (refreshing_ || !canvas()) return; run([&] { const auto id = item->data(0,Qt::UserRole).toString(); const auto name = item->text(0); const bool visible = item->checkState(0) == Qt::Checked; canvas()->document()->edit(QStringLiteral("图层属性"),[&](Snapshot &snapshot) { if (auto *layer = snapshot.find(id)) { layer->properties[s("name")] = name; layer->properties[s("visible")] = visible; } }); }); });
    auto *properties=new QDockWidget(QStringLiteral("属性"),this);properties->setObjectName(s("properties-dock"));inspector_=new LayerInspector;inspector_->setProperty("settingsPath",settings_->fileName());
    inspector_->scrubChanged=[this](bool active,const QString &path){if(canvas())canvas()->setPropertyInteraction(active,path);};inspector_->foreground=[this]{return canvas()?canvas()->color:QColor(Qt::black);};inspector_->changed=[this]{if(canvas()&&canvas()->document()->inTransaction()){canvas()->refreshPreview();return;}refresh();};inspector_->coordinatesShifted=[this](QPointF delta){if(canvas())canvas()->shiftDocumentCoordinates(delta);};inspector_->error=[this](const QString &message){RuntimeDiagnostics::record("error","inspector.failed",message);statusBar()->showMessage(message,15000);};properties->setWidget(inspector_);addDockWidget(Qt::RightDockWidgetArea,properties);splitDockWidget(properties,dock,Qt::Vertical);
    setStyleSheet(s("QMainWindow,QWidget {background:#23252a;color:#e4e6ed;} QMenuBar,QToolBar,QDockWidget::title{background:#2c2f35;} QMenu{background:#2c2f35;} QMenu::item:selected{background:#43557a;} QTreeWidget,QDoubleSpinBox,QPlainTextEdit{background:#1e2025;border:1px solid #3c4049;} QTabBar::tab{padding:8px 20px;background:#2c2f35;} QTabBar::tab:selected{background:#3b4352;} QToolButton{padding:8px;} QToolButton:hover{background:#43557a;} QStatusBar{border-top:1px solid #3c4049;}"));
    setupShapeOptions();setupColorSampling();setupWorkspacePanels();inspector_->resetDefaults=[this]{resetLayerDefaults();};
    auto *helpMenu=menuBar()->addMenu(QStringLiteral("帮助"));helpMenu->addAction(action(s("help"),QStringLiteral("使用说明与快捷键…"),QKeySequence::HelpContents,[this]{showHelp();}));
    auto *diagnosticsAction=helpMenu->addAction(QStringLiteral("打开诊断文件夹…"));diagnosticsAction->setObjectName(s("openDiagnostics"));
    connect(diagnosticsAction,&QAction::triggered,this,[this]{const auto directory=RuntimeDiagnostics::currentDirectory();if(directory.isEmpty()){QMessageBox::warning(this,QStringLiteral("诊断记录不可用"),QStringLiteral("无法创建诊断记录，请检查配置目录的写入权限和磁盘空间。"));return;}if(!QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(directory).absolutePath())))QMessageBox::warning(this,QStringLiteral("无法打开文件夹"),QDir::toNativeSeparators(QFileInfo(directory).absolutePath()));});
    restoreFamiliarWorkspace();
    QMenu *shapeOwner=nullptr;for(auto *entry:menuBar()->actions())if(entry->menu()&&entry->text().contains(QStringLiteral("图层"))){shapeOwner=entry->menu();break;}auto *customShapes=shapeOwner?shapeOwner->addMenu(QStringLiteral("自定义形状")):menuBar()->addMenu(QStringLiteral("自定义形状"));
    customShapes->addAction(QStringLiteral("保存选中形状…"),this,[this]{if(!canvas())return;const auto *layer=canvas()->document()->snapshot().find(canvas()->document()->snapshot().activeId());if(!layer||layer->type()!=s("shape"))return;const auto defaultName=layer->properties.value(s("name")).toString();const auto shape=layer->properties.value(s("shape"));bool accepted=false;const auto name=QInputDialog::getText(this,QStringLiteral("保存自定义形状"),QStringLiteral("名称"),QLineEdit::Normal,defaultName,&accepted).trimmed();if(accepted&&!name.isEmpty()){auto library=settings_->value(s("shapes/library")).toByteArray();auto values=QJsonDocument::fromJson(library).object();values[name]=shape;settings_->setValue(s("shapes/library"),QJsonDocument(values).toJson(QJsonDocument::Compact));}});
    connect(customShapes,&QMenu::aboutToShow,this,[this,customShapes]{while(customShapes->actions().size()>1)delete customShapes->actions().last();const auto values=QJsonDocument::fromJson(settings_->value(s("shapes/library")).toByteArray()).object();for(auto it=values.begin();it!=values.end();++it){const auto shape=it.value().toObject();const auto name=it.key();customShapes->addAction(name,this,[this,shape,name]{if(!canvas())return;canvas()->document()->edit(QStringLiteral("创建自定义形状"),[&](Snapshot &state){Layer layer{baseLayer(s("shape"),name),{}, {}};layer.properties[s("shape")]=shape;state.properties[s("activeId")]=layer.id();state.selectedLayers={layer.id()};state.layers.push_back(std::move(layer));});refresh();});}});

    const auto geometry=settings_->value(s("geometry")).toByteArray();if(geometry.size()<=65536&&!geometry.isEmpty())restoreGeometry(geometry);
    refresh();setHomeVisible(true);
    studioSetup();
    jobs_.changed=[this]{setProperty("backgroundJobs",jobs_.pending());};
    jobs_.completionError=[this](const QString &message){statusBar()->showMessage(message,15000);};
    QTimer::singleShot(0,this,[this]{offerRecovery();});
    AutomationService::Adapter adapter;
    adapter.documents=[this]{std::vector<std::shared_ptr<Document>> documents;for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i)))documents.push_back(view->document());return documents;};
    adapter.current=[this]{return canvas()?canvas()->document()->id():QString();};
    adapter.busy=[this]{if(QApplication::activeModalWidget()||QApplication::activePopupWidget()||jobs_.pending())return true;const auto *focused=QApplication::focusWidget();if(focused&&(focused->inherits("QLineEdit")||focused->inherits("QAbstractSpinBox")||focused->inherits("QPlainTextEdit")||focused->inherits("QTextEdit")))return true;for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i));view&&view->document()->inTransaction())return true;return false;};
    adapter.activate=[this](const QString &id){for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i));view&&view->document()->id()==id){tabs_->setCurrentIndex(i);return true;}return false;};
    adapter.create=[this](const QJsonObject &args){const QSize size(args.value(s("width")).toInt(),args.value(s("height")).toInt());auto snapshot=blankDocument(size,pool_);if(args.value(s("background"))!=s("transparent")){QImage tile(512,512,QImage::Format_RGBA8888);tile.fill(QColor(args.value(s("background")).toString()));for(int y=0;y<size.height();y+=512)for(int x=0;x<size.width();x+=512)snapshot.layers[0].pixels.replaceRegion({x,y},tile);}addDocument(std::move(snapshot),true,{},args.value(s("name")).toString());};
    adapter.changed=[this]{refresh();};automation_=std::make_unique<AutomationService>(std::move(adapter));
    automationPipe_=AutomationPipe::fromEnvironment(this,[this](const QString &method,const QJsonObject &args){return automation_->invoke(method,args);});
}
void MainWindow::addDocument(Snapshot snapshot, bool dirty, const QString &path,const QString &displayName) {
    auto document = std::make_shared<Document>(std::move(snapshot),dirty); document->setOpenedPath(path);if(!path.isEmpty())diskVersions_[document->id()]=ProjectStore::diskVersion(path);document->setDisplayName(displayName);
    auto *view = new CanvasView(document);view->gridVisible=gridVisible_;view->gridSpacing=gridSpacing_;view->gridSubdivisions=gridSubdivisions_;view->retouchScope=settings_->value(s("retouch/scope"),s("below")).toString();view->retouchAligned=settings_->value(s("retouch/aligned"),true).toBool();view->retouchNewLayer=settings_->value(s("retouch/separate"),true).toBool();view->setProperty("initializingPreview",true);
    if(!path.isEmpty()&&path.endsWith(s(".ccompx"),Qt::CaseInsensitive)){
        view->setProperty("startupCacheRoot",studioPath(s("viewports")));
        view->setProperty("startupVersion",diskVersions_.value(document->id()));
    }
    view->viewportChanged=[this,view]{refreshViewportStatus();if(navigatorPanel_&&view==canvas())navigatorPanel_->refreshViewport();if(view==canvas()&&view->property("firstFrameVisual").isValid()){if(!view->property("thumbnailVisual").isValid()||view->property("thumbnailVisual").toULongLong()!=view->document()->visualRevision()){view->setProperty("thumbnailVisual",qulonglong(view->document()->visualRevision()));refreshLayerThumbnails();}if(!view->property("recoveryPresentationSeen").toBool()){view->setProperty("recoveryPresentationSeen",true);recoveryTimer_.start();}else if(!recoveryTimer_.isActive())recoveryTimer_.start();}};view->scheduler=&jobs_;view->sampleSize=settings_->value(s("eyedropper/size"),1).toInt();view->sampleScope=settings_->value(s("eyedropper/scope"),s("visible")).toString();view->sampleFeedback=settings_->value(s("eyedropper/feedback"),true).toBool();view->sampleChanged=[this]{refreshColorSampling();};view->colorChosen=[this](QColor color){rememberChosenColor(color);};view->toolColorsCommitted=[this,view](QColor foreground,QColor background){settings_->setValue(s("foreground"),foreground.name());settings_->setValue(s("background"),background.name());settings_->sync();for(int i=0;i<tabs_->count();++i)if(auto *other=dynamic_cast<CanvasView *>(tabs_->widget(i));other&&other!=view)other->restoreToolColors(foreground,background);};view->prepareLayer=[this,view](QJsonObject properties){properties=layerDefaults_.apply(std::move(properties));if(properties.value(s("type"))==s("text"))properties[s("color")]=view->color.name();return properties;};view->prepareCurve=[this](QJsonObject shape){return layerDefaults_.applyCurve(std::move(shape));};view->curveDefaultsChanged=[this](const QJsonObject &shape){setCurveDefaults(shape);};view->cropRequested=[this,view](QRect rectangle){run([&]{applyCrop(view,rectangle);});};
    const auto geometry=[this,guard=QPointer<CanvasView>(view)](const QString &label,const std::optional<std::array<QPointF,4>> &quad,double degrees){
        if(!guard||guard->finishingRetouch())return;
        guard->finishText(true);guard->cancelGesture();
        const auto doc=guard->document();const auto source=doc->snapshot();
        const auto rev=doc->revision(),selected=doc->selectionRevision();
        const bool merge=quad&&perspectiveNeedsMerge(source,*quad);
        if(merge&&QMessageBox::question(this,QStringLiteral("确认透视裁剪"),
            QStringLiteral("文档含文字、形状、画板或智能对象。透视裁剪将合并为一个可见像素层，隐藏层不保留。可单步撤销。是否继续？"),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        if(!guard||doc->revision()!=rev||doc->selectionRevision()!=selected||doc->inTransaction())return;
        const auto transform=[source,merge,quad,degrees,pool=pool_](const std::function<bool()> &cancelled){
            auto input=source;
            if(merge){
                Layer flat{baseLayer(s("raster"),QStringLiteral("透视裁剪")),renderTiled(source,QRect({},source.size()),pool,false,cancelled),{}};
                input.properties[s("activeId")]=flat.id();input.selectedLayers={flat.id()};input.layers={std::move(flat)};
            }
            return quad?perspectiveCropCanvas(std::move(input),*quad,pool,cancelled):straightenAndCropCanvas(std::move(input),degrees,pool,cancelled);
        };
        const auto apply=[this,guard,doc,rev,selected,label](Snapshot result){
            if(!guard||closingDocuments_.contains(doc->id()))return;
            if(doc->revision()!=rev||doc->selectionRevision()!=selected||doc->inTransaction()){
                statusBar()->showMessage(QStringLiteral("裁剪期间文档已变化，未应用。"),6000);return;
            }
            guard->cancelSelection();
            doc->edit(label,[&](Snapshot &state){state=std::move(result);doc->sessionSelection={};});
            guard->cropRectangle={};guard->fit();refresh();
        };
        if(!merge&&qint64(source.size().width())*source.size().height()*qint64(source.layers.size())<=256*1024
            &&!source.properties.contains(s("savedSelections"))){apply(transform({}));return;}
        auto output=std::make_shared<Snapshot>();
        jobs_.submit(doc->id(),label,128LL*1024*1024,[output,transform](const Scheduler::Cancellation &cancel)->QVariant{
            *output=transform([cancel]{return cancel->load();});return true;
        },[this,apply,output](const Scheduler::Result &result){
            if(result.cancelled)return;
            if(!result.error.isEmpty()){statusBar()->showMessage(result.error,12000);return;}
            apply(std::move(*output));
        });
    };
    view->straightenRequested=[this,geometry](double degrees){run([&]{geometry(QStringLiteral("拉直并裁剪"),std::nullopt,degrees);});};
    view->perspectiveCropRequested=[this,geometry](std::array<QPointF,4> quad){run([&]{geometry(QStringLiteral("透视裁剪"),quad,0.);});};
    view->objectSelectionRequested=[this,view](QRect rectangle,QString mode){run([&]{QPointer<CanvasView> guardedView(view);auto document=view->document();const auto &state=document->snapshot();for(auto it=state.layers.rbegin();it!=state.layers.rend();++it)if(it->type()==s("raster")&&layerVisible(state,*it)&&QRectF({},it->pixels.size()).contains(layerTransform(it->properties).inverted().map(rectangle.center()))){document->selectLayer(it->id());break;}const auto *layer=document->snapshot().find(document->snapshot().activeId());if(!layer||layer->type()!=s("raster"))throw std::runtime_error("Choose a pixel layer for object selection");const auto local=layerTransform(layer->properties).inverted().mapRect(QRectF(rectangle)).toAlignedRect().intersected(QRect({},layer->pixels.size()));if(local.isEmpty())return;const auto previous=view->selectionMode;view->selectionMode=mode;auto restore=qScopeGuard([guardedView,previous]{if(guardedView)guardedView->selectionMode=previous;});subjectDialog(true,local,true);});}; view->changed = [this] { refresh(); }; view->error = [this](const QString &message) { statusBar()->showMessage(message,10000); };
    const auto boundedSetting=[&](const char *key,double fallback,double low,double high){bool ok=false;const double value=settings_->value(s(key),fallback).toDouble(&ok);return ok&&std::isfinite(value)?std::clamp(value,low,high):fallback;};view->diameter=boundedSetting("brush/diameter",20,1,500);view->hardness=boundedSetting("brush/hardness",1,0,1);view->opacity=boundedSetting("brush/opacity",1,0,1);const QColor foreground(settings_->value(s("foreground"),s("#000000")).toString());if(foreground.isValid())view->color=foreground;const QColor background(settings_->value(s("background"),s("#ffffff")).toString());if(background.isValid())view->backgroundColor=background;try{const auto bytes=settings_->value(s("gradient/defaults")).toByteArray();if(!bytes.isEmpty()&&bytes.size()<32768){const auto gradient=QJsonDocument::fromJson(bytes).object();validateGradient(gradient,false);view->gradientDefaults=gradient;view->gradientColorSource=settings_->value(s("gradient/colorSource"),s("custom")).toString();}}catch(const std::exception &){}view->gradientOpacity=boundedSetting("gradient/opacity",1,0,1);view->curveSnapping=settings_->value(s("curve/snapping"),true).toBool();view->curveReference=settings_->value(s("curve/reference"),true).toBool();view->curveDistance=boundedSetting("curve/distance",0,0,100000);view->curveDegree=int(boundedSetting("curve/degree",3,1,11));const auto penTool=settings_->value(s("curve/tool"),s("penInterpolate")).toString();view->preferredPenTool=penTool==s("penControl")?penTool:s("penInterpolate");const auto curveStyle=settings_->value(s("curve/style"),s("solid")).toString();if(QStringList{s("solid"),s("dash"),s("path")}.contains(curveStyle))view->curveStyle=curveStyle;
    brushLibrary_->initialize(view);
    const auto boardDefaults=layerDefaults_.artboard();view->artboardDraft={boardDefaults.value(s("width")).toInt(),boardDefaults.value(s("height")).toInt()};view->artboardBackground=boardDefaults.value(s("background")).toString();view->workspaceBackground=workspaceBackground_;view->checkerSize=checkerSize_;view->wheelZoomStep=settings_->value(s("zoom/wheelStep"),1.08).toDouble();view->document()->setHistoryLimit(historySteps_);view->showTransform=showTransform_;view->autoSelect=settings_->value(s("move/autoSelect"),true).toBool();view->autoSelectMode=settings_->value(s("move/autoSelectMode"),s("layer")).toString();view->snappingEnabled=snappingEnabled_;tabs_->addTab(view,QStringLiteral("未命名")); tabs_->setCurrentWidget(view);setHomeVisible(false); view->fit();const auto initialZoom=view->zoom();const auto initialOrigin=view->documentPoint({});QTimer::singleShot(0,view,[view,initialZoom,initialOrigin]{if(view->zoom()==initialZoom&&view->documentPoint({})==initialOrigin)view->fit();view->setProperty("initializingPreview",false);view->primeViewport();view->refreshPreview();}); refresh();view->setFocus();
}
void MainWindow::refresh() {
    if(auto *view=canvas();view&&view->document()->inTransaction()){if(histogramPanel_)histogramPanel_->setDocument(view->document());view->update();return;}
    if (refreshing_) return; refreshing_ = true;const auto resetRefresh=qScopeGuard([this]{refreshing_=false;});
    // Start the current visual revision before syncing panels and layer thumbnails.
    // The worker can composite while the UI thread updates tool controls.
    if(auto *view=canvas())view->refreshPreview();
    rememberLayerDefaults();refreshCurveAppearance();refreshShapeOptions();refreshColorSampling();refreshWorkspacePanels();
    for (int i=0;i<tabs_->count();++i) { auto *view = dynamic_cast<CanvasView *>(tabs_->widget(i)); if (!view) continue; const auto document = view->document(); const auto name = document->displayName(); tabs_->setTabText(i,name+(document->dirty()?s(" *"):QString())); }
    if (auto *view = canvas()) {
        if(brushLibrary_)brushLibrary_->sync(view);
        if(view->tool==s("penControl")||view->tool==s("penInterpolate")){settings_->setValue(s("curve/tool"),view->preferredPenTool);for(int i=0;i<tabs_->count();++i)if(auto *other=dynamic_cast<CanvasView *>(tabs_->widget(i)))other->preferredPenTool=view->preferredPenTool;}
        for(auto *item:findChildren<QAction *>())if(item->objectName().startsWith(s("tool-"))&&!item->objectName().startsWith(s("tool-cycle-"))){QSignalBlocker guard(item);item->setChecked(item->objectName()==s("tool-")+view->tool);}
        for(auto *button:findChildren<QToolButton *>())if(button->objectName().startsWith(s("tool-group-")))for(auto *item:button->menu()->actions())if(item->objectName()==s("tool-")+view->tool){button->setDefaultAction(item);break;}
        if(auto *bar=findChild<QToolBar *>(s("artboard-options")))bar->setVisible(view->tool==s("artboard"));QSize boardSize=view->artboardDraft;bool boardLocked=false;const auto *board=view->document()->snapshot().find(view->document()->snapshot().activeId());if(board&&isArtboard(*board)){const auto area=board->properties.value(s("artboard")).toObject();boardSize={area.value(s("width")).toInt(),area.value(s("height")).toInt()};boardLocked=layerLocked(view->document()->snapshot(),*board);}for(const auto &[name,value]:std::vector<std::pair<QString,int>>{{s("artboard-width"),boardSize.width()},{s("artboard-height"),boardSize.height()}})if(auto *field=findChild<QSpinBox *>(name)){QSignalBlocker block(field);if(!field->hasFocus())field->setValue(value);field->setEnabled(!boardLocked);}if(auto *preset=findChild<QComboBox *>(s("artboard-preset"))){QSignalBlocker block(preset);const int index=preset->findData(boardSize);preset->setCurrentIndex(std::max(0,index));preset->setEnabled(!boardLocked);}findChild<QAction *>(s("artboardSwap"))->setEnabled(!boardLocked);
        findChild<QAction *>(s("curveInsert"))->setChecked(view->curveInsert);
        for(const auto &[name,value]:std::vector<std::pair<QString,bool>>{{s("curve-snap"),view->curveSnapping},{s("curve-reference"),view->curveReference}})if(auto *box=findChild<QCheckBox *>(name)){QSignalBlocker block(box);box->setChecked(value);}if(auto *distance=findChild<QDoubleSpinBox *>(s("curve-distance"));distance&&!distance->hasFocus()){QSignalBlocker block(distance);distance->setValue(view->curveDistance);}
        if(auto *bar=findChild<QToolBar *>(s("gradient-options")))bar->setVisible(view->tool==s("gradient"));if(auto *field=findChild<QComboBox *>(s("tool-gradient-type"))){QSignalBlocker block(field);field->setCurrentIndex(std::max(0,field->findData(view->currentGradient().value(s("type")).toString())));}if(auto *field=findChild<QComboBox *>(s("tool-gradient-preset"))){QSignalBlocker block(field);field->setCurrentIndex(0);}
        if(auto *bar=findChild<QToolBar *>(s("curve-options")))bar->setVisible(view->tool==s("penControl")||view->tool==s("penInterpolate"));
        if(auto *box=findChild<QComboBox *>(s("retouch-scope"))){QSignalBlocker block(box);box->setCurrentIndex(box->findData(view->retouchScope));}for(const auto &[name,value]:std::vector<std::pair<QString,bool>>{{s("retouch-aligned"),view->retouchAligned},{s("retouch-separate"),view->retouchNewLayer}})if(auto *box=findChild<QCheckBox *>(name)){QSignalBlocker block(box);box->setChecked(value);}
        if(auto *box=findChild<QComboBox *>(s("selection-ratio"))){QSignalBlocker block(box);box->setCurrentIndex(box->findData(view->selectionRatio));box->setVisible(view->tool==s("select")||view->tool==s("ellipseSelect"));}if(auto *box=findChild<QSpinBox *>(s("selection-feather"))){QSignalBlocker block(box);box->setValue(view->selectionFeather);}
        if(auto *bar=findChild<QToolBar *>(s("transform-options")))bar->setVisible(view&&view->transformSession_);
        if(auto *bar=findChild<QToolBar *>(s("crop-options"))){bar->setVisible(view&&view->tool==s("crop"));if(auto *combo=bar->findChild<QComboBox *>(s("crop-mode"))){QSignalBlocker block(combo);combo->setCurrentIndex(std::max(0,combo->findData(view->cropMode)));}}
        if(auto *bar=findChild<QToolBar *>(s("measure-options"))){
            bar->setVisible(view&&view->tool==s("measure"));
            if(auto *lbl=bar->findChild<QLabel *>(s("measure-readout"))){
                if(view&&view->measureActive){
                    const double dx=view->measureEnd.x()-view->measureStart.x(),dy=view->measureEnd.y()-view->measureStart.y();
                    lbl->setText(QStringLiteral("D: %1 px   ΔX: %2   ΔY: %3   ∠: %4°").arg(std::hypot(dx,dy),0,'f',1).arg(dx,0,'f',1).arg(dy,0,'f',1).arg(std::atan2(dy,dx)*180./3.14159265358979323846,0,'f',1));
                }else lbl->setText(QStringLiteral("拖动测量距离与角度（Shift 吸附 45°）"));
            }
            if(auto *btn=bar->findChild<QPushButton *>(s("measure-straighten")))btn->setEnabled(view&&view->measureActive&&QLineF(view->measureStart,view->measureEnd).length()>=4.);
        }
        if(auto *bar=findChild<QToolBar *>(s("retouch-options")))bar->setVisible(view&&view->retouchTool());
        if(auto *bar=findChild<QToolBar *>(s("tone-options")))bar->setVisible(view&&view->toneBrushTool());
        if(auto *box=findChild<QComboBox *>(s("tone-range"))){QSignalBlocker block(box);box->setCurrentIndex(std::max(0,box->findData(view->toneRange)));box->setVisible(view->tool==s("dodge")||view->tool==s("burn"));}
        if(auto *box=findChild<QComboBox *>(s("sponge-mode"))){QSignalBlocker block(box);box->setCurrentIndex(std::max(0,box->findData(view->spongeMode)));box->setVisible(view->tool==s("sponge"));}
        if(auto *spin=findChild<QDoubleSpinBox *>(s("tone-exposure"));spin&&!spin->hasFocus()){QSignalBlocker block(spin);spin->setPrefix(view->tool==s("sponge")?QStringLiteral("流量 "):QStringLiteral("曝光度 "));spin->setValue(view->toneExposure*100.);}
        if(auto *bar=findChild<QToolBar *>(s("smudge-options")))bar->setVisible(view&&view->smudgeTool());
        if(auto *box=findChild<QComboBox *>(s("smudge-mode"))){QSignalBlocker block(box);box->setCurrentIndex(std::max(0,box->findData(view->smudgeMode)));}
        if(auto *spin=findChild<QDoubleSpinBox *>(s("smudge-strength"));spin&&!spin->hasFocus()){QSignalBlocker block(spin);spin->setValue(view->smudgeStrength*100.);}
        if(auto *bar=findChild<QToolBar *>(s("symmetry-options")))bar->setVisible(view&&(view->tool==s("brush")||view->tool==s("eraser")));
        if(auto *box=findChild<QComboBox *>(s("brush-symmetry-mode"))){QSignalBlocker block(box);box->setCurrentIndex(std::max(0,box->findData(view->symmetryMode)));}
        if(auto *spin=findChild<QSpinBox *>(s("brush-symmetry-segments"))){QSignalBlocker block(spin);spin->setValue(view->symmetrySegments);spin->setVisible(view->symmetryMode==s("radial"));}
        if(auto *btn=findChild<QPushButton *>(s("brush-symmetry-reset")))btn->setVisible(view->symmetryMode!=s("off"));
        if(auto *bar=findChild<QToolBar *>(s("selection-options")))bar->setVisible(QStringList{s("select"),s("ellipseSelect"),s("lasso"),s("polygonLasso"),s("selectionBrush"),s("objectSelect"),s("wand"),s("quickSelect")}.contains(view->tool));
        if(auto *mode=findChild<QComboBox *>(s("selection-mode"))){QSignalBlocker block(mode);mode->setCurrentIndex(mode->findData(view->selectionMode));}
        for(const auto &[name,value]:std::vector<std::pair<QString,int>>{{s("selection-hardness"),qRound(view->selectionHardness*100)},{s("selection-opacity"),qRound(view->selectionOpacity*100)}})if(auto *box=findChild<QSpinBox *>(name)){QSignalBlocker block(box);box->setValue(value);box->setVisible(view->tool==s("selectionBrush"));}
        for(const auto &[name,value]:std::vector<std::pair<QString,int>>{{s("selection-tolerance"),view->selectionTolerance},{s("selection-size"),view->selectionDiameter}})if(auto *spin=findChild<QSpinBox *>(name)){QSignalBlocker block(spin);spin->setValue(value);}
        for(const auto &[name,value]:std::vector<std::pair<QString,bool>>{{s("selection-contiguous"),view->selectionContiguous},{s("selection-all-layers"),view->selectionAllLayers}})if(auto *box=findChild<QCheckBox *>(name)){QSignalBlocker block(box);box->setChecked(value);}
        for(const auto &option:std::vector<std::pair<QString,double>>{{s("brush-size"),view->diameter},{s("brush-hardness"),view->hardness*100},{s("brush-opacity"),view->opacity*100},{s("brush-flow"),view->brushProfile.flow*100}})if(auto *spin=findChild<QDoubleSpinBox *>(option.first);spin&&!spin->hasFocus()){QSignalBlocker block(spin);if(option.first==s("brush-size"))spin->setMaximum(view->tool==s("spotHeal")?512:1000);spin->setValue(option.second);}if(auto *slider=findChild<QSlider *>(s("preset-size"))){QSignalBlocker block(slider);slider->setValue(qRound(view->diameter));}
        if(auto *hardness=findChild<QDoubleSpinBox *>(s("brush-hardness"))){hardness->setEnabled(view->brushProfile.tipPng.isEmpty());hardness->setToolTip(view->brushProfile.tipPng.isEmpty()?QString():QStringLiteral("导入的位图笔尖保留原图边缘硬度。"));}
        const auto &snapshot = view->document()->snapshot();QHash<QString,QTreeWidgetItem *> items;QJsonArray structure;
        for(const auto &layer:snapshot.layers)structure.append(QJsonArray{layer.id(),layer.properties.value(s("parentId"))});const auto signature=QJsonDocument(structure).toJson(QJsonDocument::Compact);
        const bool rebuild=layers_->property("documentOwner").toString()!=view->document()->id()||layers_->property("structure").toByteArray()!=signature;
        const QSignalBlocker layerSignals(layers_);
        if(rebuild){layers_->clear();for(auto it=snapshot.layers.rbegin();it!=snapshot.layers.rend();++it){auto *item=new QTreeWidgetItem;item->setData(0,Qt::UserRole,it->id());item->setFlags(item->flags()|Qt::ItemIsEditable|Qt::ItemIsUserCheckable);items[it->id()]=item;}for(auto it=snapshot.layers.rbegin();it!=snapshot.layers.rend();++it){auto *item=items[it->id()];const auto parent=it->properties.value(s("parentId")).toString();if(items.contains(parent))items[parent]->addChild(item);else layers_->addTopLevelItem(item);}layers_->setProperty("documentOwner",view->document()->id());layers_->setProperty("structure",signature);setProperty("layerTreeBuilds",property("layerTreeBuilds").toInt()+1);}
        else for(QTreeWidgetItemIterator it(layers_);*it;++it)items[(*it)->data(0,Qt::UserRole).toString()]=*it;
        auto selection=snapshot.selectedLayers;if(!selection.contains(snapshot.activeId()))selection={snapshot.activeId()};
        for(const auto &layer:snapshot.layers){auto *item=items.value(layer.id());if(!item)continue;const bool locked=layerLocked(snapshot,layer);item->setData(0,Qt::UserRole+5,locked);item->setData(0,Qt::UserRole+6,layer.properties.value(s("labelColor")).toString());auto flags=item->flags();flags.setFlag(Qt::ItemIsEditable,!locked);flags.setFlag(Qt::ItemIsDragEnabled,!locked);if(flags!=item->flags())item->setFlags(flags);const auto name=layer.properties.value(s("name")).toString();if(item->text(0)!=name)item->setText(0,name);const auto checked=layer.properties.value(s("visible")).toBool(true)?Qt::Checked:Qt::Unchecked;if(item->checkState(0)!=checked)item->setCheckState(0,checked);if(layer.type()==s("group"))item->setExpanded(!layer.properties.value(s("collapsed")).toBool());if(item->isSelected()!=selection.contains(layer.id()))item->setSelected(selection.contains(layer.id()));}
        if(auto *pasteStyle=findChild<QAction *>(s("pasteLayerStyle")))pasteStyle->setEnabled(!copiedLayerStyle_.isEmpty()&&!view->document()->inTransaction());
        if(auto *copyStyle=findChild<QAction *>(s("copyLayerStyle"))){const auto *activeLayer=snapshot.find(snapshot.activeId());copyStyle->setEnabled(activeLayer&&!activeLayer->properties.value(s("styles")).toObject().isEmpty());}
        if(items.contains(snapshot.activeId())&&layers_->currentItem()!=items[snapshot.activeId()])layers_->setCurrentItem(items[snapshot.activeId()],0,QItemSelectionModel::NoUpdate);
        inspector_->setDocument(view->document());view->setProperty("imageCornersLinked",inspector_->widget()?inspector_->widget()->property("imageCornersLinked"):QVariant());
        const auto ruler=rulerSettings(snapshot);for(const auto &[command,key]:std::vector<std::pair<QString,QString>>{{s("toggleRulers"),s("visible")},{s("toggleGuides"),s("guidesVisible")},{s("lockGuides"),s("locked")}})findChild<QAction *>(command)->setChecked(ruler.value(key).toBool());
        documentStatus_->setText(QStringLiteral("%1 × %2 px   %3%   %4 dpi   %5   %6").arg(snapshot.size().width()).arg(snapshot.size().height()).arg(qRound(view->zoom()*100)).arg(snapshot.properties.value(s("resolution")).toDouble(300)).arg(snapshot.properties.value(s("colorMode")).toString(s("RGB"))).arg(view->maskTarget?QStringLiteral("绘制蒙版"):QStringLiteral("绘制图层")));
    }
    if(!canvas()){layers_->clear();layers_->setProperty("documentOwner",QVariant());inspector_->setDocument({});documentStatus_->clear();for(const auto &name:{s("artboard-options"),s("gradient-options"),s("curve-options"),s("selection-options"),s("retouch-options"),s("tone-options"),s("smudge-options"),s("symmetry-options"),s("transform-options"),s("crop-options"),s("measure-options")})if(auto *bar=findChild<QToolBar *>(name))bar->hide();}
    refreshFamiliarWorkspace();refreshToolProperties();
    if(homeVisible_){for(auto *bar:findChildren<QToolBar *>())bar->hide();menuBar()->hide();statusBar()->hide();}
    if(!recoveryTimer_.isActive())recoveryTimer_.start();
}
void MainWindow::open() {
    const auto path = QFileDialog::getOpenFileName(this,QStringLiteral("打开项目 / PSD"),{},s("支持的文件 (*.ccompx *.ccomp *.psd *.psb *.png *.jpg *.jpeg *.tif *.tiff *.webp *.bmp);;Prism Photo Studio (*.ccompx *.ccomp);;Photoshop (*.psd *.psb);;图片 (*.png *.jpg *.jpeg *.tif *.tiff *.webp *.bmp)")); if (path.isEmpty()) return;
    openPath(path);
}
void MainWindow::openPath(const QString &path,const QByteArray &sourceProfile){
    // Serial presentation keeps a newly opened tab visible until its first frame.
    for(auto *active:findChildren<QDialog *>())if(active->isVisible()&&(active->objectName()==s("psd-import-progress")||active->objectName()==s("file-open-progress"))){
        connect(active,&QDialog::finished,this,[this,path,sourceProfile]{QTimer::singleShot(0,this,[this,path,sourceProfile]{run([this,path,sourceProfile]{openPath(path,sourceProfile);});});},Qt::SingleShotConnection);return;
    }
    if(path.endsWith(s(".ccompx"),Qt::CaseInsensitive)||path.endsWith(s(".ccomp"),Qt::CaseInsensitive)){
        const auto key=ProjectStore::pathKey(path);
        if(pendingSavePaths_.contains(key)){statusBar()->showMessage(QStringLiteral("工程正在保存，请稍后再打开。"),5000);return;}
        for(int i=0;i<tabs_->count();++i){
            auto *existing=dynamic_cast<CanvasView *>(tabs_->widget(i));
            if(!existing||existing->document()->path().isEmpty()||ProjectStore::pathKey(existing->document()->path())!=key)continue;
            tabs_->setCurrentIndex(i);setHomeVisible(false);existing->setFocus();return;
        }
    }
    const bool psd=path.endsWith(s(".psd"),Qt::CaseInsensitive)||path.endsWith(s(".psb"),Qt::CaseInsensitive);
    auto cancelled=std::make_shared<bool>(false);auto job=std::make_shared<quint64>(0);auto opened=std::make_shared<QPointer<CanvasView>>();
    auto percent=std::make_shared<std::atomic_int>(0);
    QPointer<QDialog> progress=new QDialog(this);progress->setObjectName(psd?s("psd-import-progress"):s("file-open-progress"));progress->setWindowTitle(psd?QStringLiteral("导入 PSD"):QStringLiteral("打开文件"));progress->setWindowModality(Qt::WindowModal);progress->setAttribute(Qt::WA_DeleteOnClose);progress->setFixedWidth(340);
    auto *layout=new QVBoxLayout(progress);layout->setContentsMargins(16,18,16,18);
    auto *stage=new QLabel(psd?QStringLiteral("正在读取图层…"):QStringLiteral("正在读取文件…"),progress);stage->setObjectName(s("file-open-stage"));layout->addWidget(stage);
    auto *bar=new QProgressBar(progress);bar->setObjectName(psd?s("psd-import-bar"):s("file-open-bar"));bar->setRange(0,psd?100:0);bar->setValue(0);layout->addWidget(bar);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Cancel,progress);buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::rejected,progress,&QDialog::reject);
    auto *reading=new QTimer(progress);connect(reading,&QTimer::timeout,bar,[bar,percent]{bar->setValue(percent->load());});if(psd||path.endsWith(s(".ccompx"),Qt::CaseInsensitive)){bar->setRange(0,100);reading->start(40);}
    const auto discard=[this,opened]{if(!*opened)return;auto *view=opened->data();const auto owner=view->document()->id();closingDocuments_.insert(owner);diskVersions_.remove(owner);jobs_.cancelOwner(owner);recovery_->discardOwned(owner);defaultsSeen_.remove(owner);tabs_->removeTab(tabs_->indexOf(view));view->deleteLater();*opened=nullptr;refresh();};
    connect(progress,&QDialog::rejected,this,[this,cancelled,job,discard]{*cancelled=true;if(*job)jobs_.cancel(*job);discard();});progress->show();
    const auto failure=[this,progress,discard](const QString &message){if(progress)progress->accept();discard();if(homeVisible_)QMessageBox::warning(this,QStringLiteral("无法打开文件"),message);else statusBar()->showMessage(message,15000);};
    const auto present=[this,path,progress,cancelled,opened,reading,stage,bar,failure](const Snapshot &snapshot,bool imported,const QString &projectPath,const QByteArray &openedVersion=QByteArray()){
        if(*cancelled||!progress)return;reading->stop();stage->setText(QStringLiteral("正在显示画布…"));bar->setRange(0,0);
        const auto previous=canvas();try{addDocument(snapshot,imported,projectPath,imported?QFileInfo(path).completeBaseName():QString());*opened=canvas();if(*opened&&!projectPath.isEmpty()&&!openedVersion.isEmpty())diskVersions_[opened->data()->document()->id()]=openedVersion;}catch(const std::exception &error){if(canvas()!=previous)*opened=canvas();failure(QString::fromUtf8(error.what()));return;}
        auto *ready=new QTimer(progress);ready->setInterval(25);
        connect(ready,&QTimer::timeout,this,[this,path,progress,ready,cancelled,opened,failure]{
            if(*cancelled||!progress){ready->stop();return;}auto *view=opened->data();if(!view){ready->stop();progress->accept();return;}
            const auto error=view->property("sourcePresentationError").toString();if(!error.isEmpty()){ready->stop();failure(error);return;}
            // A prepared cache alone does not mean the user has seen the image.
            const auto painted=view->property("firstFrameVisual");
            if(!view->property("initializingPreview").toBool()&&painted.isValid()&&painted.toULongLong()==view->document()->visualRevision()){ready->stop();progress->accept();rememberRecent(path,view->document()->snapshot());}
        });ready->start();
    };
    try{
        if(QStringList{s("png"),s("jpg"),s("jpeg"),s("tif"),s("tiff"),s("webp"),s("bmp")}.contains(QFileInfo(path).suffix().toLower())){
            QImageReader reader(path);auto size=reader.size();
            if(reader.transformation().testFlag(QImageIOHandler::TransformationRotate90))size.transpose();
            const std::vector<ImageSource> sources{{path,QFileInfo(path).completeBaseName(),{},size}};const auto reservation=imageImportReservation(sources);auto result=std::make_shared<Snapshot>();const auto pool=pool_;
            *job=jobs_.submit(s("workspace"),QStringLiteral("打开图片"),reservation,[sources,size,pool,result](const Scheduler::Cancellation &cancel)->QVariant{auto base=blankDocument(size,pool);*result=importImages(base,sources,pool,[cancel]{return cancel->load();});return true;},[result,cancelled,present,failure](const Scheduler::Result &outcome){if(*cancelled||outcome.cancelled)return;if(!outcome.error.isEmpty()){failure(outcome.error);return;}present(*result,true,{});});return;
        }
        if(psd){
            auto result=std::make_shared<PsdImport>();const auto pool=pool_;
            *job=jobs_.submit(s("workspace"),QStringLiteral("导入 PSD"),128LL*1024*1024,[path,sourceProfile,result,pool,percent](const Scheduler::Cancellation &cancel)->QVariant{*result=PsdStore::load(path,pool,sourceProfile,[cancel]{return cancel->load();},[percent](int value){percent->store(value);},false,false,false);return true;},[this,path,result,progress,cancelled,present,failure](const Scheduler::Result &outcome){
                if(*cancelled||outcome.cancelled)return;
                if(!outcome.error.isEmpty()){
                    if(outcome.error.contains(s("no embedded ICC profile"))){if(progress)progress->accept();const auto profilePath=QFileDialog::getOpenFileName(this,QStringLiteral("选择该 PSD 的源 CMYK 配置文件"),{},s("ICC (*.icc *.icm)"));if(profilePath.isEmpty())return;QFile file(profilePath);if(!file.open(QIODevice::ReadOnly)||file.size()>16*1024*1024){statusBar()->showMessage(QStringLiteral("无法读取此 ICC 配置文件。"),15000);return;}openPath(path,file.readAll());}
                    else failure(outcome.error);return;
                }
                setProperty("lastPsdReport",QStringLiteral("%1\n恢复图层：%2\n\n%3").arg(path).arg(result->snapshot.layers.size()).arg(result->warnings.join(QLatin1Char('\n'))));present(result->snapshot,true,{});
            });return;
        }
        auto result=std::make_shared<Snapshot>();const auto pool=pool_;
        const auto cacheRoot=studioPath(s("viewports"));
        auto hits=std::make_shared<std::atomic_int>(0);
        *job=jobs_.submit(s("workspace"),QStringLiteral("打开项目"),ProjectStore::loadReservation(path),[path,result,pool,percent,cacheRoot,hits](const Scheduler::Cancellation &cancel)->QVariant{
            DecodeCache cache(cacheRoot,hits);ProjectStore::Progress tracking(percent);if(cancel->load())return false;const auto version=ProjectStore::diskVersion(path);*result=ProjectStore::load(path,pool,[cancel]{return cancel->load();});
            if(version.isEmpty()||version!=ProjectStore::diskVersion(path))throw std::runtime_error("读取期间工程已更改，请重新打开。");
            return version;},[result,path,cancelled,present,failure,hits,opened](const Scheduler::Result &outcome){if(*cancelled||outcome.cancelled)return;if(!outcome.error.isEmpty()){failure(outcome.error);return;}if(outcome.value.toByteArray()!=ProjectStore::diskVersion(path)){failure(QStringLiteral("磁盘文件已更改，请重新打开。"));return;}
            present(*result,false,path.endsWith(s(".ccompx"),Qt::CaseInsensitive)?path:QString(),outcome.value.toByteArray());if(*opened)opened->data()->setProperty("decodeHits",hits->load());});
        jobs_.track(*job,s("open"),percent);
    }catch(...){if(progress)progress->accept();throw;}
}
bool MainWindow::confirmPsdExportIssues(const Snapshot &source,const std::vector<PsdExportIssue> &issues,const QString &owner){
    if(issues.empty())return true;
    QDialog dialog(this);dialog.setObjectName(s("psd-export-issues-dialog"));dialog.setWindowTitle(QStringLiteral("PSD 导出兼容性提示"));dialog.resize(640,420);
    auto *layout=new QVBoxLayout(&dialog);
    const bool merged=std::any_of(issues.begin(),issues.end(),[](const auto &issue){return issue.category==QStringLiteral("调整图层");});
    auto *summary=new QLabel(merged?QStringLiteral("有调整图层无法写入 PSD。继续会将受影响的文档合并为单一像素层，隐藏内容不会导出。原生工程保持不变。"):
        QStringLiteral("检测到 %1 项 PSD 兼容性提示。原生工程保留原始可编辑参数。").arg(issues.size()),&dialog);
    summary->setWordWrap(true);layout->addWidget(summary);
    auto *table=new QTableWidget(int(issues.size()),3,&dialog);table->setObjectName(s("psd-export-issues-table"));
    table->setHorizontalHeaderLabels({QStringLiteral("图层"),QStringLiteral("类型"),QStringLiteral("降级说明")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->setSelectionBehavior(QAbstractItemView::SelectRows);table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->hide();table->setWordWrap(true);
    table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
    for(int i=0;i<int(issues.size());++i){
        const auto &issue=issues[size_t(i)];
        auto *nameItem=new QTableWidgetItem(issue.layerName);nameItem->setData(Qt::UserRole,issue.layerId);
        table->setItem(i,0,nameItem);
        table->setItem(i,1,new QTableWidgetItem(issue.category));
        table->setItem(i,2,new QTableWidgetItem(issue.reason));
    }
    table->resizeRowsToContents();layout->addWidget(table,1);
    auto *footer=new QHBoxLayout;
    auto *locate=new QPushButton(QStringLiteral("定位选中图层"),&dialog);locate->setObjectName(s("psd-export-locate-layer"));locate->setEnabled(false);
    footer->addWidget(locate);footer->addStretch();
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(merged?QStringLiteral("合并可见内容并导出"):QStringLiteral("继续导出 PSD"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    footer->addWidget(buttons);layout->addLayout(footer);
    QString locateLayerId;
    auto selectedLayerId=[table]{const int row=table->currentRow();return row>=0&&table->item(row,0)?table->item(row,0)->data(Qt::UserRole).toString():QString();};
    connect(table,&QTableWidget::currentCellChanged,&dialog,[locate,selectedLayerId,source](int,int,int,int){const auto id=selectedLayerId();locate->setEnabled(!id.isEmpty()&&source.find(id)!=nullptr);});
    auto jumpToLayer=[&]{const auto id=selectedLayerId();if(id.isEmpty()||!source.find(id))return;locateLayerId=id;dialog.reject();};
    connect(locate,&QPushButton::clicked,&dialog,jumpToLayer);
    connect(table,&QTableWidget::cellDoubleClicked,&dialog,[jumpToLayer](int,int){jumpToLayer();});
    if(table->rowCount()>0)table->selectRow(0);
    prepareLegacyDialog(dialog);
    if(dialog.exec()!=QDialog::Accepted){
        if(!locateLayerId.isEmpty()&&canvas()&&canvas()->document()->id()==owner&&canvas()->document()->snapshot().find(locateLayerId)){
            canvas()->document()->selectLayer(locateLayerId);refresh();
            statusBar()->showMessage(QStringLiteral("已定位到待调整图层。"),8000);
        }
        return false;
    }
    return true;
}
void MainWindow::exportPsd(bool boardOnly){
    if(!canvas())return;canvas()->finishText(true);const auto owner=canvas()->document()->id();const auto source=canvas()->document()->snapshot();const auto snapshot=boardOnly?artboardProject(source,source.activeId()):source;
    if(!confirmPsdExportIssues(source,PsdStore::exportIssues(snapshot),owner))return;
    const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出 PSD"),QStringLiteral("未命名.psd"),s("Photoshop (*.psd)"));if(path.isEmpty())return;
    const auto ticket=ProjectStore::beginWrite(path);jobs_.submit(owner,QStringLiteral("导出 PSD"),128LL*1024*1024,[snapshot,path,ticket](const Scheduler::Cancellation &cancel)->QVariant{PsdStore::save(path,snapshot,[cancel]{return cancel->load();},ticket,true);return true;},[this](const Scheduler::Result &result){if(!result.cancelled)statusBar()->showMessage(result.error.isEmpty()?QStringLiteral("PSD 导出完成"):result.error,15000);});
}
bool MainWindow::save(bool saveAs) {
    if (!canvas()) return false;
    if(canvas()->finishingRetouch()){statusBar()->showMessage(QStringLiteral("修复笔画仍在提交，完成后请再保存。"),5000);return false;}
    canvas()->finishText(true); auto document = canvas()->document();if(document->isSaving()){statusBar()->showMessage(QStringLiteral("正在保存此文档，请等待本次保存完成。"),10000);return true;}if(!saveAs&&smartSessions_.contains(document->id()))return saveSmartObject();auto path = saveAs ? QString() : document->path();
    if (path.isEmpty()) path = QFileDialog::getSaveFileName(this,QStringLiteral("保存项目"),QStringLiteral("未命名.ccompx"),s("Prism Photo Studio (*.ccompx);;Prism Photo Studio v15 (*.ccomp)")); if (path.isEmpty()) return false;
    const auto key=ProjectStore::pathKey(path);
    if(pendingSavePaths_.contains(key))throw std::runtime_error("目标工程正在保存，请稍后重试。");
    for(int i=0;i<tabs_->count();++i){
        auto *other=dynamic_cast<CanvasView *>(tabs_->widget(i));
        if(other&&other->document()!=document&&!other->document()->path().isEmpty()&&ProjectStore::pathKey(other->document()->path())==key)
            throw std::runtime_error("目标已在另一个标签中打开，请另存为其他文件。");
    }
    const auto version=(!document->path().isEmpty()&&ProjectStore::pathKey(document->path())==key)
        ?diskVersions_.value(document->id()):ProjectStore::diskVersion(path);
    if(version.isEmpty()||version!=ProjectStore::diskVersion(path)){
        statusBar()->showMessage(version.isEmpty()?QStringLiteral("保存失败，无法读取目标文件。"):QStringLiteral("保存失败，磁盘上的工程已更改，请另存副本或重新打开。"),15000);
        return false;
    }
    auto ticket=ProjectStore::beginWrite(path);ticket.protectDestination(path,version);
    const auto token=document->beginSave();pendingSavePaths_.insert(key);const std::weak_ptr<Document> weak=document;const auto owner=document->id();
    auto percent=std::make_shared<std::atomic_int>(0);
    try{auto jobId=jobs_.submit(owner,QStringLiteral("保存项目"),8LL*1024*1024,[path,token,ticket,percent](const Scheduler::Cancellation &cancel)->QVariant{ProjectStore::Progress tracking(percent);ProjectStore::save(path,token.snapshot,path.endsWith(s(".ccomp"),Qt::CaseInsensitive),[cancel]{return cancel->load();},ticket);return ProjectStore::diskVersion(path);},[this,weak,token,path,owner,saveAs,key](const Scheduler::Result &result){
        pendingSavePaths_.remove(key);
        if(auto current=weak.lock();current&&!closingDocuments_.contains(owner)){
            if(!result.cancelled&&result.error.isEmpty()&&!result.value.toByteArray().isEmpty()){diskVersions_[owner]=result.value.toByteArray();current->completeSave(token,path);if(saveAs)smartSessions_.remove(owner);rememberRecent(path,token.snapshot);if(!current->dirty()){recovery_->discardOwned(owner);if(recoveredSources_.contains(owner)){recovery_->releaseRecovered(recoveredSources_.take(owner),true);}}}
            else{current->cancelSave(token);if(!result.cancelled)statusBar()->showMessage(result.error,15000);}refresh();
            if(closeAfterSave_.remove(owner)){
                if(!current->dirty()){for(int i=0;i<tabs_->count();++i)if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i));view&&view->document()->id()==owner){closeDocument(i);break;}if(quitAfterSave_)QTimer::singleShot(0,this,[this]{close();});}
                else{quitAfterSave_=false;statusBar()->showMessage(result.error.isEmpty()?QStringLiteral("保存期间有新的修改，文档仍保持打开。"):QStringLiteral("保存失败，文档仍保持打开：")+result.error,15000);}
            }
        }
    });jobs_.track(jobId,saveAs?s("saveAs"):s("save"),percent);}catch(...){pendingSavePaths_.remove(key);document->cancelSave(token);closeAfterSave_.remove(owner);quitAfterSave_=false;throw;}return true;
}
void MainWindow::importImage() {
    if(!canvas())return;const auto paths=QFileDialog::getOpenFileNames(this,QStringLiteral("导入图片"),{},s("图片 (*.png *.jpg *.jpeg *.bmp *.webp *.tif *.tiff *.gif *.svg *.ico)"));if(!paths.isEmpty())importImagePaths(paths);
}
void MainWindow::importImagePaths(const QStringList &paths,CanvasView *target){
    if(!target)target=canvas();if(!target||paths.isEmpty())return;if(paths.size()>200)throw std::runtime_error("Import 1 to 200 images at a time");std::vector<ImageSource> sources;for(const auto &path:paths){QImageReader reader(path);const auto size=reader.size();if(!size.isValid())throw std::runtime_error((s("Cannot read image header: ")+reader.errorString()).toStdString());sources.push_back({path,QFileInfo(path).completeBaseName(),{},size});}importSources(std::move(sources),target);
}
qint64 MainWindow::queuedImportBytes(const std::vector<ImageSource> &additional)const{
    qint64 bytes=0;QSet<qint64> images;const auto count=[&](const std::vector<ImageSource> &sources){for(const auto &source:sources){bytes+=(source.path.size()+source.name.size())*2+sizeof(ImageSource);if(!source.image.isNull()&&!images.contains(source.image.cacheKey())){images.insert(source.image.cacheKey());bytes+=source.image.sizeInBytes();}}};for(auto it=importQueue_.cbegin();it!=importQueue_.cend();++it)for(const auto &request:it.value())count(request.sources);count(additional);return bytes;
}
void MainWindow::importSources(std::vector<ImageSource> sources,CanvasView *view){
    if(!view||sources.empty())return;const auto reservation=imageImportReservation(sources);const auto owner=view->document()->id();if(importBusy_.contains(owner)){if(importQueue_[owner].size()>=16||queuedImportBytes(sources)>128LL*1024*1024)throw std::runtime_error("Image import queue exceeds its budget");importQueue_[owner].push_back({view,std::move(sources)});return;}view->finishText(true);view->cancelGesture();const auto document=view->document();const auto revision=document->revision();const auto snapshot=document->snapshot();const auto pool=pool_;auto result=std::make_shared<Snapshot>();QPointer<CanvasView> target(view);importBusy_.insert(owner);
    try{jobs_.submit(owner,QStringLiteral("导入图片"),reservation,[snapshot,sources=std::move(sources),pool,result](const Scheduler::Cancellation &cancel)->QVariant{*result=importImages(snapshot,sources,pool,[cancel]{return cancel->load();});return true;},[this,target,owner,revision,result](const Scheduler::Result &outcome){const auto finish=qScopeGuard([this,owner]{finishImport(owner);});if(!target||closingDocuments_.contains(owner)||outcome.cancelled)return;if(!outcome.error.isEmpty()){statusBar()->showMessage(outcome.error,15000);return;}auto document=target->document();if(document->revision()!=revision||document->inTransaction()){statusBar()->showMessage(QStringLiteral("导入期间文档已更改，请重新导入。"),12000);return;}for(auto &layer:result->layers)if(!document->snapshot().find(layer.id()))layer.properties=layerDefaults_.apply(layer.properties);validateMetadata(ProjectStore::metadata(*result));document->edit(QStringLiteral("导入图片"),[&](Snapshot &state){state=*result;});target->tool=s("move");target->setMaskTarget(false);refresh();});}catch(...){importBusy_.remove(owner);throw;}
}
void MainWindow::finishImport(const QString &owner){
    importBusy_.remove(owner);while(importQueue_.contains(owner)&&!importQueue_[owner].empty()){auto request=std::move(importQueue_[owner].front());importQueue_[owner].pop_front();if(!request.target||closingDocuments_.contains(owner))continue;try{importSources(std::move(request.sources),request.target);return;}catch(const std::exception &error){RuntimeDiagnostics::record("error","ui.operation_failed",QString::fromUtf8(error.what()));statusBar()->showMessage(QString::fromUtf8(error.what()),15000);}}importQueue_.remove(owner);
}
void MainWindow::copyMerged(){
    if(!canvas())return;canvas()->finishText(true);const auto snapshot=canvas()->document()->snapshot();const auto selection=canvas()->selection;const auto rectangle=(selection.isEmpty()?QRect({},snapshot.size()):selection.bounds()).intersected(QRect({},snapshot.size()));if(rectangle.isEmpty())throw std::runtime_error("The selected area is outside the canvas");
    const bool styles=hasLayerEffects(snapshot);const qint64 reservation=renderReservation(snapshot,styles?QSize(512,512):rectangle.size())+qint64(rectangle.width())*rectangle.height()*12;auto transfer=std::make_shared<ClipboardTransfer>();transfer->serial=++clipboardSerial_;clipboardPending_=transfer;
    try{jobs_.submit(canvas()->document()->id(),QStringLiteral("拷贝合并画面"),reservation,[snapshot,selection,rectangle,styles,transfer](const Scheduler::Cancellation &cancel)->QVariant{const auto cancelled=[cancel]{return cancel->load();};const RenderCancellationScope cancellation(cancelled);checkRenderCancellation();auto image=styles?renderTiled(snapshot,rectangle,std::make_shared<PagePool>(),true,cancelled).region(QRect({},rectangle.size())):compositor::render(snapshot,rectangle);checkRenderCancellation();if(!selection.isEmpty()){QPainter painter(&image);painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);painter.drawImage(0,0,selection.region(rectangle));}const int dpi=qRound(snapshot.properties.value(s("resolution")).toDouble(300)/.0254);image.setDotsPerMeterX(dpi);image.setDotsPerMeterY(dpi);image.setColorSpace(QColorSpace(QColorSpace::SRgb));checkRenderCancellation();transfer->image=std::move(image);return true;},[this,transfer](const Scheduler::Result &result){const bool latest=clipboardPending_==transfer;if(latest)clipboardPending_.reset();if(result.cancelled||!result.error.isEmpty()){if(!result.cancelled)statusBar()->showMessage(result.error,15000);return;}if(latest)imageClipboard.write(transfer->image);for(const auto &view:transfer->pasteTargets)if(view&&!closingDocuments_.contains(view->document()->id()))importSources({ImageSource{{},QStringLiteral("剪贴板图片"),transfer->image,transfer->image.size()}},view);if(latest)statusBar()->showMessage(QStringLiteral("已拷贝合并画面"),5000);});}catch(...){if(clipboardPending_==transfer)clipboardPending_.reset();throw;}
}
void MainWindow::pasteImage(){
    if(!canvas())return;if(clipboardPending_){clipboardPending_->pasteTargets.emplace_back(canvas());return;}const auto image=imageClipboard.read();if(image.isNull()){statusBar()->showMessage(QStringLiteral("剪贴板中没有图片。"),5000);return;}importSources({ImageSource{{},QStringLiteral("剪贴板图片"),image,image.size()}},canvas());
}
void MainWindow::dragEnterEvent(QDragEnterEvent *event){if(event->mimeData()->hasUrls())for(const auto &url:event->mimeData()->urls())if(url.isLocalFile()){event->acceptProposedAction();return;}QMainWindow::dragEnterEvent(event);}
void MainWindow::dropEvent(QDropEvent *event){
    if(!event->mimeData()->hasUrls()){QMainWindow::dropEvent(event);return;}QStringList images;run([&]{for(const auto &url:event->mimeData()->urls()){if(!url.isLocalFile())continue;const auto path=url.toLocalFile();if(homeVisible_){openPath(path);continue;}const auto suffix=QFileInfo(path).suffix().toLower();if(QStringList{s("ccompx"),s("ccomp"),s("psd"),s("psb")}.contains(suffix))openPath(path);else images.append(path);}if(images.size()==1&&canvas()){
        const auto &snap=canvas()->document()->snapshot();auto *layer=snap.find(snap.activeId());
        if(layer&&layer->properties.contains(s("frameBox"))){setProperty("frameDrop",images.first());const auto reset=qScopeGuard([this]{setProperty("frameDrop",QVariant{});});studioCommand(s("fitFrame"));return;}
    }
    if(!images.isEmpty())importImagePaths(images);});event->acceptProposedAction();
}
void MainWindow::keyPressEvent(QKeyEvent *event){if(homeVisible_){QMainWindow::keyPressEvent(event);return;}if(event->key()==Qt::Key_Delete&&canvas()){run([this]{if(!canvas()->selection.isEmpty())editPixels(s("clearSelection"));else{canvas()->finishText(true);applyLayerCommand(*canvas()->document(),s("deleteLayer"));}});event->accept();return;}QMainWindow::keyPressEvent(event);}
void MainWindow::exportImage(bool boardOnly) {
    if(!canvas())return;canvas()->finishText(true);const auto source=canvas()->document()->snapshot();const auto snapshot=boardOnly?artboardProject(source,source.activeId()):source;const auto owner=canvas()->document()->id();QString selectedFilter;
    const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出图像"),QStringLiteral("未命名.png"),s("PNG (*.png);;JPEG (*.jpg *.jpeg)"),&selectedFilter);if(path.isEmpty())return;
    const bool jpeg=path.endsWith(s(".jpg"),Qt::CaseInsensitive)||path.endsWith(s(".jpeg"),Qt::CaseInsensitive)||(!path.endsWith(s(".png"),Qt::CaseInsensitive)&&selectedFilter.startsWith(s("JPEG")));int quality=std::clamp(settings_->value(s("jpegQuality"),92).toInt(),10,100);
    if(jpeg){QDialog dialog(this);dialog.setObjectName(s("jpeg-options-dialog"));dialog.setWindowTitle(QStringLiteral("JPEG 导出选项"));auto *form=new QFormLayout(&dialog);auto *field=new EditorInteger(&dialog);field->setObjectName(s("jpeg-quality"));field->setRange(10,100);field->setValue(quality);form->addRow(QStringLiteral("质量（10–100）"),field);form->addRow(new QLabel(QStringLiteral("透明区域使用白色背景。"),&dialog));form->addRow(new QLabel(QStringLiteral("分辨率：%1 ppi").arg(snapshot.properties.value(s("resolution")).toDouble(300)),&dialog));auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));form->addRow(buttons);connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);if((prepareLegacyDialog(dialog),dialog.exec())!=QDialog::Accepted)return;quality=field->value();settings_->setValue(s("jpegQuality"),quality);}
    const auto ticket=ProjectStore::beginWrite(path);
    jobs_.submit(owner,QStringLiteral("导出图像"),renderReservation(snapshot,hasLayerEffects(snapshot)?QSize(512,512):QSize(snapshot.size().width(),64)),[snapshot,path,ticket,jpeg,quality](const Scheduler::Cancellation &cancel)->QVariant{
        QSaveFile output(path);if(!output.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot open image output");writeRenderedImage(output,snapshot,jpeg?s("jpeg"):s("png"),quality,true,[cancel]{return cancel->load();});
        if(cancel->load()||!ticket.current())throw std::runtime_error("Export cancelled or superseded");if(!ticket.commit(output))throw std::runtime_error("Atomic image replacement failed");return true;
    },[this](const Scheduler::Result &result){statusBar()->showMessage(result.cancelled?QStringLiteral("已取消导出"):result.error.isEmpty()?QStringLiteral("导出完成"):result.error,10000);});
}
void MainWindow::exportArtboardProject(){if(!canvas())return;canvas()->finishText(true);const auto owner=canvas()->document()->id();const auto source=canvas()->document()->snapshot();const auto snapshot=artboardProject(source,source.activeId());const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出画板工程"),QStringLiteral("画板.ccompx"),s("Prism Photo Studio (*.ccompx)"));if(path.isEmpty())return;const auto ticket=ProjectStore::beginWrite(path);jobs_.submit(owner,QStringLiteral("导出画板工程"),8LL*1024*1024,[snapshot,path,ticket](const Scheduler::Cancellation &cancel)->QVariant{ProjectStore::save(path,snapshot,false,[cancel]{return cancel->load();},ticket);return true;},[this](const Scheduler::Result &result){if(!result.cancelled)statusBar()->showMessage(result.error.isEmpty()?QStringLiteral("画板工程已导出"):result.error,15000);});}
void MainWindow::editActive(const QString &label,const std::function<void(Layer &)> &change) {
    if (!canvas()) return; canvas()->document()->edit(label,[&](Snapshot &snapshot) { auto *layer = snapshot.find(snapshot.activeId()); if (!layer) throw std::runtime_error("Layer missing"); if (layerLocked(snapshot,*layer)) throw std::runtime_error("Layer or parent group is locked"); change(*layer); });
}
void MainWindow::editPixels(const QString &command){
    if(!canvas())return;auto *view=canvas();view->finishText(true);view->cancelGesture();const auto document=view->document();const auto owner=document->id();if(pixelJobs_.contains(owner)){statusBar()->showMessage(QStringLiteral("请先等待或停止当前像素操作。"),10000);return;}const auto defaults=layerDefaults_;const auto snapshot=document->snapshot();const auto revision=document->revision();const auto selection=view->selection;const auto color=view->color;const double opacity=view->opacity;const bool maskTarget=view->maskTarget;const auto pool=pool_;QPointer<CanvasView> target(view);auto result=std::make_shared<Snapshot>();
    const bool flatten=QStringList{s("rasterize"),s("mergeDown"),s("mergeVisible"),s("stampVisible")}.contains(command);
    qint64 reservation=flatten?flattenReservation(snapshot,command):pixelCommandReservation(snapshot,command,maskTarget);
    const auto *layer=snapshot.find(snapshot.activeId());if(command!=s("stampVisible")&&(!layer||layerLocked(snapshot,*layer)))throw std::runtime_error("Choose an unlocked layer and parent groups");
    const auto job=jobs_.submit(owner,QStringLiteral("像素和蒙版操作"),reservation,[snapshot,command,selection,color,opacity,maskTarget,pool,result,defaults,flatten](const Scheduler::Cancellation &cancel)->QVariant{if(flatten)*result=flattenLayers(snapshot,command,pool,[cancel]{return cancel->load();});else *result=pixelCommand(snapshot,command,selection,color,opacity,maskTarget,pool,[cancel]{return cancel->load();});if(command==s("addMask")||command==s("hideMask"))for(auto &layer:result->layers)if(!layer.mask.isNull()){const auto *before=snapshot.find(layer.id());if(before&&before->mask.isNull())layer.properties[s("mask")]=defaults.applyMask(layer.properties.value(s("mask")).toObject());}return true;},[this,target,owner,revision,result,command,active=snapshot.activeId()](const Scheduler::Result &outcome){
        pixelJobs_.remove(owner);if(!target||closingDocuments_.contains(owner)||outcome.cancelled)return;auto document=target->document();if(!outcome.error.isEmpty()){statusBar()->showMessage(outcome.error,15000);return;}if(document->revision()!=revision||document->inTransaction()){statusBar()->showMessage(QStringLiteral("操作期间文档已更改，请重试。"),10000);return;}
        if(command!=s("copySelection")&&command!=s("stampVisible")&&result->find(document->snapshot().activeId())){result->properties[s("activeId")]=document->snapshot().properties.value(s("activeId"));result->selectedLayers=document->snapshot().selectedLayers;for(auto i=result->selectedLayers.begin();i!=result->selectedLayers.end();)if(!result->find(*i))i=result->selectedLayers.erase(i);else ++i;}document->edit(command==s("stampVisible")?QStringLiteral("盖印可见图层"):QStringLiteral("像素和蒙版操作"),[&](Snapshot &state){state=*result;if(command==s("copySelection"))document->sessionSelection={};});if(document->snapshot().activeId()==active){if(command==s("addMask")||command==s("hideMask"))target->setMaskTarget(true);else if(command==s("applyMask")||command==s("deleteMask"))target->setMaskTarget(false);}if(command==s("copySelection")||command==s("mergeDown")||command==s("mergeVisible")||command==s("stampVisible"))target->setMaskTarget(false);refresh();
    });pixelJobs_.insert(owner,job);
}
void MainWindow::applyCrop(CanvasView *view,QRect rectangle){
    if(!view)return;if(rectangle.isEmpty())throw std::runtime_error("Draw a crop rectangle or select an area first");view->finishText(true);view->cancelGesture();view->document()->edit(QStringLiteral("裁剪画布"),[&](Snapshot &state){state=compositor::cropCanvas(state,rectangle);view->document()->sessionSelection={};});view->cropRectangle={};view->cancelSelection();view->fit();
}
void MainWindow::resizeCanvasDialog(bool image){
    if(!canvas())return;QPointer<CanvasView> view(canvas());view->finishText(true);view->cancelGesture();const auto snapshot=view->document()->snapshot();const auto owner=view->document()->id();GeometryDialog dialog(snapshot.size(),snapshot.properties.value(s("resolution")).toDouble(300),image,this);QPointer<GeometryDialog> modal(&dialog);auto operation=std::make_shared<quint64>(0);
    dialog.cancelWork=[this,operation]{if(*operation)jobs_.cancel(*operation);};
    dialog.apply=[this,view,modal,operation]{if(!view||!modal)return;try{const auto document=view->document();if(document->inTransaction())throw std::runtime_error("Finish the active edit before resizing");const auto source=document->snapshot();const auto target=modal->targetSize();const auto dpi=modal->resolution();const auto method=modal->method();const bool sampling=modal->resampling();if(sampling)planImageResize(source,target,dpi);const auto revision=document->revision();const auto owner=document->id();auto result=std::make_shared<Snapshot>();modal->setBusy(true);const auto displaySize=view->size();const bool prepareDisplay=sampling&&qint64(target.width())*target.height()>24LL*1024*1024;
        *operation=jobs_.submit(owner,QStringLiteral("调整图像大小"),(prepareDisplay?512LL:80LL)*1024*1024,[source,target,dpi,method,sampling,result,prepareDisplay,displaySize](const Scheduler::Cancellation &cancel)->QVariant{if(sampling)*result=compositor::resizeImage(source,target,dpi,method,[cancel]{return cancel->load();});else{*result=source;result->properties[s("resolution")]=dpi;validateMetadata(ProjectStore::metadata(*result));}if(prepareDisplay){const RenderCancellationScope scope([cancel]{return cancel->load();});for(const auto &layer:result->layers)if(layerIsRendered(*result,layer)){checkRenderCancellation();(void)nativeLayerSurface(layer,1);}const double scale=std::clamp(std::min((displaySize.width()-80.)/target.width(),(displaySize.height()-80.)/target.height()),.01,1.);(void)compositor::render(*result,QRect({},target),scale,true,false,true);}return true;},[this,view,modal,revision,owner,result,operation](const Scheduler::Result &outcome){*operation=0;if(!modal)return;if(outcome.cancelled){modal->complete(false,true);return;}if(!outcome.error.isEmpty()){modal->complete(false,false,outcome.error);return;}if(!view||closingDocuments_.contains(owner)){modal->complete(false,true);return;}auto document=view->document();if(document->revision()!=revision||document->inTransaction()){modal->complete(false,false,QStringLiteral("调整期间文档已更改，请重试。"));return;}try{document->edit(QStringLiteral("调整图像大小"),[&](Snapshot &state){const auto selected=state.selectedLayers;const auto active=state.activeId();state=*result;state.selectedLayers=selected;state.properties[s("activeId")]=active;document->sessionSelection={};});view->cancelSelection();view->fit();refresh();modal->complete(true,false);}catch(const std::exception &error){modal->complete(false,false,QString::fromUtf8(error.what()));}});
    }catch(const std::exception &error){modal->setBusy(false);modal->showError(QString::fromUtf8(error.what()));}};
    quint64 previewJob=0;try{qint64 reservation=32LL*1024*1024;for(const auto &layer:snapshot.layers){const auto &p=layer.properties;if(!layer.pixels.isNull()&&(p.value(s("rotation")).toDouble()!=0||p.value(s("skew")).toDouble()!=0||!p.value(s("filters")).toArray().isEmpty()))reservation=std::max(reservation,qint64(layer.pixels.width())*layer.pixels.height()*24+32LL*1024*1024);if(!layer.mask.isNull())reservation=std::max(reservation,qint64(layer.mask.width())*layer.mask.height()*8+32LL*1024*1024);}auto preview=std::make_shared<QImage>();previewJob=jobs_.submit(owner,QStringLiteral("尺寸预览"),reservation,[snapshot,preview](const Scheduler::Cancellation &cancel)->QVariant{if(cancel->load())return false;const RenderCancellationScope scope([cancel]{return cancel->load();});const auto size=snapshot.size();*preview=compositor::render(snapshot,QRect({},size),std::min(240./size.width(),240./size.height()),true,false,true);return true;},[modal,preview](const Scheduler::Result &outcome){if(!modal||outcome.cancelled)return;if(!outcome.error.isEmpty())modal->showError(outcome.error);else modal->setPreview(*preview);});}catch(const std::exception &error){dialog.showError(QString::fromUtf8(error.what()));}const auto cancelPreview=qScopeGuard([this,previewJob]{if(previewJob)jobs_.cancel(previewJob);});
    if((prepareLegacyDialog(dialog),dialog.exec())!=QDialog::Accepted||!view||image)return;const auto target=dialog.targetSize();const auto position=dialog.anchor();view->document()->edit(QStringLiteral("调整画布大小"),[&](Snapshot &state){state=compositor::resizeCanvas(state,target,position);view->document()->sessionSelection={};});view->cancelSelection();view->fit();
}
void MainWindow::addLayer(const QString &type) {
    if (!canvas()) return; QPointer<CanvasView> view(canvas()); const auto fillColor = view->color.name(); Layer layer{baseLayer(type,QStringLiteral("新图层")),{}, {}}; const auto size = view->document()->snapshot().size();
    if (type == s("raster")) layer.pixels = TiledImage(size.width(),size.height(),pool_);
    if (type == s("group")) { layer.properties[s("collapsed")] = false; layer.properties[s("blend")] = s("pass-through"); }
    if (type == s("shape")) {
        bool ok = false; const QStringList kinds{s("rect"),s("ellipse"),s("triangle"),s("polygon"),s("line")}; const auto kind = QInputDialog::getItem(this,QStringLiteral("形状"),QStringLiteral("形状类型"),kinds,0,false,&ok); if (!ok || !view) return;
        layer.properties[s("shape")] = QJsonObject{{s("kind"),kind},{s("width"),300},{s("height"),200},{s("fill"),fillColor},{s("stroke"),s("none")},{s("strokeWidth"),1},{s("dash"),s("solid")},{s("dashLength"),8},{s("dashGap"),4},{s("dashMetric"),s("visible")},{s("lineCap"),s("butt")},{s("sides"),6},{s("radii"),QJsonArray{0,0,0,0}},{s("linked"),true}};
    }
    if (type == s("fill")) { layer.properties[s("width")] = size.width(); layer.properties[s("height")] = size.height(); layer.properties[s("fill")] = QJsonObject{{s("kind"),s("solid")},{s("color"),fillColor},{s("color2"),s("#ffffff")},{s("angle"),0},{s("scale"),100},{s("pattern"),s("checker")}}; }
    layer.properties=layerDefaults_.apply(layer.properties);
    view->document()->edit(QStringLiteral("添加图层"),[&](Snapshot &snapshot) { snapshot.properties[s("activeId")] = layer.id(); snapshot.layers.push_back(std::move(layer)); });
}
void MainWindow::closeDocument(int index) {
    if(index<0)return;QPointer<CanvasView> view=dynamic_cast<CanvasView *>(tabs_->widget(index));if(!view)return;
    if(view->finishingRetouch()){quitAfterSave_=false;statusBar()->showMessage(QStringLiteral("正在提交修复笔画，请完成后再关闭。"),5000);return;}
    view->finishText(true);view->cancelGesture();const auto owner=view->document()->id();
    if(view->document()->dirty()){
        if(closeAfterSave_.contains(owner))return;
        const auto choice=QMessageBox::question(this,QStringLiteral("未保存的修改"),QStringLiteral("保存此文档的修改？"),QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel);
        if(!view)return;index=tabs_->indexOf(view);if(index<0)return;
        if(choice==QMessageBox::Cancel){quitAfterSave_=false;return;}
        if(choice==QMessageBox::Save){tabs_->setCurrentIndex(index);closeAfterSave_.insert(owner);try{if(!save()){closeAfterSave_.remove(owner);quitAfterSave_=false;}}catch(const std::exception &e){closeAfterSave_.remove(owner);quitAfterSave_=false;RuntimeDiagnostics::record("error","save.failed",QString::fromUtf8(e.what()));QMessageBox::warning(this,QStringLiteral("保存失败"),QString::fromUtf8(e.what()));}return;}
    }
    closeAfterSave_.remove(owner);closingDocuments_.insert(owner);diskVersions_.remove(owner);importQueue_.remove(owner);jobs_.cancelOwner(owner);recovery_->discardOwned(owner);
    if(recoveredSources_.contains(owner))recovery_->releaseRecovered(recoveredSources_.take(owner),true);
    smartSessions_.remove(owner);defaultsSeen_.remove(owner);tabs_->removeTab(index);view->deleteLater();if(tabs_->count()==0)clearEffectCache();refresh();
}
void MainWindow::checkpoint(){
    for(int i=0;i<tabs_->count();++i){auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i));if(!view)continue;auto document=view->document();const auto owner=document->id();
        if(!view->property("firstFrameVisual").isValid()||view->property("initializingPreview").toBool()||!document->dirty()||document->inTransaction()||checkpointPending_.contains(owner)||checkpointRevision_.value(owner,quint64(-1))==document->revision())continue;
        const auto snapshot=document->snapshot();const auto revision=document->revision(),epoch=recovery_->epoch(owner);auto recovery=recovery_;checkpointPending_.insert(owner);
        try{jobs_.submit(owner,QStringLiteral("自动恢复检查点"),8LL*1024*1024,[owner,snapshot,epoch,recovery](const Scheduler::Cancellation &cancel)->QVariant{recovery->checkpoint(owner,snapshot,epoch,[cancel]{return cancel->load();});return true;},[this,owner,revision](const Scheduler::Result &result){checkpointPending_.remove(owner);if(result.error.isEmpty()&&result.value.toBool()){checkpointRevision_[owner]=revision;if(recoveredSources_.contains(owner)&&recoveredSources_.value(owner).unrankedSlot<0)recovery_->releaseRecovered(recoveredSources_.take(owner),true);}else if(!result.cancelled)statusBar()->showMessage(QStringLiteral("自动恢复未完成：")+result.error,15000);},Scheduler::Priority::Background);}
        catch(const std::exception &error){RuntimeDiagnostics::record("error","recovery.checkpoint_failed",QString::fromUtf8(error.what()));checkpointPending_.remove(owner);statusBar()->showMessage(QString::fromUtf8(error.what()),15000);}
    }
}
void MainWindow::offerRecovery(){
    const auto candidates=recovery_->candidates();if(candidates.empty())return;
    const auto answer=QMessageBox::question(this,QStringLiteral("发现自动恢复项目"),QStringLiteral("发现 %1 个可恢复副本，是否恢复？原项目文件会保留。").arg(candidates.size()),QMessageBox::Yes|QMessageBox::No,QMessageBox::Yes);
    if(answer!=QMessageBox::Yes)return;
    for(const auto &candidate:candidates)run([&]{auto snapshot=recovery_->recover(candidate,pool_);addDocument(std::move(snapshot),true,{},candidate.unrankedSlot>=0?candidate.name:QString());recoveredSources_[canvas()->document()->id()]=candidate;if(candidate.previousGeneration)statusBar()->showMessage(QStringLiteral("已回退到可校验的恢复代，请检查最近修改。"),15000);});
}
void MainWindow::showHelp(){
    QDialog dialog(this);dialog.setObjectName(s("help-dialog"));dialog.setWindowTitle(QStringLiteral("使用说明与快捷键"));dialog.resize(660,650);auto *layout=new QVBoxLayout(&dialog);
    auto *intro=new QLabel(QStringLiteral("Prism Photo Studio\n\n单击创建点文字，拖动创建段落文字；Ctrl+Enter 完成编辑，Esc 取消。空格拖动画布，滚轮上下滚动，Alt + 滚轮缩放；Alt 暂停吸附。画笔与橡皮擦可编辑图层或蒙版。双击图层名称可重命名。"),&dialog);intro->setWordWrap(true);layout->addWidget(intro);
    auto *table=new QTableWidget(&dialog);table->setObjectName(s("shortcut-table"));table->setColumnCount(2);table->setHorizontalHeaderLabels({QStringLiteral("操作"),QStringLiteral("快捷键")});table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->verticalHeader()->hide();table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    auto actions=findChildren<QAction *>();std::stable_sort(actions.begin(),actions.end(),[](const QAction *a,const QAction *b){return a->text().localeAwareCompare(b->text())<0;});for(const auto *item:actions)if(!item->shortcut().isEmpty()&&!item->text().isEmpty()){const int row=table->rowCount();table->insertRow(row);table->setItem(row,0,new QTableWidgetItem(item->text()));table->item(row,0)->setData(Qt::UserRole,item->objectName());table->setItem(row,1,new QTableWidgetItem(item->shortcut().toString(QKeySequence::NativeText)));}layout->addWidget(table);
    auto *formats=new QLabel(QStringLiteral("项目默认保存为 .ccompx，可读取旧 .ccomp 并显式导出 v15。支持 PNG、JPEG 及 8 位 RGB/CMYK PSD 交换；PSD 兼容报告（窗口菜单按需查看）会列出需要处理的内容。不支持 .comp、PSB、16/32 位 PSD 或 RAW。"),&dialog);formats->setWordWrap(true);layout->addWidget(formats);auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close,&dialog);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);layout->addWidget(buttons);(prepareLegacyDialog(dialog),dialog.exec());
}
void MainWindow::closeEvent(QCloseEvent *event) {
    saveSettings();
    quitAfterSave_=true;while (tabs_->count()) { const int count = tabs_->count(); closeDocument(count-1); if (tabs_->count() == count) { event->ignore(); return; } } event->accept();
}
}
