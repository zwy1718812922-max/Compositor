#pragma once
#include <QFont>
#include <QJsonObject>
#include <QPainter>
#include <vector>
#include "domain/document.h"

namespace compositor {
struct TextLine {QString text;double x=0,y=0,width=0;int paragraph=0;bool last=false;int start=0,prefix=0;};
struct TextLayout {std::vector<TextLine> lines;QSizeF size;QFont font;double fontScale=1;};
QFont textFont(const QJsonObject &properties);
double textFontScale(const QJsonObject &properties);
TextLayout layoutText(const QJsonObject &properties);
void paintText(QPainter &painter,const QJsonObject &properties);
void blendTextGamma(QImage &target,const QImage &source,double opacity,double gamma,QRect coverage={});
QList<QRectF> textCursorGeometry(const QJsonObject &properties);
int textPositionAt(const QList<QRectF> &cursors,QPointF point);
double textBaseline(const QJsonObject &properties);
bool textAppearanceKey(const QString &key);
void clearTextCache(Layer &layer);
}
