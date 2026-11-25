#include "select-mask-dialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace compositor {
namespace {
QImage buildSelectMaskPreview(const QImage &layerRgba,const QImage &refinedGray,const QString &viewMode){
    if(layerRgba.isNull()||refinedGray.isNull()||layerRgba.size()!=refinedGray.size())return {};
    const int w=layerRgba.width(),h=layerRgba.height();
    QImage out(w,h,QImage::Format_RGBA8888);
    const bool isRed=viewMode==QStringLiteral("red");
    const bool isBlack=viewMode==QStringLiteral("black");
    const bool isWhite=viewMode==QStringLiteral("white");
    for(int y=0;y<h;++y){
        const uchar *src=layerRgba.constScanLine(y);
        const uchar *msk=refinedGray.constScanLine(y);
        uchar *dst=out.scanLine(y);
        for(int x=0;x<w;++x){
            const uchar *sp=src+x*4;
            const double ma=msk[x]/255.;
            const double sa=sp[3]/255.;
            uchar *dp=dst+x*4;
            if(isRed){
                // Onion/rubylith red tint on unselected area
                const double tint=(1.-ma)*0.58;
                const double bgR=220.,bgG=38.,bgB=38.;
                const double cr=sp[0]*sa+40.*(1.-sa);
                const double cg=sp[1]*sa+40.*(1.-sa);
                const double cb=sp[2]*sa+40.*(1.-sa);
                dp[0]=uchar(std::clamp(qRound(cr*(1.-tint)+bgR*tint),0,255));
                dp[1]=uchar(std::clamp(qRound(cg*(1.-tint)+bgG*tint),0,255));
                dp[2]=uchar(std::clamp(qRound(cb*(1.-tint)+bgB*tint),0,255));
                dp[3]=255;
            }else{
                double bgR=0.,bgG=0.,bgB=0.;
                if(isWhite){bgR=bgG=bgB=255.;}
                else if(!isBlack){
                    const bool light=(((x>>3)+(y>>3))&1)==0;
                    bgR=bgG=bgB=light?210.:150.;
                }
                const double ea=sa*ma;
                dp[0]=uchar(std::clamp(qRound(sp[0]*ea+bgR*(1.-ea)),0,255));
                dp[1]=uchar(std::clamp(qRound(sp[1]*ea+bgG*(1.-ea)),0,255));
                dp[2]=uchar(std::clamp(qRound(sp[2]*ea+bgB*(1.-ea)),0,255));
                dp[3]=255;
            }
        }
    }
    return out;
}

class SelectMaskPreviewWidget final : public QWidget {
public:
    QImage image;
    explicit SelectMaskPreviewWidget(QWidget *parent=nullptr):QWidget(parent){
        setObjectName(QStringLiteral("select-mask-preview"));
        setMinimumSize(420,340);
    }
    void setImage(QImage img){image=std::move(img);update();}
protected:
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);
        p.fillRect(rect(),QColor(QStringLiteral("#202226")));
        if(image.isNull())return;
        const QSizeF scaled=QSizeF(image.size()).scaled(QSizeF(size()).shrunkBy(QMarginsF(10,10,10,10)),Qt::KeepAspectRatio);
        const QRectF target((width()-scaled.width())/2.,(height()-scaled.height())/2.,scaled.width(),scaled.height());
        p.setRenderHint(QPainter::SmoothPixmapTransform,true);
        p.drawImage(target,image);
        p.setPen(QPen(QColor(255,255,255,60),1));
        p.drawRect(target);
    }
};
}

