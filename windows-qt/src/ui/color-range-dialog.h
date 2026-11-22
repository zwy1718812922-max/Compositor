#pragma once
#include "raster/selection.h"
#include <QColor>
#include <QImage>
#include <optional>
class QWidget;

namespace compositor {
std::optional<ColorRangeOptions> editColorRange(QWidget *parent,const QImage &previewImage,QColor initialColor);
}
