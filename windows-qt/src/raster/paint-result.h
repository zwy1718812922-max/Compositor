#pragma once
#include <QImage>
#include "selection.h"

namespace compositor {
// Painting uses premultiplied bytes. Restore original straight RGBA bytes for
// pixels the operation did not change, including low-alpha and hidden colors.
QImage preserveUnchangedPixels(const QImage &before,const QImage &painted);
// Vector selections are clipped by the painter; sampled selections blend the
// completed edit against its baseline once, retaining fractional coverage.
QImage selectedPaintResult(const QImage &before,const QImage &painted,const Selection &selection,QRect rectangle,const QTransform &localToDocument);
}
