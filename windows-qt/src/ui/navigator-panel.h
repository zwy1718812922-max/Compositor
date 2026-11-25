#pragma once
#include "canvas-view.h"
#include "jobs/scheduler.h"
#include <QImage>
#include <QPointer>
#include <QTimer>
#include <QWidget>

class QLabel;
class QPushButton;
class QSlider;

namespace compositor {
class NavigatorPanel final : public QWidget {
    Q_OBJECT
public:
    explicit NavigatorPanel(Scheduler *scheduler,QWidget *parent=nullptr);
    ~NavigatorPanel()override;
    void setCanvas(CanvasView *view);
    void refreshViewport();
    void scheduleThumbnail(bool immediate=false);
    void shutdown();
    QImage thumbnail()const{return thumbnail_;}
protected:
    void showEvent(QShowEvent *event)override;
private:
    class PreviewWidget;
    void startThumbnailJob();
    void syncZoomControls();
    QPointer<Scheduler> scheduler_;
    QPointer<CanvasView> view_;
    QString lastDocId_;
    quint64 lastVisual_=0;
    quint64 serial_=0,job_=0;
    bool dirty_=true;
    QImage thumbnail_;
    QSize docSize_;
    QTimer debounce_;
    PreviewWidget *preview_=nullptr;
    QSlider *zoomSlider_=nullptr;
    QLabel *zoomLabel_=nullptr;
    QPushButton *fitBtn_=nullptr,*actualBtn_=nullptr,*zoomOutBtn_=nullptr,*zoomInBtn_=nullptr;
};
}
