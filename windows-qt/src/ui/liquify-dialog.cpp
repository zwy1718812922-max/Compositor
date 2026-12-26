#include "liquify-dialog.h"
#include "dialog-layout.h"
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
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

class LiquifyCanvas final : public QWidget {
public:
    LiquifyCanvas(const QImage &previewSource,LiquifyField &field,QWidget *parent=nullptr)
        : QWidget(parent),source_(previewSource.convertToFormat(QImage::Format_RGBA8888)),display_(source_),field_(field){
        setObjectName(s("liquify-canvas"));
        setMinimumSize(520,380);
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
    }
    LiquifyTool tool=LiquifyTool::Push;
    double radius=80.,pressure=0.65,density=0.5;
    bool showOriginal=false;
    void refreshDisplay(){
        display_=showOriginal?source_:field_.renderPreview(source_);
        update();
    }
    QRectF imageRect()const{
        if(source_.isNull())return {};
        const QSizeF area=rect().adjusted(10,10,-10,-10).size();
        const double sc=std::min(area.width()/source_.width(),area.height()/source_.height());
        const QSizeF drawn(source_.width()*sc,source_.height()*sc);
        return QRectF((width()-drawn.width())/2.,(height()-drawn.height())/2.,drawn.width(),drawn.height());
    }
    QPointF toFullImage(QPointF widgetPos)const{
        const QRectF r=imageRect();
        if(r.isEmpty())return {};
        const double nx=(widgetPos.x()-r.left())/r.width();
        const double ny=(widgetPos.y()-r.top())/r.height();
        return {nx*field_.fullSize().width(),ny*field_.fullSize().height()};
    }
    std::function<void()> changed;
protected:
    void mousePressEvent(QMouseEvent *event)override{
        if(event->button()==Qt::LeftButton){
            hover_=event->position();hoverVisible_=true;
            dragging_=true;
            lastFull_=toFullImage(event->position());
            if(tool!=LiquifyTool::Push){
                field_.stroke(tool,lastFull_,lastFull_,radius,pressure,density);
                refreshDisplay();
                if(changed)changed();
            }
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent *event)override{
        hover_=event->position();hoverVisible_=true;
        if(dragging_){
            const QPointF cur=toFullImage(event->position());
            field_.stroke(tool,lastFull_,cur,radius,pressure,density);
            lastFull_=cur;
            refreshDisplay();
            if(changed)changed();
            event->accept();
            return;
        }
        update();
        QWidget::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event)override{
        if(event->button()==Qt::LeftButton&&dragging_){dragging_=false;event->accept();return;}
        QWidget::mouseReleaseEvent(event);
    }
    void leaveEvent(QEvent *event)override{hoverVisible_=false;update();QWidget::leaveEvent(event);}
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);
        p.fillRect(rect(),QColor(s("#232529")));
        const QRectF r=imageRect();
        if(!r.isEmpty()){
            // Checkerboard behind transparent pixels
            QPixmap checker(16,16);checker.fill(QColor(235,235,235));
            {QPainter c(&checker);c.fillRect(8,0,8,8,QColor(200,200,200));c.fillRect(0,8,8,8,QColor(200,200,200));}
            p.fillRect(r,QBrush(checker));
            p.setRenderHint(QPainter::SmoothPixmapTransform,true);
            p.drawImage(r,display_);
            p.setPen(QColor(s("#5c606a")));
            p.drawRect(r);
            if(hoverVisible_){
                const double scale=r.width()/double(std::max(1,field_.fullSize().width()));
                const double screenR=std::max(3.,radius*scale);
                p.setRenderHint(QPainter::Antialiasing,true);
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(0,0,0,190),2.4));
                p.drawEllipse(hover_,screenR,screenR);
                p.setPen(QPen(QColor(255,255,255,230),1.));
                p.drawEllipse(hover_,screenR,screenR);
            }
        }
    }
private:
    QImage source_,display_;
    LiquifyField &field_;
    bool dragging_=false,hoverVisible_=false;
    QPointF hover_,lastFull_;
};
}

