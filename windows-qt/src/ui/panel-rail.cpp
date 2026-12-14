#include "dock-activation.h"
#include "main-window.h"
#include "layer-inspector.h"
#include "editor-icons.h"
#include "render/color-sampler.h"
#include "render/compositor.h"
#include <QEvent>
#include <cmath>
#include <QAction>
#include <QDockWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QMenuBar>
#include <QSignalBlocker>
#include <QFrame>
#include <QStatusBar>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
class InformationVisibility final : public QObject {
public:
    explicit InformationVisibility(QObject *parent):QObject(parent){}
    std::function<void()> refresh;
    bool eventFilter(QObject *,QEvent *event)override{
        if(event->type()==QEvent::Show||event->type()==QEvent::Hide)QTimer::singleShot(0,this,refresh);
        return false;
    }
};
void MainWindow::setupPanelRail(){
    auto *properties=findChild<QDockWidget *>(s("properties-dock"));
    auto *history=new QDockWidget(QStringLiteral("历史记录"),this);history->setObjectName(s("history-dock"));history->setProperty("railAuxiliary",true);auto *entries=new QListWidget(history);entries->setObjectName(s("history-list"));history->setWidget(entries);addDockWidget(Qt::RightDockWidgetArea,history);tabifyDockWidget(properties,history);history->hide();connect(entries,&QListWidget::itemClicked,this,[this,entries](QListWidgetItem *item){if(!canvas())return;auto document=canvas()->document();if(document->inTransaction())return;const int target=entries->row(item);while(document->historyPosition()>target)if(!document->undo())break;while(document->historyPosition()<target)if(!document->redo())break;refresh();});
    auto *information=new QDockWidget(QStringLiteral("信息"),this);information->setObjectName(s("information-dock"));information->setProperty("railAuxiliary",true);auto *label=new QLabel(information);label->setObjectName(s("document-information"));label->setWordWrap(true);label->setAlignment(Qt::AlignTop|Qt::AlignLeft);label->setMargin(10);label->setTextInteractionFlags(Qt::TextSelectableByMouse);information->setWidget(label);addDockWidget(Qt::RightDockWidgetArea,information);tabifyDockWidget(properties,information);information->hide();
    auto *visibility=new InformationVisibility(this);
    visibility->refresh=[this]{refreshPanelRail();};
    label->installEventFilter(visibility);

}
void MainWindow::refreshPanelRail(){
    auto *view=canvas();for(const auto &name:{s("character-inspector"),s("paragraph-inspector")})if(auto *editor=dynamic_cast<LayerInspector *>(findChild<QWidget *>(name)))editor->setDocument(view?view->document():nullptr);if(auto *label=findChild<QLabel *>(s("document-information"))){if(!view)label->setText(QStringLiteral("没有打开的文档"));else{const auto &snapshot=view->document()->snapshot();const auto *layer=snapshot.find(snapshot.activeId());QString text=QStringLiteral("%1\n\n画布　%2 × %3 像素\n分辨率　%4 像素/英寸\n颜色　%5 · 8 位/通道\n图层　%6\n\n当前图层　%7\n\n%8").arg(view->document()->displayName()).arg(snapshot.size().width()).arg(snapshot.size().height()).arg(snapshot.properties.value(s("resolution")).toDouble(300)).arg(snapshot.properties.value(s("colorMode")).toString(s("RGB"))).arg(snapshot.layers.size()).arg(layer?layer->properties.value(s("name")).toString():QString()).arg(view->document()->path().isEmpty()?QStringLiteral("尚未保存"):view->document()->path());
        if(view->measureActive){
            const double dx=view->measureEnd.x()-view->measureStart.x(),dy=view->measureEnd.y()-view->measureStart.y();
            const double dist=std::hypot(dx,dy);
            const double ang=std::atan2(dy,dx)*180./3.14159265358979323846;
            text+=QStringLiteral("\n\n标尺测量\nD %1 px  ∠ %2°\nΔX %3  ΔY %4").arg(dist,0,'f',1).arg(ang,0,'f',1).arg(dx,0,'f',1).arg(dy,0,'f',1);
        }
        const auto points=view->colorSamplers;
        const auto visual=view->document()->visualRevision();
        const int size=view->sampleSize;
        const bool visible=label->isVisible()&&!points.isEmpty();
        if(!visible||view->sampledPins_!=points||view->sampledVisual_!=visual||view->sampledSize_!=size){
            if(view->pinJob_){++view->pinSerial_;jobs_.cancel(view->pinJob_);view->pinJob_=0;}
            view->sampledPins_=points;view->sampledVisual_=visual;view->sampledSize_=size;
            view->sampledColors_.clear();
        }
        if(visible&&view->sampledColors_.isEmpty()&&!view->pinJob_){
            const auto serial=++view->pinSerial_;
            const QPointer<CanvasView> owner(view);
            auto result=std::make_shared<QList<QColor>>();
            try{
                view->pinJob_=jobs_.submit(view->document()->id(),QStringLiteral("信息面板取样"),renderReservation(snapshot),
                    [snapshot,points,size,result,pool=pool_](const Scheduler::Cancellation &cancel)->QVariant{
                        for(const auto &point:points){
                            if(cancel->load())return false;
                            result->append(sampleDocumentColor(snapshot,point,size,s("visible"),false,[cancel]{return cancel->load();},pool).color);
                        }
                        return true;
                    },[this,owner,serial,visual,size,points,result](const Scheduler::Result &outcome){
                        if(!owner||serial!=owner->pinSerial_)return;
                        owner->pinJob_=0;
                        if(outcome.cancelled||owner->document()->visualRevision()!=visual||owner->colorSamplers!=points||owner->sampleSize!=size)return;
                        if(outcome.error.isEmpty())owner->sampledColors_=*result;
                        else owner->sampledColors_=QList<QColor>(points.size());
                        if(canvas()==owner)refreshPanelRail();
                    },Scheduler::Priority::Background);
            }catch(const std::exception &){
                if(!view->property("pinRetry").toBool()){
                    view->setProperty("pinRetry",true);
                    QTimer::singleShot(250,this,[this,owner]{
                        if(!owner)return;
                        owner->setProperty("pinRetry",false);
                        if(canvas()==owner)refreshPanelRail();
                    });
                }
            }
        }
        if(visible){
            text+=QStringLiteral("\n\n颜色取样点");
            for(int i=0;i<view->colorSamplers.size();++i){
                const QPointF pt=view->colorSamplers[i];
                if(i>=view->sampledColors_.size()){text+=QStringLiteral("\n#%1  取样中…").arg(i+1);continue;}
                const auto color=view->sampledColors_.at(i);
                if(color.isValid()){
                    int h=0,sat=0,lum=0;color.getHsl(&h,&sat,&lum);
                    text+=QStringLiteral("\n#%1 (%2,%3)  RGB %4,%5,%6  HSL %7°,%8%,%9%  %10").arg(i+1).arg(qRound(pt.x())).arg(qRound(pt.y())).arg(color.red()).arg(color.green()).arg(color.blue()).arg(std::max(0,h)).arg(qRound(sat*100./255.)).arg(qRound(lum*100./255.)).arg(color.name());
                }else{
                    text+=QStringLiteral("\n#%1 (%2,%3)  透明/越界").arg(i+1).arg(qRound(pt.x())).arg(qRound(pt.y()));
                }
            }
        }
        label->setText(text);
    }}
    if(auto *list=findChild<QListWidget *>(s("history-list"))){const QSignalBlocker guard(list);list->clear();if(view){const auto document=view->document();list->addItems(document->historyLabels());list->setCurrentRow(document->historyPosition());list->setEnabled(!document->inTransaction());}else list->setEnabled(false);}
}
}
