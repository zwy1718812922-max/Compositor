#pragma once
#include "raster/selection.h"
#include <QImage>
#include <optional>
class QWidget;

namespace compositor {
std::optional<RefineEdgeOptions> editSelectAndMask(QWidget *parent,const QImage &previewLayer,const QImage &previewMask);
}
