#include "color-range-dialog.h"
#include "dialog-layout.h"
#include "editor-theme.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace compositor {
namespace {
QString s(const char *v){return QString::fromLatin1(v);}

class ColorRangePreview final : public QWidget {
public:
    explicit ColorRangePreview(const QImage &source,QWidget *parent=nullptr)
        : QWidget(parent),source_(source.convertToFormat(QImage::Format_RGBA8888)){
        setObjectName(s("color-range-preview"));
        setMinimumSize(360,240);
        setCursor(Qt::CrossCursor);
    }
    void setMaskImage(QImage mask){mask_=std::move(mask);update();}
    void setShowMask(bool show){showMask_=show;update();}
    std::function<void(QColor)> sampled;
protected:
    QRectF imageRect()const{
        if(source_.isNull())return {};
        const QSizeF area=rect().adjusted(6,6,-6,-6).size();
        const double scale=std::min(area.width()/source_.width(),area.height()/source_.height());
        const QSizeF drawn(source_.width()*scale,source_.height()*scale);
        return QRectF((width()-drawn.width())/2.,(height()-drawn.height())/2.,drawn.width(),drawn.height());
    }
    void sampleAt(QPointF pos){
        if(!sampled||source_.isNull())return;
        const QRectF r=imageRect();
        if(!r.contains(pos))return;
        const int x=std::clamp(int((pos.x()-r.left())*source_.width()/r.width()),0,source_.width()-1);
        const int y=std::clamp(int((pos.y()-r.top())*source_.height()/r.height()),0,source_.height()-1);
        const QColor c=source_.pixelColor(x,y);
        if(c.alpha()>0)sampled(c);
    }
    void mousePressEvent(QMouseEvent *event)override{
        if(event->button()==Qt::LeftButton){dragging_=true;sampleAt(event->position());event->accept();return;}
        QWidget::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent *event)override{
        if(dragging_){sampleAt(event->position());event->accept();return;}
        QWidget::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event)override{
        if(event->button()==Qt::LeftButton&&dragging_){dragging_=false;event->accept();return;}
        QWidget::mouseReleaseEvent(event);
    }
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);
        p.fillRect(rect(),QColor(s("#25272b")));
        const QRectF r=imageRect();
        if(r.isEmpty())return;
        p.setRenderHint(QPainter::SmoothPixmapTransform,true);
        const QImage &shown=(showMask_&&!mask_.isNull())?mask_:source_;
        p.drawImage(r,shown);
        p.setPen(QColor(s("#5b5f69")));
        p.drawRect(r);
    }
private:
    QImage source_,mask_;
    bool showMask_=true,dragging_=false;
};
}

