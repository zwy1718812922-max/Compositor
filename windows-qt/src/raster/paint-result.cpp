#include "paint-result.h"
#include <cstring>
#include <stdexcept>

namespace compositor {
QImage preserveUnchangedPixels(const QImage &before,const QImage &painted){
    if(before.size()!=painted.size())throw std::runtime_error("Paint result dimensions differ from its source");const auto original=before.convertToFormat(QImage::Format_RGBA8888),baseline=before.convertToFormat(QImage::Format_ARGB32_Premultiplied),result=painted.convertToFormat(QImage::Format_ARGB32_Premultiplied);auto output=result.convertToFormat(QImage::Format_RGBA8888);
    for(int y=0;y<output.height();++y){const auto *a=reinterpret_cast<const QRgb *>(baseline.constScanLine(y)),*b=reinterpret_cast<const QRgb *>(result.constScanLine(y));const auto *source=original.constScanLine(y);auto *destination=output.scanLine(y);for(int x=0;x<output.width();++x)if(a[x]==b[x])std::memcpy(destination+x*4,source+x*4,4);}return output;
}
}
