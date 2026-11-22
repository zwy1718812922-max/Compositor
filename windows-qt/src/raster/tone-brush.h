#pragma once
#include "selection.h"
#include "tiled-image.h"
#include <QTransform>
#include <optional>

namespace compositor {
struct ToneBrushSettings {
    QString kind=QStringLiteral("dodge");          // "dodge", "burn", "sponge"
    QString range=QStringLiteral("midtones");      // "shadows", "midtones", "highlights"
    QString spongeMode=QStringLiteral("saturate"); // "saturate", "desaturate"
    double diameter=32,hardness=0.5,exposure=0.5;
    QTransform localToDocument;
    Selection selection;
};

class ToneBrushStroke {
public:
    ToneBrushStroke(const TiledImage &baseline,ToneBrushSettings settings);
    QRect append(TiledImage &target,QPointF documentPoint,double pressure=1);
private:
    TiledImage baseline_;
    ToneBrushSettings settings_;
    QTransform inverse_;
    std::optional<QPointF> last_;
    double carry_=0;
    void dab(TiledImage &target,QPointF localCenter,double pressure,QRect &dirty);
};
}
