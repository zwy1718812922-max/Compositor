#include "render/tone-curve.h"
#include "editor-number.h"
#include "interop/psd-patterns.h"
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QBuffer>
#include <QTimer>
#include <QSet>
#include <QUuid>
#include <QColorSpace>
#include "rounded-preview.h"
#include "dialog-layout.h"
#include "color-picker.h"
#include "filter-dialog.h"
#include "fill-dialog.h"
#include "domain/layer-commands.h"
#include "persistence/project-store.h"
#include "render/compositor.h"
#include "render/effects.h"
#include "jobs/scheduler.h"
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QScrollArea>
#include <QSettings>
#include <QScopeGuard>
#include <QSignalBlocker>
#include "domain/generated/parameter-schema.h"
#include "render/filters.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static QJsonObject schema(){static const auto data=QJsonDocument::fromJson(CompositorParameterSchema).object();return data;}
class CurveEditor : public QWidget {
public:
    bool smooth=false;QJsonObject points;QString channel=s("rgb");std::function<void()> changed,selectionChanged;
    QPointF selectedPoint()const{const auto list=current();if(list.isEmpty())return {0,0};const auto point=list[std::clamp(selected_,0,int(list.size())-1)].toArray();return {point[0].toDouble(),point[1].toDouble()};}
    void setSelectedPoint(double x,double y){auto list=current();if(list.isEmpty())return;selected_=std::clamp(selected_,0,int(list.size())-1);x=selected_==0?0:selected_==list.size()-1?255:std::clamp(x,list[selected_-1].toArray()[0].toDouble()+.01,list[selected_+1].toArray()[0].toDouble()-.01);list[selected_]=QJsonArray{x,std::clamp(y,0.,255.)};points[channel]=list;emitChange();}
    void selectChannel(const QString &value){channel=value;selected_=0;update();if(selectionChanged)selectionChanged();}
    explicit CurveEditor(QWidget *parent=nullptr):QWidget(parent){setMinimumSize(160,200);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);setFocusPolicy(Qt::StrongFocus);setToolTip(QStringLiteral("单击添加或选择节点，拖动调整；右键删除节点"));setObjectName(s("curves-editor"));}
protected:
    void paintEvent(QPaintEvent *) override {QPainter p(this);p.setRenderHint(QPainter::Antialiasing);QPainterPath frame;frame.addRoundedRect(QRectF(rect()),6,6);p.setClipPath(frame);p.fillRect(rect(),QColor(s("#333333")));p.setPen(QColor(s("#595959")));for(int i=0;i<=4;++i){const int x=12+(width()-24)*i/4,y=12+(height()-24)*i/4;p.drawLine(x,12,x,height()-12);p.drawLine(12,y,width()-12,y);}const auto list=current();p.setRenderHint(QPainter::Antialiasing);QPainterPath path;const ToneCurve curve(list,smooth);for(int i=0;i<=512;++i){const double x=i*255./512;const auto point=screen(x,curve(x));if(!i)path.moveTo(point);else path.lineTo(point);}p.setPen(QPen(QColor(s("#84b0ff")),2));p.drawPath(path);p.setBrush(Qt::white);for(const auto &value:list){const auto pair=value.toArray();p.drawEllipse(screen(pair[0].toDouble(),pair[1].toDouble()),4,4);}}
    void mousePressEvent(QMouseEvent *event) override {auto list=current();if(list.size()<2)return;selected_=-1;double best=12;for(int i=0;i<list.size();++i){const auto pair=list[i].toArray();const double distance=QLineF(event->position(),screen(pair[0].toDouble(),pair[1].toDouble())).length();if(distance<best){best=distance;selected_=i;}}
        if(selectionChanged&&selected_>=0)selectionChanged();
        if(event->button()==Qt::RightButton){if(selected_>0&&selected_<list.size()-1){list.removeAt(selected_);points[channel]=list;emitChange();}return;}
        if(selected_<0&&list.size()<32){const auto value=coordinate(event->position());int index=1;while(index<list.size()-1&&list[index].toArray()[0].toDouble()<value.x())++index;const double low=list[index-1].toArray()[0].toDouble(),high=list[index].toArray()[0].toDouble();if(high-low>1){list.insert(index,QJsonArray{std::clamp(value.x(),low+.01,high-.01),value.y()});selected_=index;points[channel]=list;emitChange();}}}
    void mouseMoveEvent(QMouseEvent *event) override {if(!(event->buttons()&Qt::LeftButton)||selected_<0)return;auto list=current();if(selected_>=list.size())return;const auto value=coordinate(event->position());const double x=selected_==0?0:selected_==list.size()-1?255:std::clamp(value.x(),list[selected_-1].toArray()[0].toDouble()+.01,list[selected_+1].toArray()[0].toDouble()-.01);list[selected_]=QJsonArray{x,value.y()};points[channel]=list;emitChange();}
private:
    int selected_=0;
    QJsonArray current() const {return points.value(channel).toArray(QJsonArray{QJsonArray{0,0},QJsonArray{255,255}});}
    QPointF screen(double x,double y)const{return {12+x/255*(width()-24),height()-12-y/255*(height()-24)};}
    QPointF coordinate(QPointF point)const{return {std::clamp((point.x()-12)/std::max(1,width()-24)*255,0.,255.),std::clamp((height()-12-point.y())/std::max(1,height()-24)*255,0.,255.)};}
    void emitChange(){smooth=true;update();if(selectionChanged)selectionChanged();if(changed)changed();}
};
class ColorWheelWidget final : public QWidget {
public:
    double hue=0.,sat=0.;
    std::function<void(double,double)> changed;
    explicit ColorWheelWidget(QWidget *parent=nullptr):QWidget(parent){
        setObjectName(s("parameter-colorGrading-wheel"));
        setFixedSize(164,164);
    }
    void setHueSat(double h,double sVal){hue=std::fmod(std::max(0.,h),360.);sat=std::clamp(sVal,0.,100.);update();}
protected:
    void paintEvent(QPaintEvent *)override{
        if(wheel_.isNull()){
            const int d=152;
            wheel_=QImage(d,d,QImage::Format_ARGB32_Premultiplied);
            wheel_.fill(Qt::transparent);
            const double r=d*0.5;
            for(int y=0;y<d;++y){
                auto *row=reinterpret_cast<QRgb *>(wheel_.scanLine(y));
                const double dy=(y+0.5-r)/r;
                for(int x=0;x<d;++x){
                    const double dx=(x+0.5-r)/r;
                    const double dist=std::hypot(dx,dy);
                    if(dist>1.)continue;
                    double ang=std::atan2(dy,dx)*180./3.14159265358979323846;
                    if(ang<0.)ang+=360.;
                    const QColor c=QColor::fromHsvF(float(ang/360.),float(dist),0.92f);
                    const double edgeAlpha=dist>0.97?std::clamp((1.-dist)/0.03,0.,1.):1.;
                    row[x]=qPremultiply(qRgba(c.red(),c.green(),c.blue(),qRound(edgeAlpha*255.)));
                }
            }
        }
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing,true);
        const QPointF center(width()*0.5,height()*0.5);
        const double radius=wheel_.width()*0.5;
        p.drawImage(QPointF(center.x()-radius,center.y()-radius),wheel_);
        p.setPen(QPen(QColor(255,255,255,90),1));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(center,radius,radius);
        p.drawLine(QPointF(center.x()-6,center.y()),QPointF(center.x()+6,center.y()));
        p.drawLine(QPointF(center.x(),center.y()-6),QPointF(center.x(),center.y()+6));
        const double rad=hue*3.14159265358979323846/180.;
        const double dist=(sat/100.)*radius;
        const QPointF pt(center.x()+std::cos(rad)*dist,center.y()+std::sin(rad)*dist);
        p.setPen(QPen(Qt::black,2.5));
        p.drawEllipse(pt,6,6);
        p.setPen(QPen(Qt::white,1.5));
        p.setBrush(QColor::fromHsvF(float(hue/360.),float(sat/100.),1.f));
        p.drawEllipse(pt,5,5);
    }
    void mousePressEvent(QMouseEvent *e)override{if(e->button()==Qt::LeftButton){dragging_=true;pick(e->position());}}
    void mouseMoveEvent(QMouseEvent *e)override{if(dragging_)pick(e->position());}
    void mouseReleaseEvent(QMouseEvent *e)override{if(e->button()==Qt::LeftButton)dragging_=false;}
    void mouseDoubleClickEvent(QMouseEvent *)override{hue=0.;sat=0.;update();if(changed)changed(hue,sat);}
