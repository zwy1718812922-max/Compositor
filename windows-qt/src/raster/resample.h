#pragma once
#include "tiled-image.h"
#include <functional>

namespace compositor {
TiledImage resample(const TiledImage &source,QSize target,const QString &method,const std::function<bool()> &cancelled={});
}
