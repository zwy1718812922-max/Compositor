// Preserve the existing psdEffects/ag-psd JSON contract (ag-psd, MIT).
// Preview approximation remains separate from these complete exchange definitions.
#include "psd-effects.h"
#include "psd-binary.h"
#include "generated/psd-effect-enums.h"
#include <QJsonDocument>
#include <QMap>

namespace compositor::psd {
static const QJsonObject &enums(){static const auto value=QJsonDocument::fromJson(PsdEffectEnums).object();return value;}
static QString decode(const char *group,const QJsonValue &value){const auto definition=enums().value(s(group)).toObject(),values=definition.value(s("values")).toObject();const auto code=enumValue(value);for(auto it=values.begin();it!=values.end();++it)if(it.value()==code)return it.key();return definition.value(s("default")).toString();}
static QJsonObject encode(const char *group,const QJsonValue &value){const auto definition=enums().value(s(group)).toObject(),values=definition.value(s("values")).toObject();return tagged("enum",definition.value(s("type")).toString()+QLatin1Char('.')+values.value(value.toString()).toString(values.value(definition.value(s("default")).toString()).toString()));}
static const QMap<QString,QString> units{{s("#Ang"),s("Angle")},{s("#Rsl"),s("Density")},{s("#Rlt"),s("Distance")},{s("#Nne"),s("None")},{s("#Prc"),s("Percent")},{s("#Pxl"),s("Pixels")},{s("#Mlm"),s("Millimeters")},{s("#Pnt"),s("Points")},{s("RrPi"),s("Picas")},{s("RrIn"),s("Inches")},{s("RrCm"),s("Centimeters")}};
static QJsonObject readUnits(const QJsonValue &value){const auto object=value.toObject();const auto name=units.value(object.value(s("units")).toString());if(name.isEmpty())throw Unsupported("Unknown PSD effect unit");return {{s("units"),name},{s("value"),numeric(value)}};}
static QJsonObject writeUnits(const QJsonValue &value){const auto object=value.toObject();const auto name=units.key(object.value(s("units")).toString());if(name.isEmpty())throw Unsupported("Unknown preserved PSD effect unit");return unit(object.value(s("value")).toDouble(),name.toLatin1().constData());}
static QJsonObject readColor(const QJsonValue &value){const auto color=value.toObject();QJsonObject out;const auto channels=[&](std::initializer_list<std::pair<const char *,const char *>> fields){for(const auto &[source,target]:fields)out[s(target)]=numeric(color.value(s(source)));};
    if(color.contains(s("H   "))){const auto hue=color.value(s("H   "));out[s("h")]=numeric(hue)/(hue.toObject().value(s("units"))==s("#Ang")?360:100);channels({{"Strt","s"},{"Brgh","b"}});}
    else if(color.contains(s("Rd  ")))channels({{"Rd  ","r"},{"Grn ","g"},{"Bl  ","b"}});
    else if(color.contains(s("Cyn ")))channels({{"Cyn ","c"},{"Mgnt","m"},{"Ylw ","y"},{"Blck","k"}});
    else if(color.contains(s("Gry ")))channels({{"Gry ","k"}});
    else if(color.contains(s("Lmnc")))channels({{"Lmnc","l"},{"A   ","a"},{"B   ","b"}});
    else if(color.contains(s("redFloat")))channels({{"redFloat","fr"},{"greenFloat","fg"},{"blueFloat","fb"}});
    else throw Unsupported("Unknown PSD effect color");return out;
}
static QJsonObject writeColor(const QJsonValue &value){const auto color=value.toObject();QJsonObject out;const auto channels=[&](const char *kind,std::initializer_list<std::pair<const char *,const char *>> fields){out[s("_classID")]=s(kind);for(const auto &[source,target]:fields)out[s(target)]=color.value(s(source)).toDouble();};
    if(color.contains(s("r")))channels("RGBC",{{"r","Rd  "},{"g","Grn "},{"b","Bl  "}});
    else if(color.contains(s("fr")))channels("RGBC",{{"fr","redFloat"},{"fg","greenFloat"},{"fb","blueFloat"}});
    else if(color.contains(s("h"))){channels("HSBC",{{"s","Strt"},{"b","Brgh"}});out[s("H   ")]=unit(color.value(s("h")).toDouble()*360,"#Ang");}
    else if(color.contains(s("c")))channels("CMYC",{{"c","Cyn "},{"m","Mgnt"},{"y","Ylw "},{"k","Blck"}});
    else if(color.contains(s("l")))channels("LABC",{{"l","Lmnc"},{"a","A   "},{"b","B   "}});
    else if(color.contains(s("k")))channels("GRYC",{{"k","Gry "}});
    else channels("RGBC",{{"r","Rd  "},{"g","Grn "},{"b","Bl  "}});return out;
}
static QJsonObject readGradient(const QJsonObject &input){QJsonObject out{{s("name"),input.value(s("Nm  ")).toString()}};
    if(enumValue(input.value(s("GrdF")))==s("CstS")){const double samples=numeric(input.value(s("Intr")),4096);out[s("type")]=s("solid");out[s("smoothness")]=samples/4096;QJsonArray colors,opacity;
        for(const auto &value:input.value(s("Clrs")).toArray()){const auto stop=value.toObject();colors.append(QJsonObject{{s("color"),readColor(stop.value(s("Clr ")))},{s("location"),numeric(stop.value(s("Lctn")))/(samples?samples:4096)},{s("midpoint"),numeric(stop.value(s("Mdpn")))/100}});}
        for(const auto &value:input.value(s("Trns")).toArray()){const auto stop=value.toObject();opacity.append(QJsonObject{{s("opacity"),numeric(stop.value(s("Opct")),100)/100},{s("location"),numeric(stop.value(s("Lctn")))/(samples?samples:4096)},{s("midpoint"),numeric(stop.value(s("Mdpn")))/100}});}
        out[s("colorStops")]=colors;out[s("opacityStops")]=opacity;
    }else{out[s("type")]=s("noise");out[s("roughness")]=numeric(input.value(s("Smth")))/4096;out[s("colorModel")]=decode("ClrS",input.value(s("ClrS")));out[s("randomSeed")]=numeric(input.value(s("RndS")));out[s("restrictColors")]=input.value(s("VctC")).toBool();out[s("addTransparency")]=input.value(s("ShTr")).toBool();for(const auto &[source,target]:{std::pair{"Mnm ","min"},std::pair{"Mxm ","max"}}){QJsonArray values;for(const auto &value:input.value(s(source)).toArray())values.append(numeric(value)/100);out[s(target)]=values;}}
    return out;
}
static QJsonObject writeGradient(const QJsonObject &input){QJsonObject out{{s("_classID"),s("Grdn")},{s("Nm  "),input.value(s("name")).toString()}};
    if(input.value(s("type"))==s("solid")){const double samples=std::round(input.value(s("smoothness")).toDouble(1)*4096);out[s("GrdF")]=enumeration("GrdF.CstS");out[s("Intr")]=tagged("long",samples);QJsonArray colors,opacity;
        for(const auto &value:input.value(s("colorStops")).toArray()){const auto stop=value.toObject();colors.append(QJsonObject{{s("_classID"),s("Clrt")},{s("Clr "),writeColor(stop.value(s("color")))},{s("Type"),enumeration("Clry.UsrS")},{s("Lctn"),tagged("long",std::round(stop.value(s("location")).toDouble()*samples))},{s("Mdpn"),tagged("long",std::round(stop.value(s("midpoint")).toDouble(.5)*100))}});}
        for(const auto &value:input.value(s("opacityStops")).toArray()){const auto stop=value.toObject();opacity.append(QJsonObject{{s("_classID"),s("TrnS")},{s("Opct"),unit(std::round(stop.value(s("opacity")).toDouble()*100),"#Prc")},{s("Lctn"),tagged("long",std::round(stop.value(s("location")).toDouble()*samples))},{s("Mdpn"),tagged("long",std::round(stop.value(s("midpoint")).toDouble(.5)*100))}});}
        out[s("Clrs")]=colors;out[s("Trns")]=opacity;
    }else{out[s("GrdF")]=enumeration("GrdF.ClNs");out[s("Smth")]=tagged("long",std::round(input.value(s("roughness")).toDouble(1)*4096));out[s("ClrS")]=encode("ClrS",input.value(s("colorModel")));out[s("RndS")]=tagged("long",input.value(s("randomSeed")).toDouble());out[s("VctC")]=input.value(s("restrictColors")).toBool();out[s("ShTr")]=input.value(s("addTransparency")).toBool();for(const auto &[source,target]:{std::pair{"min","Mnm "},std::pair{"max","Mxm "}}){QJsonArray values;for(const auto &value:input.value(s(source)).toArray())values.append(tagged("long",value.toDouble()*100));out[s(target)]=values;}}
    return out;
}
struct Field {const char *descriptor,*name,*kind;};
static const Field fields[]{
    {"enab","enabled","bool"},{"uglg","useGlobalLight","bool"},{"AntA","antialiased","bool"},{"Algn","align","bool"},{"Dthr","dither","bool"},{"Invr","invert","bool"},{"Rvrs","reverse","bool"},
    {"Clr ","color","color"},{"hglC","highlightColor","color"},{"sdwC","shadowColor","color"},
    {"Styl","position","FStl"},{"Md  ","blendMode","BlnM"},{"hglM","highlightBlendMode","BlnM"},{"sdwM","shadowBlendMode","BlnM"},{"bvlS","style","BESl"},{"bvlD","direction","BESs"},{"bvlT","technique","bvlT"},{"GlwT","technique","BETE"},{"glwS","source","IGSr"},{"Type","type","GrdT"},{"gs99","interpolationMethod","gradientInterpolationMethodType"},
    {"Opct","opacity","percent"},{"hglO","highlightOpacity","percent"},{"sdwO","shadowOpacity","percent"},{"lagl","angle","angle"},{"Angl","angle","angle"},{"Lald","altitude","angle"},{"Sftn","soften","units"},{"srgR","strength","percent"},{"blur","size","units"},{"Nose","noise","percent"},{"Inpr","range","percent"},{"Ckmt","choke","units"},{"ShdN","jitter","percent"},{"Dstn","distance","units"},{"Scl ","scale","percent"},
    {"useTexture","useTexture","bool"},{"useShape","useShape","bool"},{"layerConceals","layerConceals","bool"},{"present","present","bool"},{"showInDialog","showInDialog","bool"},{"antialiasGloss","antialiasGloss","bool"}
};
static QJsonObject readEffect(const QJsonObject &input){QJsonObject out;
    for(const auto &field:fields){if(!input.contains(s(field.descriptor)))continue;const auto value=input.value(s(field.descriptor));const auto kind=s(field.kind);if(kind==s("bool"))out[s(field.name)]=value.toBool();else if(kind==s("color"))out[s(field.name)]=readColor(value);else if(kind==s("units"))out[s(field.name)]=readUnits(value);else if(kind==s("percent"))out[s(field.name)]=numeric(value,100)/100;else if(kind==s("angle"))out[s(field.name)]=numeric(value);else out[s(field.name)]=decode(field.kind,value);}
    if(input.contains(s("Ptrn"))){const auto pattern=input.value(s("Ptrn")).toObject();out[s("pattern")]=QJsonObject{{s("name"),pattern.value(s("Nm  ")).toString()},{s("id"),pattern.value(s("Idnt")).toString()}};}
    for(const auto &[source,target]:{std::pair{"phase","phase"},std::pair{"Ofst","offset"}})if(input.contains(s(source))){const auto point=input.value(s(source)).toObject();out[s(target)]=QJsonObject{{s("x"),numeric(point.value(s("Hrzn")))/(s(source)==s("Ofst")?100:1)},{s("y"),numeric(point.value(s("Vrtc")))/(s(source)==s("Ofst")?100:1)}};}
    for(const char *key:{"MpgS","TrnS"})if(input.contains(s(key))){const auto contour=input.value(s(key)).toObject();QJsonArray points;for(const auto &value:contour.value(s("Crv ")).toArray()){const auto point=value.toObject();points.append(QJsonObject{{s("x"),numeric(point.value(s("Hrzn")))},{s("y"),numeric(point.value(s("Vrtc")))}});}out[s("contour")]=QJsonObject{{s("name"),contour.value(s("Nm  ")).toString()},{s("curve"),points}};}
    if(input.contains(s("Grad")))out[s("gradient")]=readGradient(input.value(s("Grad")).toObject());return out;
}
static QJsonObject writeEffect(const QJsonObject &input,const QString &name){QJsonObject out{{s("_classID"),s("null")},{s("enab"),false}};
    if(name==s("dropShadow"))out[s("TrnS")]=QJsonObject{{s("_classID"),s("ShpC")},{s("Nm  "),QString()},{s("Crv "),QJsonArray()}};
    for(const auto &field:fields){if(!input.contains(s(field.name)))continue;if(s(field.name)==s("angle")&&s(field.descriptor)!=(name==s("gradientOverlay")||name==s("patternOverlay")?s("Angl"):s("lagl")))continue;if(s(field.name)==s("technique")&&s(field.descriptor)!=(name==s("bevel")?s("bvlT"):s("GlwT")))continue;const auto value=input.value(s(field.name));const auto kind=s(field.kind);if(kind==s("bool"))out[s(field.descriptor)]=value.toBool();else if(kind==s("color"))out[s(field.descriptor)]=writeColor(value);else if(kind==s("units"))out[s(field.descriptor)]=writeUnits(value);else if(kind==s("percent"))out[s(field.descriptor)]=unit(std::round(value.toDouble()*100),"#Prc");else if(kind==s("angle"))out[s(field.descriptor)]=unit(value.toDouble(),"#Ang");else out[s(field.descriptor)]=encode(field.kind,value);}
    if(input.contains(s("pattern"))){const auto pattern=input.value(s("pattern")).toObject();out[s("Ptrn")]=QJsonObject{{s("_classID"),s("Ptrn")},{s("Nm  "),pattern.value(s("name")).toString()},{s("Idnt"),pattern.value(s("id")).toString()}};}
    for(const auto &[source,target]:{std::pair{"phase","phase"},std::pair{"offset","Ofst"}})if(input.contains(s(source))){const auto point=input.value(s(source)).toObject();QJsonObject value{{s("_classID"),s("Pnt ")}};for(const auto &[axis,key]:{std::pair{"x","Hrzn"},std::pair{"y","Vrtc"}})value[s(key)]=s(source)==s("offset")?QJsonValue(unit(point.value(s(axis)).toDouble()*100,"#Prc")):QJsonValue(point.value(s(axis)).toDouble());out[s(target)]=value;}
    if(input.contains(s("contour"))){const auto contour=input.value(s("contour")).toObject();QJsonArray points;for(const auto &value:contour.value(s("curve")).toArray()){const auto point=value.toObject();points.append(QJsonObject{{s("_classID"),s("CrPt")},{s("Hrzn"),point.value(s("x")).toDouble()},{s("Vrtc"),point.value(s("y")).toDouble()}});}out[name==s("satin")?s("MpgS"):s("TrnS")]=QJsonObject{{s("_classID"),s("ShpC")},{s("Nm  "),contour.value(s("name")).toString()},{s("Crv "),points}};}
    if(input.contains(s("gradient")))out[s("Grad")]=writeGradient(input.value(s("gradient")).toObject());return out;
}
static QJsonObject readStroke(const QJsonObject &input){QJsonObject out{{s("enabled"),input.value(s("enab")).toBool()},{s("position"),decode("FStl",input.value(s("Styl")))},{s("fillType"),decode("FrFl",input.value(s("PntT")))},{s("blendMode"),decode("BlnM",input.value(s("Md  ")))},{s("opacity"),numeric(input.value(s("Opct")),100)/100},{s("size"),readUnits(input.value(s("Sz  ")))}};
    for(const char *key:{"present","showInDialog","overprint"})if(input.contains(s(key)))out[s(key)]=input.value(s(key));if(input.contains(s("Clr ")))out[s("color")]=readColor(input.value(s("Clr ")));
    if(input.contains(s("Grad"))){auto gradient=readGradient(input.value(s("Grad")).toObject());gradient[s("style")]=decode("GrdT",input.value(s("Type")));for(const auto &field:fields)if(QStringList{s("dither"),s("reverse"),s("align"),s("angle"),s("scale")}.contains(s(field.name))&&input.contains(s(field.descriptor)))gradient[s(field.name)]=readEffect(input).value(s(field.name));if(input.contains(s("gradientsInterpolationMethod")))gradient[s("interpolationMethod")]=decode("gradientInterpolationMethodType",input.value(s("gradientsInterpolationMethod")));if(input.contains(s("Ofst")))gradient[s("offset")]=readEffect(input).value(s("offset"));out[s("gradient")]=gradient;}
    if(input.contains(s("Ptrn"))){auto pattern=readEffect(input).value(s("pattern")).toObject();if(input.contains(s("Lnkd")))pattern[s("linked")]=input.value(s("Lnkd"));if(input.contains(s("phase")))pattern[s("phase")]=readEffect(input).value(s("phase"));out[s("pattern")]=pattern;}return out;
}
static QJsonObject writeStroke(const QJsonObject &input){QJsonObject out{{s("_classID"),s("FrFX")},{s("enab"),input.value(s("enabled")).toBool()},{s("Styl"),encode("FStl",input.value(s("position")))},{s("PntT"),encode("FrFl",input.value(s("fillType")))},{s("Md  "),encode("BlnM",input.value(s("blendMode")))},{s("Opct"),unit(std::round(input.value(s("opacity")).toDouble(1)*100),"#Prc")},{s("Sz  "),writeUnits(input.value(s("size")))}};
    for(const char *key:{"present","showInDialog","overprint"})if(input.contains(s(key)))out[s(key)]=input.value(s(key));if(input.contains(s("color")))out[s("Clr ")]=writeColor(input.value(s("color")));
    if(input.contains(s("gradient"))){auto gradient=input.value(s("gradient")).toObject();QJsonObject content;for(const char *key:{"dither","reverse","align","angle","scale","offset"})if(gradient.contains(s(key)))content[s(key)]=gradient.value(s(key));auto desc=writeEffect(content,s("gradientOverlay"));desc.remove(s("_classID"));desc.remove(s("enab"));for(auto it=desc.begin();it!=desc.end();++it)out[it.key()]=it.value();out[s("Type")]=encode("GrdT",gradient.value(s("style")));out[s("Grad")]=writeGradient(gradient);if(gradient.contains(s("interpolationMethod")))out[s("gradientsInterpolationMethod")]=encode("gradientInterpolationMethodType",gradient.value(s("interpolationMethod")));}
    if(input.contains(s("pattern"))){const auto pattern=input.value(s("pattern")).toObject();const auto desc=writeEffect(QJsonObject{{s("pattern"),pattern}},s("patternOverlay"));out[s("Ptrn")]=desc.value(s("Ptrn"));if(pattern.contains(s("linked")))out[s("Lnkd")]=pattern.value(s("linked"));if(pattern.contains(s("phase")))out[s("phase")]=writeEffect(QJsonObject{{s("phase"),pattern.value(s("phase"))}},s("patternOverlay")).value(s("phase"));}return out;
}
struct Effect {const char *single,*multiple,*name;bool array;};
static const Effect effects[]{{"DrSh","dropShadowMulti","dropShadow",true},{"IrSh","innerShadowMulti","innerShadow",true},{"OrGl","","outerGlow",false},{"IrGl","","innerGlow",false},{"ebbl","","bevel",false},{"SoFi","solidFillMulti","solidFill",true},{"patternFill","","patternOverlay",false},{"GrFl","gradientFillMulti","gradientOverlay",true},{"ChFX","","satin",false},{"FrFX","frameFXMulti","stroke",true}};
QJsonObject parseEffectDefinitions(const QJsonObject &input){QJsonObject out;if(!input.value(s("masterFXSwitch")).toBool())out[s("disabled")]=true;if(input.contains(s("Scl ")))out[s("scale")]=numeric(input.value(s("Scl ")))/100;
    for(const auto &effect:effects){auto value=input.value(s(effect.single));if(*effect.multiple&&input.contains(s(effect.multiple)))value=input.value(s(effect.multiple));if(value.isUndefined())continue;const auto list=value.isArray()?value.toArray():QJsonArray{value};QJsonArray parsed;for(const auto &item:list)parsed.append(s(effect.name)==s("stroke")?readStroke(item.toObject()):readEffect(item.toObject()));out[s(effect.name)]=effect.array?QJsonValue(parsed):(parsed.isEmpty()?QJsonValue():QJsonValue(parsed[0]));}
    return out;
}
QJsonObject effectDefinitionsDescriptor(const QJsonObject &input){QJsonObject out{{s("_classID"),s("null")},{s("masterFXSwitch"),!input.value(s("disabled")).toBool()},{s("Scl "),unit(input.value(s("scale")).toDouble(1)*100,"#Prc")}};
    for(const auto &effect:effects){if(!input.contains(s(effect.name)))continue;const auto value=input.value(s(effect.name));const auto list=value.isArray()?value.toArray():QJsonArray{value};QJsonArray encoded;for(const auto &item:list)encoded.append(s(effect.name)==s("stroke")?writeStroke(item.toObject()):writeEffect(item.toObject(),s(effect.name)));if(encoded.size()==1)out[s(effect.single)]=encoded[0];else if(!encoded.isEmpty())out[s(effect.multiple)]=encoded;}
    return out;
}
}
