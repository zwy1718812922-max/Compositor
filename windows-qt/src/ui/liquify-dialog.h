#pragma once
#include "raster/liquify.h"
#include <QImage>
#include <QSize>
#include <optional>
class QWidget;

namespace compositor {
std::optional<LiquifyField> editLiquify(QWidget *parent,const QImage &previewImage,QSize fullSize,const QByteArray &prior={});
}
