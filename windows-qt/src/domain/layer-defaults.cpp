#include "layer-defaults.h"
#include "document.h"
#include "curves.h"
#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
static QString category(const QJsonObject &layer){const auto type=layer.value(s("type")).toString();if(layer.contains(s("artboard")))return s("artboard");for(const auto &kind:{s("shape"),s("fill"),s("adjustment")})if(type==kind)return type+s("-")+layer.value(kind).toObject().value(s("kind")).toString();return type;}
static const QStringList &keys(){static const QStringList value{s("opacity"),s("blend"),s("fillOpacity"),s("cornerRadii"),s("stroke"),s("font"),s("fontSize"),s("fontWeight"),s("bold"),s("italic"),s("underline"),s("strike"),s("align"),s("lineHeight"),s("letterSpacing"),s("color"),s("paragraph"),s("textOptions"),s("textBlendGamma"),s("styles"),s("stylesEnabled"),s("fill"),s("adjustment")};return value;}
static const QStringList &curveKeys(){static const QStringList value{s("degree"),s("stroke"),s("strokeWidth"),s("pathStyle"),s("lineCap"),s("dashLength"),s("dashGap"),s("closure"),s("dashMetric")};return value;}
static void validate(const QJsonObject &layer){auto trial=layer;trial.remove(s("parentId"));trial[s("clipping")]=false;validateMetadata({{s("format"),s("com.compositor.windows")},{s("version"),18},{s("width"),16384},{s("height"),16384},{s("resolution"),300},{s("colorSpace"),s("sRGB")},{s("colorMode"),s("RGB")},{s("activeId"),trial.value(s("id"))},{s("layers"),QJsonArray{trial}}});}
bool LayerDefaults::remember(const QJsonObject &layer){
    auto next=values_;const auto shape=layer.value(s("shape")).toObject();if(shape.value(s("kind"))==s("path")){QJsonObject style;for(const auto &key:curveKeys())if(shape.contains(key))style[key]=shape.value(key);next[s("curve")]=style;}
    else {QJsonObject saved;for(const auto &key:keys())if(layer.contains(key))saved[key]=layer.value(key);if(!shape.isEmpty())saved[s("shape")]=shape;if(layer.contains(s("artboard")))saved[s("artboard")]=layer.value(s("artboard"));next[category(layer)]=saved;}
    if(layer.contains(s("mask"))){const auto mask=layer.value(s("mask")).toObject();next[s("mask")]=QJsonObject{{s("density"),mask.value(s("density"))},{s("feather"),mask.value(s("feather"))}};}
    if(next==values_)return false;values_=std::move(next);return true;
}
QJsonObject LayerDefaults::apply(QJsonObject layer)const{
    const auto saved=values_.value(category(layer)).toObject();if(saved.isEmpty())return layer;const auto original=layer;
    try{
        for(const auto &key:keys())if(saved.contains(key))layer[key]=saved.value(key);
        layer[s("scale")]=layer[s("scaleY")]=1;layer[s("rotation")]=layer[s("skew")]=0;
        const auto geometry=original.value(s("shape")).toObject();if(!geometry.isEmpty()&&geometry.value(s("kind"))!=s("path")&&saved.value(s("shape")).isObject()){
            auto shape=saved.value(s("shape")).toObject();shape[s("kind")]=geometry.value(s("kind"));shape[s("width")]=geometry.value(s("width"));shape[s("height")]=geometry.value(s("height"));const double maximum=std::min(geometry.value(s("width")).toDouble(),geometry.value(s("height")).toDouble())/2;
            for(const auto &key:{s("radii"),s("vertexRadii")})if(shape.contains(key)){auto radii=shape.value(key).toArray();for(int i=0;i<radii.size();++i)radii[i]=std::clamp(radii[i].toDouble(),0.,maximum);shape[key]=radii;}
            for(const auto &key:{s("horizontal"),s("vertical")}){shape.remove(key);if(geometry.contains(key))shape[key]=geometry.value(key);}layer[s("shape")]=shape;
        }
        if(original.contains(s("artboard"))){auto board=original.value(s("artboard")).toObject();const auto previous=saved.value(s("artboard")).toObject();if(previous.contains(s("background")))board[s("background")]=previous.value(s("background"));layer[s("artboard")]=board;}
        validate(layer);return layer;
    }catch(const std::exception &){return original;}
}
QJsonObject LayerDefaults::applyMask(QJsonObject mask)const{
    const auto saved=values_.value(s("mask")).toObject();for(const auto &[key,high]:std::vector<std::pair<QString,double>>{{s("density"),1},{s("feather"),100}}){const auto value=saved.value(key);if(value.isDouble()&&std::isfinite(value.toDouble()))mask[key]=std::clamp(value.toDouble(),0.,high);}return mask;
}
QJsonObject LayerDefaults::applyCurve(QJsonObject shape)const{
    const auto original=shape,saved=values_.value(s("curve")).toObject();try{for(const auto &key:curveKeys())if(saved.contains(key))shape[key]=saved.value(key);auto trial=shape;if(trial.value(s("points")).toArray().size()<2)trial[s("points")]=QJsonArray{QJsonObject{{s("x"),0},{s("y"),0}},QJsonObject{{s("x"),10},{s("y"),10}}};validateCurve(trial);return shape;}catch(const std::exception &){return original;}
}
QJsonObject LayerDefaults::artboard()const{
    const auto board=values_.value(s("artboard")).toObject().value(s("artboard")).toObject();const auto width=board.value(s("width")).toInt(),height=board.value(s("height")).toInt();const auto background=board.value(s("background")).toString();if(width>=1&&height>=1&&width<=16384&&height<=16384&&(background==s("transparent")||QColor(background).isValid()))return board;return {{s("width"),1280},{s("height"),800},{s("background"),s("#ffffff")}};
}
}
