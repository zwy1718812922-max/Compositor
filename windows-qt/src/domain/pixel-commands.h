#pragma once
#include "document.h"
#include "raster/selection.h"
#include <functional>

namespace compositor {
qint64 pixelCommandReservation(const Snapshot &snapshot,const QString &command,bool maskTarget=false);
Snapshot pixelCommand(Snapshot snapshot,const QString &command,const Selection &selection,QColor color,double opacity,bool maskTarget,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
Snapshot gradientMask(Snapshot snapshot,QJsonObject gradient,const Selection &selection,double opacity,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
Snapshot shapeMask(Snapshot snapshot,const QString &kind,QPointF start,QPointF end,const Selection &selection,QColor color,double opacity,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
Selection selectionFromLayer(const Snapshot &snapshot,const QString &layerId,bool fromMask,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
Selection colorRangeSelection(const Snapshot &snapshot,const ColorRangeOptions &options,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
}
