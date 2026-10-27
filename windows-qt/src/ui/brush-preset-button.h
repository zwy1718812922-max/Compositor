#pragma once
#include <QPushButton>
#include <QPainter>
#include <QStyleOptionButton>
namespace compositor {
class BrushPresetButton final:public QPushButton {
public:using QPushButton::QPushButton;
protected:
    void paintEvent(QPaintEvent *)override{
        QStyleOptionButton option;initStyleOption(&option);option.text.clear();option.icon={};QPainter painter(this);style()->drawControl(QStyle::CE_PushButtonBevel,&option,&painter,this);
        const int previewWidth=std::min(width()-28,260);const auto sample=icon().pixmap(QSize(previewWidth,38),devicePixelRatioF());painter.drawPixmap(QRect(14,5,previewWidth,38),sample,sample.rect());painter.setPen(palette().color(QPalette::ButtonText));painter.drawText(QRect(14,41,width()-28,20),Qt::AlignLeft|Qt::AlignVCenter,text());
    }
};
}
