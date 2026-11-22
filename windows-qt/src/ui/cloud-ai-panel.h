#pragma once
#include "canvas-view.h"
#include "domain/cloud-ai-commands.h"
#include "platform/cloud-ai.h"
#include <QSettings>
#include <QThreadPool>
class QCheckBox;class QComboBox;class QFutureWatcherBase;class QLabel;class QListWidget;class QPlainTextEdit;class QPushButton;class QSpinBox;
namespace compositor {
struct CloudAiBackend {
    std::function<QByteArray(const QString &)> credential=readCloudAiCredential;
    std::function<QByteArray(const CloudAiConfig &,const QByteArray &,const CloudAiRequest &,const std::function<bool()> &)> generate=[](const CloudAiConfig &c,const QByteArray &key,const CloudAiRequest &r,const std::function<bool()> &cancelled){return generateCloudAi(c,key,r,cancelled);};
};
class CloudAiPanel : public QWidget {
public:
    CloudAiPanel(QSettings *settings,Scheduler *scheduler,std::shared_ptr<PagePool> pool,QWidget *parent=nullptr,std::shared_ptr<CloudAiBackend> backend=std::make_shared<CloudAiBackend>());
    ~CloudAiPanel() override;
    void refreshTarget(CanvasView *view);
    void reloadConfig();
    void shutdown();
    bool busy()const{return busy_;}
    std::function<void()> configure,changed;
    std::function<void(TiledImage)> openResult;
private:
    struct Task;
    QSettings *settings_;Scheduler *scheduler_;std::shared_ptr<PagePool> pool_;
    std::shared_ptr<CloudAiBackend> backend_;
    QThreadPool networkPool_;
    QPointer<QFutureWatcherBase> networkWatcher_;
    QPointer<CanvasView> view_;QComboBox *provider_,*model_,*mode_,*promptHistory_=nullptr,*size_,*aspect_,*quality_,*complexity_,*background_;QLabel *scope_,*status_,*qualityLabel_,*complexityLabel_,*backgroundLabel_,*backgroundHint_,*optionHint_,*sizeHint_;QPlainTextEdit *prompt_;QPushButton *generate_,*cancel_,*recover_,*discard_,*paintRegion_=nullptr;
    QWidget *outpaintBox_=nullptr,*refBox_=nullptr;QSpinBox *outpaintLeft_=nullptr,*outpaintTop_=nullptr,*outpaintRight_=nullptr,*outpaintBottom_=nullptr;QCheckBox *outpaintExpandCanvas_=nullptr;
    QListWidget *refLayers_=nullptr;QLabel *refHint_=nullptr;QStringList checkedRefIds_;
    quint64 job_=0;bool busy_=false,stopping_=false;std::shared_ptr<Task> task_;
    void start();
    void startNetwork(const std::shared_ptr<Task> &task,const CloudAiConfig &config,std::shared_ptr<QByteArray> sharedKey);
    void startDecode(const std::shared_ptr<Task> &task,QByteArray bytes);
    void finish(const std::shared_ptr<Task> &task);void setBusy(bool busy);
    CloudAiConfig selectedConfig()const;
    CloudAiOutpaintMargins outpaintMargins()const;
    QSize selectedSize()const;
    void refreshReferenceLayers();
    QStringList selectedReferenceLayerIds()const;
    void exitPaintRegion(CanvasView *view=nullptr);
    void reloadPromptHistory();void recordPromptHistory(const QString &prompt);
    void updateModelOptions();void saveOptions();
};
}
