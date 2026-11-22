#include "histogram-panel.h"
#include "render/cancellation.h"
#include "render/compositor.h"
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QShowEvent>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace compositor {
namespace {
QString s(const char *v){return QString::fromLatin1(v);}
const std::array<quint32,256> &binsFor(const HistogramData &data,const QString &channel){
    if(channel==s("red"))return data.red;
    if(channel==s("green"))return data.green;
    if(channel==s("blue"))return data.blue;
    return data.lum;
}
}
double HistogramData::mean(const QString &channel)const{
    if(!sampledPixels)return 0;
    const auto &bins=binsFor(*this,channel);
    double sum=0;
    for(int i=0;i<256;++i)sum+=double(i)*bins[size_t(i)];
    return sum/double(sampledPixels);
}
double HistogramData::stdDev(const QString &channel)const{
    if(!sampledPixels)return 0;
    const double avg=mean(channel);
    const auto &bins=binsFor(*this,channel);
    double var=0;
    for(int i=0;i<256;++i){const double d=double(i)-avg;var+=d*d*bins[size_t(i)];}
    return std::sqrt(var/double(sampledPixels));
}
int HistogramData::median(const QString &channel)const{
    if(!sampledPixels)return 0;
    const auto &bins=binsFor(*this,channel);
    const quint64 half=(sampledPixels+1)/2;
    quint64 acc=0;
    for(int i=0;i<256;++i){acc+=bins[size_t(i)];if(acc>=half)return i;}
    return 255;
}
double HistogramData::shadowClipPercent(const QString &channel)const{
    if(!sampledPixels)return 0;
    const quint64 count=channel==s("rgb")?rgbShadowClip:binsFor(*this,channel)[0];
    return 100.*double(count)/double(sampledPixels);
}
double HistogramData::highlightClipPercent(const QString &channel)const{
    if(!sampledPixels)return 0;
    const quint64 count=channel==s("rgb")?rgbHighlightClip:binsFor(*this,channel)[255];
    return 100.*double(count)/double(sampledPixels);
}
HistogramData computeHistogram(const QImage &image){
    HistogramData result;
    if(image.isNull())return result;
    const QImage rgba=image.format()==QImage::Format_RGBA8888?image:image.convertToFormat(QImage::Format_RGBA8888);
    for(int y=0;renderingContinues(y,rgba.height());++y){
        const uchar *row=rgba.constScanLine(y);
        for(int x=0;x<rgba.width();++x){
            const uchar a=row[x*4+3];
            if(!a)continue;
            const int r=row[x*4],g=row[x*4+1],b=row[x*4+2];
            const int l=std::clamp(qRound(0.2126*r+0.7152*g+0.0722*b),0,255);
            ++result.red[size_t(r)];
            ++result.green[size_t(g)];
            ++result.blue[size_t(b)];
            ++result.lum[size_t(l)];
            if(r==0||g==0||b==0)++result.rgbShadowClip;
            if(r==255||g==255||b==255)++result.rgbHighlightClip;
            ++result.sampledPixels;
        }
    }
    return result;
}

class HistogramPanel::GraphWidget final : public QWidget {
public:
    explicit GraphWidget(QWidget *parent=nullptr):QWidget(parent){setObjectName(s("histogram-graph"));setMinimumHeight(136);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);}
    void setData(const HistogramData &hist,const QString &channel){data_=hist;channel_=channel;update();}
protected:
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing,true);
        const QRectF r=QRectF(rect()).adjusted(0.5,0.5,-0.5,-0.5);
        p.fillRect(r,QColor(QStringLiteral("#1a1c20")));
        p.setPen(QColor(QStringLiteral("#3a3e47")));
        p.drawRect(r);
        // Quarter-tone vertical guides (25%, 50%, 75%).
        p.setPen(QColor(QStringLiteral("#2a2d34")));
        for(int i=1;i<=3;++i){const double x=r.left()+r.width()*i/4.;p.drawLine(QPointF(x,r.top()+1),QPointF(x,r.bottom()-1));}
        if(!data_.sampledPixels){
            p.setPen(QColor(QStringLiteral("#8d929e")));
            p.drawText(r,Qt::AlignCenter,QStringLiteral("无可见像素"));
            return;
        }
        const QRectF plot=r.adjusted(4,12,-4,-4);
        auto peakOf=[&](const std::array<quint32,256> &bins){
            // Use max excluding extreme 0/255 clip spikes when interior bins exist so midtones stay readable.
            quint32 interior=0,overall=0;
            for(int i=0;i<256;++i){overall=std::max(overall,bins[size_t(i)]);if(i>0&&i<255)interior=std::max(interior,bins[size_t(i)]);}
            return std::max<quint32>(1,interior>0?std::min(overall,interior*2):overall);
        };
        auto drawCurve=[&](const std::array<quint32,256> &bins,quint32 scalePeak,const QColor &fill,const QColor &stroke){
            QPainterPath area,line;
            for(int i=0;i<256;++i){
                const double x=plot.left()+plot.width()*double(i)/255.;
                const double h=std::min(1.,double(bins[size_t(i)])/double(scalePeak));
                const double y=plot.bottom()-h*plot.height();
                if(i==0){area.moveTo(x,plot.bottom());area.lineTo(x,y);line.moveTo(x,y);}
                else{area.lineTo(x,y);line.lineTo(x,y);}
            }
            area.lineTo(plot.right(),plot.bottom());area.closeSubpath();
            if(fill.alpha()>0)p.fillPath(area,fill);
            if(stroke.alpha()>0){p.setPen(QPen(stroke,1.1));p.drawPath(line);}
        };
        if(channel_==s("rgb")){
            const quint32 peak=std::max({peakOf(data_.red),peakOf(data_.green),peakOf(data_.blue)});
            p.setCompositionMode(QPainter::CompositionMode_Plus);
            drawCurve(data_.red,peak,QColor(220,70,70,130),Qt::transparent);
            drawCurve(data_.green,peak,QColor(70,190,95,130),Qt::transparent);
            drawCurve(data_.blue,peak,QColor(70,130,235,130),Qt::transparent);
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            drawCurve(data_.lum,peakOf(data_.lum),Qt::transparent,QColor(230,234,242,200));
        }else{
            const auto &bins=binsFor(data_,channel_);
            const QColor base=channel_==s("red")?QColor(224,88,88):channel_==s("green")?QColor(82,190,108):channel_==s("blue")?QColor(84,142,240):QColor(210,216,226);
            QColor fill=base;fill.setAlpha(150);
            drawCurve(bins,peakOf(bins),fill,base);
        }
        // Clipping corner warning badges (> 0.5% clipped).
        const bool shadowWarn=data_.shadowClipPercent(channel_)>0.5;
        const bool highWarn=data_.highlightClipPercent(channel_)>0.5;
        auto drawCorner=[&](bool right,bool active,const QColor &activeColor){
            QPainterPath tri;
            if(!right){tri.moveTo(r.left()+3,r.top()+3);tri.lineTo(r.left()+12,r.top()+3);tri.lineTo(r.left()+3,r.top()+12);}
            else{tri.moveTo(r.right()-3,r.top()+3);tri.lineTo(r.right()-12,r.top()+3);tri.lineTo(r.right()-3,r.top()+12);}
            tri.closeSubpath();
            p.fillPath(tri,active?activeColor:QColor(QStringLiteral("#353942")));
        };
        drawCorner(false,shadowWarn,QColor(QStringLiteral("#4aa8ff")));
        drawCorner(true,highWarn,QColor(QStringLiteral("#ff5f52")));
    }
