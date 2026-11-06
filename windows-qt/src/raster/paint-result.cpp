#include "paint-result.h"
#include <cstring>
#include <stdexcept>

namespace compositor {
QImage selectedPaintResult(const QImage &before,const QImage &painted,const Selection &selection,QRect rectangle,const QTransform &localToDocument){
    if(!selection.sampled())return preserveUnchangedPixels(before,painted);
    if(before.size()!=painted.size()||before.size()!=rectangle.size())throw std::runtime_error("Selected paint dimensions differ from its source");
    const auto coverage=selection.localRegion(rectangle,localToDocument),baseline=before.convertToFormat(QImage::Format_ARGB32_Premultiplied);auto result=painted.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for(int y=0;y<result.height();++y){const auto *mask=coverage.constScanLine(y),*original=reinterpret_cast<const uchar *>(baseline.constScanLine(y));auto *output=result.scanLine(y);for(int x=0;x<result.width();++x){const int alpha=mask[x*4+3];for(int c=0;c<4;++c){const int at=x*4+c;output[at]=uchar((original[at]*(255-alpha)+output[at]*alpha+127)/255);}}}
    return preserveUnchangedPixels(before,result);
}
QImage preserveUnchangedPixels(const QImage &before,const QImage &painted){
    if(before.size()!=painted.size())throw std::runtime_error("Paint result dimensions differ from its source");const auto original=before.convertToFormat(QImage::Format_RGBA8888),baseline=before.convertToFormat(QImage::Format_ARGB32_Premultiplied),result=painted.convertToFormat(QImage::Format_ARGB32_Premultiplied);auto output=result.convertToFormat(QImage::Format_RGBA8888);
    for(int y=0;y<output.height();++y){const auto *a=reinterpret_cast<const QRgb *>(baseline.constScanLine(y)),*b=reinterpret_cast<const QRgb *>(result.constScanLine(y));const auto *source=original.constScanLine(y);auto *destination=output.scanLine(y);for(int x=0;x<output.width();++x)if(a[x]==b[x])std::memcpy(destination+x*4,source+x*4,4);}return output;
}
}
