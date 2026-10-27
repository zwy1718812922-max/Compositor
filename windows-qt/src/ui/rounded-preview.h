#pragma once
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>

namespace compositor {
// Round the preview viewport, never the source pixels or document geometry.
class RoundedPreviewLabel:public QLabel {
public:using QLabel::QLabel;
protected:
    void paintEvent(QPaintEvent *event)override{
        const auto image=pixmap();if(image.isNull()){QLabel::paintEvent(event);return;}
        QPainter painter(this);painter.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);QPainterPath frame;frame.addRoundedRect(QRectF(rect()),6,6);painter.setClipPath(frame);painter.fillRect(rect(),QColor(48,48,48));
        const auto size=image.deviceIndependentSize().toSize();const auto target=hasScaledContents()?contentsRect():QStyle::alignedRect(layoutDirection(),alignment(),size,contentsRect());painter.drawPixmap(target,image,image.rect());
    }
};
}
