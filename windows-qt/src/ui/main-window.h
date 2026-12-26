#pragma once
#include "canvas-view.h"
#include "domain/layer-commands.h"
#include "domain/layer-defaults.h"
#include "jobs/scheduler.h"
#include "persistence/recovery-store.h"
#include "automation/service.h"
#include "automation/pipe.h"
#include "layer-inspector.h"
#include "interop/image-import.h"
#include <QMainWindow>
#include <QTabWidget>
#include <QTreeWidget>
#include <QDoubleSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QSet>
#include <QLabel>
#include <QSettings>
#include <QMenu>

namespace compositor {
struct PsdExportIssue;
class PanelWorkspace;
class BrushLibrary;
class AdjustmentPanel;
class CloudAiPanel;
class HistogramPanel;
class NavigatorPanel;
class MainWindow : public QMainWindow {
public:
    explicit MainWindow(QWidget *parent = nullptr,const QString &profile = {});
    ~MainWindow() override;
    CanvasView *canvas() const;
    template<class T> T findChild(QAnyStringView name={},Qt::FindChildOptions options=Qt::FindChildrenRecursively)const{
        if(auto found=QMainWindow::findChild<T>(name,options))return found;
        for(auto *root:panelContentRoots())if(auto found=root->findChild<T>(name,options))return found;
        return nullptr;
    }
    void addDocument(Snapshot snapshot, bool dirty = true, const QString &path = {},const QString &displayName={});
    void openPath(const QString &path,const QByteArray &sourceProfile={});
    void importImagePaths(const QStringList &paths,CanvasView *target=nullptr);
    struct ImageClipboard {std::function<QImage()> read;std::function<void(const QImage &)> write;};
    ImageClipboard imageClipboard;
    void refresh();
    QStringList userSwatches()const;
    void addUserSwatch(QColor color);
    void rememberChosenColor(QColor color,const QString &role={});
    QColor lastUsedColor()const{return lastColor_.isValid()?lastColor_:QColor(QStringLiteral("#7aa2ff"));}
    QColor lastTextColor()const{return lastTextColor_.isValid()?lastTextColor_:lastUsedColor();}
    void run(const std::function<void()> &action);
private:
    std::shared_ptr<PagePool> pool_ = std::make_shared<PagePool>();
    QTabWidget *tabs_ = nullptr;
    QTreeWidget *layers_ = nullptr;
    LayerInspector *inspector_=nullptr;
    QPointer<QWidget> toolProperties_;
    void refreshToolProperties();
    LayerInspector *maskInspector_=nullptr;
    QByteArray defaultLayout_;
    PanelWorkspace *panelWorkspace_=nullptr;
    BrushLibrary *brushLibrary_=nullptr;
    AdjustmentPanel *adjustmentPanel_=nullptr;
    CloudAiPanel *cloudAiPanel_=nullptr;
    HistogramPanel *histogramPanel_=nullptr;
    NavigatorPanel *navigatorPanel_=nullptr;
    bool gridVisible_=false;
    int gridSpacing_=64,gridSubdivisions_=4;
    QList<QWidget *> panelContentRoots()const;
    void setupPanelDocking();
    void showPanel(const QString &name);
    QString shownMaskTarget_;
    void setupColorSampling();
    void refreshColorSampling();
    void rebuildUserSwatches();
    void restoreFamiliarWorkspace();
    void setupReferenceWorkspace();
    void refreshReferenceWorkspace();
    void alignReferenceLayers(int operation);
    void refreshViewportStatus();
    void constrainWorkspace();
    void setupWorkspaceWelcome();
    void setHomeVisible(bool visible);
    bool homeVisible_=false;
    QPointer<QWidget> welcome_;
    QList<QPointer<QWidget>> homeHiddenChrome_;
    QStringList homeRecentPaths_;
    void refreshWorkspaceWelcome(bool showHome = false);
    void refreshFamiliarWorkspace();
    void setupWorkspacePanels();
    void refreshWorkspacePanels();
    bool refreshing_ = false;
    bool snappingEnabled_=true,showTransform_=true;
    std::unique_ptr<QSettings> settings_;
    LayerStyleClipboard copiedLayerStyle_;
    LayerDefaults layerDefaults_;
    QColor lastColor_,lastTextColor_;
    QHash<QString,QPair<quint64,QString>> defaultsSeen_;
    void rememberLayerDefaults();
    void resetLayerDefaults();
    void setCurveDefaults(const QJsonObject &shape);
    void setupCurveAppearance();
    void refreshCurveAppearance();
    void setupShapeOptions();
    void refreshShapeOptions();
    QStringList shapeToolTargets()const;
    QJsonObject shapeToolSettings()const;
    void changeShapeOptions(const std::function<void(QJsonObject &)> &change);
    void editShapeToolFill();
    void editToolStroke(bool curve);
    void createParameterLayer(const QString &type,const QString &kind,bool inlineEditor=false);
    QString shapeOptionsOwner_,shapeOptionsLayer_;
    bool shapeFresh_=false,shapeProportion_=false;
    QColor workspaceBackground_=QColor(QStringLiteral("#262626"));
    int checkerSize_=16,historySteps_=25,recentLimit_=20;
    void preferencesDialog(bool aiServices=false);
    void cacheManager();
    void studioMenu(QMenu *menu);
    void studioCommand(const QString &key);
    void studioSetup();
    void studioAutomation(const QString &key);
    void studioDesign(const QString &key);
    void studioVectors(const QString &key);
    void productionMenu(QMenu *file);
    void productionCommand(const QString &command);
    void aiQueue();
    void printDelivery();
    QString studioPath(const QString &name) const;
    void showHelp();
    void saveSettings();
    QMenu *recentMenu_=nullptr;
    void rememberRecent(const QString &path,std::optional<Snapshot> explicitState={});
    void refreshRecents();
    QLabel *documentStatus_=nullptr;
    std::unique_ptr<QTemporaryDir> ephemeralProfile_;
    std::shared_ptr<RecoveryStore> recovery_;
    Scheduler jobs_{this};
    QTimer recoveryTimer_;
    QHash<QString,quint64> checkpointRevision_;
    QSet<QString> checkpointPending_,closingDocuments_;
    QHash<QString,QByteArray> diskVersions_;
    QSet<QString> pendingSavePaths_;
    QSet<QString> closeAfterSave_;
    bool quitAfterSave_=false;
    QHash<QString,quint64> pixelJobs_;
    struct ClipboardTransfer;
    std::shared_ptr<ClipboardTransfer> clipboardPending_;
    quint64 clipboardSerial_=0;
    struct ImportRequest {QPointer<CanvasView> target;std::vector<ImageSource> sources;};
    QHash<QString,std::deque<ImportRequest>> importQueue_;
    QSet<QString> importBusy_;
    QHash<QString,RecoveryStore::Candidate> recoveredSources_;
    std::unique_ptr<AutomationService> automation_;
    std::unique_ptr<AutomationPipe> automationPipe_;
    QAction *action(const QString &name,const QString &label,const QKeySequence &shortcut,const std::function<void()> &callback);
    void newDocument();
    void open();
    bool save(bool saveAs = false);
    void exportImage(bool boardOnly=false);
    void exportDialog();
    void batchExportDialog();
    void setupLayerThumbnails();
    void setupPanelRail();
    void refreshPanelRail();
    void refreshLayerThumbnails();
    void setupTextToolOptions();
    void refreshTextToolOptions();
    void changeTextToolProperty(const QString &key,const QJsonValue &value);
    QHash<QString,QIcon> layerThumbnails_;
    QSet<QString> pendingThumbnails_;
    bool thumbnailsRefreshing_=false;
    void exportArtboardProject();
    bool confirmPsdExportIssues(const Snapshot &source,const std::vector<PsdExportIssue> &issues,const QString &owner);
    void exportPsd(bool boardOnly=false);
    void importImage();
    void importSources(std::vector<ImageSource> sources,CanvasView *target);
    void finishImport(const QString &owner);
    qint64 queuedImportBytes(const std::vector<ImageSource> &additional)const;
    void pasteImage();
    void copyMerged();
    void addLayer(const QString &type);
    void editActive(const QString &label,const std::function<void(Layer &)> &change);
    void editPixels(const QString &command);
    void editSmartObject();
    void replaceSmartObjectFile();
    bool saveSmartObject();
    struct SmartSession {std::weak_ptr<Document> parent;QString layerId;QByteArray sourceHash;};
    QHash<QString,SmartSession> smartSessions_;
    void resizeCanvasDialog(bool image=false);
    void editFilterStack(const QString &kind={});
    void subjectDialog(bool selectionOutput=false,QRect region={},bool autoRun=false);
    void curveOperation(bool connect);
    void curveCoordinates(bool append);
    void applyCrop(CanvasView *view,QRect rectangle);
    void closeDocument(int index);
    void checkpoint();
    void offerRecovery();
protected:
    bool eventFilter(QObject *,QEvent *) override;
    void showEvent(QShowEvent *) override;
    void changeEvent(QEvent *) override;
    void closeEvent(QCloseEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
};
}
