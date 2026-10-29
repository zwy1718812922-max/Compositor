#pragma once
#include "raster/brush-profile.h"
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
    std::function<void()> changed;
private:
    QSettings *settings_;
    QPointer<CanvasView> canvas_;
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
    void rebuild();
    void queuePreviews();
    void apply();
    void persist();
    void menu(QPoint position);
};
}
