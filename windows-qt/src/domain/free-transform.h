#pragma once
#include "document.h"
#include <QTransform>
#include <optional>

namespace compositor {
struct TransformItem {QString owner;bool mask=false;};
struct TransformFrame {QTransform transform;QSizeF size;std::vector<TransformItem> items;};
std::optional<TransformFrame> transformFrame(const Snapshot &snapshot,bool maskTarget=false);
Snapshot freeTransform(const Snapshot &source,const TransformFrame &frame,const QString &handle,QPointF start,QPointF point,bool centered=false,bool proportional=false,std::optional<QPointF> pivot={},QString mode={});
}
