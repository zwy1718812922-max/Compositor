#include "navigator-panel.h"
#include "render/cancellation.h"
#include "render/compositor.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace compositor {
namespace {
QString s(const char *v){return QString::fromLatin1(v);}
// Logarithmic slider mapping: [0, 1000] <-> [0.05, 16.0]
int zoomToSlider(double zoom){
    const double z=std::clamp(zoom,0.05,16.);
    const double t=(std::log(z)-std::log(0.05))/(std::log(16.)-std::log(0.05));
    return std::clamp(qRound(t*1000.),0,1000);
}
double sliderToZoom(int val){
    const double t=std::clamp(val,0,1000)/1000.;
    return std::exp(std::log(0.05)+t*(std::log(16.)-std::log(0.05)));
}
}

class NavigatorPanel::PreviewWidget final : public QWidget {
public:
    explicit PreviewWidget(QWidget *parent=nullptr):QWidget(parent){
        setObjectName(s("navigator-preview"));
        setMinimumHeight(140);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        setCursor(Qt::OpenHandCursor);
    }
    void setState(const QImage &thumb,QSize docSize,QRectF visibleDoc){
        thumb_=thumb;docSize_=docSize;visibleDoc_=visibleDoc;update();
    }
    std::function<void(QPointF)> navigateTo;
protected:
    QRectF thumbRect()const{
        if(!docSize_.isValid()||docSize_.isEmpty())return {};
        const QSizeF area=rect().adjusted(8,8,-8,-8).size();
        const double sc=std::min(area.width()/docSize_.width(),area.height()/docSize_.height());
        const QSizeF drawn(docSize_.width()*sc,docSize_.height()*sc);
        return QRectF((width()-drawn.width())/2.,(height()-drawn.height())/2.,drawn.width(),drawn.height());
    }
    void panFrom(QPointF pos){
        if(!navigateTo||!docSize_.isValid()||docSize_.isEmpty())return;
        const QRectF r=thumbRect();
        if(r.isEmpty())return;
        const double nx=std::clamp((pos.x()-r.left())/r.width(),0.,1.);
        const double ny=std::clamp((pos.y()-r.top())/r.height(),0.,1.);
        navigateTo(QPointF(nx*docSize_.width(),ny*docSize_.height()));
    }
    void mousePressEvent(QMouseEvent *event)override{
        if(event->button()==Qt::LeftButton){dragging_=true;setCursor(Qt::ClosedHandCursor);panFrom(event->position());event->accept();return;}
        QWidget::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent *event)override{
        if(dragging_){panFrom(event->position());event->accept();return;}
        QWidget::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event)override{
        if(event->button()==Qt::LeftButton&&dragging_){dragging_=false;setCursor(Qt::OpenHandCursor);event->accept();return;}
        QWidget::mouseReleaseEvent(event);
    }
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);
        p.fillRect(rect(),QColor(s("#25272b")));
        const QRectF r=thumbRect();
        if(r.isEmpty()){
            p.setPen(QColor(s("#9aa0ac")));
            p.drawText(rect(),Qt::AlignCenter,QStringLiteral("无打开文档"));
            return;
        }
        QPixmap checker(12,12);checker.fill(QColor(235,235,235));
        {QPainter c(&checker);c.fillRect(6,0,6,6,QColor(200,200,200));c.fillRect(0,6,6,6,QColor(200,200,200));}
        p.fillRect(r,QBrush(checker));
        if(!thumb_.isNull()){
            p.setRenderHint(QPainter::SmoothPixmapTransform,true);
            p.drawImage(r,thumb_);
        }
        p.setPen(QColor(s("#5e626c")));
        p.drawRect(r);
        if(!visibleDoc_.isNull()&&docSize_.width()>0&&docSize_.height()>0){
            const double sx=r.width()/docSize_.width(),sy=r.height()/docSize_.height();
            QRectF vp(r.left()+visibleDoc_.left()*sx,r.top()+visibleDoc_.top()*sy,visibleDoc_.width()*sx,visibleDoc_.height()*sy);
            vp=vp.intersected(r.adjusted(-1,-1,1,1));
            if(!vp.isEmpty()){
                p.setPen(QPen(QColor(235,65,65),2));
                p.setBrush(QColor(235,65,65,24));
                p.drawRect(vp);
            }
        }
    }
