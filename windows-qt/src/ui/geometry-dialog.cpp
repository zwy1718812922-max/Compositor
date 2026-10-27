#include "rounded-preview.h"
#include "editor-number.h"
#include "geometry-dialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <cmath>
#include <vector>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
GeometryDialog::GeometryDialog(QSize original,double dpi,bool image,QWidget *parent):QDialog(parent),original_(original),image_(image),widthPixels_(original.width()),heightPixels_(original.height()){
    const auto prefix=image?s("image"):s("canvas");setObjectName(prefix+s("-size-dialog"));setWindowTitle(image?QStringLiteral("图像大小"):QStringLiteral("画布大小"));auto *layout=new QHBoxLayout(this);fields_=new QWidget(this);auto *left=new QVBoxLayout(fields_);auto *form=new QFormLayout;left->addLayout(form);layout->addWidget(fields_);
    presets_=new QComboBox(this);presets_->setObjectName(s("image-preset"));presets_->addItems({QStringLiteral("原始尺寸"),QStringLiteral("50%"),QStringLiteral("200%"),QStringLiteral("高清 1920 × 1080"),QStringLiteral("A4 · 2480 × 3508 · 300 ppi")});if(image)form->addRow(QStringLiteral("预设"),presets_);else presets_->hide();
    width_=new EditorNumber(this);height_=new EditorNumber(this);width_->setObjectName(prefix+s("-width"));height_->setObjectName(prefix+s("-height"));for(auto *field:{width_,height_}){field->setDecimals(6);field->setRange(1,16384);}form->addRow(QStringLiteral("宽度"),width_);form->addRow(QStringLiteral("高度"),height_);
    unit_=new QComboBox(this);unit_->setObjectName(prefix+s("-unit"));for(const auto &[key,label]:std::vector<std::pair<QString,QString>>{{s("px"),QStringLiteral("像素")},{s("in"),QStringLiteral("英寸")},{s("cm"),QStringLiteral("厘米")},{s("mm"),QStringLiteral("毫米")},{s("pt"),QStringLiteral("点")}})unit_->addItem(label,key);form->addRow(QStringLiteral("单位"),unit_);
    resolution_=new EditorNumber(this);resolution_->setObjectName(s("image-resolution"));resolution_->setRange(1,9600);resolution_->setDecimals(6);resolution_->setSuffix(s(" ppi"));resolution_->setValue(dpi);if(image)form->addRow(QStringLiteral("分辨率"),resolution_);else resolution_->hide();
    linked_=new QCheckBox(QStringLiteral("保持宽高比例"),this);linked_->setObjectName(s("image-linked"));linked_->setChecked(true);resample_=new QCheckBox(QStringLiteral("重新采样像素"),this);resample_->setObjectName(s("image-resample"));resample_->setChecked(true);method_=new QComboBox(this);method_->setObjectName(s("image-method"));for(const auto &[key,label]:std::vector<std::pair<QString,QString>>{{s("auto"),QStringLiteral("自动")},{s("nearest"),QStringLiteral("最近邻")},{s("bilinear"),QStringLiteral("双线性")},{s("high"),QStringLiteral("高质量")}})method_->addItem(label,key);
    if(image){form->addRow(linked_);form->addRow(resample_);form->addRow(QStringLiteral("采样方法"),method_);}else{linked_->hide();resample_->hide();method_->hide();}
    anchor_=new QComboBox(this);anchor_->setObjectName(s("canvas-anchor"));const QStringList labels{QStringLiteral("左上"),QStringLiteral("上中"),QStringLiteral("右上"),QStringLiteral("左中"),QStringLiteral("居中"),QStringLiteral("右中"),QStringLiteral("左下"),QStringLiteral("下中"),QStringLiteral("右下")};for(int row=0;row<3;++row)for(int col=0;col<3;++col)anchor_->addItem(labels[row*3+col],QPointF(col/2.,row/2.));anchor_->setCurrentIndex(4);if(image)anchor_->hide();else form->addRow(QStringLiteral("锚点"),anchor_);
    auto *right=new QVBoxLayout;layout->addLayout(right);preview_=new RoundedPreviewLabel(this);preview_->setObjectName(prefix+s("-preview"));preview_->setFixedSize(240,240);preview_->setAlignment(Qt::AlignCenter);preview_->setText(QStringLiteral("正在准备预览…"));right->addWidget(preview_);message_=new QLabel(image?QStringLiteral("保留可编辑图层、蒙版和文字。"):QStringLiteral("画布外的图层像素仍会保留。"),this);message_->setObjectName(prefix+s("-message"));message_->setWordWrap(true);message_->setMaximumWidth(260);right->addWidget(message_);right->addStretch();buttons_=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,this);buttons_->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用"));buttons_->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));right->addWidget(buttons_);
    connect(buttons_,&QDialogButtonBox::accepted,this,&GeometryDialog::accept);connect(buttons_,&QDialogButtonBox::rejected,this,&GeometryDialog::reject);
    connect(width_,&QDoubleSpinBox::valueChanged,this,[this](double v){changeDimension(true,v);});connect(height_,&QDoubleSpinBox::valueChanged,this,[this](double v){changeDimension(false,v);});connect(unit_,&QComboBox::currentIndexChanged,this,[this]{sync();});connect(anchor_,&QComboBox::currentIndexChanged,this,[this]{updatePreview();});connect(resolution_,&QDoubleSpinBox::valueChanged,this,[this]{if(!updating_)sync();});
    connect(resample_,&QCheckBox::toggled,this,[this](bool enabled){widthPixels_=original_.width();heightPixels_=original_.height();method_->setEnabled(enabled);linked_->setEnabled(enabled);if(!enabled&&unit_->currentData()==s("px"))unit_->setCurrentIndex(unit_->findData(s("cm")));sync();});
    connect(presets_,&QComboBox::activated,this,[this](int index){resample_->setChecked(true);QSize target=original_;if(index==1)target={std::max(1,qRound(original_.width()/2.)),std::max(1,qRound(original_.height()/2.))};if(index==2)target=original_*2;if(index==3)target={1920,1080};if(index==4)target={2480,3508};if(target.width()>16384||target.height()>16384){showError(QStringLiteral("该预设超出 16384 像素限制。"));return;}widthPixels_=target.width();heightPixels_=target.height();if(index==4){QSignalBlocker guard(resolution_);resolution_->setValue(300);}sync();});sync();
}
double GeometryDialog::unitFactor()const{const auto key=unit_->currentData().toString();const double dpi=resolution();return key==s("in")?dpi:key==s("cm")?dpi/2.54:key==s("mm")?dpi/25.4:key==s("pt")?dpi/72:1.;}
QSize GeometryDialog::targetSize()const{return {qRound(widthPixels_),qRound(heightPixels_)};}
double GeometryDialog::resolution()const{return resolution_->value();}
bool GeometryDialog::resampling()const{return image_&&resample_->isChecked();}
QString GeometryDialog::method()const{return method_->currentData().toString();}
QPointF GeometryDialog::anchor()const{return anchor_->currentData().toPointF();}
void GeometryDialog::sync(){updating_=true;QSignalBlocker w(width_),h(height_);const double multiplier=unitFactor();for(auto *field:{width_,height_})field->setRange(1/multiplier,16384/multiplier);width_->setValue(widthPixels_/multiplier);height_->setValue(heightPixels_/multiplier);updating_=false;updatePreview();}
void GeometryDialog::changeDimension(bool width,double value){if(updating_)return;if(image_&&!resampling()){const double oldPixels=width?original_.width():original_.height(),dpi=resolution();double newDpi=oldPixels/(value*unitFactor()/dpi);if(unit_->currentData()==s("px")){showError(QStringLiteral("关闭重新采样后，请使用物理单位调整打印大小。"));sync();return;}if(newDpi<1||newDpi>9600){showError(QStringLiteral("分辨率须为 1–9600 ppi。"));sync();return;}{QSignalBlocker guard(resolution_);resolution_->setValue(newDpi);}sync();return;}double w=width?value*unitFactor():widthPixels_,h=width?heightPixels_:value*unitFactor();if(image_&&linked_->isChecked()){if(width)h=w*original_.height()/original_.width();else w=h*original_.width()/original_.height();}if(w<1||h<1||w>16384||h>16384){showError(QStringLiteral("宽度和高度均须为 1–16384 像素。"));sync();return;}widthPixels_=w;heightPixels_=h;sync();}
void GeometryDialog::setPreview(QImage image){previewSource_=std::move(image);updatePreview();}
void GeometryDialog::updatePreview(){if(previewSource_.isNull())return;QImage output(240,240,QImage::Format_ARGB32_Premultiplied);output.fill(QColor(40,42,47));QPainter painter(&output);const auto target=targetSize();const double scale=std::min(224./target.width(),224./target.height());const QRectF frame((240-target.width()*scale)/2,(240-target.height()*scale)/2,target.width()*scale,target.height()*scale);painter.setClipRect(frame);for(int y=0;y<240;y+=8)for(int x=0;x<240;x+=8)painter.fillRect(QRect(x,y,8,8),(x/8+y/8)%2?QColor(90,92,96):QColor(65,67,71));painter.setRenderHint(QPainter::SmoothPixmapTransform);if(image_)painter.drawImage(frame,previewSource_);else{const auto position=anchor();const double x=std::floor((target.width()-original_.width())*position.x()+.5),y=std::floor((target.height()-original_.height())*position.y()+.5);painter.drawImage(QRectF(frame.left()+x*scale,frame.top()+y*scale,original_.width()*scale,original_.height()*scale),previewSource_);}painter.end();preview_->setPixmap(QPixmap::fromImage(output));}
void GeometryDialog::showError(const QString &error){message_->setText(error);}
void GeometryDialog::setBusy(bool busy){busy_=busy;fields_->setEnabled(!busy);for(QWidget *field:std::vector<QWidget *>{width_,height_,resolution_,unit_,presets_,linked_,resample_,method_,anchor_})field->setEnabled(!busy);buttons_->button(QDialogButtonBox::Ok)->setEnabled(!busy);if(busy)message_->setText(QStringLiteral("正在后台调整图像，可取消…"));}
void GeometryDialog::complete(bool success,bool cancelled,const QString &error){setBusy(false);if(success){QDialog::accept();return;}if(cancelled||cancelRequested_){QDialog::reject();return;}showError(error);}
void GeometryDialog::accept(){if(busy_)return;if(image_&&apply)apply();else QDialog::accept();}
void GeometryDialog::reject(){if(busy_){cancelRequested_=true;message_->setText(QStringLiteral("正在取消，请稍候…"));if(cancelWork)cancelWork();return;}QDialog::reject();}
}
