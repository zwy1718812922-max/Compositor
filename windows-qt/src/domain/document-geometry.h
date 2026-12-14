#pragma once
#include "document.h"
#include <array>
#include <QTransform>
#include <functional>

namespace compositor {
void transformSavedSelections(Snapshot &snapshot,QSize size,const QTransform &transform);
bool perspectiveNeedsMerge(const Snapshot &snapshot,const std::array<QPointF,4> &quad);
Snapshot resizeCanvas(Snapshot snapshot,QSize size,QPointF anchor={.5,.5});
Snapshot cropCanvas(Snapshot snapshot,QRect rectangle);
double computeStraightenAngle(QPointF p1,QPointF p2);
QSize inscribedRotatedSize(QSize size,double degrees);
Snapshot straightenAndCropCanvas(Snapshot snapshot,double degrees,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
Snapshot perspectiveCropCanvas(Snapshot snapshot,const std::array<QPointF,4> &quad,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
}