private:
    QImage thumb_;
    QSize docSize_;
    QRectF visibleDoc_;
    bool dragging_=false;
};

NavigatorPanel::NavigatorPanel(Scheduler *scheduler,QWidget *parent)
    : QWidget(parent),scheduler_(scheduler){
    setObjectName(s("navigator-panel"));
    auto *root=new QVBoxLayout(this);
    root->setContentsMargins(8,6,8,6);
    root->setSpacing(6);

    preview_=new PreviewWidget(this);
    preview_->navigateTo=[this](QPointF docPt){if(view_)view_->centerDocumentPoint(docPt);};
    root->addWidget(preview_,1);

    auto *zoomRow=new QHBoxLayout;
    zoomRow->setSpacing(4);
    zoomOutBtn_=new QPushButton(QStringLiteral("-"),this);zoomOutBtn_->setObjectName(s("navigator-zoom-out"));zoomOutBtn_->setFixedWidth(24);
    zoomSlider_=new QSlider(Qt::Horizontal,this);zoomSlider_->setObjectName(s("navigator-zoom-slider"));zoomSlider_->setRange(0,1000);
    zoomInBtn_=new QPushButton(QStringLiteral("+"),this);zoomInBtn_->setObjectName(s("navigator-zoom-in"));zoomInBtn_->setFixedWidth(24);
    zoomLabel_=new QLabel(QStringLiteral("100%"),this);zoomLabel_->setObjectName(s("navigator-zoom-label"));zoomLabel_->setMinimumWidth(44);zoomLabel_->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    zoomRow->addWidget(zoomOutBtn_);
    zoomRow->addWidget(zoomSlider_,1);
    zoomRow->addWidget(zoomInBtn_);
    zoomRow->addWidget(zoomLabel_);
    root->addLayout(zoomRow);

    auto *btnRow=new QHBoxLayout;
    btnRow->setSpacing(6);
    fitBtn_=new QPushButton(QStringLiteral("适合窗口"),this);fitBtn_->setObjectName(s("navigator-fit"));
    actualBtn_=new QPushButton(QStringLiteral("100% 实际像素"),this);actualBtn_->setObjectName(s("navigator-actual"));
    btnRow->addWidget(fitBtn_,1);
    btnRow->addWidget(actualBtn_,1);
    root->addLayout(btnRow);

    connect(zoomSlider_,&QSlider::valueChanged,this,[this](int val){
        if(!view_)return;
        view_->setZoom(sliderToZoom(val),QPointF(view_->width()/2.,view_->height()/2.));
        refreshViewport();
    });
    connect(zoomOutBtn_,&QPushButton::clicked,this,[this]{if(view_){view_->setZoom(view_->zoom()/1.25,QPointF(view_->width()/2.,view_->height()/2.));refreshViewport();}});
    connect(zoomInBtn_,&QPushButton::clicked,this,[this]{if(view_){view_->setZoom(view_->zoom()*1.25,QPointF(view_->width()/2.,view_->height()/2.));refreshViewport();}});
    connect(fitBtn_,&QPushButton::clicked,this,[this]{if(view_){view_->fit();refreshViewport();}});
    connect(actualBtn_,&QPushButton::clicked,this,[this]{if(view_){view_->actualSize();refreshViewport();}});

    debounce_.setSingleShot(true);
    debounce_.setInterval(120);
    connect(&debounce_,&QTimer::timeout,this,[this]{startThumbnailJob();});
    syncZoomControls();
}

