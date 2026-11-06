#pragma once
#include <DockManager.h>
#include <QJsonArray>
#include <QPointer>
#include <QTimer>

class QSettings;
class QMenu;
class QMainWindow;
class QSplitter;
namespace ads { class CAutoHideDockContainer; }
namespace compositor {
class PanelWorkspace final : public ads::CDockManager {
    Q_OBJECT
public:
    PanelWorkspace(QMainWindow *window, QSettings *settings);
    ads::CDockWidget *addPanel(const QString &id, const QString &title, const QIcon &icon, QWidget *content);
    void initialize(QMenu *menu);
    void showPanel(const QString &id);
    void resetLayout();
    void saveCurrent();
    void setHomeMode(bool home);
    QByteArray layoutState() const;
    bool restoreLayout(const QByteArray &state);
    void toggleColumn(ads::SideBarLocation side);
    void expandPanelGroup(const QString &id);
    void recoverFloatingWindows();
    void togglePanels(bool includeTools=false);
protected:
    bool eventFilter(QObject *object, QEvent *event) override;
private:
    void decorate();
    void decorateArea(ads::CDockAreaWidget *area);
    void rememberGroup(ads::CDockAreaWidget *area);
    void positionRail();
    void collapseOtherAutoHide(ads::CAutoHideDockContainer *automatic);
    void scheduleSave();
    void updateWorkspaceMenu();
    void restoreExpandedPanels();
    void restorePanelSize(ads::CDockWidget *dock,QSize size);
    QSettings *settings_;
    QMenu *workspaceMenu_=nullptr;
    QTimer saveTimer_, decorateTimer_;
    QJsonArray collapsedGroups_;
    QHash<int,int> railWidths_;
    QPointer<QWidget> resizingRail_;
    QPoint resizeStart_;
    int resizeWidth_=0;
    QPointer<QSplitter> resizingColumn_;
    QList<int> columnStartSizes_;
    bool compactInitialColumn_=false;
    bool restoring_=false, ready_=false;
    bool positioning_=false,homeMode_=false;
    QList<QPointer<ads::CDockWidget>> homeFloatingDocks_;
    QPointer<QSplitter> railSplitter_;
    QByteArray hiddenLayout_, homeLayout_, restoredLayout_;
    QJsonArray expandedPanels_;
    QHash<QString,QSize> panelSizes_;
    QList<QPointer<QWidget>> hiddenTools_;
    QString currentWorkspace_;
};
}
