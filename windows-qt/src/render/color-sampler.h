#pragma once
#include "domain/document.h"
#include <QColor>
#include <QImage>
#include <functional>

namespace compositor {
struct ColorSample {QColor color;QPoint point;QRect rectangle,region;QImage pixels;QString reason;};
ColorSample sampleDocumentColor(const Snapshot &snapshot,QPointF point,int size,const QString &scope,bool mask,
    const std::function<bool()> &cancelled={},std::shared_ptr<PagePool> sharedPool={});
}
