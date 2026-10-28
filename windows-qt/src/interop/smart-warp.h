#pragma once
#include "domain/document.h"

namespace compositor {
// Evaluates preserved PSD envelope/quilt geometry without changing its controls.
TiledImage renderSmartWarp(const TiledImage &source, const QJsonObject &object,
                          QSize cacheSize, std::shared_ptr<PagePool> pool);
}
