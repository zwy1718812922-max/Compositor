#include "color-values.h"
#include <algorithm>
#include <cmath>

namespace compositor {
namespace {
constexpr double Epsilon=216./24389,Kappa=24389./27;
constexpr std::array<double,3> White{.96422,1,.82521};
constexpr std::array<std::array<double,3>,3> RgbXyz{{{.4360747,.3850649,.1430804},{.2225045,.7168786,.0606169},{.0139322,.0971045,.7141733}}};
constexpr std::array<std::array<double,3>,3> XyzRgb{{{3.1338561,-1.6168667,-.4906146},{-.9787684,1.9161415,.033454},{.0719453,-.2289914,1.4052427}}};
std::array<double,3> multiply(const std::array<std::array<double,3>,3> &m,std::array<double,3> v){std::array<double,3> result{};for(size_t row=0;row<3;++row)for(size_t col=0;col<3;++col)result[row]+=m[row][col]*v[col];return result;}
QColor rgb(std::array<double,3> values){const auto byte=[](double v){return int(std::floor(std::clamp(v,0.,255.)+.5));};return QColor(byte(values[0]),byte(values[1]),byte(values[2]));}
}
std::array<double,3> pickerLab(QColor color){
    std::array<double,3> values{color.red()/255.,color.green()/255.,color.blue()/255.};for(auto &v:values)v=v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);auto f=multiply(RgbXyz,values);for(size_t i=0;i<3;++i){f[i]/=White[i];f[i]=f[i]>Epsilon?std::cbrt(f[i]):(Kappa*f[i]+16)/116;}return {116*f[1]-16,500*(f[0]-f[1]),200*(f[1]-f[2])};
}
QColor pickerFromLab(std::array<double,3> lab){
    const double y=(lab[0]+16)/116;std::array<double,3> xyz{y+lab[1]/500,y,y-lab[2]/200};for(size_t i=0;i<3;++i){const double cube=xyz[i]*xyz[i]*xyz[i];xyz[i]=White[i]*(cube>Epsilon?cube:(116*xyz[i]-16)/Kappa);}auto values=multiply(XyzRgb,xyz);for(auto &v:values)v=255*(v<=.0031308?12.92*v:1.055*std::pow(std::max(0.,v),1/2.4)-.055);return rgb(values);
}
std::array<double,4> pickerCmyk(QColor color,const std::shared_ptr<ColorProfile> &profile){
    if(profile){QByteArray input(3,0);input[0]=char(color.red());input[1]=char(color.green());input[2]=char(color.blue());const auto result=profile->toCmyk(input);return {uchar(result[0])/255.*100,uchar(result[1])/255.*100,uchar(result[2])/255.*100,uchar(result[3])/255.*100};}
    const std::array<double,3> values{color.red()/255.,color.green()/255.,color.blue()/255.};const double k=1-*std::max_element(values.begin(),values.end());if(k==1)return {0,0,0,100};return {(1-values[0]-k)/(1-k)*100,(1-values[1]-k)/(1-k)*100,(1-values[2]-k)/(1-k)*100,k*100};
}
QColor pickerFromCmyk(std::array<double,4> cmyk,const std::shared_ptr<ColorProfile> &profile){
    for(auto &v:cmyk)v=std::clamp(v/100,0.,1.);if(profile){QByteArray input(4,0);for(int i=0;i<4;++i)input[i]=char(int(cmyk[size_t(i)]*255));const auto result=profile->toRgb(input);return QColor(uchar(result[0]),uchar(result[1]),uchar(result[2]));}return rgb({255*(1-cmyk[0])*(1-cmyk[3]),255*(1-cmyk[1])*(1-cmyk[3]),255*(1-cmyk[2])*(1-cmyk[3])});
}
}