NavigatorPanel::~NavigatorPanel(){shutdown();}

void NavigatorPanel::shutdown(){
    debounce_.stop();
    ++serial_;
    if(job_&&scheduler_)scheduler_->cancel(job_);
    job_=0;
}

void NavigatorPanel::setCanvas(CanvasView *view){
    if(!view){
        if(view_||!lastDocId_.isEmpty()){
            shutdown();
            view_=nullptr;lastDocId_.clear();lastVisual_=0;thumbnail_=QImage();docSize_={};
            preview_->setState({},{},{});
            syncZoomControls();
        }
        return;
    }
    const auto doc=view->document();
    const QString id=doc->id();
    const quint64 visual=doc->visualRevision();
    const bool changed=(view_!=view)||(id!=lastDocId_)||(visual!=lastVisual_);
    view_=view;
    docSize_=doc->snapshot().size();
    refreshViewport();
    if(changed){
        lastDocId_=id;
        lastVisual_=visual;
        dirty_=true;
        scheduleThumbnail();
    }
}

void NavigatorPanel::refreshViewport(){
    if(!view_){
        preview_->setState({},{},{});
        syncZoomControls();
        return;
    }
    docSize_=view_->document()->snapshot().size();
    preview_->setState(thumbnail_,docSize_,view_->visibleDocumentRectF());
    syncZoomControls();
}

void NavigatorPanel::syncZoomControls(){
    const bool active=view_!=nullptr;
    for(auto *w:std::vector<QWidget *>{zoomSlider_,zoomOutBtn_,zoomInBtn_,fitBtn_,actualBtn_})w->setEnabled(active);
    if(!active){zoomLabel_->setText(QStringLiteral("—"));return;}
    const QSignalBlocker b(zoomSlider_);
    zoomSlider_->setValue(zoomToSlider(view_->zoom()));
    zoomLabel_->setText(QStringLiteral("%1%").arg(qRound(view_->zoom()*100.)));
}

void NavigatorPanel::scheduleThumbnail(bool immediate){
    if(!view_||!isVisible())return;
    if(immediate){debounce_.stop();startThumbnailJob();}
    else debounce_.start();
}

void NavigatorPanel::showEvent(QShowEvent *event){
    QWidget::showEvent(event);
    if(dirty_&&view_)scheduleThumbnail(true);
}

void NavigatorPanel::startThumbnailJob(){
    if(!view_||!isVisible())return;
    dirty_=false;
    const auto snapshot=view_->document()->snapshot();
    const QSize sz=snapshot.size();
    if(!sz.isValid()||sz.isEmpty())return;
    const int longEdge=std::max(sz.width(),sz.height());
    const double scale=longEdge>280?280./longEdge:1.;
    if(!scheduler_){
        thumbnail_=compositor::render(snapshot,QRect({},sz),scale,false,false,false);
        refreshViewport();
        return;
    }
    if(job_)scheduler_->cancel(job_);
    const quint64 serial=++serial_;
    auto out=std::make_shared<QImage>();
    QPointer<NavigatorPanel> self(this);
    try{
    job_=scheduler_->submit(s("navigator"),QStringLiteral("导航器缩略图"),16LL*1024*1024,[snapshot,sz,scale,out](const Scheduler::Cancellation &cancel)->QVariant{
        const RenderCancellationScope scope([cancel]{return cancel->load();});
        *out=compositor::render(snapshot,QRect({},sz),scale,false,false,false);
        return true;
    },[self,serial,out](const Scheduler::Result &res){
        if(!self||self->serial_!=serial)return;
        self->job_=0;
        if(res.cancelled||!res.error.isEmpty())return;
        self->thumbnail_=std::move(*out);
        self->refreshViewport();
    },Scheduler::Priority::Background);
    }catch(const std::exception &){
        job_=0;dirty_=true;
        if(isVisible())debounce_.start();
    }
}
}
