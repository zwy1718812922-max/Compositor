#pragma once
#include "domain/affine.h"
#include "domain/layer-commands.h"
#include "domain/shapes.h"
#include <QJsonArray>

inline compositor::Snapshot fillUiSnapshot(const QJsonObject &reference,double worldFactor=10){
    using namespace compositor;
    auto snapshot=blankDocument({qRound(72*worldFactor),qRound(54*worldFactor)},std::make_shared<PagePool>());
    const auto matrix=reference.value(QStringLiteral("matrix")).toArray();
    QTransform transform;
    if(!matrix.isEmpty())transform=QTransform(matrix[0].toDouble(),matrix[1].toDouble(),matrix[2].toDouble(),matrix[3].toDouble(),matrix[4].toDouble(),matrix[5].toDouble());
    else if(reference.value(QStringLiteral("transformed")).toBool())transform=QTransform(1.1,.2,-.1,.8,3,2);
    transform=QTransform(transform.m11()*worldFactor,transform.m12()*worldFactor,transform.m21()*worldFactor,transform.m22()*worldFactor,transform.dx()*worldFactor,transform.dy()*worldFactor);
    const bool shape=reference.value(QStringLiteral("target"))==QStringLiteral("shape");
    auto properties=baseLayer(shape?QStringLiteral("shape"):QStringLiteral("fill"),QStringLiteral("Editable gradient"));
    const auto geometry=decomposeTransform(transform);for(auto i=geometry.begin();i!=geometry.end();++i)properties[i.key()]=i.value();
    properties[QStringLiteral("id")]=QStringLiteral("fixture-gradient");auto gradient=reference.value(QStringLiteral("gradient")).toObject();
    if(shape){
        for(auto key:{"start","end"}){auto point=gradient.value(QString::fromLatin1(key)).toObject();point[QStringLiteral("x")]=point.value(QStringLiteral("x")).toDouble()/72;point[QStringLiteral("y")]=point.value(QStringLiteral("y")).toDouble()/54;gradient[QString::fromLatin1(key)]=point;}
        auto settings=shapeSettings(QStringLiteral("rect"),{72,54},QStringLiteral("#c52a91"));settings[QStringLiteral("paint")]=QJsonObject{{QStringLiteral("kind"),QStringLiteral("gradient")},{QStringLiteral("color"),QStringLiteral("#c52a91")},{QStringLiteral("opacity"),1},{QStringLiteral("gradient"),gradient}};properties[QStringLiteral("shape")]=settings;
    }else{
        properties[QStringLiteral("width")]=72;properties[QStringLiteral("height")]=54;properties[QStringLiteral("fill")]=QJsonObject{{QStringLiteral("kind"),QStringLiteral("gradient")},{QStringLiteral("color"),QStringLiteral("#c52a91")},{QStringLiteral("color2"),QStringLiteral("#f0c731")},{QStringLiteral("angle"),0},{QStringLiteral("scale"),100},{QStringLiteral("pattern"),QStringLiteral("checker")},{QStringLiteral("alpha"),1},{QStringLiteral("gradient"),gradient}};
    }
    snapshot.layers={Layer{properties,{},{}}};snapshot.properties[QStringLiteral("activeId")]=QStringLiteral("fixture-gradient");snapshot.selectedLayers={QStringLiteral("fixture-gradient")};return snapshot;
}
struct FillUiDifference{int alpha=0,color=0;};
inline FillUiDifference fillUiDifference(const QImage &actualImage,const QImage &expectedImage){
    const auto actual=actualImage.convertToFormat(QImage::Format_ARGB32_Premultiplied),expected=expectedImage.convertToFormat(QImage::Format_ARGB32_Premultiplied);FillUiDifference difference;
    if(actual.size()!=expected.size())return {256,256};
    for(int y=0;y<actual.height();++y)for(int x=0;x<actual.width();++x){const auto a=actual.pixel(x,y),e=expected.pixel(x,y);difference.alpha=std::max(difference.alpha,std::abs(qAlpha(a)-qAlpha(e)));difference.color=std::max({difference.color,std::abs(qRed(a)-qRed(e)),std::abs(qGreen(a)-qGreen(e)),std::abs(qBlue(a)-qBlue(e))});}return difference;
}
