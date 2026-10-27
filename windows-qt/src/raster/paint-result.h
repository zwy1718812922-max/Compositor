#pragma once
#include <QImage>

namespace compositor {
// Painting uses premultiplied bytes. Restore original straight RGBA bytes for
// pixels the operation did not change, including low-alpha and hidden colors.
QImage preserveUnchangedPixels(const QImage &before,const QImage &painted);
}
