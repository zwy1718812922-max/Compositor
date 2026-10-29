#include "brush-studio.h"
#include "pressure-feedback.h"
#include "editor-theme.h"
#include "raster/brush-stroke.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QStackedWidget>
#include <QScrollArea>
#include <QSlider>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>
#include <QComboBox>
#include <QPainter>
#include <QMouseEvent>
#include <QTabletEvent>
#include <QTimer>
#include <QElapsedTimer>
#include <QPainterPath>
#include <cmath>
#include <tuple>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
class BrushPad:public QWidget {
public:
    BrushProfile profile;
    QColor paper=QColor(s("#ede9e0"));
    bool light=true;
    explicit BrushPad(QWidget *parent=nullptr):QWidget(parent){setObjectName(s("brush-test-pad"));setMinimumSize(270,200);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);setCursor(Qt::CrossCursor);setAttribute(Qt::WA_TabletTracking);timer_.setInterval(16);connect(&timer_,&QTimer::timeout,this,[this]{if(stroke_&&profile.spray)append(last_,pressure_,pen_);});}
    bool drawing()const{return bool(stroke_);}
    void reset(){timer_.stop();stroke_.reset();pixels_={};example_={};update();}
    void example(){reset();example_=brushPreview(profile,{480,180},light?QColor(s("#333d43")):QColor(s("#e3dfd5")));update();}
protected:
    void paintEvent(QPaintEvent *)override{QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(Qt::NoPen);p.setBrush(light?paper:QColor(s("#303438")));p.drawRoundedRect(rect(),10,10);if(!pixels_.isNull())p.drawImage(0,0,pixels_.region(QRect({},pixels_.size())));else if(!example_.isNull())p.drawImage(QRectF(12,height()*.25,width()-24,height()*.45),example_);p.setPen(light?QColor(s("#8e8981")):QColor(s("#aaaaaa")));auto f=font();f.setPixelSize(11);p.setFont(f);p.drawText(rect().adjusted(16,16,-16,-16),Qt::AlignBottom|Qt::AlignHCenter,QStringLiteral("在此试画 · 不影响文档"));}
    void mousePressEvent(QMouseEvent *e)override{if(e->button()!=Qt::LeftButton||e->source()!=Qt::MouseEventNotSynthesized)return;begin(e->position(),1,false,e->timestamp());}
    void mouseMoveEvent(QMouseEvent *e)override{if(stroke_&&!pen_&&(e->buttons()&Qt::LeftButton))append(e->position(),1,false,e->timestamp());}
    void mouseReleaseEvent(QMouseEvent *e)override{if(e->button()==Qt::LeftButton&&!pen_){if(stroke_){append(e->position(),1,false,e->timestamp());stroke_->finish(pixels_,e->position(),1,false);update();}stroke_.reset();timer_.stop();}}
    void tabletEvent(QTabletEvent *e)override{if(e->type()==QEvent::TabletPress)begin(e->position(),e->pressure(),true,e->timestamp());else if(e->type()==QEvent::TabletMove&&stroke_)append(e->position(),e->pressure(),true,e->timestamp());else if(e->type()==QEvent::TabletRelease){if(stroke_){append(e->position(),pressure_,true,e->timestamp());stroke_->finish(pixels_,e->position(),pressure_,true);update();}stroke_.reset();timer_.stop();pen_=false;}e->accept();}
    void resizeEvent(QResizeEvent *)override{reset();}
