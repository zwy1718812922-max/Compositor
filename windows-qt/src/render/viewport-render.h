#pragma once
#include "domain/document.h"
#include <functional>

namespace compositor {
// Render only the requested display pixels. Cancellation discards the result.
QImage renderViewport(const Snapshot &snapshot,QRect rectangle,double scale,const std::function<bool()> &cancelled={});
}
