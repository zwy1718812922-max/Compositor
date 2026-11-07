#pragma once
#include "domain/document.h"
#include <functional>

namespace compositor {
struct ViewportRenderCache {QByteArray key;Snapshot snapshot;TiledImage pixels;};
// Render only the requested display pixels. Cancellation discards the result.
QImage renderViewport(const Snapshot &snapshot,QRect rectangle,double scale,const std::function<bool()> &cancelled={},ViewportRenderCache *cache=nullptr,bool nativeSurfaces=false);
}
