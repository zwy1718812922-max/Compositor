#pragma once
#include "brush-stroke.h"
namespace compositor {
class ArtisticStroke {
public:
    ArtisticStroke(const TiledImage &baseline,const BrushSettings &settings);
    ~ArtisticStroke();
    QRect append(TiledImage &target,QPointF point,double pressure,double seconds,QPointF tilt,bool pen);
    QRect finish(TiledImage &target,QPointF point,double pressure,bool pen);
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
