#pragma once
#include "document.h"
#include <QRectF>
#include <optional>

namespace compositor {
struct SnapTarget {QRectF box;QString id,axis;bool canvas=false,guide=false;};
struct SnapHit {bool x=true;double delta=0,value=0;int target=0,pair=-1;bool spacing=false;};
struct SnapResult {QPointF delta;QRectF box;std::vector<SnapHit> hits;};
SnapResult snapBox(QRectF box,const std::vector<SnapTarget> &targets,QPointF delta,double threshold,const SnapResult *previous=nullptr);
std::optional<QPair<double,double>> boxGap(QRectF a,QRectF b,bool x);
struct SnapPlan {std::optional<QRectF> box;std::vector<SnapTarget> targets;};
SnapPlan planSnapping(const Snapshot &snapshot,bool maskOnly=false);
}
