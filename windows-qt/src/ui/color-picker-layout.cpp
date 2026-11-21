#include "editor-theme.h"
#include <QPainterPath>
#include "editor-number.h"
#include "color-picker-layout.h"
#include "domain/color-values.h"
#include <QColorDialog>
#include <QButtonGroup>
#include <QCheckBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>
#include <array>
#include <functional>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
class ColorMap final:public QWidget {
public:
    QColor color;double hue=0;int channel=0;bool strip=false;std::function<void(QColor)> changed;
    ColorMap(bool hueStrip,QWidget *parent):QWidget(parent),strip(hueStrip){setFixedSize(strip?19:256,256);setCursor(Qt::CrossCursor);}
    QColor at(double x,double y,const std::array<double,3> *precomputedLab=nullptr)const{
        const double v=1-y,h=std::min(x,.999999);const auto lab=precomputedLab?*precomputedLab:pickerLab(color);
        if(strip){switch(channel){case 0:return QColor::fromHsvF(std::min(v,.999999),1,1);case 1:return QColor::fromHsvF(hue,v,color.valueF());case 2:return QColor::fromHsvF(hue,color.hsvSaturationF(),v);case 3:return QColor::fromRgbF(v,color.greenF(),color.blueF());case 4:return QColor::fromRgbF(color.redF(),v,color.blueF());case 5:return QColor::fromRgbF(color.redF(),color.greenF(),v);case 6:return pickerFromLab({v*100,lab[1],lab[2]});case 7:return pickerFromLab({lab[0],v*255-128,lab[2]});default:return pickerFromLab({lab[0],lab[1],v*255-128});}}
        switch(channel){case 0:return QColor::fromHsvF(hue,x,v);case 1:return QColor::fromHsvF(h,color.hsvSaturationF(),v);case 2:return QColor::fromHsvF(h,v,color.valueF());case 3:return QColor::fromRgbF(color.redF(),v,x);case 4:return QColor::fromRgbF(v,color.greenF(),x);case 5:return QColor::fromRgbF(x,v,color.blueF());case 6:return pickerFromLab({lab[0],x*255-128,v*255-128});case 7:return pickerFromLab({v*100,lab[1],x*255-128});default:return pickerFromLab({v*100,x*255-128,lab[2]});}
    }
    QPointF cursor()const{const auto lab=pickerLab(color);if(strip){double v=channel==0?hue:channel==1?color.hsvSaturationF():channel==2?color.valueF():channel==3?color.redF():channel==4?color.greenF():channel==5?color.blueF():channel==6?lab[0]/100:(lab[size_t(channel-6)]+128)/255;return {0,1-std::clamp(v,0.,1.)};}switch(channel){case 0:return {color.hsvSaturationF(),1-color.valueF()};case 1:return {hue,1-color.valueF()};case 2:return {hue,1-color.hsvSaturationF()};case 3:return {color.blueF(),1-color.greenF()};case 4:return {color.blueF(),1-color.redF()};case 5:return {color.redF(),1-color.greenF()};case 6:return {(lab[1]+128)/255,1-(lab[2]+128)/255};case 7:return {(lab[2]+128)/255,1-lab[0]/100};default:return {(lab[1]+128)/255,1-lab[0]/100};}}
    void paintEvent(QPaintEvent *)override{
        if(cache_.isNull()||cacheColor_!=color||cacheHue_!=hue||cacheChannel_!=channel){const auto lab=pickerLab(color);cache_=QImage(strip?1:256,256,QImage::Format_RGB32);for(int y=0;y<256;++y)for(int x=0;x<cache_.width();++x)cache_.setPixelColor(x,y,at(x/255.,y/255.,&lab));cacheColor_=color;cacheHue_=hue;cacheChannel_=channel;}
        QPainter painter(this);painter.setRenderHint(QPainter::Antialiasing);QPainterPath clip;clip.addRoundedRect(QRectF(rect()),strip?3:5,strip?3:5);painter.setClipPath(clip);painter.drawImage(rect(),cache_);const auto point=cursor();if(strip){const int y=qRound(point.y()*255);painter.setPen(QPen(Qt::black,3));painter.drawLine(0,y,width(),y);painter.setPen(QPen(Qt::white,1));painter.drawLine(0,y,width(),y);}else{const QPointF center(std::clamp(point.x(),0.,1.)*255,std::clamp(point.y(),0.,1.)*255);painter.setPen(QPen(Qt::black,2));painter.drawEllipse(center,5,5);painter.setPen(QPen(Qt::white,1));painter.drawEllipse(center,4,4);}
    }
    void select(QPointF point){const double x=std::clamp(point.x()/(width()-1),0.,1.),y=std::clamp(point.y()/255,0.,1.);if(strip&&channel==0){hue=std::min(1-y,.999999);color=QColor::fromHsvF(hue,color.hsvSaturationF(),color.valueF());}else color=at(x,y);if(changed)changed(color);update();}
    void mousePressEvent(QMouseEvent *event)override{if(event->button()==Qt::LeftButton)select(event->position());}
    void mouseMoveEvent(QMouseEvent *event)override{if(event->buttons()&Qt::LeftButton)select(event->position());}
private:QImage cache_;QColor cacheColor_;double cacheHue_=-1;int cacheChannel_=-1;
};
void restoreColorPickerLayout(QColorDialog *dialog,QColor original){
    auto *reset=dialog->findChild<QPushButton *>(s("picker-reset"));auto *add=dialog->findChild<QPushButton *>(s("picker-add-swatch"));auto *canvas=dialog->findChild<QPushButton *>(s("picker-canvas"));auto *screen=dialog->findChild<QPushButton *>(s("picker-screen"));auto *palette=dialog->findChild<QScrollArea *>(s("picker-swatches"));
    for(auto *child:dialog->findChildren<QWidget *>(QString(),Qt::FindDirectChildrenOnly))child->hide();delete dialog->layout();
    prepareEditorWindow(*dialog);dialog->setStyleSheet(editorControlStyle()+s("QColorDialog{background:#535353;color:#ddd;font-size:12px;} QLabel,QRadioButton,QCheckBox{color:#ddd;background:transparent;} QLineEdit,QDoubleSpinBox{background:#494949;color:#eee;border:1px solid #777;border-radius:4px;padding:0;min-height:0;} QPushButton{background:transparent;color:#eee;border:1px solid #818181;border-radius:11px;padding:0;min-height:0;} QPushButton:hover{background:#626262;} QPushButton:default{border-color:#ddd;} QPushButton:disabled{color:#888;} QToolButton{color:#ddd;background:transparent;border:0;padding:0;} QRadioButton::indicator,QCheckBox::indicator{width:12px;height:12px;} QRadioButton::indicator{width:10px;height:10px;border:1px solid #969696;border-radius:6px;background:transparent;} QRadioButton::indicator:checked{width:8px;height:8px;border:2px solid #dedede;border-radius:6px;background:#777;} QScrollArea{background:#535353;border:1px solid #777;border-radius:6px;}"));
    auto *layout=new QVBoxLayout(dialog);layout->setContentsMargins(10,10,10,10);layout->setSpacing(8);auto *body=new QWidget(dialog);body->setFixedSize(515,351);layout->addWidget(body);
    auto *square=new ColorMap(false,body),*hue=new ColorMap(true,body);square->setObjectName(s("picker-square"));hue->setObjectName(s("picker-hue"));square->move(0,21);hue->move(268,21);
    auto *web=new QCheckBox(QStringLiteral("只有 Web 颜色"),body);web->setObjectName(s("picker-web-only"));web->setGeometry(0,289,142,22);web->setToolTip(QStringLiteral("将 RGB 各通道限制为 00、33、66、99、CC、FF"));
    canvas->setParent(body);canvas->setText(QStringLiteral("画布"));canvas->setToolTip(QStringLiteral("从当前画布取色，Esc 取消"));canvas->setGeometry(162,289,50,22);canvas->show();if(screen){auto *button=new QPushButton(QStringLiteral("屏幕"),body);button->setObjectName(s("picker-screen-visible"));button->setGeometry(219,289,50,22);button->setToolTip(QStringLiteral("从屏幕取色"));QObject::connect(button,&QPushButton::clicked,screen,&QPushButton::click);}
    auto *newLabel=new QLabel(QStringLiteral("新的"),body);newLabel->setGeometry(316,20,52,17);auto *newColor=new QPushButton(body),*oldColor=new QPushButton(body);newColor->setObjectName(s("picker-new"));oldColor->setObjectName(s("picker-current"));newColor->setGeometry(300,37,60,34);oldColor->setGeometry(300,71,60,34);oldColor->setStyleSheet(s("background:")+original.name()+s(";border:1px solid #333;border-top:0;border-radius:0;border-bottom-left-radius:5px;border-bottom-right-radius:5px;"));oldColor->setToolTip(QStringLiteral("恢复当前颜色"));auto *currentLabel=new QLabel(QStringLiteral("当前"),body);currentLabel->setGeometry(316,106,52,17);QObject::connect(oldColor,&QPushButton::clicked,dialog,[=]{dialog->setCurrentColor(original);});
    auto *accept=new QPushButton(QStringLiteral("确定"),body);accept->setObjectName(s("picker-accept"));accept->setDefault(true);reset->setParent(body);reset->setText(QStringLiteral("复位"));add->setParent(body);add->setText(QStringLiteral("添加到色板"));auto *library=new QPushButton(QStringLiteral("颜色库"),body);std::array<QPushButton *,4> actions{accept,reset,add,library};for(int i=0;i<4;++i){actions[size_t(i)]->setGeometry(409,i==0?0:i==1?34:i==2?75:117,105,26);actions[size_t(i)]->show();}QObject::connect(accept,&QPushButton::clicked,dialog,&QDialog::accept);
    auto *group=new QButtonGroup(dialog);group->setExclusive(true);std::array<QDoubleSpinBox *,6> rgbhsv{};const QStringList keys{s("h"),s("s"),s("v"),s("r"),s("g"),s("b")},names{s("H:"),s("S:"),s("B:"),s("R:"),s("G:"),s("B:")};
    for(int i=0;i<6;++i){const int y=159+i*27;auto *radio=new QRadioButton(names[i],body);radio->setObjectName(s("picker-channel-")+keys[i]);radio->setGeometry(300,y,44,22);group->addButton(radio,i);radio->setChecked(i==0);auto *field=new EditorNumber(body);rgbhsv[size_t(i)]=field;field->setObjectName(s("picker-rgbhsv-")+keys[i]);field->setRange(0,i==0?360:i<3?100:255);field->setDecimals(0);field->setGeometry(346,y,36,22);if(i<3){auto *unit=new QLabel(i==0?QStringLiteral("度"):s("%"),body);unit->setGeometry(387,y,20,22);}QObject::connect(field,&QDoubleSpinBox::valueChanged,dialog,[=](double){auto color=dialog->currentColor();if(i<3)color=QColor::fromHsvF(i==0?std::min(field->value()/360.,.999999):square->hue,i==1?field->value()/100:color.hsvSaturationF(),i==2?field->value()/100:color.valueF());else if(i==3)color.setRed(qRound(field->value()));else if(i==4)color.setGreen(qRound(field->value()));else color.setBlue(qRound(field->value()));dialog->setCurrentColor(color);});}
    int index=0;for(const auto key:{s("L"),s("a"),s("b"),s("C"),s("M"),s("Y"),s("K")}){auto *field=dialog->findChild<QDoubleSpinBox *>(s("picker-")+key);if(!field)continue;const QSignalBlocker guard(field);field->setParent(body);field->setPrefix({});field->setDecimals(0);field->setGeometry(458,159+index*27,44,22);field->show();if(index<3){auto *radio=new QRadioButton(key+s(":"),body);radio->setObjectName(s("picker-channel-")+key);radio->setGeometry(413,159+index*27,44,22);group->addButton(radio,index+6);}else{auto *label=new QLabel(key+s(":"),body);label->setGeometry(439,159+index*27,20,22);auto *unit=new QLabel(s("%"),body);unit->setGeometry(504,159+index*27,14,22);}++index;}
    auto *hexLabel=new QLabel(s("#"),body);hexLabel->setGeometry(300,329,14,22);auto *hex=new QLineEdit(body);hex->setObjectName(s("picker-hex"));hex->setMaxLength(6);hex->setGeometry(317,329,80,22);QObject::connect(hex,&QLineEdit::textEdited,dialog,[=](const QString &value){if(value.size()==6&&QColor(s("#")+value).isValid())dialog->setCurrentColor(QColor(s("#")+value));});
    palette->setParent(dialog);palette->setMinimumWidth(0);palette->setMaximumWidth(16777215);layout->addWidget(palette);palette->hide();QObject::connect(library,&QPushButton::clicked,dialog,[=]{palette->setVisible(!palette->isVisible());dialog->adjustSize();});QObject::connect(add,&QPushButton::clicked,dialog,[=]{palette->show();dialog->adjustSize();});
    const auto sync=[=](QColor color){if(web->isChecked()){const QColor rounded(qRound(color.red()/51.)*51,qRound(color.green()/51.)*51,qRound(color.blue()/51.)*51);if(rounded!=color){dialog->setCurrentColor(rounded);return;}}if(color.hsvHueF()>=0)square->hue=hue->hue=color.hsvHueF();square->color=hue->color=color;square->update();hue->update();newColor->setStyleSheet(s("background:")+color.name()+s(";border:1px solid #333;border-bottom:0;border-radius:0;border-top-left-radius:5px;border-top-right-radius:5px;"));const std::array<double,6> values{square->hue*360,color.hsvSaturationF()*100.,color.valueF()*100.,double(color.red()),double(color.green()),double(color.blue())};for(int i=0;i<6;++i){const QSignalBlocker guard(rgbhsv[size_t(i)]);rgbhsv[size_t(i)]->setValue(values[size_t(i)]);}if(!hex->hasFocus())hex->setText(color.name().mid(1));};
    QObject::connect(group,&QButtonGroup::idClicked,dialog,[=](int channel){square->channel=hue->channel=channel;square->update();hue->update();});square->changed=hue->changed=[=](QColor color){dialog->setCurrentColor(color);};QObject::connect(dialog,&QColorDialog::currentColorChanged,dialog,sync);QObject::connect(web,&QCheckBox::toggled,dialog,[=]{sync(dialog->currentColor());});sync(dialog->currentColor());hex->setText(dialog->currentColor().name().mid(1));hex->setFocus();hex->selectAll();dialog->adjustSize();
}
}
