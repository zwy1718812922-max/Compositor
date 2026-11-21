#pragma once
#include <QHash>
#include <QImage>
#include <QPointF>
#include <QRect>
#include <functional>

namespace compositor {
// Worker-owned state for one stroke. Inputs accumulate coverage, never paint
// repeatedly over earlier results. Coordinates and sampling remain full size.
class SpotHealStroke {
public:
    struct Result { QRect bounds; QImage pixels; int matched=0; };
    void add(QPointF from,QPointF to,double previousSize,double size,double hardness,QRect canvas);
    Result render(const std::function<QImage(QRect)> &sample,QRect canvas);
private:
    struct Match { QPoint offset; QRect donor; bool valid=false; };
    QHash<quint64,Match> matches_;
    QRect bounds_,dirty_;
    QImage coverage_,repaired_;
    double diameter_=1;
};
}
