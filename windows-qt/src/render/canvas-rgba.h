#pragma once
#include "cancellation.h"
#include <QImage>
#include <algorithm>
#include <array>
#include <cmath>

namespace compositor {
inline QImage canvasRgba(const QImage &image){
    // Canvas reads normalize byte channels through single-precision color stages.
    // Keep this conversion separate from Qt's reciprocal approximation, since a
    // one-byte input difference can change a subsequent sharpening threshold.
    static const auto channels=[] {
        std::array<std::array<uchar,256>,256> table{};
        for(int alpha=1;alpha<256;++alpha){volatile float normalizedAlpha=float(alpha)*(1.f/255.f);volatile float inverse=1.f/normalizedAlpha;for(int channel=0;channel<256;++channel){volatile float normalized=float(channel)*(1.f/255.f);volatile float straight=normalized*inverse;volatile float output=straight*255.f;const double value=std::clamp(double(output),0.,255.),low=std::floor(value),fraction=value-low;table[size_t(alpha)][size_t(channel)]=uchar(int(low)+(fraction>.5||(fraction==.5&&(int(low)&1))?1:0));}}
        return table;
    }();
    const auto premultiplied=image.convertToFormat(QImage::Format_ARGB32_Premultiplied);QImage result(image.size(),QImage::Format_RGBA8888);
    for(int y=0;renderingContinues(y,image.height());++y){const auto *source=reinterpret_cast<const QRgb *>(premultiplied.constScanLine(y));auto *target=result.scanLine(y);for(int x=0;x<image.width();++x){const auto pixel=source[x];const auto &row=channels[size_t(qAlpha(pixel))];target[x*4]=row[size_t(qRed(pixel))];target[x*4+1]=row[size_t(qGreen(pixel))];target[x*4+2]=row[size_t(qBlue(pixel))];target[x*4+3]=uchar(qAlpha(pixel));}}
    return result;
}
}