private:
    QImage wheel_;
    bool dragging_=false;
    void pick(QPointF pos){
        const QPointF center(width()*0.5,height()*0.5);
        const double radius=std::max(1.,wheel_.width()*0.5);
        const double dx=pos.x()-center.x(),dy=pos.y()-center.y();
        double ang=std::atan2(dy,dx)*180./3.14159265358979323846;
        if(ang<0.)ang+=360.;
        hue=std::round(ang);
        if(hue>=360.)hue=0.;
        sat=std::clamp(std::round(std::hypot(dx,dy)/radius*100.),0.,100.);
        update();
        if(changed)changed(hue,sat);
    }
};
static QJsonObject parseCube(const QString &text,const QString &name){QJsonObject lut{{s("name"),name.left(200)},{s("size"),0},{s("min"),QJsonArray{0,0,0}},{s("max"),QJsonArray{1,1,1}}};QJsonArray data;bool seen=false;
    for(auto line:text.split(QLatin1Char('\n'))){line=line.section(QLatin1Char('#'),0,0).trimmed();if(line.isEmpty())continue;const auto parts=line.simplified().split(QLatin1Char(' '));const auto key=parts[0];
        if(key==s("TITLE")){const int first=line.indexOf(QLatin1Char('"')),last=line.lastIndexOf(QLatin1Char('"'));if(first<0||last<=first)throw std::runtime_error("Invalid LUT title");lut[s("name")]=line.mid(first+1,last-first-1).left(200);}
        else if(key==s("LUT_3D_SIZE")){if(seen||parts.size()!=2)throw std::runtime_error("Duplicate LUT size");seen=true;bool ok=false;const int size=parts[1].toInt(&ok);if(!ok||size<2||size>65)throw std::runtime_error("LUT size must be 2-65");lut[s("size")]=size;}
        else if(key==s("DOMAIN_MIN")||key==s("DOMAIN_MAX")){if(parts.size()!=4)throw std::runtime_error("Invalid LUT domain");QJsonArray range;for(int i=1;i<4;++i){bool ok=false;const double value=parts[i].toDouble(&ok);if(!ok||!std::isfinite(value)||value< -16||value>16)throw std::runtime_error("Invalid LUT range");range.append(value);}lut[key==s("DOMAIN_MIN")?s("min"):s("max")]=range;}
        else {if(!seen||parts.size()!=3)throw std::runtime_error("Only standard 3D cube LUT is supported");for(const auto &part:parts){bool ok=false;const double value=part.toDouble(&ok);if(!ok||!std::isfinite(value)||value< -16||value>16)throw std::runtime_error("Invalid LUT sample");data.append(value);}const int n=lut.value(s("size")).toInt();if(data.size()>n*n*n*3)throw std::runtime_error("Too many LUT samples");}}
    const int n=lut.value(s("size")).toInt();if(n<2||data.size()!=n*n*n*3)throw std::runtime_error("Incomplete LUT");const auto low=lut.value(s("min")).toArray(),high=lut.value(s("max")).toArray();for(int i=0;i<3;++i)if(high[i].toDouble()<=low[i].toDouble())throw std::runtime_error("Invalid LUT bounds");lut[s("data")]=data;return lut;
}
QJsonObject editableAdjustmentValues(const QString &kind,QJsonObject values){
    if(kind==s("curves")&&!values.contains(s("points"))){values[s("interpolation")]=s("smooth");QJsonArray points;const int segments=values.value(s("amount")).toDouble()==0?1:16;for(int i=0;i<=segments;++i){const double input=std::round(i/double(segments)*255),x=input/255,output=std::clamp(255*(x+values.value(s("amount")).toDouble()/100*(3*x*x-2*x*x*x-x)),0.,255.);points.append(QJsonArray{input,output});}values[s("points")]=QJsonObject{{s("rgb"),points}};}
    if(kind==s("photo")||kind==s("gradientMap")){if(!values.contains(s("color")))values[s("color")]=kind==s("gradientMap")?s("#000000"):s("#ec8d32");if(!values.contains(s("color2")))values[s("color2")]=s("#ffffff");}
    if(kind==s("selective")&&!values.contains(s("range")))values[s("range")]=s("neutrals");
    if(kind==s("hslMixer")){
        QJsonObject bands=values.value(s("bands")).toObject();
        for(const char *k:{"red","orange","yellow","green","cyan","blue","purple","magenta"}){
            if(!bands.contains(s(k))||bands.value(s(k)).toArray().size()!=3)bands[s(k)]=QJsonArray{0,0,0};
        }
        values[s("bands")]=bands;
    }
    if(kind==s("colorGrading")){
        QJsonObject wheels=values.value(s("wheels")).toObject();
        for(const char *k:{"shadows","midtones","highlights"}){
            if(!wheels.contains(s(k))||wheels.value(s(k)).toArray().size()!=3)wheels[s(k)]=QJsonArray{0,0,0};
        }
        values[s("wheels")]=wheels;
    }
    return values;
}
void adjustmentFields(QFormLayout *form,const QJsonObject &definition,QJsonObject values,const std::function<void(QJsonObject)> &change,const QString &kind){
    auto state=std::make_shared<QJsonObject>(editableAdjustmentValues(kind,std::move(values)));
    for(const auto &value:definition.value(s("fields")).toArray()){const auto field=value.toArray();if(kind==s("curves")&&field[0]==s("amount"))continue;auto *box=new EditorNumber;box->setObjectName(s("parameter-")+field[0].toString());box->setRange(field[3].toDouble(),field[4].toDouble());box->setSingleStep(field[5].toDouble(1));box->setDecimals(field[5].toDouble(1)<1?2:0);box->setValue(state->value(field[0].toString()).toDouble(field[2].toDouble()));form->addRow(field[1].toString(),box);QObject::connect(box,&QDoubleSpinBox::valueChanged,form,[state,change,key=field[0].toString()](double v){(*state)[key]=v;change(*state);});}
    if(state->contains(s("points"))){auto *editor=new CurveEditor;editor->smooth=state->value(s("interpolation"))==s("smooth");editor->points=state->value(s("points")).toObject();auto *channel=new QComboBox;channel->setObjectName(s("parameter-channel"));channel->addItem(QStringLiteral("RGB"),s("rgb"));channel->addItem(QStringLiteral("红"),s("red"));channel->addItem(QStringLiteral("绿"),s("green"));channel->addItem(QStringLiteral("蓝"),s("blue"));form->addRow(QStringLiteral("通道"),channel);form->addRow(editor);QObject::connect(channel,&QComboBox::currentIndexChanged,editor,[editor,channel]{editor->selectChannel(channel->currentData().toString());});editor->changed=[state,editor,change]{(*state)[s("interpolation")]=s("smooth");(*state)[s("points")]=editor->points;change(*state);};
        auto *preset=new QComboBox;preset->setObjectName(s("parameter-curve-preset"));preset->addItems({QStringLiteral("自定义"),QStringLiteral("标准"),QStringLiteral("增强对比"),QStringLiteral("提亮"),QStringLiteral("压暗")});form->insertRow(1,QStringLiteral("预设"),preset);
        auto *coordinates=new QWidget;auto *row=new QHBoxLayout(coordinates);row->setContentsMargins(0,0,0,0);auto *input=new EditorNumber;auto *output=new EditorNumber;input->setObjectName(s("curve-input"));output->setObjectName(s("curve-output"));for(auto *box:{input,output}){box->setRange(0,255);box->setDecimals(0);box->setMaximumWidth(80);box->setMinimumWidth(48);box->setKeyboardTracking(false);}row->addWidget(new QLabel(QStringLiteral("输入")));row->addWidget(input);row->addWidget(new QLabel(QStringLiteral("输出")));row->addWidget(output);form->addRow(coordinates);
        editor->selectionChanged=[editor,input,output]{const auto point=editor->selectedPoint();QSignalBlocker a(input),b(output);input->setValue(point.x());output->setValue(point.y());input->setEnabled(point.x()>0&&point.x()<255);};editor->selectionChanged();
        QObject::connect(input,&QDoubleSpinBox::editingFinished,editor,[editor,input,output]{editor->setSelectedPoint(input->value(),output->value());});QObject::connect(output,&QDoubleSpinBox::editingFinished,editor,[editor,input,output]{editor->setSelectedPoint(input->value(),output->value());});
        QObject::connect(preset,&QComboBox::activated,editor,[editor,state,change](int index){if(!index)return;QJsonArray list;list.append(QJsonArray{0,0});if(index==2){list.append(QJsonArray{64,48});list.append(QJsonArray{192,208});}else if(index==3)list.append(QJsonArray{128,160});else if(index==4)list.append(QJsonArray{128,96});list.append(QJsonArray{255,255});editor->smooth=true;(*state)[s("interpolation")]=s("smooth");editor->points[editor->channel]=list;editor->selectChannel(editor->channel);(*state)[s("points")]=editor->points;change(*state);});}
    if(kind==s("photo")||kind==s("gradientMap")){
        std::function<void()> syncColors;
        std::vector<std::function<void()>> colorSyncs;
        for(const auto &key:kind==s("gradientMap")?QStringList{s("color"),s("midColor"),s("color2")}:QStringList{s("color")}){
            auto *button=new QPushButton;button->setObjectName(s("parameter-")+key);QPointer<QPushButton> safeButton(button);
            const auto sync=[state,safeButton,key]{
                if(!safeButton)return;
                const auto color=state->value(key).toString();
                if(key==s("midColor")&&color.isEmpty()){safeButton->setText(QStringLiteral("未启用（点击设置）"));safeButton->setStyleSheet({});return;}
                safeButton->setText(color);safeButton->setStyleSheet(s("QPushButton { border-left: 24px solid ")+color+s("; }"));
            };
            colorSyncs.push_back(sync);sync();
            const QString rowLabel=key==s("color")?(kind==s("gradientMap")?QStringLiteral("暗部颜色"):QStringLiteral("颜色")):key==s("midColor")?QStringLiteral("中间调颜色"):QStringLiteral("高光颜色");
            form->addRow(rowLabel,button);
            QObject::connect(button,&QPushButton::clicked,form,[state,change,key,safeButton,sync]{
                if(!safeButton)return;
                const QColor startColor=state->value(key).toString().isEmpty()?QColor(s("#808080")):QColor(state->value(key).toString());
                const auto color=chooseNativeColor(startColor,safeButton,QStringLiteral("选择调整颜色"),{},[state,change,key,sync](QColor color){(*state)[key]=color.name();sync();change(*state);});
                if(color.isValid()){(*state)[key]=color.name();sync();change(*state);}
            });
        }
        if(kind==s("gradientMap")){
            auto *rev=new QCheckBox(QStringLiteral("反向渐变"));rev->setObjectName(s("parameter-reverse"));rev->setChecked(state->value(s("reverse")).toBool(false));
            form->addRow(QStringLiteral("方向"),rev);
            QObject::connect(rev,&QCheckBox::toggled,form,[state,change](bool checked){if(checked)(*state)[s("reverse")]=true;else state->remove(s("reverse"));change(*state);});
            auto *preset=new QComboBox;preset->setObjectName(s("parameter-gradientMap-preset"));
            const std::vector<std::tuple<QString,QString,QString,QString>> presets{
                {QStringLiteral("选择预设…"),{},{},{}},
                {QStringLiteral("暖金胶片"),s("#16110e"),s("#c67b35"),s("#fbf1dc")},
                {QStringLiteral("冷调青橙"),s("#0b2232"),s("#3b7c8c"),s("#f4b56a")},
                {QStringLiteral("黑金奢华"),s("#0c0c0e"),s("#b89146"),s("#faf3e0")},
                {QStringLiteral("赛博霓虹"),s("#14082e"),s("#d92b7a"),s("#48f0ff")},
                {QStringLiteral("银盐黑白"),s("#080808"),s("#7c7a76"),s("#f5f3ef")}
            };
            for(const auto &[label,c0,cm,c1]:presets)preset->addItem(label);
            form->insertRow(0,QStringLiteral("质感预设"),preset);
            QObject::connect(preset,&QComboBox::activated,form,[state,change,presets,colorSyncs](int index){
                if(index<=0||index>=int(presets.size()))return;
                const auto &[label,c0,cm,c1]=presets[size_t(index)];
                Q_UNUSED(label);
                (*state)[s("color")]=c0;(*state)[s("midColor")]=cm;(*state)[s("color2")]=c1;
                for(const auto &fn:colorSyncs)fn();
                change(*state);
            });
        }
    }
    if(kind==s("selective")){auto *combo=new QComboBox;combo->setObjectName(s("parameter-range"));const QStringList labels{QStringLiteral("红色"),QStringLiteral("中性色"),QStringLiteral("黑色"),QStringLiteral("白色")},keys{s("reds"),s("neutrals"),s("blacks"),s("whites")};for(int i=0;i<keys.size();++i)combo->addItem(labels[i],keys[i]);combo->setCurrentIndex(std::max(0,combo->findData(state->value(s("range")).toString(s("neutrals")))));form->addRow(QStringLiteral("颜色范围"),combo);QObject::connect(combo,&QComboBox::currentIndexChanged,form,[state,change,combo]{(*state)[s("range")]=combo->currentData().toString();change(*state);});}
    if(kind==s("whiteBalance")){
        auto *pickGray=new QPushButton(QStringLiteral("中性灰吸管校正…"));
        pickGray->setObjectName(s("parameter-whiteBalance-pickGray"));
        form->addRow(QStringLiteral("白平衡取样"),pickGray);
        QPointer<QPushButton> safePick(pickGray);
        QObject::connect(pickGray,&QPushButton::clicked,form,[state,change,form,safePick]{
            if(!safePick)return;
            const QColor chosen=chooseNativeColor(QColor(128,128,128),safePick,QStringLiteral("选择画面中的中性灰 / 白色区域"));
            if(!chosen.isValid())return;
            const auto [temp,tint]=whiteBalanceFromNeutralSample(chosen);
            (*state)[s("temperature")]=temp;
            (*state)[s("tint")]=tint;
            if(auto *parentWidget=safePick->parentWidget()){
                if(auto *tb=parentWidget->findChild<QDoubleSpinBox *>(s("parameter-temperature"))){QSignalBlocker b(tb);tb->setValue(temp);}
                if(auto *tn=parentWidget->findChild<QDoubleSpinBox *>(s("parameter-tint"))){QSignalBlocker b(tn);tn->setValue(tint);}
            }
            change(*state);
        });
    }
    if(kind==s("hslMixer")){
        auto *bandCombo=new QComboBox;
        bandCombo->setObjectName(s("parameter-hslMixer-band"));
        const std::vector<std::tuple<QString,QString,QColor>> bandsMeta{
            {s("red"),QStringLiteral("红色 (Red)"),QColor(225,55,55)},
            {s("orange"),QStringLiteral("橙色 (Orange)"),QColor(235,140,45)},
            {s("yellow"),QStringLiteral("黄色 (Yellow)"),QColor(230,210,50)},
            {s("green"),QStringLiteral("绿色 (Green)"),QColor(65,195,85)},
            {s("cyan"),QStringLiteral("青色 (Cyan)"),QColor(45,195,215)},
            {s("blue"),QStringLiteral("蓝色 (Blue)"),QColor(60,125,235)},
            {s("purple"),QStringLiteral("紫色 (Purple)"),QColor(150,85,225)},
            {s("magenta"),QStringLiteral("品红 (Magenta)"),QColor(225,70,175)}
        };
        for(const auto &[key,label,swatch]:bandsMeta){
            QPixmap px(12,12);px.fill(swatch);
            bandCombo->addItem(QIcon(px),label,key);
        }
        form->addRow(QStringLiteral("目标色相"),bandCombo);
        auto *hueBox=new EditorNumber;hueBox->setObjectName(s("parameter-hslMixer-hue"));hueBox->setRange(-180,180);hueBox->setSingleStep(1);hueBox->setDecimals(0);
        auto *satBox=new EditorNumber;satBox->setObjectName(s("parameter-hslMixer-sat"));satBox->setRange(-100,100);satBox->setSingleStep(1);satBox->setDecimals(0);
        auto *lumBox=new EditorNumber;lumBox->setObjectName(s("parameter-hslMixer-lum"));lumBox->setRange(-100,100);lumBox->setSingleStep(1);lumBox->setDecimals(0);
        form->addRow(QStringLiteral("色相"),hueBox);
        form->addRow(QStringLiteral("饱和度"),satBox);
        form->addRow(QStringLiteral("明度"),lumBox);
        auto *resetBand=new QPushButton(QStringLiteral("重置当前色相"));
        resetBand->setObjectName(s("parameter-hslMixer-reset-band"));
        form->addRow(QString(),resetBand);
        const auto syncFromBand=[state,bandCombo,hueBox,satBox,lumBox]{
            const auto key=bandCombo->currentData().toString();
            const auto arr=state->value(s("bands")).toObject().value(key).toArray();
            const QSignalBlocker bh(hueBox),bs(satBox),bl(lumBox);
            hueBox->setValue(arr.size()==3?arr[0].toDouble():0.);
            satBox->setValue(arr.size()==3?arr[1].toDouble():0.);
            lumBox->setValue(arr.size()==3?arr[2].toDouble():0.);
        };
        const auto commitBand=[state,change,bandCombo,hueBox,satBox,lumBox]{
            const auto key=bandCombo->currentData().toString();
            QJsonObject bands=state->value(s("bands")).toObject();
            bands[key]=QJsonArray{hueBox->value(),satBox->value(),lumBox->value()};
            (*state)[s("bands")]=bands;
            change(*state);
        };
        syncFromBand();
        QObject::connect(bandCombo,&QComboBox::currentIndexChanged,form,syncFromBand);
        QObject::connect(hueBox,&QDoubleSpinBox::valueChanged,form,commitBand);
        QObject::connect(satBox,&QDoubleSpinBox::valueChanged,form,commitBand);
        QObject::connect(lumBox,&QDoubleSpinBox::valueChanged,form,commitBand);
        QObject::connect(resetBand,&QPushButton::clicked,form,[syncFromBand,commitBand,hueBox,satBox,lumBox]{
            {const QSignalBlocker bh(hueBox),bs(satBox),bl(lumBox);hueBox->setValue(0);satBox->setValue(0);lumBox->setValue(0);}
            commitBand();
            syncFromBand();
        });
    }
    if(kind==s("colorGrading")){
        auto *zoneCombo=new QComboBox;
        zoneCombo->setObjectName(s("parameter-colorGrading-zone"));
        zoneCombo->addItem(QStringLiteral("阴影 (Shadows)"),s("shadows"));
        zoneCombo->addItem(QStringLiteral("中间调 (Midtones)"),s("midtones"));
        zoneCombo->addItem(QStringLiteral("高光 (Highlights)"),s("highlights"));
        form->insertRow(0,QStringLiteral("色轮区域"),zoneCombo);
        auto *wheel=new ColorWheelWidget;
        form->insertRow(1,QString(),wheel);
        auto *hueBox=new EditorNumber;hueBox->setObjectName(s("parameter-colorGrading-hue"));hueBox->setRange(0,360);hueBox->setSingleStep(1);hueBox->setDecimals(0);
        auto *satBox=new EditorNumber;satBox->setObjectName(s("parameter-colorGrading-sat"));satBox->setRange(0,100);satBox->setSingleStep(1);satBox->setDecimals(0);
        auto *lumBox=new EditorNumber;lumBox->setObjectName(s("parameter-colorGrading-lum"));lumBox->setRange(-100,100);lumBox->setSingleStep(1);lumBox->setDecimals(0);
        form->insertRow(2,QStringLiteral("色相 °"),hueBox);
        form->insertRow(3,QStringLiteral("饱和度 %"),satBox);
        form->insertRow(4,QStringLiteral("明度"),lumBox);
        auto *resetZone=new QPushButton(QStringLiteral("重置当前色轮"));
        resetZone->setObjectName(s("parameter-colorGrading-reset-zone"));
        form->insertRow(5,QString(),resetZone);
        const auto syncZone=[state,zoneCombo,wheel,hueBox,satBox,lumBox]{
            const auto key=zoneCombo->currentData().toString();
            const auto arr=state->value(s("wheels")).toObject().value(key).toArray();
            const double h=arr.size()==3?arr[0].toDouble():0.;
            const double sVal=arr.size()==3?arr[1].toDouble():0.;
            const double lVal=arr.size()==3?arr[2].toDouble():0.;
            const QSignalBlocker bh(hueBox),bs(satBox),bl(lumBox);
            hueBox->setValue(h);satBox->setValue(sVal);lumBox->setValue(lVal);
            wheel->setHueSat(h,sVal);
        };
        const auto commitZone=[state,change,zoneCombo,wheel,hueBox,satBox,lumBox]{
            const auto key=zoneCombo->currentData().toString();
            QJsonObject wheels=state->value(s("wheels")).toObject();
            wheels[key]=QJsonArray{hueBox->value(),satBox->value(),lumBox->value()};
            (*state)[s("wheels")]=wheels;
            wheel->setHueSat(hueBox->value(),satBox->value());
            change(*state);
        };
        wheel->changed=[hueBox,satBox,commitZone](double h,double sVal){
            {const QSignalBlocker bh(hueBox),bs(satBox);hueBox->setValue(h);satBox->setValue(sVal);}
            commitZone();
        };
        syncZone();
        QObject::connect(zoneCombo,&QComboBox::currentIndexChanged,form,syncZone);
        QObject::connect(hueBox,&QDoubleSpinBox::valueChanged,form,commitZone);
        QObject::connect(satBox,&QDoubleSpinBox::valueChanged,form,commitZone);
        QObject::connect(lumBox,&QDoubleSpinBox::valueChanged,form,commitZone);
        QObject::connect(resetZone,&QPushButton::clicked,form,[hueBox,satBox,lumBox,commitZone]{
            {const QSignalBlocker bh(hueBox),bs(satBox),bl(lumBox);hueBox->setValue(0);satBox->setValue(0);lumBox->setValue(0);}
            commitZone();
        });
    }
    if(kind==s("lookup")||kind==s("lut")||definition.value(s("name")).toString().contains(QStringLiteral("LUT"))||state->contains(s("lut"))){auto *button=new QPushButton(state->value(s("lut")).toObject().value(s("name")).toString(QStringLiteral("导入 .cube LUT…")));button->setObjectName(s("parameter-lut"));form->addRow(button);auto *error=new QLabel;error->setObjectName(s("parameter-lut-error"));error->setWordWrap(true);form->addRow(error);QPointer<QPushButton> safeButton(button);QPointer<QLabel> safeError(error);QObject::connect(button,&QPushButton::clicked,form,[state,change,safeButton,safeError]{if(!safeButton)return;const auto path=QFileDialog::getOpenFileName(safeButton,QStringLiteral("导入 LUT"),{},s("3D LUT (*.cube)"));if(path.isEmpty()||!safeButton)return;try{QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>32*1024*1024)throw std::runtime_error("Cannot read LUT (maximum 32 MiB)");const auto lut=parseCube(QString::fromUtf8(file.readAll()),QFileInfo(path).fileName());(*state)[s("lut")]=lut;if(safeButton)safeButton->setText(lut.value(s("name")).toString());if(safeError)safeError->clear();change(*state);}catch(const std::exception &exception){if(safeError)safeError->setText(QStringLiteral("LUT 导入失败：")+QString::fromUtf8(exception.what()));}});}

}
bool editParameterLayer(QWidget *parent,std::shared_ptr<Document> document,Snapshot prepared,const std::function<void()> &notify,const std::function<bool()> &contextValid){
    const auto id=prepared.activeId();const auto *layer=prepared.find(id);if(!layer||(layer->type()!=s("fill")&&layer->type()!=s("adjustment")))throw std::runtime_error("Expected a prepared new fill or adjustment layer");validateMetadata(ProjectStore::metadata(prepared));const bool existing=document->snapshot().find(id)!=nullptr;const auto type=layer->type();const auto initial=layer->properties.value(type==s("fill")?s("fill"):s("adjustment")).toObject();const QPointer<QWidget> owner=parent;const bool hasOwner=parent!=nullptr;const auto update=[&]{if((!hasOwner||owner)&&notify)notify();};document->begin(existing?QStringLiteral("编辑填充或调整图层"):QStringLiteral("新建填充或调整图层"));const auto serial=document->transactionSerial(),revision=document->revision();bool done=false;const auto rollback=qScopeGuard([&]{if(!done&&document->inTransaction()&&document->transactionSerial()==serial){document->cancel();update();}});
    const auto preview=[&](const QJsonObject &params){if((hasOwner&&!owner)||!document->inTransaction()||document->transactionSerial()!=serial||document->revision()!=revision||(contextValid&&!contextValid()))throw std::runtime_error("The document changed during layer creation");document->preview([&](Snapshot &state){state=prepared;auto *layer=state.find(id);if(type==s("fill"))layer->properties[s("fill")]=params;else{auto adjustment=initial;adjustment[s("values")]=params;layer->properties[s("adjustment")]=adjustment;}validateMetadata(ProjectStore::metadata(state));});update();};
    bool accepted=false;if(type==s("fill")){preview(initial);const auto result=editFill(parent,initial,prepared.size(),false,preview,QColor(initial.value(s("color")).toString()));if(result){preview(*result);accepted=true;}}
    else{const auto definition=schema().value(s("adjustments")).toObject().value(initial.value(s("kind")).toString()).toObject();if(definition.isEmpty())throw std::runtime_error("Unknown adjustment");auto values=editableAdjustmentValues(initial.value(s("kind")).toString(),initial.value(s("values")).toObject());QPointer<QDialog> dialog=new QDialog(parent);const auto cleanup=qScopeGuard([&]{delete dialog.data();});dialog->setObjectName(s("adjustment-dialog"));dialog->setWindowTitle(definition.value(s("name")).toString());auto *layout=new QVBoxLayout(dialog);auto *form=new QFormLayout;layout->addLayout(form);std::exception_ptr dialogFailure;adjustmentFields(form,definition,values,[&](const QJsonObject &v){try{preview(v);}catch(...){dialogFailure=std::current_exception();if(dialog)dialog->reject();}},initial.value(s("kind")).toString());auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,dialog);buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));layout->addWidget(buttons);QObject::connect(buttons,&QDialogButtonBox::accepted,dialog,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);preview(values);accepted=(prepareLegacyDialog(*dialog),dialog->exec())==QDialog::Accepted;if(dialogFailure)std::rethrow_exception(dialogFailure);}
    if(!document->inTransaction()||document->transactionSerial()!=serial||document->revision()!=revision||(contextValid&&!contextValid()))throw std::runtime_error("The document changed before layer creation completed");const bool committed=accepted?document->commit():false;if(!accepted)document->cancel();done=true;update();return committed;
}
void editStyles(QWidget *parent,Document &document,const std::function<void()> &notify,QSettings &settings,Scheduler &scheduler,QColor foreground){
    const auto id=document.snapshot().activeId();const auto *layer=document.snapshot().find(id);
    if(!layer||layerLocked(document.snapshot(),*layer))throw std::runtime_error("Choose an unlocked layer");
    const auto originalLayer=*layer;auto workingLayer=originalLayer;const auto original=layer->properties;auto working=original;auto styles=working.value(s("styles")).toObject();
    const auto definitions=schema().value(s("effects")).toObject();QStringList names{s("blending"),s("bevel"),s("stroke"),s("innerShadow"),s("innerGlow"),s("satin"),s("colorOverlay"),s("gradientOverlay"),s("patternOverlay"),s("outerGlow"),s("dropShadow")};
    QHash<QString,int> selectedInstances;
    const auto selectedEffect=[&](const QString &kind){const auto entries=effectInstances(styles.value(kind).toObject());if(entries.isEmpty())return QJsonObject();return entries.at(std::clamp(selectedInstances.value(kind),0,std::max(0,int(entries.size())-1))).toObject();};
    const auto setEffect=[&](const QString &kind,QJsonObject effect){auto entries=effectInstances(styles.value(kind).toObject());const int index=std::clamp(selectedInstances.value(kind),0,std::max(0,int(entries.size())-1));if(entries.isEmpty())entries.append(effect);else entries[index]=effect;auto first=entries.takeAt(0).toObject();if(!entries.isEmpty())first[s("additional")]=entries;styles[kind]=first;working[s("styles")]=styles;};
    const auto extent=layerSize(*layer);bool gradientEdited=false;std::exception_ptr failure;
    QDialog dialog(parent);dialog.setObjectName(s("styles-dialog"));dialog.setWindowTitle(QStringLiteral("图层样式"));dialog.resize(880,650);
    auto *layout=new QVBoxLayout(&dialog);auto *presetRow=new QHBoxLayout;layout->addLayout(presetRow);
    auto *presets=new QComboBox;presets->setObjectName(s("style-presets"));presetRow->addWidget(presets,1);
    auto *presetName=new QLineEdit;presetName->setObjectName(s("style-preset-name"));presetName->setMaxLength(80);presetName->setPlaceholderText(QStringLiteral("样式名称"));presetRow->addWidget(presetName);
    auto *savePreset=new QPushButton(QStringLiteral("保存样式"));savePreset->setObjectName(s("style-save-preset"));presetRow->addWidget(savePreset);
    auto *row=new QHBoxLayout;layout->addLayout(row,1);auto *sidebar=new QVBoxLayout;row->addLayout(sidebar);
    auto *list=new QListWidget;list->setObjectName(s("styles-list"));list->setMaximumWidth(190);sidebar->addWidget(list,1);
    auto *sample=new RoundedPreviewLabel;sample->setObjectName(s("styles-sample"));sample->setFixedSize(192,192);sidebar->addWidget(sample);
    auto *scroll=new QScrollArea;scroll->setWidgetResizable(true);row->addWidget(scroll,1);auto *panel=new QWidget;auto *form=new QFormLayout(panel);scroll->setWidget(panel);
    auto *error=new QLabel;error->setObjectName(s("styles-error"));error->setWordWrap(true);layout->addWidget(error);
    auto *footer=new QHBoxLayout;layout->addLayout(footer);
    auto *master=new QCheckBox(QStringLiteral("启用图层样式"));master->setObjectName(s("styles-master"));master->setChecked(working.value(s("stylesEnabled")).toBool(true));footer->addWidget(master);
    auto *previewCheck=new QCheckBox(QStringLiteral("在画布上预览"));previewCheck->setObjectName(s("styles-preview"));previewCheck->setChecked(true);footer->addWidget(previewCheck);
    auto *reset=new QPushButton(QStringLiteral("重置"));reset->setObjectName(s("styles-reset"));footer->addWidget(reset);footer->addStretch();
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));footer->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    layout->removeItem(presetRow);layout->removeItem(footer);row->removeWidget(scroll);auto *center=new QVBoxLayout;row->insertLayout(1,center,1);center->addWidget(scroll,1);center->addLayout(presetRow);auto *actions=new QVBoxLayout;row->addLayout(actions);sidebar->removeWidget(sample);footer->removeWidget(buttons);buttons->setOrientation(Qt::Vertical);actions->addWidget(buttons);footer->removeWidget(reset);reset->setText(QStringLiteral("复位"));actions->addWidget(reset);footer->removeWidget(previewCheck);previewCheck->setText(QStringLiteral("预览"));actions->addWidget(previewCheck);actions->addWidget(sample);actions->addStretch();footer->removeWidget(master);sidebar->addWidget(master);delete footer;list->setMinimumWidth(170);auto *identity=new QLabel(QStringLiteral("名称：%1").arg(original.value(s("name")).toString()),&dialog);layout->insertWidget(0,identity);dialog.resize(850,570);
    QJsonArray stored;const auto bytes=settings.value(s("layerStylePresets")).toByteArray();if(bytes.size()<=2*1024*1024)stored=QJsonDocument::fromJson(bytes).array();QJsonArray saved;
    const auto validate=[&](const QJsonObject &properties){auto trial=document.snapshot();trial.find(id)->properties=properties;validateMetadata(ProjectStore::metadata(trial));};
    for(const auto &value:stored){const auto preset=value.toObject();const auto name=preset.value(s("name")).toString();if(name.trimmed().isEmpty()||name.size()>80||!preset.value(s("styles")).isObject())continue;try{auto properties=original;properties[s("styles")]=preset.value(s("styles"));properties[s("fillOpacity")]=preset.value(s("fillOpacity")).toDouble(1);validate(properties);saved.append(preset);if(saved.size()==20)break;}catch(const std::exception &){} }
    const auto refreshPresets=[&]{const QSignalBlocker guard(presets);presets->clear();presets->addItem(QStringLiteral("选择已保存样式…"));for(const auto &entry:saved)presets->addItem(entry.toObject().value(s("name")).toString());};refreshPresets();
    quint64 sampleJob=0;auto generation=std::make_shared<quint64>(0);
    const auto endSample=qScopeGuard([&]{++*generation;if(sampleJob)scheduler.cancel(sampleJob);});
    const auto samplePreview=[&]{
        sample->setProperty("samplePending",true);const auto serial=++*generation;if(sampleJob)scheduler.cancel(sampleJob);const auto properties=working;const auto assetOwner=workingLayer;auto image=std::make_shared<QImage>();QPointer<QLabel> label(sample),message(error);
        const qint64 side=64+2*qint64(std::ceil(effectPadding(properties)/3.));const qint64 reservation=16LL*1024*1024+side*side*80;
        try{sampleJob=scheduler.submit(document.id(),QStringLiteral("图层样式示例"),reservation,[properties,image,assetOwner](const Scheduler::Cancellation &cancel)->QVariant{
            if(cancel->load())return false;QImage source(64,64,QImage::Format_ARGB32_Premultiplied);source.fill(Qt::transparent);{QPainter painter(&source);painter.fillRect(18,18,28,28,QColor(s("#bfbfbf")));}const auto effected=applyEffects(source,properties,1./3,{},assetOwner.attachments);
            QImage result(64,64,QImage::Format_ARGB32_Premultiplied);for(int y=0;y<64;y+=4)for(int x=0;x<64;x+=4){QPainter painter(&result);painter.fillRect(x,y,4,4,QColor((x/4+y/4)%2?150:190,(x/4+y/4)%2?150:190,(x/4+y/4)%2?150:190));}{QPainter painter(&result);painter.setOpacity(properties.value(s("opacity")).toDouble(1));painter.drawImage(0,0,effected);}*image=std::move(result);return true;
        },[generation,serial,label,message,image](const Scheduler::Result &result){if(!label||*generation!=serial)return;label->setProperty("samplePending",false);if(result.cancelled)return;if(!result.error.isEmpty()){if(message)message->setText(result.error);return;}label->setPixmap(QPixmap::fromImage(*image).scaled(192,192,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));});}catch(const std::exception &exception){sample->setProperty("samplePending",false);error->setText(QString::fromUtf8(exception.what()));}
    };
    document.begin(QStringLiteral("图层样式"));
    const auto retainPatternAssets=[&]{QSet<QString> used;const auto all=working.value(s("styles")).toObject();for(auto it=all.begin();it!=all.end();++it)for(const auto &entry:effectInstances(it.value().toObject())){const auto identity=entry.toObject().value(s("patternId")).toString();if(!identity.isEmpty())used.insert(identity);}const auto keys=workingLayer.attachments.keys();for(const auto &key:keys)if((key.startsWith(s("pattern/"))||key.startsWith(s("psdPattern/")))&&!used.contains(key.section(QLatin1Char('/'),1))){workingLayer.attachments.remove(key);workingLayer.attachmentStorage.remove(key);}};
    const auto preview=[&]{try{retainPatternAssets();validate(working);document.preview([&](Snapshot &state){*state.find(id)=previewCheck->isChecked()?workingLayer:originalLayer;state.find(id)->properties=previewCheck->isChecked()?working:original;});notify();samplePreview();}catch(...){failure=std::current_exception();document.cancel();dialog.reject();}};
    std::function<void(int)> select;std::function<void()> syncList;
    const auto enableStyles=[&]{working[s("stylesEnabled")]=true;working[s("stylesModified")]=true;const QSignalBlocker guard(master);master->setChecked(true);};
    syncList=[&]{const QSignalBlocker guard(list);for(int i=1;i<names.size();++i){bool enabled=false;for(const auto &entry:effectInstances(styles.value(names[i]).toObject()))enabled|=entry.toObject().value(s("enabled")).toBool();list->item(i)->setCheckState(enabled?Qt::Checked:Qt::Unchecked);}};
    const auto blendLabels=QStringList{QStringLiteral("正常"),QStringLiteral("正片叠底"),QStringLiteral("滤色"),QStringLiteral("叠加"),QStringLiteral("柔光"),QStringLiteral("强光"),QStringLiteral("变暗"),QStringLiteral("变亮"),QStringLiteral("差值"),QStringLiteral("颜色减淡"),QStringLiteral("颜色加深"),QStringLiteral("线性减淡"),QStringLiteral("线性加深"),QStringLiteral("深色"),QStringLiteral("浅色"),QStringLiteral("亮光"),QStringLiteral("线性光"),QStringLiteral("点光"),QStringLiteral("实色混合"),QStringLiteral("排除"),QStringLiteral("减去"),QStringLiteral("划分"),QStringLiteral("色相"),QStringLiteral("饱和度"),QStringLiteral("颜色"),QStringLiteral("明度")};
    const auto blendValues=QStringList{s("source-over"),s("multiply"),s("screen"),s("overlay"),s("soft-light"),s("hard-light"),s("darken"),s("lighten"),s("difference"),s("color-dodge"),s("color-burn"),s("linear-dodge"),s("linear-burn"),s("darker-color"),s("lighter-color"),s("vivid-light"),s("linear-light"),s("pin-light"),s("hard-mix"),s("exclusion"),s("subtract"),s("divide"),s("hue"),s("saturation"),s("color"),s("luminosity")};
    select=[&](int index){
        while(form->rowCount())form->removeRow(0);if(index<0||index>=names.size())return;const auto kind=names[index];
        auto effect=kind==s("blending")?working:definitions.value(kind).toObject().value(s("defaults")).toObject();if(kind!=s("blending")){const auto given=selectedEffect(kind);for(auto it=given.begin();it!=given.end();++it)effect[it.key()]=it.value();}
        const auto update=[&,kind](const QString &key,const QJsonValue &value){if(kind==s("blending"))working[key]=value;else{auto effect=definitions.value(kind).toObject().value(s("defaults")).toObject();const auto given=selectedEffect(kind);for(auto it=given.begin();it!=given.end();++it)effect[it.key()]=it.value();effect[key]=value;setEffect(kind,effect);enableStyles();syncList();}preview();};
        const auto numeric=[&](const QString &label,const char *key,double low,double high,double multiplier=1,double fallback=0){auto *field=new EditorNumber;field->setObjectName(s("effect-")+s(key));field->setRange(low,high);field->setDecimals(2);field->setValue(effect.value(s(key)).toDouble(fallback)*multiplier);form->addRow(label,field);QObject::connect(field,&QDoubleSpinBox::valueChanged,&dialog,[update,key=s(key),multiplier](double value){update(key,value/multiplier);});};
        const auto choice=[&](const QString &label,const char *key,const QStringList &labels,const QStringList &values,const QString &fallback=s("source-over")){auto *field=new QComboBox;field->setObjectName(s("effect-")+s(key));for(int i=0;i<labels.size();++i)field->addItem(labels[i],values[i]);const int selected=field->findData(effect.value(s(key)).toString(fallback));if(selected>=0)field->setCurrentIndex(selected);form->addRow(label,field);QObject::connect(field,&QComboBox::currentIndexChanged,&dialog,[update,field,key=s(key)]{update(key,field->currentData().toString());});};
        if(kind==s("blending")){choice(QStringLiteral("混合模式"),"blend",blendLabels.mid(0,9),blendValues.mid(0,9));numeric(QStringLiteral("图层不透明度 %"),"opacity",0,100,100,1);numeric(QStringLiteral("填充不透明度 %"),"fillOpacity",0,100,100,1);auto *note=new QLabel(QStringLiteral("填充控制图层内容，图层样式保持独立。"));note->setWordWrap(true);form->addRow(note);return;}
        if(QStringList{s("dropShadow"),s("innerShadow"),s("colorOverlay"),s("gradientOverlay"),s("stroke")}.contains(kind)){
            auto *instances=new QComboBox;instances->setObjectName(s("effect-instance"));const auto entries=effectInstances(styles.value(kind).toObject());for(int i=0;i<std::max(1,int(entries.size()));++i)instances->addItem(QStringLiteral("效果 %1").arg(i+1));instances->setCurrentIndex(selectedInstances.value(kind));form->addRow(QStringLiteral("当前效果"),instances);
            QObject::connect(instances,&QComboBox::currentIndexChanged,&dialog,[&,kind,index](int item){selectedInstances[kind]=item;QTimer::singleShot(0,&dialog,[&,index]{select(index);});});
            auto *controls=new QWidget;auto *actions=new QHBoxLayout(controls);actions->setContentsMargins(0,0,0,0);
            for(const auto &[key,label]:std::vector<std::pair<QString,QString>>{{s("add"),QStringLiteral("添加")},{s("remove"),QStringLiteral("删除")},{s("up"),QStringLiteral("上移")},{s("down"),QStringLiteral("下移")}}){auto *button=new QPushButton(label);button->setObjectName(s("effect-instance-")+key);actions->addWidget(button);const int current=selectedInstances.value(kind);button->setEnabled(key==s("add")?entries.size()<10:key==s("remove")?entries.size()>1:key==s("up")?current>0:current+1<entries.size());QObject::connect(button,&QPushButton::clicked,&dialog,[&,kind,key,index]{auto items=effectInstances(styles.value(kind).toObject());if(items.isEmpty())items.append(definitions.value(kind).toObject().value(s("defaults")));int current=std::clamp(selectedInstances.value(kind),0,int(items.size())-1);if(key==s("add")){auto copy=items[current].toObject();copy[s("enabled")]=true;items.insert(++current,copy);}else if(key==s("remove")){items.removeAt(current);current=std::min(current,int(items.size())-1);}else{const int next=current+(key==s("up")?-1:1);const auto moving=items.takeAt(current);items.insert(next,moving);current=next;}auto first=items.takeAt(0).toObject();if(!items.isEmpty())first[s("additional")]=items;styles[kind]=first;working[s("styles")]=styles;selectedInstances[kind]=current;enableStyles();syncList();preview();QTimer::singleShot(0,&dialog,[&,index]{select(index);});});}form->addRow(controls);
        }
        auto *enabled=new QCheckBox;enabled->setObjectName(s("effect-enabled"));enabled->setChecked(effect.value(s("enabled")).toBool());form->addRow(QStringLiteral("启用"),enabled);QObject::connect(enabled,&QCheckBox::toggled,&dialog,[update](bool checked){update(s("enabled"),checked);});
        numeric(QStringLiteral("不透明度 %"),"opacity",0,100,100);choice(QStringLiteral("混合模式"),"blend",blendLabels,blendValues);
        const auto picker=[&](const QString &label,const char *key){auto *button=new QPushButton(effect.value(s(key)).toString());button->setObjectName(s("effect-")+s(key));form->addRow(label,button);QPointer<QPushButton> safeButton(button);QObject::connect(button,&QPushButton::clicked,&dialog,[safeButton,update,key=s(key)]{if(!safeButton)return;const auto color=chooseNativeColor(QColor(safeButton->text()),safeButton,QStringLiteral("选择颜色"),{},[safeButton,update,key](QColor color){if(safeButton)safeButton->setText(color.name());update(key,color.name());});if(color.isValid()){if(safeButton)safeButton->setText(color.name());update(key,color.name());}});};
        if(kind!=s("gradientOverlay"))picker(QStringLiteral("颜色"),"color");
        if(kind!=s("colorOverlay")&&kind!=s("gradientOverlay"))numeric(QStringLiteral("大小"),"size",0,250);
        if(QStringList{s("dropShadow"),s("innerShadow"),s("satin"),s("bevel"),s("gradientOverlay")}.contains(kind))numeric(QStringLiteral("角度 °"),"angle",-360,360);
        if(QStringList{s("dropShadow"),s("innerShadow"),s("satin")}.contains(kind))numeric(QStringLiteral("距离"),"distance",0,1000);
        if(kind==s("dropShadow")||kind==s("outerGlow"))numeric(QStringLiteral("扩展 %"),"spread",0,100);
        if(kind==s("stroke")){choice(QStringLiteral("填充类型"),"strokeFill",{QStringLiteral("颜色"),QStringLiteral("渐变"),QStringLiteral("图案")},{s("color"),s("gradient"),s("pattern")});}if(kind==s("stroke"))choice(QStringLiteral("位置"),"position",{QStringLiteral("外部"),QStringLiteral("居中"),QStringLiteral("内部")},{s("outside"),s("center"),s("inside")});
        if(kind==s("innerGlow"))choice(QStringLiteral("来源"),"source",{QStringLiteral("边缘"),QStringLiteral("中心")},{s("edge"),s("center")});
        if(kind==s("patternOverlay")||kind==s("bevel"))picker(QStringLiteral("第二颜色"),"color2");
        if(kind==s("patternOverlay"))choice(QStringLiteral("图案"),"pattern",{QStringLiteral("棋盘"),QStringLiteral("条纹"),QStringLiteral("圆点"),QStringLiteral("图片图案")},{s("checker"),s("stripes"),s("dots"),s("image")});
        if(kind==s("gradientOverlay")||kind==s("stroke")){
            auto *button=new QPushButton(QStringLiteral("编辑渐变色标…"));button->setObjectName(s("effect-gradient-editor"));form->addRow(button);
            QObject::connect(button,&QPushButton::clicked,&dialog,[&,kind]{
                const auto previousStyles=styles,previousWorking=working;auto effect=definitions.value(kind).toObject().value(s("defaults")).toObject();const auto given=selectedEffect(kind);for(auto it=given.begin();it!=given.end();++it)effect[it.key()]=it.value();auto gradient=effect.value(s("gradient")).toObject();
                if(gradient.isEmpty())gradient={{s("type"),effect.value(s("gradientType")).toString(s("linear"))},{s("stops"),QJsonArray{QJsonObject{{s("position"),0},{s("color"),effect.value(s("color")).toString(s("#000000"))},{s("opacity"),1}},QJsonObject{{s("position"),1},{s("color"),effect.value(s("color2")).toString(s("#ffffff"))},{s("opacity"),1}}}}};
                gradient[s("reverse")]=gradient.value(s("reverse")).toBool()!=effect.value(s("reverse")).toBool();
                const auto radians=effect.value(s("angle")).toDouble()*std::numbers::pi/180;if(!gradient.contains(s("start")))gradient[s("start")]=QJsonObject{{s("x"),.5},{s("y"),.5}};if(!gradient.contains(s("end")))gradient[s("end")]=QJsonObject{{s("x"),.5+std::cos(radians)*.5},{s("y"),.5+std::sin(radians)*.5}};
                const auto apply=[&](const QJsonObject &fill){auto effect=definitions.value(kind).toObject().value(s("defaults")).toObject();const auto given=selectedEffect(kind);for(auto it=given.begin();it!=given.end();++it)effect[it.key()]=it.value();auto gradient=fill.value(s("gradient")).toObject();gradient.remove(s("start"));gradient.remove(s("end"));const auto stops=gradient.value(s("stops")).toArray();if(stops.isEmpty())return;if(kind==s("stroke"))effect[s("strokeFill")]=s("gradient");effect[s("gradient")]=gradient;effect[s("gradientType")]=gradient.value(s("type"));effect[s("color")]=stops.first().toObject().value(s("color"));effect[s("color2")]=stops.last().toObject().value(s("color"));effect[s("reverse")]=false;setEffect(kind,effect);enableStyles();preview();};
                QJsonObject fill{{s("kind"),s("gradient")},{s("gradient"),gradient},{s("opacity"),1}};const auto result=editFill(&dialog,fill,extent,true,apply,foreground,true);
                if(result){apply(*result);gradientEdited=true;}else{styles=previousStyles;working=previousWorking;{const QSignalBlocker guard(master);master->setChecked(working.value(s("stylesEnabled")).toBool(true));}syncList();preview();}select(list->currentRow());
            });
        }
        if(QStringList{s("dropShadow"),s("innerShadow"),s("innerGlow"),s("outerGlow"),s("satin")}.contains(kind)){
            numeric(QStringLiteral("杂色 %"),"noise",0,100);numeric(QStringLiteral("范围 %"),"range",1,100,1,100);
            auto *contour=new QLineEdit;contour->setObjectName(s("effect-contour-points"));QStringList points;for(const auto &value:effect.value(s("fxContour")).toArray()){const auto point=value.toObject();points<<QString::number(point.value(s("x")).toDouble(),'g',4)+QLatin1Char(':')+QString::number(point.value(s("y")).toDouble(),'g',4);}contour->setText(points.isEmpty()?s("0:0 1:1"):points.join(QLatin1Char(' ')));contour->setToolTip(QStringLiteral("轮廓节点 x:y，范围 0–1，按 x 递增，例如 0:0 0.5:1 1:0"));form->addRow(QStringLiteral("轮廓节点"),contour);QObject::connect(contour,&QLineEdit::editingFinished,&dialog,[contour,update]{QJsonArray curve;double previous=-1;for(const auto &token:contour->text().simplified().split(QLatin1Char(' '),Qt::SkipEmptyParts)){const auto pair=token.split(QLatin1Char(':'));if(pair.size()!=2)return;bool okX=false,okY=false;const double x=pair[0].toDouble(&okX),y=pair[1].toDouble(&okY);if(!okX||!okY||x<0||x>1||y<0||y>1||x<=previous)return;previous=x;curve.append(QJsonObject{{s("x"),x},{s("y"),y}});}if(curve.size()>=2&&curve.size()<=32)update(s("fxContour"),curve);});
        }
        if(kind==s("patternOverlay")||kind==s("stroke")||kind==s("bevel")){
            if(!effect.value(s("patternId")).toString().isEmpty()){numeric(QStringLiteral("图案缩放 %"),"patternScale",1,1000,1,100);if(kind==s("patternOverlay"))numeric(QStringLiteral("图案角度 °"),"patternAngle",-360,360);numeric(QStringLiteral("图案水平偏移"),"phaseX",-100000,100000);numeric(QStringLiteral("图案垂直偏移"),"phaseY",-100000,100000);}
            auto *loadPattern=new QPushButton(QStringLiteral("载入图案图片…"));loadPattern->setObjectName(s("effect-load-pattern"));form->addRow(loadPattern);QObject::connect(loadPattern,&QPushButton::clicked,&dialog,[&,kind,update]{const auto path=QFileDialog::getOpenFileName(&dialog,QStringLiteral("载入图案"),{},QStringLiteral("图片 (*.png *.jpg *.jpeg *.tif *.tiff *.bmp *.webp)"));if(path.isEmpty())return;try{QImageReader reader(path);const auto size=reader.size();if(!size.isValid()||size.width()>8192||size.height()>8192||qint64(size.width())*size.height()>16LL*1024*1024)throw std::runtime_error("Pattern image exceeds decode workspace");auto image=reader.read();if(image.isNull())throw std::runtime_error("Cannot decode pattern image");if(image.colorSpace().isValid())image.convertToColorSpace(QColorSpace(QColorSpace::SRgb));const auto identity=QUuid::createUuid().toString(QUuid::WithoutBraces);QByteArray png;QBuffer buffer(&png);buffer.open(QIODevice::WriteOnly);if(!image.save(&buffer,"PNG"))throw std::runtime_error("Cannot encode pattern");setLayerAttachment(workingLayer,s("pattern/")+identity,png);setLayerAttachment(workingLayer,s("psdPattern/")+identity,encodePsdPattern(identity,QFileInfo(path).completeBaseName(),image));update(s("patternId"),identity);update(s("pattern"),s("image"));if(kind==s("stroke"))update(s("strokeFill"),s("pattern"));if(kind==s("bevel"))update(s("texture"),true);select(list->currentRow());}catch(const std::exception &e){error->setText(QString::fromUtf8(e.what()));}});
        }
        if(kind==s("gradientOverlay")){numeric(QStringLiteral("缩放 %"),"gradientScale",1,1000,1,100);numeric(QStringLiteral("水平偏移 %"),"offsetX",-100,100);numeric(QStringLiteral("垂直偏移 %"),"offsetY",-100,100);}
        if(kind==s("bevel")){choice(QStringLiteral("样式"),"bevelStyle",{QStringLiteral("内斜面"),QStringLiteral("外斜面"),QStringLiteral("浮雕"),QStringLiteral("枕状浮雕")},{s("InrB"),s("OtrB"),s("Embs"),s("PlEb")});numeric(QStringLiteral("软化"),"soften",0,250);choice(QStringLiteral("高光混合"),"highlightBlend",blendLabels,blendValues,s("screen"));choice(QStringLiteral("阴影混合"),"shadowBlend",blendLabels,blendValues,s("multiply"));}
        if(kind==s("satin")){auto *field=new QCheckBox;field->setObjectName(s("effect-invert"));field->setChecked(effect.value(s("invert")).toBool());form->addRow(QStringLiteral("反相"),field);QObject::connect(field,&QCheckBox::toggled,&dialog,[update](bool value){update(s("invert"),value);});}
        if(kind==s("bevel")){numeric(QStringLiteral("深度 %"),"depth",0,1000);numeric(QStringLiteral("高度角 °"),"altitude",0,90);numeric(QStringLiteral("阴影不透明度 %"),"shadowOpacity",0,100,100);choice(QStringLiteral("方向"),"direction",{QStringLiteral("上"),QStringLiteral("下")},{s("up"),s("down")});choice(QStringLiteral("轮廓"),"contour",{QStringLiteral("线性"),QStringLiteral("锥形"),QStringLiteral("环形")},{s("linear"),s("cone"),s("ring")});auto *texture=new QCheckBox;texture->setObjectName(s("effect-texture"));texture->setChecked(effect.value(s("texture")).toBool());form->addRow(QStringLiteral("纹理"),texture);QObject::connect(texture,&QCheckBox::toggled,&dialog,[update](bool value){update(s("texture"),value);});numeric(QStringLiteral("纹理深度 %"),"textureDepth",0,100);}
    };
    for(int i=0;i<names.size();++i){auto *item=new QListWidgetItem(i?definitions.value(names[i]).toObject().value(s("name")).toString():QStringLiteral("混合选项"),list);item->setData(Qt::UserRole,names[i]);if(i)item->setFlags(item->flags()|Qt::ItemIsUserCheckable);}syncList();
    QObject::connect(list,&QListWidget::currentRowChanged,&dialog,[&](int index){select(index);});list->setCurrentRow(0);
    QObject::connect(list,&QListWidget::itemChanged,&dialog,[&](QListWidgetItem *item){const auto kind=item->data(Qt::UserRole).toString();if(kind==s("blending"))return;auto effect=definitions.value(kind).toObject().value(s("defaults")).toObject();const auto given=selectedEffect(kind);for(auto it=given.begin();it!=given.end();++it)effect[it.key()]=it.value();effect[s("enabled")]=item->checkState()==Qt::Checked;auto items=effectInstances(styles.value(kind).toObject());if(items.isEmpty())items.append(effect);for(int i=0;i<items.size();++i){auto entry=items[i].toObject();entry[s("enabled")]=effect.value(s("enabled"));items[i]=entry;}auto first=items.takeAt(0).toObject();if(!items.isEmpty())first[s("additional")]=items;styles[kind]=first;working[s("styles")]=styles;enableStyles();preview();if(names.value(list->currentRow())==kind)select(list->currentRow());});
    QObject::connect(master,&QCheckBox::toggled,&dialog,[&](bool value){working[s("stylesEnabled")]=value;preview();});QObject::connect(previewCheck,&QCheckBox::toggled,&dialog,[&]{preview();});
    QObject::connect(reset,&QPushButton::clicked,&dialog,[&]{styles={};working[s("styles")]=styles;working[s("opacity")]=1;working[s("fillOpacity")]=1;working[s("blend")]=s("source-over");enableStyles();syncList();list->setCurrentRow(0);select(0);preview();});
    QObject::connect(savePreset,&QPushButton::clicked,&dialog,[&]{const auto name=presetName->text().trimmed();if(name.isEmpty()){presetName->setFocus();return;}QJsonObject assets;for(auto it=workingLayer.attachments.begin();it!=workingLayer.attachments.end();++it)if(it.key().startsWith(s("pattern/"))||it.key().startsWith(s("psdPattern/")))assets[it.key()]=QString::fromLatin1(it.value().toBase64());QJsonArray next{QJsonObject{{s("name"),name},{s("styles"),styles},{s("patternAssets"),assets},{s("fillOpacity"),working.value(s("fillOpacity")).toDouble(1)}}};for(const auto &entry:saved)if(entry.toObject().value(s("name")).toString()!=name&&next.size()<20)next.append(entry);const auto encoded=QJsonDocument(next).toJson(QJsonDocument::Compact);if(encoded.size()>2*1024*1024){error->setText(QStringLiteral("图案超过本机样式库的 2 MiB 容量；图层和项目仍保留完整图案，请使用项目保存。"));return;}settings.setValue(s("layerStylePresets"),encoded);settings.sync();if(settings.status()!=QSettings::NoError){error->setText(QStringLiteral("样式预设无法写入当前配置目录。"));return;}saved=next;refreshPresets();error->setText(QStringLiteral("样式已保存在本机，可应用到其他图层。"));});
    QObject::connect(presets,&QComboBox::currentIndexChanged,&dialog,[&](int index){if(index<1||index>saved.size())return;const auto preset=saved[index-1].toObject();const auto assets=preset.value(s("patternAssets")).toObject();for(auto it=assets.begin();it!=assets.end();++it)if(it.key().startsWith(s("pattern/"))||it.key().startsWith(s("psdPattern/")))setLayerAttachment(workingLayer,it.key(),QByteArray::fromBase64(it.value().toString().toLatin1()));styles=preset.value(s("styles")).toObject();working[s("styles")]=styles;working[s("fillOpacity")]=preset.value(s("fillOpacity")).toDouble(1);enableStyles();syncList();list->setCurrentRow(0);select(0);preview();});
    samplePreview();
    try{
        const auto result=(prepareLegacyDialog(dialog),dialog.exec());if(failure)std::rethrow_exception(failure);
        if(result==QDialog::Accepted){const auto comparable=[](const QJsonObject &p){return QJsonObject{{s("styles"),p.value(s("styles")).toObject()},{s("stylesEnabled"),p.value(s("stylesEnabled")).toBool(true)},{s("blend"),p.value(s("blend")).toString(s("source-over"))},{s("opacity"),p.value(s("opacity")).toDouble(1)},{s("fillOpacity"),p.value(s("fillOpacity")).toDouble(1)}};};if(comparable(working)==comparable(original)&&workingLayer.attachments==originalLayer.attachments)working=original;validate(working);document.preview([&](Snapshot &state){*state.find(id)=workingLayer;state.find(id)->properties=working;});const bool changed=document.commit();if(changed&&gradientEdited){const auto effect=selectedEffect(s("gradientOverlay"));auto gradient=effect.value(s("gradient")).toObject();gradient.remove(s("start"));gradient.remove(s("end"));settings.setValue(s("gradient/defaults"),QJsonDocument(gradient).toJson(QJsonDocument::Compact));settings.setValue(s("gradient/colorSource"),s("custom"));settings.setValue(s("gradient/opacity"),effect.value(s("opacity")).toDouble(1));}}
        else document.cancel();notify();
    }catch(...){document.cancel();notify();throw;}
}
}
