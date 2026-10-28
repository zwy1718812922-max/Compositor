#pragma once
#include "tiled-image.h"
#include "selection.h"
#include "brush-profile.h"
#include <QTransform>
#include <optional>

namespace compositor {
struct BrushSettings {
    double diameter=32,hardness=.8,opacity=1;
    QColor color=Qt::black;
    bool erase=false,mask=false;
    QTransform localToDocument;
    Selection selection;
    std::optional<BrushProfile> profile;
};
class BrushStroke {
public:
    BrushStroke(const TiledImage &baseline,BrushSettings settings);
    ~BrushStroke();
    QRect append(TiledImage &target,QPointF documentPoint,double pressure=1,double seconds=.016,QPointF tilt={},bool pen=false);
    QRect finish(TiledImage &target,QPointF point,double pressure=1,bool pen=false);
private:
    std::unique_ptr<class ArtisticStroke> engine_;
    TiledImage baseline_,overlay_;
    BrushSettings settings_;
    QTransform inverse_;
    std::optional<QPointF> last_;
    double sigma_=0;
};
}