private:
    HistogramData data_;
    QString channel_=s("rgb");
};

HistogramPanel::HistogramPanel(Scheduler *scheduler,QWidget *parent):QWidget(parent),scheduler_(scheduler){
    setObjectName(s("histogram-panel"));
    auto *layout=new QVBoxLayout(this);layout->setContentsMargins(10,8,10,8);layout->setSpacing(8);
    auto *header=new QHBoxLayout;header->setSpacing(6);
    header->addWidget(new QLabel(QStringLiteral("通道:"),this));
    channel_=new QComboBox(this);channel_->setObjectName(s("histogram-channel"));
    channel_->addItem(QStringLiteral("RGB 综合"),s("rgb"));
    channel_->addItem(QStringLiteral("明度"),s("lum"));
    channel_->addItem(QStringLiteral("红通道"),s("red"));
    channel_->addItem(QStringLiteral("绿通道"),s("green"));
    channel_->addItem(QStringLiteral("蓝通道"),s("blue"));
    header->addWidget(channel_,1);
    auto *refreshBtn=new QPushButton(QStringLiteral("刷新"),this);refreshBtn->setObjectName(s("histogram-refresh"));refreshBtn->setFixedWidth(54);
    header->addWidget(refreshBtn);
    layout->addLayout(header);

    graph_=new GraphWidget(this);
    layout->addWidget(graph_);

    clipLabel_=new QLabel(this);clipLabel_->setObjectName(s("histogram-clip-warning"));clipLabel_->setWordWrap(true);
    clipLabel_->setStyleSheet(s("padding:4px 6px;border-radius:3px;background:#262930;color:#b8becb;font-size:12px;"));
    layout->addWidget(clipLabel_);

    stats_=new QLabel(this);stats_->setObjectName(s("histogram-stats"));stats_->setWordWrap(true);
    stats_->setStyleSheet(s("color:#cfd4de;font-size:12px;"));
    layout->addWidget(stats_);
    layout->addStretch();

    debounce_.setSingleShot(true);debounce_.setInterval(120);
    connect(&debounce_,&QTimer::timeout,this,[this]{startComputation();});
    connect(channel_,&QComboBox::currentIndexChanged,this,[this]{updateReadout();});
    connect(refreshBtn,&QPushButton::clicked,this,[this]{dirty_=true;scheduleRefresh(true);});
    updateReadout();
}
HistogramPanel::~HistogramPanel(){shutdown();}
void HistogramPanel::shutdown(){
    debounce_.stop();++serial_;
    if(job_&&scheduler_)scheduler_->cancel(job_);
    job_=0;document_.reset();
}
QString HistogramPanel::channel()const{return channel_?channel_->currentData().toString():s("rgb");}
void HistogramPanel::setDocument(std::shared_ptr<Document> document){
    const QString nextId=document?document->id():QString();
    const quint64 nextVisual=document?document->visualRevision():0;
    const bool changed=(document_!=document)||(lastDocumentId_!=nextId)||(lastVisual_!=nextVisual);
    document_=std::move(document);
    if(!document_){
        debounce_.stop();++serial_;if(job_&&scheduler_)scheduler_->cancel(job_);job_=0;
        lastDocumentId_.clear();lastVisual_=0;dirty_=false;data_={};updateReadout();return;
    }
    if(!changed)return;
    lastDocumentId_=nextId;lastVisual_=nextVisual;dirty_=true;
    scheduleRefresh(false);
}
void HistogramPanel::scheduleRefresh(bool immediate){
    if(!document_||!dirty_)return;
    if(!isVisible())return;
    if(immediate){debounce_.stop();startComputation();}
    else debounce_.start();
}
void HistogramPanel::showEvent(QShowEvent *event){
    QWidget::showEvent(event);
    if(document_&&dirty_)scheduleRefresh(true);
}
void HistogramPanel::startComputation(){
    if(!document_||!isVisible())return;
    dirty_=false;
    ++serial_;
    if(job_&&scheduler_)scheduler_->cancel(job_);
    job_=0;
    const auto snapshot=document_->snapshot();
    const QString owner=document_->id();
    const quint64 visual=document_->visualRevision();
    const quint64 currentSerial=serial_;
    auto compute=[snapshot](const std::function<bool()> &cancelled)->HistogramData{
        const RenderCancellationScope scope(cancelled);
        checkRenderCancellation();
        const QSize size=snapshot.size();
        const double scale=std::min(1.,384./std::max(1,std::max(size.width(),size.height())));
        const QImage preview=compositor::render(snapshot,QRect({},size),scale,true,false,true);
        return computeHistogram(preview);
    };
    if(!scheduler_){
        try{data_=compute({});}catch(const std::exception &){data_={};}
        updateReadout();return;
    }
    auto result=std::make_shared<HistogramData>();
    QPointer<HistogramPanel> self(this);
    try{
        job_=scheduler_->submit(owner,QStringLiteral("更新直方图"),16LL*1024*1024,[compute,result](const Scheduler::Cancellation &cancel)->QVariant{
            *result=compute([cancel]{return cancel->load();});
            return true;
        },[self,result,currentSerial,owner,visual](const Scheduler::Result &outcome){
            if(!self||self->serial_!=currentSerial)return;
            self->job_=0;
            if(outcome.cancelled||!outcome.error.isEmpty())return;
            if(!self->document_||self->document_->id()!=owner||self->document_->visualRevision()!=visual){
                self->dirty_=true;self->scheduleRefresh(false);return;
            }
            self->data_=*result;
            self->updateReadout();
        },Scheduler::Priority::Background);
    }catch(const std::exception &){}
}
void HistogramPanel::updateReadout(){
    const QString ch=channel();
    if(graph_)graph_->setData(data_,ch);
    if(!document_||!data_.sampledPixels){
        clipLabel_->setText(document_?QStringLiteral("等待统计画面分布…"):QStringLiteral("打开文档后显示实时直方图。"));
        clipLabel_->setStyleSheet(s("padding:4px 6px;border-radius:3px;background:#262930;color:#9ea5b3;font-size:12px;"));
        stats_->setText(QStringLiteral("均值：—   标准差：—\n中位数：—   采样像素：0"));
        setProperty("histogramShadowClip",0.);setProperty("histogramHighlightClip",0.);
        return;
    }
    const double shadow=data_.shadowClipPercent(ch),high=data_.highlightClipPercent(ch);
    setProperty("histogramShadowClip",shadow);setProperty("histogramHighlightClip",high);
    const bool warnShadow=shadow>0.5,warnHigh=high>0.5;
    if(warnShadow||warnHigh){
        QStringList parts;
        if(warnShadow)parts.append(QStringLiteral("暗部死黑 %1%").arg(QString::number(shadow,'f',1)));
        if(warnHigh)parts.append(QStringLiteral("高光溢出 %1%").arg(QString::number(high,'f',1)));
        clipLabel_->setText(QStringLiteral("裁切警示：")+parts.join(QStringLiteral(" · ")));
        clipLabel_->setStyleSheet(s("padding:4px 6px;border-radius:3px;background:#4a2926;border:1px solid #a84d45;color:#ffd8d2;font-size:12px;"));
    }else{
        clipLabel_->setText(QStringLiteral("曝光正常 · 暗部 %1% · 高光 %2%").arg(QString::number(shadow,'f',1)).arg(QString::number(high,'f',1)));
        clipLabel_->setStyleSheet(s("padding:4px 6px;border-radius:3px;background:#262930;color:#b8becb;font-size:12px;"));
    }
    stats_->setText(QStringLiteral("均值：%1   标准差：%2\n中位数：%3   采样像素：%4")
        .arg(QString::number(data_.mean(ch),'f',1))
        .arg(QString::number(data_.stdDev(ch),'f',1))
        .arg(data_.median(ch))
        .arg(data_.sampledPixels));
}
}
