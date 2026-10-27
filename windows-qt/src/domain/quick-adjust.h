#pragma once
#include "document.h"
#include "raster/selection.h"

namespace compositor {
QJsonObject quickAdjustmentDefaults();
QImage quickAdjustedImage(const QImage &source,const QJsonObject &settings,const std::function<bool()> &cancelled={});
qint64 quickAdjustmentReservation(const Layer &layer,const Selection &selection,const QJsonObject &settings);
TiledImage quickAdjustedRaster(const Layer &layer,const Selection &selection,const QJsonObject &settings,const std::function<bool()> &cancelled={});
Snapshot quickAdjustedSnapshot(Snapshot snapshot,const Selection &selection,const QJsonObject &settings,const std::function<bool()> &cancelled={});
Snapshot parameterAdjustedSnapshot(Snapshot snapshot,const Selection &selection,const QString &kind,const QJsonObject &settings,const std::function<bool()> &cancelled={});
}
