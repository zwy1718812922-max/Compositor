#pragma once
#include "raster/brush-profile.h"
#include "pressure-devices.h"
#include <QWidget>
#include <QSettings>
#include <QListWidget>
#include <QComboBox>
#include <QLineEdit>
#include <QLabel>
#include <QPointer>
#include <functional>
namespace compositor {
class CanvasView;
class PressureFeedback;
class BrushLibrary:public QWidget {
public:
    explicit BrushLibrary(QSettings *settings,QWidget *parent=nullptr);
    void sync(CanvasView *view);
    void initialize(CanvasView *view);
    void editCurrent();
    void selectBrush(const QString &id);
    BrushProfile current()const;
    void storeCurrent(const BrushProfile &profile);
    void importBrushes();
    void importBrushPaths(const QStringList &paths);
    int addImportedProfiles(const std::vector<BrushProfile> &profiles);
    PressureDevices pressureDevices()const{return devices_;}
    void setPressureDevices(PressureDevices devices);
    std::function<void()> changed;
private:
    QSettings *settings_;
    QPointer<CanvasView> canvas_;
    PressureDevices devices_;
    std::vector<BrushProfile> profiles_;
    QString currentId_,mode_=QStringLiteral("brush");
    QStringList favorites_,recent_;
    QListWidget *list_;
    QComboBox *category_;
    QLineEdit *search_;
    QLabel *count_;
    PressureFeedback *feedback_;
    QHash<QString,QImage> previews_;
    bool rebuilding_=false;
    bool applying_=false;
    void rebuild();
    void queuePreviews();
    void apply();
    void persist();
    void menu(QPoint position);
};
}