std::optional<ColorRangeOptions> editColorRange(QWidget *parent,const QImage &previewImage,QColor initialColor){
    QDialog dialog(parent);
    dialog.setObjectName(s("color-range-dialog"));
    dialog.setWindowTitle(QStringLiteral("色彩范围"));
    dialog.resize(460,520);
    ColorRangeOptions options;
    if(initialColor.isValid())options.samples.push_back(initialColor);

    auto *root=new QVBoxLayout(&dialog);
    root->setContentsMargins(14,12,14,12);
    root->setSpacing(10);

    auto *form=new QFormLayout;
    form->setSpacing(8);

    auto *preset=new QComboBox(&dialog);
    preset->setObjectName(s("color-range-preset"));
    const std::vector<std::pair<QString,QString>> presets{
        {s("sampled"),QStringLiteral("取样颜色")},
        {s("highlights"),QStringLiteral("高光")},
        {s("midtones"),QStringLiteral("中间调")},
        {s("shadows"),QStringLiteral("阴影")},
        {s("reds"),QStringLiteral("红色")},
        {s("yellows"),QStringLiteral("黄色")},
        {s("greens"),QStringLiteral("绿色")},
        {s("cyans"),QStringLiteral("青色")},
        {s("blues"),QStringLiteral("蓝色")},
        {s("magentas"),QStringLiteral("洋红")}
    };
    for(const auto &[id,label]:presets)preset->addItem(label,id);
    form->addRow(QStringLiteral("选择"),preset);

    auto *fuzzRow=new QHBoxLayout;
    auto *fuzzSlider=new QSlider(Qt::Horizontal,&dialog);
    fuzzSlider->setObjectName(s("color-range-fuzziness-slider"));
    fuzzSlider->setRange(0,200);
    fuzzSlider->setValue(options.fuzziness);
    auto *fuzzSpin=new QSpinBox(&dialog);
    fuzzSpin->setObjectName(s("color-range-fuzziness"));
    fuzzSpin->setRange(0,200);
    fuzzSpin->setValue(options.fuzziness);
    fuzzRow->addWidget(fuzzSlider,1);
    fuzzRow->addWidget(fuzzSpin);
    form->addRow(QStringLiteral("颜色容差"),fuzzRow);

    auto *sampleControls=new QWidget(&dialog);
    auto *sampleLayout=new QHBoxLayout(sampleControls);
    sampleLayout->setContentsMargins(0,0,0,0);
    sampleLayout->setSpacing(6);
    QString sampleMode=s("replace");
    auto *pickBtn=new QPushButton(QStringLiteral("吸管取色"),sampleControls);
    auto *addBtn=new QPushButton(QStringLiteral("添加到取样 (+)"),sampleControls);
    auto *subBtn=new QPushButton(QStringLiteral("从取样减去 (-)"),sampleControls);
    auto *resetBtn=new QPushButton(QStringLiteral("重置"),sampleControls);
    pickBtn->setObjectName(s("color-range-mode-replace"));
    addBtn->setObjectName(s("color-range-mode-add"));
    subBtn->setObjectName(s("color-range-mode-remove"));
    for(auto *btn:{pickBtn,addBtn,subBtn}){btn->setCheckable(true);}
    pickBtn->setChecked(true);
    sampleLayout->addWidget(pickBtn);
    sampleLayout->addWidget(addBtn);
    sampleLayout->addWidget(subBtn);
    sampleLayout->addWidget(resetBtn);
    form->addRow(QStringLiteral("取样工具"),sampleControls);

    auto *swatchSummary=new QLabel(&dialog);
    swatchSummary->setObjectName(s("color-range-samples"));
    swatchSummary->setWordWrap(true);
    form->addRow(QStringLiteral("已取样"),swatchSummary);

    auto *flagsRow=new QHBoxLayout;
    auto *invert=new QCheckBox(QStringLiteral("反选"),&dialog);
    invert->setObjectName(s("color-range-invert"));
    auto *viewMode=new QComboBox(&dialog);
    viewMode->setObjectName(s("color-range-view"));
    viewMode->addItem(QStringLiteral("选区蒙版（白色为选中）"),true);
    viewMode->addItem(QStringLiteral("原图预览"),false);
    flagsRow->addWidget(invert);
    flagsRow->addStretch();
    flagsRow->addWidget(viewMode);
    form->addRow(QStringLiteral("预览方式"),flagsRow);

    root->addLayout(form);

    auto *preview=new ColorRangePreview(previewImage,&dialog);
    root->addWidget(preview,1);

    auto *hint=new QLabel(QStringLiteral("提示：在预览图上点击可直接取样颜色；切换到「+ / -」可添加或剔除多种颜色。"),&dialog);
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("生成选区"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    root->addWidget(buttons);

    auto refreshPreview=[&]{
        const bool sampledMode=options.preset==s("sampled");
        sampleControls->setEnabled(sampledMode);
        if(sampledMode){
            QStringList names;
            for(const auto &c:options.samples)names.append(c.name());
            swatchSummary->setText(names.isEmpty()?QStringLiteral("未取样（点击预览图取色）"):names.join(QStringLiteral(" · ")));
        }else{
            swatchSummary->setText(QStringLiteral("按预设「%1」自动计算").arg(preset->currentText()));
        }
        const QByteArray mask=colorRangeMask(previewImage,options);
        if(!mask.isEmpty()&&!previewImage.isNull()){
            QImage maskImg(previewImage.size(),QImage::Format_RGB32);
            const int w=previewImage.width(),h=previewImage.height();
            for(int y=0;y<h;++y){
                const uchar *src=reinterpret_cast<const uchar *>(mask.constData())+size_t(y)*w;
                QRgb *dst=reinterpret_cast<QRgb *>(maskImg.scanLine(y));
                for(int x=0;x<w;++x){const int v=src[x];dst[x]=qRgb(v,v,v);}
            }
            preview->setMaskImage(std::move(maskImg));
        }
    };

    auto selectSampleMode=[&](const QString &mode){
        sampleMode=mode;
        pickBtn->setChecked(mode==s("replace"));
        addBtn->setChecked(mode==s("add"));
        subBtn->setChecked(mode==s("remove"));
    };
    QObject::connect(pickBtn,&QPushButton::clicked,&dialog,[&]{selectSampleMode(s("replace"));});
    QObject::connect(addBtn,&QPushButton::clicked,&dialog,[&]{selectSampleMode(s("add"));});
    QObject::connect(subBtn,&QPushButton::clicked,&dialog,[&]{selectSampleMode(s("remove"));});
    QObject::connect(resetBtn,&QPushButton::clicked,&dialog,[&]{
        options.samples.clear();
        if(initialColor.isValid())options.samples.push_back(initialColor);
        refreshPreview();
    });
    QObject::connect(preset,&QComboBox::currentIndexChanged,&dialog,[&]{
        options.preset=preset->currentData().toString();
        refreshPreview();
    });
    QObject::connect(fuzzSlider,&QSlider::valueChanged,fuzzSpin,&QSpinBox::setValue);
    QObject::connect(fuzzSpin,qOverload<int>(&QSpinBox::valueChanged),fuzzSlider,&QSlider::setValue);
    QObject::connect(fuzzSpin,qOverload<int>(&QSpinBox::valueChanged),&dialog,[&](int v){
        options.fuzziness=v;
        refreshPreview();
    });
    QObject::connect(invert,&QCheckBox::toggled,&dialog,[&](bool checked){
        options.invert=checked;
        refreshPreview();
    });
    QObject::connect(viewMode,&QComboBox::currentIndexChanged,&dialog,[&]{
        preview->setShowMask(viewMode->currentData().toBool());
    });
    preview->sampled=[&](QColor color){
        if(options.preset!=s("sampled")){
            preset->setCurrentIndex(0);
            options.preset=s("sampled");
        }
        if(sampleMode==s("replace")){
            options.samples={color};
        }else if(sampleMode==s("add")){
            if(options.samples.size()<12&&std::none_of(options.samples.begin(),options.samples.end(),[&](QColor existing){return existing==color;}))
                options.samples.push_back(color);
        }else if(sampleMode==s("remove")&&options.samples.size()>1){
            auto best=options.samples.begin();
            double bestDist=1e9;
            for(auto it=options.samples.begin();it!=options.samples.end();++it){
                const double d=std::hypot(it->red()-color.red(),std::hypot(it->green()-color.green(),it->blue()-color.blue()));
                if(d<bestDist){bestDist=d;best=it;}
            }
            options.samples.erase(best);
        }
        refreshPreview();
    };

    refreshPreview();
    prepareLegacyDialog(dialog);
    if(dialog.exec()!=QDialog::Accepted)return std::nullopt;
    return options;
}
}
