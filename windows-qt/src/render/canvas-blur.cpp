#include "cancellation.h"
#include "canvas-blur.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace compositor {
// SVG Gaussian approximation: two oppositely shifted even windows followed by
// an odd window, or three centered odd windows. Intermediate sums stay exact.
// This matches the frozen baseline CPU Canvas path, including its small windows.
int canvasBlurRadius(double sigma){if(!std::isfinite(sigma)||sigma<0||sigma>20000)throw std::runtime_error("Invalid canvas blur sigma");return sigma<=.03?0:int(std::ceil(3*sigma));}
template<size_t Channels>
static void lineBlur(const uchar *source,int count,int sourceStride,uchar *target,int targetStride,double sigma){
    const int radius=canvasBlurRadius(sigma),length=count+2*radius;
    const int window=std::max(1,int(std::floor(sigma*3*std::sqrt(2*std::numbers::pi)/4+.5)));const std::array<int,3> widths{window,window,window+(window%2==0?1:0)},left{window/2,window%2?window/2:window/2-1,window/2};
    using Pixel=std::array<qint64,Channels>;std::vector<Pixel> values(size_t(length),Pixel{}),next(values.size()),prefix(values.size()+1);for(int x=0;x<count;++x)for(size_t c=0;c<Channels;++c)values[size_t(x+radius)][c]=source[x*sourceStride+c];
    qint64 divisor=1;for(int pass=0;pass<3;++pass){checkRenderCancellation();prefix[0].fill(0);for(int x=0;x<length;++x)for(size_t c=0;c<Channels;++c)prefix[size_t(x+1)][c]=prefix[size_t(x)][c]+values[size_t(x)][c];for(int x=0;x<length;++x){const int first=std::max(0,x-left[size_t(pass)]),end=std::min(length,x-left[size_t(pass)]+widths[size_t(pass)]);for(size_t c=0;c<Channels;++c)next[size_t(x)][c]=prefix[size_t(end)][c]-prefix[size_t(first)][c];}divisor*=widths[size_t(pass)];values.swap(next);}
    for(int x=0;x<count;++x)for(size_t c=0;c<Channels;++c){const auto sum=values[size_t(x+radius)][c],quotient=sum/divisor,remainder=sum%divisor;const auto rounded=quotient+(remainder*2>divisor||(remainder*2==divisor&&(quotient&1)));target[x*targetStride+c]=uchar(std::clamp<qint64>(rounded,0,255));}
}
QImage canvasBlur(const QImage &source,double sigma){if(!canvasBlurRadius(sigma))return source;auto input=source.convertToFormat(QImage::Format_RGBA8888_Premultiplied);QImage horizontal(input.size(),input.format()),output(input.size(),input.format());if(input.isNull()||horizontal.isNull()||output.isNull())throw std::runtime_error("Canvas blur allocation failed");for(int y=0;renderingContinues(y,input.height());++y)lineBlur<4>(input.constScanLine(y),input.width(),4,horizontal.scanLine(y),4,sigma);for(int x=0;renderingContinues(x,input.width());++x)lineBlur<4>(horizontal.constBits()+x*4,input.height(),horizontal.bytesPerLine(),output.bits()+x*4,output.bytesPerLine(),sigma);return output.convertToFormat(QImage::Format_RGBA8888);}
QImage canvasBlurAlpha(const QImage &source,double sigma){
    if(source.isNull()||source.format()!=QImage::Format_Alpha8)throw std::runtime_error("Canvas alpha blur requires an Alpha8 image");
    checkRenderCancellation();if(!canvasBlurRadius(sigma))return source;
    QImage horizontal(source.size(),QImage::Format_Alpha8),output(source.size(),QImage::Format_Alpha8);if(horizontal.isNull()||output.isNull())throw std::runtime_error("Canvas alpha blur allocation failed");
    for(int y=0;renderingContinues(y,source.height());++y)lineBlur<1>(source.constScanLine(y),source.width(),1,horizontal.scanLine(y),1,sigma);
    for(int x=0;renderingContinues(x,source.width());++x)lineBlur<1>(horizontal.constBits()+x,source.height(),horizontal.bytesPerLine(),output.bits()+x,output.bytesPerLine(),sigma);
    return output;
}
}
