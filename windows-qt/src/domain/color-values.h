#pragma once
#include "domain/color-profile.h"
#include <QColor>
#include <array>

namespace compositor {
std::array<double,3> pickerLab(QColor color);
QColor pickerFromLab(std::array<double,3> lab);
std::array<double,4> pickerCmyk(QColor color,const std::shared_ptr<ColorProfile> &profile={});
QColor pickerFromCmyk(std::array<double,4> cmyk,const std::shared_ptr<ColorProfile> &profile={});
}
