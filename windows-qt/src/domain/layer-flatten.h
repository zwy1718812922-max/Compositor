#pragma once
#include "document.h"
#include <functional>
namespace compositor {
qint64 flattenReservation(const Snapshot &snapshot,const QString &command);
Snapshot flattenLayers(Snapshot source,const QString &command,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
}
