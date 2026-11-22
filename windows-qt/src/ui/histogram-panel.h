#pragma once
#include "domain/document.h"
#include "jobs/scheduler.h"
#include <QImage>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <array>
#include <memory>

class QComboBox;
class QLabel;

namespace compositor {
struct HistogramData {
    std::array<quint32,256> lum{};
    std::array<quint32,256> red{};
    std::array<quint32,256> green{};
    std::array<quint32,256> blue{};
    quint64 sampledPixels=0;
    quint64 rgbShadowClip=0;
    quint64 rgbHighlightClip=0;
    double mean(const QString &channel)const;
    double stdDev(const QString &channel)const;
    int median(const QString &channel)const;
    double shadowClipPercent(const QString &channel)const;
    double highlightClipPercent(const QString &channel)const;
};
HistogramData computeHistogram(const QImage &image);

class HistogramPanel final : public QWidget {
    Q_OBJECT
public:
    explicit HistogramPanel(Scheduler *scheduler,QWidget *parent=nullptr);
    ~HistogramPanel()override;
    void setDocument(std::shared_ptr<Document> document);
    void scheduleRefresh(bool immediate=false);
    void shutdown();
    const HistogramData &data()const{return data_;}
    QString channel()const;
protected:
    void showEvent(QShowEvent *event)override;
private:
    class GraphWidget;
    void startComputation();
    void updateReadout();
    QPointer<Scheduler> scheduler_;
    std::shared_ptr<Document> document_;
    QString lastDocumentId_;
    quint64 lastVisual_=0;
    quint64 serial_=0;
    quint64 job_=0;
    bool dirty_=true;
    HistogramData data_;
    QTimer debounce_;
    QComboBox *channel_=nullptr;
    GraphWidget *graph_=nullptr;
    QLabel *stats_=nullptr;
    QLabel *clipLabel_=nullptr;
};
}