std::optional<LiquifyField> editLiquify(QWidget *parent,const QImage &previewImage,QSize fullSize,const QByteArray &prior){
    QDialog dialog(parent);
    dialog.setObjectName(s("liquify-dialog"));
    dialog.setWindowTitle(QStringLiteral("液化"));
    dialog.resize(820,560);

    LiquifyField field(fullSize);
    if(!prior.isEmpty())field.restore(prior);
    auto *root=new QVBoxLayout(&dialog);
    root->setContentsMargins(12,12,12,12);
    root->setSpacing(10);

    auto *mainRow=new QHBoxLayout;
    mainRow->setSpacing(12);

    // Left tool column
    auto *toolCol=new QVBoxLayout;
    toolCol->setSpacing(6);
    auto *pushBtn=new QPushButton(QStringLiteral("向前变形"),&dialog);pushBtn->setObjectName(s("liquify-tool-push"));
    auto *bloatBtn=new QPushButton(QStringLiteral("膨胀"),&dialog);bloatBtn->setObjectName(s("liquify-tool-bloat"));
    auto *puckerBtn=new QPushButton(QStringLiteral("褶皱"),&dialog);puckerBtn->setObjectName(s("liquify-tool-pucker"));
    auto *reconBtn=new QPushButton(QStringLiteral("重建还原"),&dialog);reconBtn->setObjectName(s("liquify-tool-reconstruct"));
    for(auto *btn:{pushBtn,bloatBtn,puckerBtn,reconBtn}){btn->setCheckable(true);btn->setMinimumWidth(88);toolCol->addWidget(btn);}
    pushBtn->setChecked(true);
    toolCol->addStretch();
    mainRow->addLayout(toolCol);

    // Center live canvas
    auto *canvas=new LiquifyCanvas(previewImage,field,&dialog);
    if(!prior.isEmpty())canvas->refreshDisplay();
    const double defaultRadius=std::clamp(std::max(fullSize.width(),fullSize.height())*0.12,24.,300.);
    canvas->radius=defaultRadius;
    mainRow->addWidget(canvas,1);

    // Right controls
    auto *rightCol=new QVBoxLayout;
    rightCol->setSpacing(8);
    auto *form=new QFormLayout;
    form->setSpacing(8);

    auto makeSlider=[&](const char *spinName,int minVal,int maxVal,int initial,const QString &suffix){
        auto *row=new QHBoxLayout;
        auto *slider=new QSlider(Qt::Horizontal,&dialog);
        slider->setRange(minVal,maxVal);slider->setValue(initial);
        auto *spin=new QSpinBox(&dialog);
        spin->setObjectName(s(spinName));spin->setRange(minVal,maxVal);spin->setValue(initial);spin->setSuffix(suffix);
        QObject::connect(slider,&QSlider::valueChanged,spin,&QSpinBox::setValue);
        QObject::connect(spin,qOverload<int>(&QSpinBox::valueChanged),slider,&QSlider::setValue);
        row->addWidget(slider,1);row->addWidget(spin);
        return std::pair<QHBoxLayout *,QSpinBox *>{row,spin};
    };

    const int maxRadius=std::clamp(std::max(fullSize.width(),fullSize.height()),64,1200);
    auto [rRow,rSpin]=makeSlider("liquify-radius",8,maxRadius,qRound(defaultRadius),QStringLiteral(" px"));
    auto [pRow,pSpin]=makeSlider("liquify-pressure",5,100,65,s("%"));
    auto [dRow,dSpin]=makeSlider("liquify-density",0,100,50,s("%"));
    form->addRow(QStringLiteral("大小"),rRow);
    form->addRow(QStringLiteral("压力"),pRow);
    form->addRow(QStringLiteral("柔和度"),dRow);
    rightCol->addLayout(form);

    auto *compare=new QCheckBox(QStringLiteral("显示原图对比"),&dialog);
    compare->setObjectName(s("liquify-compare"));
    rightCol->addWidget(compare);

    auto *resetBtn=new QPushButton(QStringLiteral("全部重置"),&dialog);
    resetBtn->setObjectName(s("liquify-reset"));
    rightCol->addWidget(resetBtn);

    auto *hint=new QLabel(QStringLiteral("在画布上拖动即可推拉、膨胀、收缩或局部还原；基于位移场计算，不重复模糊原图。"),&dialog);
    hint->setWordWrap(true);
    hint->setMaximumWidth(210);
    rightCol->addWidget(hint);
    rightCol->addStretch();
    mainRow->addLayout(rightCol);

    root->addLayout(mainRow,1);

    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用液化"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    root->addWidget(buttons);

    auto setTool=[&](LiquifyTool t){
        canvas->tool=t;
        pushBtn->setChecked(t==LiquifyTool::Push);
        bloatBtn->setChecked(t==LiquifyTool::Bloat);
        puckerBtn->setChecked(t==LiquifyTool::Pucker);
        reconBtn->setChecked(t==LiquifyTool::Reconstruct);
    };
    QObject::connect(pushBtn,&QPushButton::clicked,&dialog,[&]{setTool(LiquifyTool::Push);});
    QObject::connect(bloatBtn,&QPushButton::clicked,&dialog,[&]{setTool(LiquifyTool::Bloat);});
    QObject::connect(puckerBtn,&QPushButton::clicked,&dialog,[&]{setTool(LiquifyTool::Pucker);});
    QObject::connect(reconBtn,&QPushButton::clicked,&dialog,[&]{setTool(LiquifyTool::Reconstruct);});
    QObject::connect(rSpin,qOverload<int>(&QSpinBox::valueChanged),&dialog,[&](int v){canvas->radius=double(v);canvas->update();});
    QObject::connect(pSpin,qOverload<int>(&QSpinBox::valueChanged),&dialog,[&](int v){canvas->pressure=v/100.;});
    QObject::connect(dSpin,qOverload<int>(&QSpinBox::valueChanged),&dialog,[&](int v){canvas->density=v/100.;});
    QObject::connect(compare,&QCheckBox::toggled,&dialog,[&](bool checked){canvas->showOriginal=checked;canvas->refreshDisplay();});
    QObject::connect(resetBtn,&QPushButton::clicked,&dialog,[&]{field.reset();canvas->refreshDisplay();});

    prepareLegacyDialog(dialog);
    if(dialog.exec()!=QDialog::Accepted||(prior.isEmpty()&&!field.isModified()))return std::nullopt;
    return field;
}
}