private:
    TiledImage pixels_;
    std::unique_ptr<BrushStroke> stroke_;
    QImage example_;
    QTimer timer_;
    QElapsedTimer clock_;
    quint64 timestamp_=0;
    QPointF last_;
    double pressure_=1;
    bool pen_=false;
    void begin(QPointF point,double pressure,bool pen,quint64 timestamp=0){example_={};if(pixels_.size()!=size())pixels_=TiledImage(width(),height(),std::make_shared<PagePool>(32LL*1024*1024));BrushSettings settings;settings.profile=profile;settings.diameter=profile.diameter;settings.hardness=profile.hardness;settings.opacity=profile.opacity;settings.color=light?QColor(s("#333d43")):QColor(s("#e3dfd5"));stroke_=std::make_unique<BrushStroke>(pixels_,settings);timestamp_=0;clock_.start();append(point,pressure,pen,timestamp);if(profile.spray)timer_.start();}
    void append(QPointF point,double pressure,bool pen,quint64 timestamp=0){if(!stroke_)return;const auto seconds=timestamp&&timestamp_&&timestamp>timestamp_?(timestamp-timestamp_)/1000.:clock_.isValid()?clock_.nsecsElapsed()/1e9:.016;timestamp_=timestamp;clock_.restart();stroke_->append(pixels_,point,pressure,seconds,{},pen);last_=point;pressure_=pressure;pen_=pen;update();}
};
class PressureGraph:public QWidget {
public:BrushProfile profile;double raw=-1;using QWidget::QWidget;
protected:void paintEvent(QPaintEvent *)override{QPainter p(this);p.setRenderHint(QPainter::Antialiasing);const QRectF r=QRectF(rect()).adjusted(14,14,-14,-14);p.fillRect(rect(),QColor(s("#373b3f")));p.setPen(QPen(QColor(s("#4f5459")),1));for(int i=0;i<=4;++i){const double t=i/4.;p.drawLine(QPointF(r.left()+r.width()*t,r.top()),QPointF(r.left()+r.width()*t,r.bottom()));p.drawLine(QPointF(r.left(),r.top()+r.height()*t),QPointF(r.right(),r.top()+r.height()*t));}QPainterPath curve;for(int i=0;i<=100;++i){const double t=i/100.;const QPointF at(r.left()+r.width()*t,r.bottom()-r.height()*profile.mappedPressure(t));if(!i)curve.moveTo(at);else curve.lineTo(at);}p.setPen(QPen(QColor(s("#b9c9d6")),2));p.drawPath(curve);if(raw>=0){p.setBrush(QColor(s("#c0dfcd")));p.setPen(Qt::NoPen);p.drawEllipse(QPointF(r.left()+r.width()*raw,r.bottom()-r.height()*profile.mappedPressure(raw)),4,4);}}
};
BrushStudio::BrushStudio(BrushProfile profile,QWidget *parent):QDialog(parent),profile_(std::move(profile)){
    setObjectName(s("brush-studio"));setWindowTitle(QStringLiteral("画笔工作室"));setMinimumSize(880,590);resize(1040,700);prepareEditorWindow(*this);setStyleSheet(editorDialogStyle()+s("QDialog#brush-studio{background:#3e3e3e;} QLabel[muted=true]{color:#b2b2b0;font-size:12px;} QListWidget#brush-sections{background:#373737;border:0;border-radius:8px;} QListWidget#brush-sections::item{height:40px;padding-left:12px;margin:3px 6px;} QListWidget#brush-sections::item:selected{background:#59636b;color:#ffffff;} QDoubleSpinBox{min-height:27px;} QScrollArea{background:transparent;border:0;} QPushButton{min-height:27px;}"));
    auto *outer=new QVBoxLayout(this);outer->setContentsMargins(22,18,22,18);outer->setSpacing(16);auto *header=new QHBoxLayout;auto *heading=new QVBoxLayout;auto *title=new QLabel(QStringLiteral("画笔工作室"),this);title->setStyleSheet(s("font-size:22px;font-weight:600;color:#f0eee9;"));heading->addWidget(title);auto *subtitle=new QLabel(QStringLiteral("调整每一笔的性格，让笔触跟随你的手。"),this);subtitle->setProperty("muted",true);heading->addWidget(subtitle);header->addLayout(heading);header->addStretch();auto *name=new QLineEdit(profile_.name,this);name->setObjectName(s("brush-profile-name"));name->setMaxLength(60);name->setFixedWidth(220);name->setMinimumHeight(32);name->setAccessibleName(QStringLiteral("画笔名称"));header->addWidget(name);connect(name,&QLineEdit::textChanged,this,[this](const QString &v){if(!v.trimmed().isEmpty())profile_.name=v.trimmed();});outer->addLayout(header);
    auto *body=new QHBoxLayout;body->setSpacing(18);auto *sections=new QListWidget(this);sections->setObjectName(s("brush-sections"));sections->setFixedWidth(130);sections->addItems({QStringLiteral("基础设置"),QStringLiteral("笔迹与稳定"),QStringLiteral("笔尖形状"),QStringLiteral("颗粒与散布"),QStringLiteral("压力响应"),QStringLiteral("喷枪")});body->addWidget(sections);auto *pages=new QStackedWidget(this);pages->setMinimumWidth(310);body->addWidget(pages,4);
    auto *previewColumn=new QVBoxLayout;auto *previewHead=new QHBoxLayout;auto *previewTitle=new QLabel(QStringLiteral("试画区"),this);previewTitle->setStyleSheet(s("font-size:14px;font-weight:600;"));previewHead->addWidget(previewTitle);previewHead->addStretch();auto *background=new QComboBox(this);background->addItems({QStringLiteral("暖白纸"),QStringLiteral("深色纸")});previewHead->addWidget(background);previewColumn->addLayout(previewHead);auto *pad=new BrushPad(this);pad->profile=profile_;previewColumn->addWidget(pad,1);auto *previewButtons=new QHBoxLayout;auto *sample=new QPushButton(QStringLiteral("示例笔迹"),this),*clear=new QPushButton(QStringLiteral("清空试画"),this);clear->setObjectName(s("brush-pad-clear"));previewButtons->addWidget(sample);previewButtons->addWidget(clear);previewColumn->addLayout(previewButtons);auto *hint=new QLabel(QStringLiteral("数位笔：真实压感\n鼠标：固定粗细，不模拟压感"),this);hint->setProperty("muted",true);hint->setWordWrap(true);previewColumn->addWidget(hint);auto *feedback=new PressureFeedback(this);feedback->profile=[this]{return profile_;};feedback->watch(pad);previewColumn->addWidget(feedback);body->addLayout(previewColumn,5);outer->addLayout(body,1);
    auto *previewTimer=new QTimer(this);previewTimer->setSingleShot(true);previewTimer->setInterval(100);connect(previewTimer,&QTimer::timeout,this,[this,pad,previewTimer]{if(pad->drawing()){previewTimer->start();return;}pad->profile=profile_;pad->example();});const auto refresh=[previewTimer]{previewTimer->start();};connect(sample,&QPushButton::clicked,pad,[this,pad]{pad->profile=profile_;pad->example();});connect(clear,&QPushButton::clicked,pad,&BrushPad::reset);connect(background,&QComboBox::currentIndexChanged,pad,[pad](int index){pad->light=index==0;pad->example();});
    const auto page=[&](const QString &label,const QString &description){auto *scroll=new QScrollArea(pages);scroll->setWidgetResizable(true);auto *widget=new QWidget(scroll);widget->setObjectName(s("brush-settings-page"));widget->setStyleSheet(s("QWidget#brush-settings-page{background:#454545;border-radius:8px;}"));scroll->viewport()->setAutoFillBackground(false);auto *layout=new QVBoxLayout(widget);layout->setContentsMargins(16,14,16,12);layout->setSpacing(15);auto *title=new QLabel(label,widget);title->setStyleSheet(s("font-size:17px;font-weight:600;"));layout->addWidget(title);auto *help=new QLabel(description,widget);help->setWordWrap(true);help->setProperty("muted",true);layout->addWidget(help);scroll->setWidget(widget);pages->addWidget(scroll);return layout;};
    const auto slider=[&](QVBoxLayout *layout,const QString &label,const char *key,double *value,double low,double high,double factor,int decimals,const QString &suffix){auto *box=new QWidget(this);auto *column=new QVBoxLayout(box);column->setContentsMargins(0,0,0,0);column->setSpacing(5);auto *row=new QHBoxLayout;row->addWidget(new QLabel(label,box));row->addStretch();auto *number=new QDoubleSpinBox(box);number->setObjectName(s("studio-")+s(key));number->setDecimals(decimals);number->setRange(low*factor,high*factor);number->setSingleStep(decimals? .1:1);number->setSuffix(suffix);number->setFixedWidth(100);number->setValue(*value*factor);row->addWidget(number);column->addLayout(row);auto *track=new QSlider(Qt::Horizontal,box);track->setRange(0,1000);track->setValue(qRound((*value-low)/(high-low)*1000));column->addWidget(track);layout->addWidget(box);connect(track,&QSlider::valueChanged,number,[=](int v){number->setValue((low+(high-low)*v/1000.)*factor);});connect(number,&QDoubleSpinBox::valueChanged,this,[=](double v){*value=v/factor;QSignalBlocker guard(track);track->setValue(qRound((*value-low)/(high-low)*1000));refresh();});return number;};
    const auto check=[&](QVBoxLayout *layout,const QString &label,const char *key,bool *value){auto *box=new QCheckBox(label,this);box->setObjectName(s("studio-")+s(key));box->setChecked(*value);layout->addWidget(box);connect(box,&QCheckBox::toggled,this,[=](bool v){*value=v;refresh();});};
    auto *basic=page(QStringLiteral("基础设置"),QStringLiteral("不透明度限制整笔覆盖，流量决定每次落点的着色量。"));slider(basic,QStringLiteral("大小"),"diameter",&profile_.diameter,1,1000,1,0,QStringLiteral(" px"));slider(basic,QStringLiteral("硬度"),"hardness",&profile_.hardness,0,1,100,0,s("%"));slider(basic,QStringLiteral("不透明度"),"opacity",&profile_.opacity,0,1,100,0,s("%"));slider(basic,QStringLiteral("流量"),"flow",&profile_.flow,0,1,100,0,s("%"));basic->addStretch();
    auto *stroke=page(QStringLiteral("笔迹与稳定"),QStringLiteral("更小的间距让笔迹连续；增加稳定可减轻手部抖动。"));slider(stroke,QStringLiteral("落点间距"),"spacing",&profile_.spacing,.03,2,100,0,s("%"));slider(stroke,QStringLiteral("稳定强度"),"smoothing",&profile_.smoothing,0,1,100,0,s("%"));stroke->addStretch();
    auto *shape=page(QStringLiteral("笔尖形状"),QStringLiteral("调节圆度与角度，形成扁平、倾斜的笔触。"));slider(shape,QStringLiteral("圆度"),"roundness",&profile_.roundness,.1,1,100,0,s("%"));slider(shape,QStringLiteral("角度"),"angle",&profile_.angle,-180,180,1,0,QStringLiteral("°"));shape->addStretch();
    auto *grain=page(QStringLiteral("颗粒与散布"),QStringLiteral("颗粒形成纸面质感，散布让落点偏离笔迹中心。"));slider(grain,QStringLiteral("颗粒强度"),"grain",&profile_.grain,0,1,100,0,s("%"));slider(grain,QStringLiteral("散布范围"),"scatter",&profile_.scatter,0,3,100,0,s("%"));grain->addStretch();
    auto *pressure=page(QStringLiteral("压力响应"),QStringLiteral("默认直接响应真实笔压力。校准仅影响当前画笔；鼠标始终保持固定粗细。"));
    auto *targets=new QHBoxLayout;targets->setSpacing(6);targets->addWidget(new QLabel(QStringLiteral("压力控制"),this));
    for(const auto &[key,label,value]:std::vector<std::tuple<const char *,QString,bool *>>{{"pressure-size",QStringLiteral("大小"),&profile_.pressureSize},{"pressure-flow",QStringLiteral("流量"),&profile_.pressureFlow},{"pressure-opacity",QStringLiteral("不透明度"),&profile_.pressureOpacity}}){auto *box=new QCheckBox(label,this);box->setObjectName(s("studio-")+s(key));box->setChecked(*value);targets->addWidget(box);connect(box,&QCheckBox::toggled,this,[=](bool checked){*value=checked;refresh();});}targets->addStretch();pressure->addLayout(targets);
    auto *presets=new QComboBox(this);presets->setObjectName(s("pressure-presets"));presets->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);presets->addItems({QStringLiteral("自定义曲线"),QStringLiteral("轻手感 · 轻按更明显"),QStringLiteral("标准 · 线性响应"),QStringLiteral("重手感 · 重按更明显")});pressure->addWidget(presets);
    auto *response=slider(pressure,QStringLiteral("压力曲线"),"pressure-gamma",&profile_.pressureGamma,.2,3,1,1,{});
    auto *graph=new PressureGraph(this);graph->setObjectName(s("pressure-graph"));graph->setMinimumHeight(130);graph->profile=profile_;graph->setToolTip(QStringLiteral("横轴：原始压力；纵轴：输出响应。亮点显示当前笔压力。"));pressure->addWidget(graph);
    auto *axis=new QLabel(QStringLiteral("横轴：原始压力 → 纵轴：输出响应"),this);axis->setWordWrap(true);axis->setProperty("muted",true);pressure->addWidget(axis);
    auto *bounds=new QHBoxLayout;
    auto *low=new QDoubleSpinBox(this),*high=new QDoubleSpinBox(this);
    low->setObjectName(s("studio-pressure-min"));high->setObjectName(s("studio-pressure-max"));
    for(auto *number:{low,high}){number->setFixedWidth(82);number->setDecimals(1);number->setSuffix(s("%"));number->setSingleStep(1);}
    low->setRange(0,95);high->setRange(5,100);low->setValue(profile_.pressureMin*100);high->setValue(profile_.pressureMax*100);
    bounds->addWidget(new QLabel(QStringLiteral("轻压"),this));bounds->addWidget(low);bounds->addWidget(new QLabel(QStringLiteral("重压"),this));bounds->addWidget(high);pressure->addLayout(bounds);
    auto *captureRow=new QHBoxLayout;auto *light=new QPushButton(QStringLiteral("采集轻压"),this),*heavy=new QPushButton(QStringLiteral("采集重压"),this);light->setObjectName(s("pressure-capture-light"));heavy->setObjectName(s("pressure-capture-heavy"));light->setCheckable(true);heavy->setCheckable(true);captureRow->addWidget(light);captureRow->addWidget(heavy);pressure->addLayout(captureRow);
    auto *status=new QLabel(QStringLiteral("轻压映射为 0%，重压映射为 100%。点击采集后，用数位笔在右侧轻画或重画一笔，抬笔完成。"),this);status->setObjectName(s("pressure-calibration-status"));status->setWordWrap(true);status->setProperty("muted",true);pressure->addWidget(status);
    auto *resetPressure=new QPushButton(QStringLiteral("重置为原始压力"),this);resetPressure->setObjectName(s("pressure-reset"));pressure->addWidget(resetPressure);
    slider(pressure,QStringLiteral("最小直径"),"min-size",&profile_.minSize,.01,1,100,0,s("%"));pressure->addStretch();
    const auto updateCurve=[this,graph,feedback]{graph->profile=profile_;graph->update();feedback->update();};
    const auto syncPreset=[presets](double value){QSignalBlocker guard(presets);presets->setCurrentIndex(qFuzzyCompare(value,.6)?1:qFuzzyCompare(value,1.)?2:qFuzzyCompare(value,1.6)?3:0);};syncPreset(profile_.pressureGamma);
    connect(presets,&QComboBox::activated,this,[response](int index){if(index>0)response->setValue(index==1?.6:index==2?1.:1.6);});
    connect(response,&QDoubleSpinBox::valueChanged,this,[=](double value){syncPreset(value);updateCurve();});
    connect(low,&QDoubleSpinBox::valueChanged,this,[=,this](double value){const double actual=std::min(value,high->value()-5);{QSignalBlocker guard(low);low->setValue(actual);}profile_.pressureMin=actual/100;updateCurve();refresh();});
    connect(high,&QDoubleSpinBox::valueChanged,this,[=,this](double value){const double actual=std::max(value,low->value()+5);{QSignalBlocker guard(high);high->setValue(actual);}profile_.pressureMax=actual/100;updateCurve();refresh();});
    struct Capture{int mode=0;std::vector<double> samples;bool drawing=false;};auto capture=std::make_shared<Capture>();
    const auto stopCapture=[=]{capture->mode=0;capture->samples.clear();capture->drawing=false;light->setChecked(false);heavy->setChecked(false);};
    for(auto *button:{light,heavy})connect(button,&QPushButton::clicked,this,[=,this](bool checked){previewTimer->stop();pad->profile=profile_;stopCapture();if(!checked){status->setText(QStringLiteral("已取消采集。"));return;}capture->mode=button==light?1:2;button->setChecked(true);status->setText(button==light?QStringLiteral("请用数位笔在右侧保持轻压画一笔，然后抬笔。再次点击可取消。最小直径决定轻压笔迹的宽度。"):QStringLiteral("请用数位笔在右侧以舒适的重压画一笔，然后抬笔。再次点击可取消。"));});
    feedback->sample=[=](double raw,bool pen,bool contact){
        graph->raw=pen&&contact?raw:-1;graph->update();if(!capture->mode)return;
        if(!pen){status->setText(QStringLiteral("鼠标没有压感。请用数位笔试画，或再次点击采集按钮取消。"));return;}
        if(contact){if(!capture->drawing){capture->samples.clear();capture->drawing=true;}if(raw>0&&capture->samples.size()<4096)capture->samples.push_back(raw);return;}
        if(!capture->drawing)return;capture->drawing=false;
        if(capture->samples.size()<3){capture->samples.clear();status->setText(QStringLiteral("采样不足，请用数位笔再画一小段，抬笔完成。"));return;}
        auto values=capture->samples;std::sort(values.begin(),values.end());const double value=std::round(values[size_t((values.size()-1)*(capture->mode==1?.5:.9))]*1000)/10;
        if((capture->mode==1&&value>high->value()-5)||(capture->mode==2&&value<low->value()+5)){capture->samples.clear();status->setText(QStringLiteral("轻重压需相差至少 5%。请调整力度重试，或先重置为原始压力。"));return;}
        const bool isLight=capture->mode==1;stopCapture();if(isLight)low->setValue(value);else high->setValue(value);status->setText(QStringLiteral("已采集%1：%2%。可继续试画；保存后用于画布。").arg(isLight?QStringLiteral("轻压"):QStringLiteral("重压")).arg(value,0,'f',1));
    };
    feedback->canceled=[=]{graph->raw=-1;graph->update();if(capture->drawing){stopCapture();status->setText(QStringLiteral("采集已中断，未更改校准。"));}};
    connect(clear,&QPushButton::clicked,feedback,&PressureFeedback::reset);connect(sample,&QPushButton::clicked,feedback,&PressureFeedback::reset);connect(background,&QComboBox::currentIndexChanged,feedback,[feedback]{feedback->reset();});
    connect(resetPressure,&QPushButton::clicked,this,[=]{stopCapture();low->setValue(0);high->setValue(100);response->setValue(1);status->setText(QStringLiteral("已恢复原始压力：0–100%，线性响应。压力控制的项目保持当前选择。"));});
    auto *spray=page(QStringLiteral("喷枪"),QStringLiteral("按住不移动也会持续喷涂。低流量适合柔和地叠加颜色。"));check(spray,QStringLiteral("启用停留累积"),"spray",&profile_.spray);slider(spray,QStringLiteral("喷涂速度"),"spray-rate",&profile_.sprayRate,1,60,1,0,QStringLiteral(" 次/秒"));spray->addStretch();
    connect(sections,&QListWidget::currentRowChanged,pages,&QStackedWidget::setCurrentIndex);sections->setCurrentRow(0);
    auto *footer=new QHBoxLayout;auto *restore=new QPushButton(QStringLiteral("恢复默认"),this);restore->setObjectName(s("brush-reset"));footer->addWidget(restore);footer->addStretch();auto *cancel=new QPushButton(QStringLiteral("取消"),this);auto *copy=new QPushButton(QStringLiteral("另存为新画笔"),this);copy->setObjectName(s("brush-save-copy"));auto *save=new QPushButton(QStringLiteral("保存设置"),this);save->setObjectName(s("brush-save"));save->setDefault(true);footer->addWidget(cancel);footer->addWidget(copy);footer->addWidget(save);outer->addLayout(footer);connect(cancel,&QPushButton::clicked,this,&QDialog::reject);connect(save,&QPushButton::clicked,this,&QDialog::accept);connect(copy,&QPushButton::clicked,this,[this]{copy_=true;accept();});
    connect(restore,&QPushButton::clicked,this,[this,initial=profile_,name,stopCapture,low,high]{stopCapture();low->setValue(0);high->setValue(100);auto original=initial;for(const auto &p:builtinBrushes())if(p.id==initial.id)original=p;const auto json=original.toJson();for(auto *number:findChildren<QDoubleSpinBox *>()){auto key=number->objectName().mid(7);if(key==s("min-size"))key=s("minSize");if(key==s("pressure-gamma"))key=s("pressureGamma");if(key==s("pressure-min"))key=s("pressureMin");if(key==s("pressure-max"))key=s("pressureMax");if(key==s("spray-rate"))key=s("sprayRate");const double factor=number->suffix()==s("%")?100:1;if(json.contains(key))number->setValue(json.value(key).toDouble()*factor);}for(const auto &[key,value]:std::vector<std::pair<QString,bool>>{{s("pressure-size"),original.pressureSize},{s("pressure-flow"),original.pressureFlow},{s("pressure-opacity"),original.pressureOpacity},{s("spray"),original.spray}})findChild<QCheckBox *>(s("studio-")+key)->setChecked(value);name->setText(original.name);});QTimer::singleShot(0,pad,&BrushPad::example);
}
BrushProfile BrushStudio::resultProfile()const{return profile_;}
}
