#include "color-profile.h"
#include <QCryptographicHash>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <lcms2.h>
#include <stdexcept>
#include <limits>
#include <vector>

namespace compositor {
struct ColorProfile::Impl {
    cmsContext context=cmsCreateContext(nullptr,nullptr);
    cmsHTRANSFORM forward=nullptr,reverse=nullptr,gamut=nullptr;
    QString name;
    QByteArray digest;
    QMutex mutex;
    ~Impl(){if(gamut)cmsDeleteTransform(gamut);if(forward)cmsDeleteTransform(forward);if(reverse)cmsDeleteTransform(reverse);if(context)cmsDeleteContext(context);}
};
ColorProfile::ColorProfile(const QByteArray &icc):impl_(std::make_unique<Impl>()){
    if(icc.size()<128||icc.size()>4*1024*1024||icc.mid(36,4)!="acsp"||icc.mid(16,4)!="CMYK")throw std::runtime_error("Invalid CMYK ICC profile");
    impl_->digest=QCryptographicHash::hash(icc,QCryptographicHash::Sha256);
    if(!impl_->context)throw std::runtime_error("Cannot create ICC context");
    cmsHPROFILE cmyk=cmsOpenProfileFromMemTHR(impl_->context,icc.constData(),cmsUInt32Number(icc.size())),rgb=cmsCreate_sRGBProfileTHR(impl_->context);
    if(!cmyk||!rgb){if(cmyk)cmsCloseProfile(cmyk);if(rgb)cmsCloseProfile(rgb);throw std::runtime_error("Cannot decode ICC profile");}
    impl_->forward=cmsCreateTransformTHR(impl_->context,rgb,TYPE_RGB_8,cmyk,TYPE_CMYK_8,INTENT_RELATIVE_COLORIMETRIC,cmsFLAGS_BLACKPOINTCOMPENSATION);
    impl_->reverse=cmsCreateTransformTHR(impl_->context,cmyk,TYPE_CMYK_8,rgb,TYPE_RGB_8,INTENT_RELATIVE_COLORIMETRIC,cmsFLAGS_BLACKPOINTCOMPENSATION);
    // Alarm color is outside the 8-bit RGB lattice (low bits differ).
    cmsUInt16Number alarm[cmsMAXCHANNELS]={0xfffe,0x0001,0xfffe};
    cmsSetAlarmCodesTHR(impl_->context,alarm);
    impl_->gamut=cmsCreateProofingTransformTHR(impl_->context,rgb,TYPE_RGB_8,rgb,TYPE_RGB_16,cmyk,
        INTENT_RELATIVE_COLORIMETRIC,INTENT_RELATIVE_COLORIMETRIC,
        cmsFLAGS_GAMUTCHECK|cmsFLAGS_SOFTPROOFING|cmsFLAGS_NOCACHE);
    const auto count=cmsGetProfileInfoASCII(cmyk,cmsInfoDescription,"en","US",nullptr,0);QByteArray description(count,'\0');if(count)cmsGetProfileInfoASCII(cmyk,cmsInfoDescription,"en","US",description.data(),count);impl_->name=QString::fromUtf8(description.constData());cmsCloseProfile(rgb);cmsCloseProfile(cmyk);
    if(!impl_->forward||!impl_->reverse)throw std::runtime_error("Cannot create CMYK transforms");
}
std::shared_ptr<ColorProfile> ColorProfile::create(const QByteArray &icc){static QMutex mutex;static QHash<QByteArray,std::weak_ptr<ColorProfile>> profiles;QMutexLocker guard(&mutex);const auto key=QCryptographicHash::hash(icc,QCryptographicHash::Sha256);if(const auto found=profiles.value(key).lock())return found;auto profile=std::shared_ptr<ColorProfile>(new ColorProfile(icc));profiles[key]=profile;for(auto it=profiles.begin();it!=profiles.end();)if(it.value().expired())it=profiles.erase(it);else ++it;return profile;}
ColorProfile::~ColorProfile()=default;
QString ColorProfile::name()const{return impl_->name;}
QByteArray ColorProfile::digest()const{return impl_->digest;}
QByteArray ColorProfile::toCmyk(QByteArrayView rgb)const{if(rgb.size()%3||rgb.size()/3>quint64(std::numeric_limits<cmsUInt32Number>::max()))throw std::runtime_error("Invalid RGB transform buffer");QByteArray output(rgb.size()/3*4,'\0');QMutexLocker guard(&impl_->mutex);cmsDoTransform(impl_->forward,rgb.data(),output.data(),cmsUInt32Number(rgb.size()/3));return output;}
QByteArray ColorProfile::toRgb(QByteArrayView cmyk)const{if(cmyk.size()%4||cmyk.size()/4>quint64(std::numeric_limits<cmsUInt32Number>::max()))throw std::runtime_error("Invalid CMYK transform buffer");QByteArray output(cmyk.size()/4*3,'\0');QMutexLocker guard(&impl_->mutex);cmsDoTransform(impl_->reverse,cmyk.data(),output.data(),cmsUInt32Number(cmyk.size()/4));return output;}
QImage ColorProfile::gamutWarning(const QImage &input)const{
    if(!impl_->gamut)throw std::runtime_error("ICC profile does not support gamut checking");
    auto display=proof(input).convertToFormat(QImage::Format_RGBA8888);
    auto rgb=input.convertToFormat(QImage::Format_RGB888);
    std::vector<cmsUInt16Number> row(size_t(input.width())*3);
    QMutexLocker guard(&impl_->mutex);
    for(int y=0;y<rgb.height();++y){
        cmsDoTransform(impl_->gamut,rgb.constScanLine(y),row.data(),rgb.width());
        auto *out=display.scanLine(y);
        for(int x=0;x<rgb.width();++x)if(row[x*3]==0xfffe&&row[x*3+1]==1&&row[x*3+2]==0xfffe){
            out[x*4]=255;out[x*4+1]=0;out[x*4+2]=255;
        }
    }
    return display;
}
QImage ColorProfile::proof(const QImage &input)const{auto image=input.convertToFormat(QImage::Format_RGBA8888);QByteArray rgb(qsizetype(image.width())*image.height()*3,'\0');for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)memcpy(rgb.data()+(qsizetype(y)*image.width()+x)*3,image.constScanLine(y)+x*4,3);const auto proofed=toRgb(toCmyk(rgb));image.detach();for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)memcpy(image.scanLine(y)+x*4,proofed.constData()+(qsizetype(y)*image.width()+x)*3,3);return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);}
}
