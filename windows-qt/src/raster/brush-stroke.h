#pragma once
#include "tiled-image.h"
#include "selection.h"
#include <QTransform>
#include <optional>

namespace compositor {
struct BrushSettings {
    double diameter=32,hardness=.8,opacity=1;
    QColor color=Qt::black;
    bool erase=false,mask=false;
    QTransform localToDocument;
    Selection selection;
};
class BrushStroke {
public:
    BrushStroke(const TiledImage &baseline,BrushSettings settings);
    QRect append(TiledImage &target,QPointF documentPoint);
private:
    TiledImage baseline_,overlay_;
    BrushSettings settings_;
    QTransform inverse_;
    std::optional<QPointF> last_;
    double sigma_=0;
};
}
