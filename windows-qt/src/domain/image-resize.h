#pragma once
#include "document.h"
#include <functional>

namespace compositor {
Snapshot planImageResize(Snapshot snapshot,QSize target,double resolution);
Snapshot resizeImage(Snapshot snapshot,QSize target,double resolution,const QString &method,const std::function<bool()> &cancelled={});
}
