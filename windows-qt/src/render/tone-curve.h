#pragma once
#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <vector>
namespace compositor {
// Shape-preserving cubic Hermite interpolation. Flat spots and extrema have
// zero tangent, so a smooth segment cannot overshoot its control-point values.
class ToneCurve {
    std::vector<double> x_,y_,m_;
    bool smooth_;
public:
    ToneCurve(const QJsonArray &points,bool smooth):smooth_(smooth){
        std::vector<std::pair<double,double>> pts;
        for(const auto &value:points){const auto p=value.toArray();if(p.size()>=2){const double px=p[0].toDouble(),py=p[1].toDouble();if(std::isfinite(px)&&std::isfinite(py))pts.emplace_back(px,py);}}
        std::stable_sort(pts.begin(),pts.end(),[](const auto &a,const auto &b){return a.first<b.first;});
        x_.reserve(pts.size());y_.reserve(pts.size());
        for(const auto &[px,py]:pts){x_.push_back(px);y_.push_back(py);}
        if(x_.size()<2)return;const size_t n=x_.size();std::vector<double> h(n-1),d(n-1);for(size_t i=0;i+1<n;++i){h[i]=x_[i+1]-x_[i];d[i]=std::abs(h[i])>1e-9?(y_[i+1]-y_[i])/h[i]:0.;}m_.resize(n);m_[0]=d[0];m_[n-1]=d[n-2];
        for(size_t i=1;i+1<n;++i){if(d[i-1]*d[i]<=0)m_[i]=0;else{const double a=2*h[i]+h[i-1],b=h[i]+2*h[i-1],denom=a/d[i-1]+b/d[i];m_[i]=std::abs(denom)>1e-12?(a+b)/denom:0.;}}
        if(n>2){const auto end=[](double h0,double h1,double d0,double d1){if(std::abs(h0+h1)<=1e-9)return 0.;double m=((2*h0+h1)*d0-h0*d1)/(h0+h1);if(m*d0<=0)return 0.;if(d0*d1<0&&std::abs(m)>3*std::abs(d0))return 3*d0;return m;};m_[0]=end(h[0],h[1],d[0],d[1]);m_[n-1]=end(h[n-2],h[n-3],d[n-2],d[n-3]);}
    }
    double operator()(double x)const{
        if(x_.size()<2)return x;const auto it=std::upper_bound(x_.begin(),x_.end(),x);const size_t i=std::clamp<ptrdiff_t>(it-x_.begin()-1,0,x_.size()-2);const double h=x_[i+1]-x_[i],t=std::abs(h)>1e-9?std::clamp((x-x_[i])/h,0.,1.):0.;if(!smooth_)return y_[i]+t*(y_[i+1]-y_[i]);const double t2=t*t,t3=t2*t;return std::clamp((2*t3-3*t2+1)*y_[i]+(t3-2*t2+t)*h*m_[i]+(-2*t3+3*t2)*y_[i+1]+(t3-t2)*h*m_[i+1],0.,255.);
    }
};
}