std::optional<RefineEdgeOptions> editSelectAndMask(QWidget *parent,const QImage &previewLayer,const QImage &previewMask){
    if(previewLayer.isNull()||previewMask.isNull())return std::nullopt;
    const QImage baseRgba=previewLayer.format()==QImage::Format_RGBA8888?previewLayer:previewLayer.convertToFormat(QImage::Format_RGBA8888);
    QImage baseMask=previewMask;
    if(baseMask.size()!=baseRgba.size())baseMask=baseMask.scaled(baseRgba.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("select-mask-dialog"));
    dialog.setWindowTitle(QStringLiteral("选择并遮住 / 调整边缘"));
    dialog.resize(840,540);

    auto *root=new QVBoxLayout(&dialog);
    auto *body=new QHBoxLayout;
    auto *preview=new SelectMaskPreviewWidget(&dialog);
    body->addWidget(preview,1);

    auto *controls=new QFrame(&dialog);
    controls->setFixedWidth(290);
    auto *form=new QFormLayout(controls);
    form->setContentsMargins(10,6,6,6);
    form->setSpacing(10);

    auto *viewCombo=new QComboBox(controls);
    viewCombo->setObjectName(QStringLiteral("select-mask-view"));
    viewCombo->addItem(QStringLiteral("红膜叠加"),QStringLiteral("red"));
    viewCombo->addItem(QStringLiteral("黑底预览"),QStringLiteral("black"));
    viewCombo->addItem(QStringLiteral("白底预览"),QStringLiteral("white"));
    viewCombo->addItem(QStringLiteral("透明棋盘格"),QStringLiteral("checker"));
    form->addRow(QStringLiteral("视图模式"),viewCombo);

    auto makeSliderRow=[&](const QString &name,int minV,int maxV,int initV,const QString &suffix){
        auto *row=new QWidget(controls);
        auto *lay=new QHBoxLayout(row);
        lay->setContentsMargins(0,0,0,0);
        auto *sl=new QSlider(Qt::Horizontal,row);
        sl->setObjectName(name);
        sl->setRange(minV,maxV);
        sl->setValue(initV);
        auto *val=new QLabel(QString::number(initV)+suffix,row);
        val->setFixedWidth(48);
        val->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        QObject::connect(sl,&QSlider::valueChanged,val,[val,suffix](int v){val->setText(QString::number(v)+suffix);});
        lay->addWidget(sl,1);
        lay->addWidget(val);
        return std::pair<QWidget *,QSlider *>{row,sl};
    };

    auto [smoothRow,smoothSlider]=makeSliderRow(QStringLiteral("select-mask-smooth"),0,32,0,QStringLiteral(" px"));
    auto [featherRow,featherSlider]=makeSliderRow(QStringLiteral("select-mask-feather"),0,64,0,QStringLiteral(" px"));
    auto [contrastRow,contrastSlider]=makeSliderRow(QStringLiteral("select-mask-contrast"),0,100,0,QStringLiteral("%"));
    auto [shiftRow,shiftSlider]=makeSliderRow(QStringLiteral("select-mask-shift"),-100,100,0,QStringLiteral("%"));
    form->addRow(QStringLiteral("平滑"),smoothRow);
    form->addRow(QStringLiteral("羽化"),featherRow);
    form->addRow(QStringLiteral("对比度"),contrastRow);
    form->addRow(QStringLiteral("移动边缘"),shiftRow);

    auto *decontamCheck=new QCheckBox(QStringLiteral("净化杂边颜色"),controls);
    decontamCheck->setObjectName(QStringLiteral("select-mask-decontaminate"));
    form->addRow(QString(),decontamCheck);

    auto [decontamRow,decontamSlider]=makeSliderRow(QStringLiteral("select-mask-decontaminate-amount"),0,100,60,QStringLiteral("%"));
    decontamSlider->setEnabled(false);
    form->addRow(QStringLiteral("净化数量"),decontamRow);

    auto *outputCombo=new QComboBox(controls);
    outputCombo->setObjectName(QStringLiteral("select-mask-output"));
    outputCombo->addItem(QStringLiteral("更新为选区"),QStringLiteral("selection"));
    outputCombo->addItem(QStringLiteral("应用为当前图层蒙版"),QStringLiteral("mask"));
    outputCombo->addItem(QStringLiteral("新建带蒙版图层"),QStringLiteral("newLayer"));
    form->addRow(QStringLiteral("输出到"),outputCombo);

    auto *resetBtn=new QPushButton(QStringLiteral("重置参数"),controls);
    resetBtn->setObjectName(QStringLiteral("select-mask-reset"));
    form->addRow(QString(),resetBtn);

    body->addWidget(controls);
    root->addLayout(body,1);

    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    root->addWidget(buttons);

    auto currentOptions=[&]{
        RefineEdgeOptions opt;
        opt.smooth=smoothSlider->value();
        opt.feather=double(featherSlider->value());
        opt.contrast=contrastSlider->value();
        opt.shiftEdge=shiftSlider->value();
        opt.decontaminate=decontamCheck->isChecked();
        opt.decontaminateAmount=decontamSlider->value();
        opt.outputMode=outputCombo->currentData().toString();
        return opt;
    };

    auto updatePreview=[&]{
        const auto opt=currentOptions();
        const QImage refined=refineMaskAlpha(baseMask,opt);
        const QImage layerImg=opt.decontaminate?decontaminateEdgePixels(baseRgba,refined,opt.decontaminateAmount):baseRgba;
        preview->setImage(buildSelectMaskPreview(layerImg,refined,viewCombo->currentData().toString()));
    };

    QObject::connect(viewCombo,&QComboBox::currentIndexChanged,&dialog,updatePreview);
    QObject::connect(smoothSlider,&QSlider::valueChanged,&dialog,updatePreview);
    QObject::connect(featherSlider,&QSlider::valueChanged,&dialog,updatePreview);
    QObject::connect(contrastSlider,&QSlider::valueChanged,&dialog,updatePreview);
    QObject::connect(shiftSlider,&QSlider::valueChanged,&dialog,updatePreview);
    QObject::connect(decontamSlider,&QSlider::valueChanged,&dialog,updatePreview);
    QObject::connect(decontamCheck,&QCheckBox::toggled,&dialog,[&](bool checked){
        decontamSlider->setEnabled(checked);
        if(checked&&outputCombo->currentData().toString()==QStringLiteral("selection")){
            outputCombo->setCurrentIndex(2); // newLayer
        }
        updatePreview();
    });
    QObject::connect(resetBtn,&QPushButton::clicked,&dialog,[&]{
        smoothSlider->setValue(0);
        featherSlider->setValue(0);
        contrastSlider->setValue(0);
        shiftSlider->setValue(0);
        decontamCheck->setChecked(false);
        decontamSlider->setValue(60);
        outputCombo->setCurrentIndex(0);
        updatePreview();
    });

    updatePreview();
    if(dialog.exec()!=QDialog::Accepted)return std::nullopt;
    return currentOptions();
}
}
