// PSD metadata mappings follow the existing MIT Compositor/ag-psd adapter.
#include "psd-metadata.h"
#include "domain/shapes.h"
#include "render/studio-path.h"
#include "psd-effects.h"
#include "render/effects.h"
#include "domain/generated/parameter-schema.h"
#include "render/compositor.h"
#include "render/text-layout.h"
#include <QBuffer>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QRawFont>

namespace compositor::psd {
static QString fontKey(QString value){static const QRegularExpression punctuation(QStringLiteral("[^\\p{L}\\p{N}]"));value.remove(punctuation);return value.toCaseFolded();}
static QString fontStem(QString value){static const QRegularExpression suffix(QStringLiteral("-?(ExtraLight|UltraLight|ExtraBold|UltraBold|SemiBold|DemiBold|Regular|Medium|Italic|Oblique|Thin|Light|Book|Heavy|Black|Bold|MT)$"),QRegularExpression::CaseInsensitiveOption);for(int i=0;i<4;++i){const auto before=value;value.remove(suffix);if(before==value)break;}return value;}
static int fontWeight(const QString &name){if(name.contains(s("Black"),Qt::CaseInsensitive)||name.contains(s("Heavy"),Qt::CaseInsensitive))return 900;if(name.contains(s("ExtraBold"),Qt::CaseInsensitive)||name.contains(s("UltraBold"),Qt::CaseInsensitive))return 800;if(name.contains(s("SemiBold"),Qt::CaseInsensitive)||name.contains(s("DemiBold"),Qt::CaseInsensitive))return 600;if(name.contains(s("Bold"),Qt::CaseInsensitive))return 700;if(name.contains(s("Medium"),Qt::CaseInsensitive))return 500;if(name.contains(s("ExtraLight"),Qt::CaseInsensitive)||name.contains(s("UltraLight"),Qt::CaseInsensitive))return 200;if(name.contains(s("Light"),Qt::CaseInsensitive))return 300;if(name.contains(s("Thin"),Qt::CaseInsensitive))return 100;return 400;}
static QString fontFamily(const QString &name){
    const auto stem=fontStem(name),key=fontKey(stem);if(!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))return stem;
    thread_local QStringList previousFamilies;thread_local QHash<QString,QString> familyByKey;const auto families=QFontDatabase::families();
    // Reuse normalization across text layers, while noticing runtime font changes.
    if(families!=previousFamilies){QHash<QString,QString> next;next.reserve(families.size());for(const auto &family:families){const auto normalized=fontKey(family);if(!next.contains(normalized))next.insert(normalized,family);}familyByKey=std::move(next);previousFamilies=families;}
    return familyByKey.value(key,stem);
}
struct FontFace {QString name;int weight=400;bool italic=false,unsupported=false;};
static FontFace fontFace(const QJsonObject &properties){
    const auto font=textFont(properties);FontFace result{properties.value(s("psdFont")).toString(font.family()),int(font.weight()),false,false};if(!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))return result;const auto raw=QRawFont::fromFont(font);if(!raw.isValid())return result;result.weight=raw.weight();result.italic=raw.style()!=QFont::StyleNormal;
    const auto table=raw.fontTable("name");if(table.size()<6)return result;const int count=qFromBigEndian<quint16>(table.constData()+2),storage=qFromBigEndian<quint16>(table.constData()+4);QMap<int,QString> names;
    for(int i=0;i<count&&6+(i+1)*12<=table.size();++i){const auto *record=table.constData()+6+i*12;const int platform=qFromBigEndian<quint16>(record),id=qFromBigEndian<quint16>(record+6),length=qFromBigEndian<quint16>(record+8),offset=qFromBigEndian<quint16>(record+10);if(storage+offset+length>table.size())continue;const auto bytes=table.mid(storage+offset,length);QString value;if(platform==0||platform==3){for(int at=0;at+1<bytes.size();at+=2)value+=QChar(qFromBigEndian<quint16>(bytes.constData()+at));}else value=QString::fromLatin1(bytes);if(!names.contains(id)||platform==3)names[id]=value;}
    if(!names.value(6).isEmpty())result.name=names.value(6);const bool variable=!raw.fontTable("fvar").isEmpty();if(variable){const QMap<int,QString> weights{{100,s("Thin")},{200,s("ExtraLight")},{300,s("Light")},{400,s("Regular")},{500,s("Medium")},{600,s("SemiBold")},{700,s("Bold")},{800,s("ExtraBold")},{900,s("Black")}};const auto expected=fontKey(fontStem(result.name)+weights.value(int(font.weight()),s("Unknown")));bool found=false;for(const auto &name:names)if(!name.contains(QLatin1Char(' '))&&fontKey(name)==expected){result.name=name;result.weight=int(font.weight());found=true;break;}result.unsupported=!found&&int(font.weight())!=400;}
    const auto original=properties.value(s("psdFont")).toString();const bool originalItalic=original.contains(s("Italic"),Qt::CaseInsensitive)||original.contains(s("Oblique"),Qt::CaseInsensitive);if(!original.isEmpty()&&fontKey(fontFamily(original))==fontKey(font.family())&&fontWeight(original)==int(font.weight())&&font.italic()==originalItalic){result.name=original;result.weight=int(font.weight());result.italic=originalItalic;result.unsupported=false;}
    return result;
}
QByteArray packBlock(const std::function<void(Writer &)> &body){QByteArray bytes;QBuffer b(&bytes);require(b.open(QIODevice::WriteOnly),"Cannot create PSD metadata buffer");Writer w(b);body(w);return bytes;}
static QJsonObject readDescriptor(const QByteArray &bytes,int prefix=0){QBuffer b; b.setData(bytes);b.open(QIODevice::ReadOnly);Reader r(b);r.skip(prefix);return versionDescriptor(r);}
static QByteArray writeDescriptor(const QJsonObject &object,int prefix=-1){return packBlock([&](Writer &w){if(prefix>=0)w.u32(prefix);versionDescriptor(w,object);});}
static QJsonObject defaults(const char *domain,const QString &kind){return QJsonDocument::fromJson(CompositorParameterSchema).object().value(s(domain)).toObject().value(kind).toObject().value(s("defaults")).toObject();}
static QJsonObject rgb(const QString &hex){const QColor c(hex);return {{s("_classID"),s("RGBC")},{s("Rd  "),double(c.red())},{s("Grn "),double(c.green())},{s("Bl  "),double(c.blue())}};}
static QColor color(const QJsonValue &value,QColor fallback=Qt::black){
    const auto object=value.toObject();const auto byte=[](double v){return std::clamp(qRound(v),0,255);};
    if(object.contains(s("Rd  ")))return {byte(numeric(object.value(s("Rd  ")))),byte(numeric(object.value(s("Grn ")))),byte(numeric(object.value(s("Bl  "))))};
    if(object.contains(s("r")))return {byte(object.value(s("r")).toDouble()),byte(object.value(s("g")).toDouble()),byte(object.value(s("b")).toDouble())};
    if(object.contains(s("fr"))||object.contains(s("redFloat"))){const bool descriptor=object.contains(s("redFloat"));return {byte(numeric(object.value(descriptor?s("redFloat"):s("fr")))*255),byte(numeric(object.value(descriptor?s("greenFloat"):s("fg")))*255),byte(numeric(object.value(descriptor?s("blueFloat"):s("fb")))*255)};}
    if(object.contains(s("h"))||object.contains(s("H   "))){const bool descriptor=object.contains(s("H   "));const auto field=object.value(s("H   "));double hue=descriptor?numeric(field)/(field.toObject().value(s("units"))==s("#Ang")?360:100):object.value(s("h")).toDouble();hue=(std::fmod(std::fmod(hue,1.)+1.,1.))*6;const double saturation=numeric(object.value(descriptor?s("Strt"):s("s"))),brightness=numeric(object.value(descriptor?s("Brgh"):s("b"))),chroma=brightness*saturation,x=chroma*(1-std::abs(std::fmod(hue,2.)-1)),minimum=brightness-chroma;const double values[6][3]{{chroma,x,0},{x,chroma,0},{0,chroma,x},{0,x,chroma},{x,0,chroma},{chroma,0,x}};const int sector=std::clamp(int(std::floor(hue)),0,5);return {byte((values[sector][0]+minimum)*255),byte((values[sector][1]+minimum)*255),byte((values[sector][2]+minimum)*255)};}
    if(object.contains(s("Cyn "))||object.contains(s("c"))){const bool descriptor=object.contains(s("Cyn "));const double black=numeric(object.value(descriptor?s("Blck"):s("k")))/100;return {byte(255*(1-numeric(object.value(descriptor?s("Cyn "):s("c")))/100)*(1-black)),byte(255*(1-numeric(object.value(descriptor?s("Mgnt"):s("m")))/100)*(1-black)),byte(255*(1-numeric(object.value(descriptor?s("Ylw "):s("y")))/100)*(1-black))};}
    if(object.contains(s("Gry "))||object.contains(s("k"))){const int gray=byte(numeric(object.value(object.contains(s("Gry "))?s("Gry "):s("k")))*255/100);return {gray,gray,gray};}
    return fallback;
}
static QJsonObject agColor(const QJsonValue &value){const auto c=color(value);return {{s("r"),c.red()},{s("g"),c.green()},{s("b"),c.blue()}};}
static QString hex(const QJsonValue &value,QColor fallback=Qt::black){return color(value,fallback).name();}
static QJsonObject fromAgColor(const QJsonValue &v){return rgb(hex(v));}
static QString canvasBlend(const QString &key){static const QHash<QString,QString> extended{{s("CDdg"),s("color-dodge")} ,{s("CBrn"),s("color-burn")} ,{s("linearDodge"),s("linear-dodge")} ,{s("linearBurn"),s("linear-burn")} ,{s("darkerColor"),s("darker-color")} ,{s("lighterColor"),s("lighter-color")} ,{s("vividLight"),s("vivid-light")} ,{s("linearLight"),s("linear-light")} ,{s("pinLight"),s("pin-light")} ,{s("hardMix"),s("hard-mix")} ,{s("Xclu"),s("exclusion")} ,{s("blendSubtraction"),s("subtract")} ,{s("blendDivide"),s("divide")} ,{s("H   "),s("hue")} ,{s("Strt"),s("saturation")} ,{s("Clr "),s("color")} ,{s("Lmns"),s("luminosity")} };if(extended.contains(key))return extended.value(key);static const QHash<QString,QString> m{{s("Nrml"),s("source-over")},{s("normal"),s("source-over")},{s("Mltp"),s("multiply")},{s("Scrn"),s("screen")},{s("Ovrl"),s("overlay")},{s("Drkn"),s("darken")},{s("Lghn"),s("lighten")},{s("Dfrn"),s("difference")},{s("SftL"),s("soft-light")},{s("HrdL"),s("hard-light")},{s("soft light"),s("soft-light")},{s("hard light"),s("hard-light")}};return m.value(key,key);}
static QJsonObject blendEnum(const QString &blend){static const QHash<QString,QString> extended{{s("color-dodge"),s("BlnM.CDdg")} ,{s("color-burn"),s("BlnM.CBrn")} ,{s("linear-dodge"),s("BlnM.linearDodge")} ,{s("linear-burn"),s("BlnM.linearBurn")} ,{s("darker-color"),s("BlnM.darkerColor")} ,{s("lighter-color"),s("BlnM.lighterColor")} ,{s("vivid-light"),s("BlnM.vividLight")} ,{s("linear-light"),s("BlnM.linearLight")} ,{s("pin-light"),s("BlnM.pinLight")} ,{s("hard-mix"),s("BlnM.hardMix")} ,{s("exclusion"),s("BlnM.Xclu")} ,{s("subtract"),s("BlnM.blendSubtraction")} ,{s("divide"),s("BlnM.blendDivide")} ,{s("hue"),s("BlnM.H   ")} ,{s("saturation"),s("BlnM.Strt")} ,{s("color"),s("BlnM.Clr ")} ,{s("luminosity"),s("BlnM.Lmns")} };if(extended.contains(blend))return tagged("enum",extended.value(blend));static const QHash<QString,const char *> m{{s("source-over"),"BlnM.Nrml"},{s("multiply"),"BlnM.Mltp"},{s("screen"),"BlnM.Scrn"},{s("overlay"),"BlnM.Ovrl"},{s("darken"),"BlnM.Drkn"},{s("lighten"),"BlnM.Lghn"},{s("difference"),"BlnM.Dfrn"},{s("soft-light"),"BlnM.SftL"},{s("hard-light"),"BlnM.HrdL"}};return enumeration(m.value(canvasBlend(blend),"BlnM.Nrml"));}
static QString agBlend(const QString &value){const auto b=canvasBlend(value);return b==s("source-over")?s("normal"):QString(b).replace(QLatin1Char('-'),QLatin1Char(' '));}
static QJsonArray gradientStops(const QJsonObject &desc){const auto colors=desc.value(s("Clrs")).toArray(),opacities=desc.value(s("Trns")).toArray();const double rawSamples=numeric(desc.value(s("Intr")),4096),samples=rawSamples>0&&std::isfinite(rawSamples)?rawSamples:4096;QJsonArray stops;for(const auto &value:colors){const auto c=value.toObject();const double position=std::clamp(numeric(c.value(s("Lctn")))/samples,0.,1.);double opacity=1;if(!opacities.isEmpty()){auto a=opacities[0].toObject(),b=a;for(const auto &v:opacities){const auto item=v.toObject();if(numeric(item.value(s("Lctn")))/samples<=position)a=item;else{b=item;break;}b=a;}const double pa=numeric(a.value(s("Lctn")))/samples,pb=numeric(b.value(s("Lctn")))/samples,t=pa==pb?0:std::clamp((position-pa)/(pb-pa),0.,1.);opacity=(numeric(a.value(s("Opct")),100)*(1-t)+numeric(b.value(s("Opct")),100)*t)/100;}stops.append(QJsonObject{{s("position"),position},{s("color"),hex(c.value(s("Clr ")))},{s("opacity"),std::clamp(opacity,0.,1.)}});}return stops;}
static QJsonObject gradientDescriptor(const QJsonArray &stops){QJsonArray colors,opacities;for(const auto &value:stops){const auto stop=value.toObject();const auto location=tagged("long",std::round(stop.value(s("position")).toDouble()*4096));colors.append(QJsonObject{{s("_classID"),s("Clrt")},{s("Clr "),rgb(stop.value(s("color")).toString())},{s("Type"),enumeration("Clry.UsrS")},{s("Lctn"),location},{s("Mdpn"),tagged("long",50)}});opacities.append(QJsonObject{{s("_classID"),s("TrnS")},{s("Opct"),unit(std::round(stop.value(s("opacity")).toDouble(1)*100),"#Prc")},{s("Lctn"),location},{s("Mdpn"),tagged("long",50)}});}return {{s("_classID"),s("Grdn")},{s("Nm  "),QStringLiteral("Compositor 渐变")},{s("GrdF"),enumeration("GrdF.CstS")},{s("Intr"),tagged("long",4096)},{s("Clrs"),colors},{s("Trns"),opacities}};}
static QJsonArray twoStops(const QJsonObject &p){return {QJsonObject{{s("position"),0},{s("color"),p.value(s("color"))},{s("opacity"),1}},QJsonObject{{s("position"),1},{s("color"),p.value(s("color2"))},{s("opacity"),1}}};}
static QString gradientType(const QJsonValue &v){static const QHash<QString,QString> map{{s("Lnr "),s("linear")},{s("Rdl "),s("radial")},{s("Angl"),s("angle")},{s("Rflc"),s("reflected")},{s("Dmnd"),s("diamond")}};return map.value(enumValue(v),s("linear"));}
static QJsonObject gradientTypeEnum(const QString &v){static const QHash<QString,const char *> map{{s("linear"),"GrdT.Lnr "},{s("radial"),"GrdT.Rdl "},{s("angle"),"GrdT.Angl"},{s("reflected"),"GrdT.Rflc"},{s("diamond"),"GrdT.Dmnd"}};return enumeration(map.value(v,"GrdT.Lnr "));}

static const QMap<QString,QString> warpStyles{
    {s("arc"),s("warpArc")},{s("arch"),s("warpArch")},{s("flag"),s("warpFlag")},
    {s("wave"),s("warpWave")},{s("bulge"),s("warpBulge")}
};
static void importText(Layer &layer,const QByteArray &bytes,QStringList &warnings){QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);Reader r(buffer);require(r.u16()==1,"Invalid PSD text tool version");QJsonArray matrix;for(int i=0;i<6;++i){const auto number=r.f64();require(std::isfinite(number),"Invalid PSD text transform");matrix.append(number);}require(r.u16()==50,"Unsupported PSD text version");const auto text=versionDescriptor(r);require(r.u16()==1,"Unsupported PSD text warp version");const auto warp=versionDescriptor(r);QJsonArray bounds;for(int i=0;i<4;++i)bounds.append(double(r.f32()));const auto raw=QByteArray::fromBase64(text.value(s("EngineData")).toObject().value(s("value")).toString().toLatin1());const auto engine=parseEngine(raw).toObject();const auto dict=engine.value(s("EngineDict")).toObject(),resources=engine.value(s("ResourceDict")).toObject();const auto runs=dict.value(s("StyleRun")).toObject().value(s("RunArray")).toArray();require(!runs.isEmpty(),"PSD text lacks its style runs");QJsonObject style;
    const auto warpName=enumValue(warp.value(s("warpStyle")));
    const auto mappedWarp=warpStyles.key(warpName);
    bool simple=enumValue(text.value(s("Ornt")))!=s("Vrtc")&&(warpName==s("warpNone")||!warp.contains(s("warpStyle"))||
        (!mappedWarp.isEmpty()&&enumValue(warp.value(s("warpRotate")))!=s("Vrtc")));for(const auto &run:runs){const auto data=run.toObject().value(s("StyleSheet")).toObject().value(s("StyleSheetData")).toObject();if(style.isEmpty())style=data;else if(style!=data&&runs.size()>512)simple=false;}const double a=matrix[0].toDouble(),b=matrix[1].toDouble(),c=matrix[2].toDouble(),d=matrix[3].toDouble();simple&=std::abs(a*d-b*c)>1e-9;
    if(!simple){warnings.append(QStringLiteral("「%1」的混合样式、变形或竖排文字已单独转为像素层。其他图层保留。").arg(layer.properties.value(s("name")).toString()));return;}
    const auto fonts=resources.value(s("FontSet")).toArray();const int fontIndex=style.value(s("Font")).toInt();require(fontIndex>=0&&fontIndex<fonts.size(),"PSD text font index outside its font set");const auto psFont=fonts[fontIndex].toObject().value(s("Name")).toString();const auto font=fontFamily(psFont);auto content=dict.value(s("Editor")).toObject().value(s("Text")).toString(text.value(s("Txt ")).toString());content.replace(QLatin1Char('\r'),QLatin1Char('\n'));while(content.endsWith(QLatin1Char('\n')))content.chop(1);require(content.size()<=10000,"PSD text exceeds the editor's text limit");
    const auto fill=style.value(s("FillColor")).toObject().value(s("Values")).toArray();const auto fillColor=fill.size()>=4?QColor::fromRgbF(std::clamp(fill[1].toDouble(),0.,1.),std::clamp(fill[2].toDouble(),0.,1.),std::clamp(fill[3].toDouble(),0.,1.)):QColor(Qt::black);const auto paragraphRuns=dict.value(s("ParagraphRun")).toObject().value(s("RunArray")).toArray();const auto paragraph=paragraphRuns.isEmpty()?QJsonObject():paragraphRuns[0].toObject().value(s("ParagraphSheet")).toObject().value(s("Properties")).toObject();const QStringList aligns{s("left"),s("right"),s("center"),s("justify-left"),s("justify-right"),s("justify-center"),s("justify-all")};const int align=std::clamp(paragraph.value(s("Justification")).toInt(),0,6);
    const auto rendered=dict.value(s("Rendered")).toObject().value(s("Shapes")).toObject().value(s("Children")).toArray();const auto photoshop=rendered.isEmpty()?QJsonObject():rendered[0].toObject().value(s("Cookie")).toObject().value(s("Photoshop")).toObject();const bool box=photoshop.value(s("ShapeType")).toInt()==1;const auto boxBounds=photoshop.value(s("BoxBounds")).toArray();const bool uniform=std::abs(b)<1e-4&&std::abs(c)<1e-4&&std::abs(a-d)<1e-4;auto &p=layer.properties;p[s("type")]=s("text");p[s("textBlendGamma")]=1.45;p[s("text")]=content;p[s("font")]=font;p[s("psdFont")]=psFont;p[s("fontSize")]=std::clamp(style.value(s("FontSize")).toDouble(64)*(uniform?std::abs(a):1.),1.,1000.);p[s("color")]=fillColor.name();p[s("fontWeight")]=fontWeight(psFont);p[s("bold")]=style.value(s("FauxBold")).toBool();p[s("italic")]=style.value(s("FauxItalic")).toBool()||psFont.contains(s("Italic"),Qt::CaseInsensitive);p[s("underline")]=style.value(s("Underline")).toBool();p[s("textMode")]=box?s("paragraph"):s("point");p[s("align")]=aligns[align];p[s("textRasterCache")]=!layer.pixels.isNull();p[s("textCacheOrigin")]=QJsonObject{{s("x"),p.value(s("x"))},{s("y"),p.value(s("y"))}};const double fontUnits=uniform?std::abs(a):1.;p[s("textGeometry")]=QJsonObject{{s("matrix"),QJsonArray{a/fontUnits,b/fontUnits,c/fontUnits,d/fontUnits,matrix[4],matrix[5]}}};if(box){p[s("boxWidth")]=boxBounds.size()==4?std::clamp((boxBounds[2].toDouble()-boxBounds[0].toDouble())*fontUnits,1.,16384.):300;p[s("boxHeight")]=boxBounds.size()==4?std::clamp((boxBounds[3].toDouble()-boxBounds[1].toDouble())*fontUnits,1.,16384.):200;}
    if(!mappedWarp.isEmpty()){
        const auto readWarp=[&](const char *key){return std::clamp(numeric(warp.value(s(key))),-100.,100.);};
        p[s("textWarp")]=QJsonObject{{s("style"),mappedWarp},{s("bend"),readWarp("warpValue")},
            {s("horizontal"),readWarp("warpPerspective")},{s("vertical"),readWarp("warpPerspectiveOther")}};
        warnings.append(QStringLiteral("文字变形参数已保留，重新编辑时不同排版引擎可能产生差异。"));
    }
    p[s("strike")]=style.value(s("Strikethrough")).toBool();p[s("letterSpacing")]=style.value(s("Tracking")).toDouble()*p.value(s("fontSize")).toDouble()/1000.;p[s("lineHeight")]=std::clamp(paragraph.value(s("AutoLeading")).toDouble(1.2),.5,5.);if(!style.value(s("AutoLeading")).toBool(true))p[s("lineHeight")]=std::clamp(style.value(s("Leading")).toDouble(style.value(s("FontSize")).toDouble()*1.35)/std::max(1.,style.value(s("FontSize")).toDouble()),.5,5.);
    QJsonObject paragraphSettings;for(const auto &[native,external]:std::vector<std::pair<QString,QString>>{{s("leftIndent"),s("StartIndent")},{s("rightIndent"),s("EndIndent")},{s("firstIndent"),s("FirstLineIndent")},{s("spaceBefore"),s("SpaceBefore")},{s("spaceAfter"),s("SpaceAfter")}}){const double value=paragraph.value(external).toDouble()*(uniform?std::abs(a):1.);if(value)paragraphSettings[native]=std::clamp(value,native==s("firstIndent")?-1000.:0.,10000.);}if(!paragraphSettings.isEmpty())p[s("paragraph")]=paragraphSettings;
    if(runs.size()>1){
        auto lengths=dict.value(s("StyleRun")).toObject().value(s("RunLengthArray")).toArray();
        QJsonArray native;
        int start=0;
        for(int i=0;i<runs.size()&&start<content.size();++i){
            auto st=runs.at(i).toObject().value(s("StyleSheet")).toObject().value(s("StyleSheetData")).toObject();
            const int len=std::min(lengths.at(i).toInt(),int(content.size())-start);
            if(len<1)break;
            const auto ps=fonts.at(st.value(s("Font")).toInt(fontIndex)).toObject().value(s("Name")).toString(psFont);
            auto rgb=st.value(s("FillColor")).toObject().value(s("Values")).toArray();
            const auto ink=rgb.size()>=4?QColor::fromRgbF(std::clamp(rgb[1].toDouble(),0.,1.),std::clamp(rgb[2].toDouble(),0.,1.),std::clamp(rgb[3].toDouble(),0.,1.)):fillColor;
            native.append(QJsonObject{{s("start"),start},{s("length"),len},{s("font"),fontFamily(ps)},{s("psdFont"),ps},
                {s("fontSize"),std::clamp(st.value(s("FontSize")).toDouble(style.value(s("FontSize")).toDouble(64))*fontUnits,1.,1000.)},
                {s("color"),ink.name()},{s("fontWeight"),fontWeight(ps)},{s("italic"),st.value(s("FauxItalic")).toBool()||ps.contains(s("Italic"),Qt::CaseInsensitive)},
                {s("bold"),st.value(s("FauxBold")).toBool()},{s("underline"),st.value(s("Underline")).toBool()},{s("strike"),st.value(s("Strikethrough")).toBool()}});
            start+=len;
        }
        if(start==content.size()&&!native.isEmpty())p[s("textRuns")]=native;
        else warnings.append(QStringLiteral("文字样式范围不完整，已保留基础文字及原始像素。"));
    }
    QJsonObject agStyle{{s("font"),QJsonObject{{s("name"),psFont}}},{s("fontSize"),style.value(s("FontSize"))},{s("fauxBold"),style.value(s("FauxBold"))},{s("fauxItalic"),style.value(s("FauxItalic"))},{s("underline"),style.value(s("Underline"))},{s("fillColor"),QJsonObject{{s("r"),fillColor.red()},{s("g"),fillColor.green()},{s("b"),fillColor.blue()}}}};p[s("psdTextSource")]=QJsonObject{{s("text"),content},{s("transform"),matrix},{s("style"),agStyle},{s("orientation"),s("horizontal")},{s("shapeType"),box?s("box"):s("point")},{s("boxBounds"),boxBounds},{s("paragraphStyle"),QJsonObject{{s("justification"),aligns[align]}}}};warnings.append(QStringLiteral("水平单样式文字保持可编辑；首次编辑会使用本机字体重新排版。"));
}
static QByteArray exportText(const Layer &layer,QStringList &warnings){const auto &p=layer.properties;const auto paragraph=p.value(s("textMode"))==s("paragraph");const auto align=p.value(s("align")).toString(s("left"));const auto paragraphValues=p.value(s("paragraph")).toObject(),language=p.value(s("textOptions")).toObject();if((paragraphValues.value(s("list")).toString()!=s("none")&&!paragraphValues.value(s("list")).toString().isEmpty())||paragraphValues.value(s("direction"))==s("rtl")||!language.isEmpty()){warnings.append(QStringLiteral("「%1」的语言或列表排版缓存为独立像素层；原生项目保留全部可编辑参数。").arg(p.value(s("name")).toString()));return {};}
    QJsonArray matrix;const auto t=layerTransform(p);const auto source=p.value(s("psdTextSource")).toObject();const bool cached=p.value(s("textRasterCache")).toBool()&&source.value(s("transform")).toArray().size()==6;const auto sourceStyle=source.value(s("style")).toObject();const double rawFontSize=cached?sourceStyle.value(s("fontSize")).toDouble(p.value(s("fontSize")).toDouble(64)):p.value(s("fontSize")).toDouble(64),fontSize=std::isfinite(rawFontSize)&&rawFontSize>0?rawFontSize:64.;const double baseline=textBaseline(p);const auto position=t.map(QPointF(0,baseline));matrix={t.m11(),t.m12(),t.m21(),t.m22(),position.x(),position.y()};if(cached){const auto original=source.value(s("transform")).toArray();const auto origin=p.value(s("textCacheOrigin")).toObject();const double dx=original[4].toDouble()-origin.value(s("x")).toDouble(p.value(s("x")).toDouble()),dy=original[5].toDouble()-origin.value(s("y")).toDouble(p.value(s("y")).toDouble());matrix={t.m11()*original[0].toDouble()+t.m21()*original[1].toDouble(),t.m12()*original[0].toDouble()+t.m22()*original[1].toDouble(),t.m11()*original[2].toDouble()+t.m21()*original[3].toDouble(),t.m12()*original[2].toDouble()+t.m22()*original[3].toDouble(),p.value(s("x")).toDouble()+t.m11()*dx+t.m21()*dy,p.value(s("y")).toDouble()+t.m12()*dx+t.m22()*dy};}auto content=p.value(s("text")).toString();content.replace(QLatin1Char('\n'),QLatin1Char('\r'));const auto c=cached?color(sourceStyle.value(s("fillColor")),QColor(p.value(s("color")).toString())):QColor(p.value(s("color")).toString());const auto face=fontFace(p);if(!cached&&face.unsupported){warnings.append(QStringLiteral("「%1」当前变量字重没有对应的 PostScript 命名实例，PSD 保留独立像素缓存；原生项目保留可编辑文字。").arg(p.value(s("name")).toString()));return {};}const auto font=cached?sourceStyle.value(s("font")).toObject().value(s("name")).toString(p.value(s("font")).toString()):face.name;QJsonObject style{{s("Font"),0},{s("FontSize"),fontSize},{s("FauxBold"),cached?sourceStyle.value(s("fauxBold")).toBool():p.value(s("bold")).toBool()&&face.weight<700},{s("FauxItalic"),cached?sourceStyle.value(s("fauxItalic")).toBool():p.value(s("italic")).toBool()&&!face.italic},{s("Underline"),cached?sourceStyle.value(s("underline")).toBool():p.value(s("underline")).toBool()},{s("AutoKerning"),true},{s("AutoLeading"),true},{s("FillColor"),QJsonObject{{s("Type"),1},{s("Values"),QJsonArray{1,c.redF(),c.greenF(),c.blueF()}}}}};const QStringList aligns{s("left"),s("right"),s("center"),s("justify-left"),s("justify-right"),s("justify-center"),s("justify-all")};QJsonObject paragraphStyle{{s("Justification"),int(std::max<qsizetype>(0,aligns.indexOf(align)))},{s("AutoLeading"),1.2},{s("StartIndent"),0},{s("EndIndent"),0},{s("FirstLineIndent"),0},{s("SpaceBefore"),0},{s("SpaceAfter"),0}};
    const double rawUnitScale=cached?p.value(s("fontSize")).toDouble(fontSize)/fontSize:1.,textUnitScale=std::isfinite(rawUnitScale)&&rawUnitScale>0?rawUnitScale:1.;style[s("Strikethrough")]=p.value(s("strike")).toBool();style[s("Tracking")]=p.value(s("letterSpacing")).toDouble()*1000/(fontSize*textUnitScale);style[s("AutoLeading")]=false;style[s("Leading")]=fontSize*p.value(s("lineHeight")).toDouble(1.35);
    for(const auto &[native,external]:std::vector<std::pair<QString,QString>>{{s("leftIndent"),s("StartIndent")},{s("rightIndent"),s("EndIndent")},{s("firstIndent"),s("FirstLineIndent")},{s("spaceBefore"),s("SpaceBefore")},{s("spaceAfter"),s("SpaceAfter")}})paragraphStyle[external]=paragraphValues.value(native).toDouble()/textUnitScale;
    QJsonObject photoshop{{s("ShapeType"),paragraph?1:0},{s("Base"),QJsonObject{{s("ShapeType"),paragraph?1:0},{s("TransformPoint0"),QJsonArray{1,0}},{s("TransformPoint1"),QJsonArray{0,1}},{s("TransformPoint2"),QJsonArray{0,0}}}}};if(paragraph)photoshop[s("BoxBounds")]=cached&&source.value(s("boxBounds")).toArray().size()==4?source.value(s("boxBounds")):QJsonValue(QJsonArray{0,-baseline,p.value(s("boxWidth")).toDouble(300),p.value(s("boxHeight")).toDouble(200)-baseline});else photoshop[s("PointBase")]=QJsonArray{0,0};QJsonObject resources;
    resources[s("FontSet")]=QJsonArray{QJsonObject{{s("Name"),font},{s("Script"),0},{s("FontType"),0},{s("Synthetic"),0}}};
    resources[s("TheNormalStyleSheet")]=0;resources[s("TheNormalParagraphSheet")]=0;
    resources[s("StyleSheetSet")]=QJsonArray{QJsonObject{{s("Name"),s("Normal RGB")},{s("StyleSheetData"),style}}};
    resources[s("ParagraphSheetSet")]=QJsonArray{QJsonObject{{s("Name"),s("Normal RGB")},{s("DefaultStyleSheet"),0},{s("Properties"),paragraphStyle}}};
    resources[s("SuperscriptSize")]=.583;resources[s("SuperscriptPosition")]=.333;resources[s("SubscriptSize")]=.583;resources[s("SubscriptPosition")]=.333;resources[s("SmallCapSize")]=.7;
    QJsonObject dict;
    dict[s("Editor")]=QJsonObject{{s("Text"),content+QLatin1Char('\r')}};
    const QJsonObject styleRun{{s("StyleSheet"),QJsonObject{{s("StyleSheetData"),style}}}};
    dict[s("StyleRun")]=QJsonObject{{s("DefaultRunData"),QJsonObject{{s("StyleSheet"),QJsonObject{{s("StyleSheetData"),QJsonObject()}}}}},{s("RunArray"),QJsonArray{styleRun}},{s("RunLengthArray"),QJsonArray{int(content.size()+1)}},{s("IsJoinable"),2}};
    QJsonObject paragraphRun;
    if(p.contains(s("textRuns"))){
        QJsonArray entries,lengths,fonts=resources.value(s("FontSet")).toArray();
        int cursor=0;
        const auto append=[&](QJsonObject data,int n){
            if(n<=0)return;
            entries.append(QJsonObject{{s("StyleSheet"),QJsonObject{{s("StyleSheetData"),data}}}});
            lengths.append(n);cursor+=n;
        };
        for(auto entry:p.value(s("textRuns")).toArray()){
            auto run=entry.toObject();int at=run.value(s("start")).toInt();
            if(at<cursor||at>=content.size())continue;
            append(style,at-cursor);
            auto part=style;
            auto spec=p;spec.remove(s("psdFont"));
            for(auto it=run.begin();it!=run.end();++it)spec[it.key()]=it.value();
            auto name=run.value(s("psdFont")).toString();
            if(name.isEmpty())name=fontFace(spec).name;
            part[s("Font")]=int(fonts.size());
            fonts.append(QJsonObject{{s("Name"),name},{s("Script"),0},{s("FontType"),0},{s("Synthetic"),0}});
            part[s("FontSize")]=spec.value(s("fontSize")).toDouble(64)/textUnitScale;
            const auto ink=QColor(spec.value(s("color")).toString());
            if(ink.isValid())part[s("FillColor")]=QJsonObject{{s("Type"),1},{s("Values"),QJsonArray{1,ink.redF(),ink.greenF(),ink.blueF()}}};
            part[s("FauxBold")]=spec.value(s("bold")).toBool();part[s("FauxItalic")]=spec.value(s("italic")).toBool();
            part[s("Underline")]=spec.value(s("underline")).toBool();part[s("Strikethrough")]=spec.value(s("strike")).toBool();
            append(part,std::min(int(content.size())-at,run.value(s("length")).toInt()));
        }
        append(style,int(content.size())-cursor+1);
        auto styles=dict.value(s("StyleRun")).toObject();styles[s("RunArray")]=entries;styles[s("RunLengthArray")]=lengths;
        dict[s("StyleRun")]=styles;resources[s("FontSet")]=fonts;
    }
    paragraphRun[s("ParagraphSheet")]=QJsonObject{{s("DefaultStyleSheet"),0},{s("Properties"),paragraphStyle}};
    paragraphRun[s("Adjustments")]=QJsonObject{{s("Axis"),QJsonArray{1,0,1}},{s("XY"),QJsonArray{0,0}}};
    const QJsonObject paragraphDefault{{s("ParagraphSheet"),QJsonObject{{s("DefaultStyleSheet"),0},{s("Properties"),QJsonObject()}}}};
    dict[s("ParagraphRun")]=QJsonObject{{s("DefaultRunData"),paragraphDefault},{s("RunArray"),QJsonArray{paragraphRun}},{s("RunLengthArray"),QJsonArray{int(content.size()+1)}},{s("IsJoinable"),1}};
    const QJsonObject child{{s("ShapeType"),0},{s("Procession"),0},{s("Lines"),QJsonObject()},{s("Cookie"),QJsonObject{{s("Photoshop"),photoshop}}}};
    dict[s("Rendered")]=QJsonObject{{s("Version"),1},{s("Shapes"),QJsonObject{{s("WritingDirection"),0},{s("Children"),QJsonArray{child}}}}};
    dict[s("AntiAlias")]=4;dict[s("UseFractionalGlyphWidths")]=true;
    QJsonObject engine{{s("ResourceDict"),resources},{s("DocumentResources"),resources},{s("EngineDict"),dict}};
    QJsonObject text{{s("_classID"),s("TxLr")},{s("Txt "),content},{s("textGridding"),enumeration("textGridding.None")},{s("Ornt"),enumeration("Ornt.Hrzn")},{s("AntA"),enumeration("Annt.AnSm")},{s("TextIndex"),tagged("long",0)},{s("EngineData"),tagged("tdta",QString::fromLatin1(writeEngine(engine).toBase64()))}};QJsonObject warp{{s("_classID"),s("warp")},{s("warpStyle"),enumeration("warpStyle.warpNone")},{s("warpValue"),0},{s("warpPerspective"),0},{s("warpPerspectiveOther"),0},{s("warpRotate"),enumeration("Ornt.Hrzn")}};
    const auto nativeWarp=p.value(s("textWarp")).toObject();
    const auto warpName=warpStyles.value(nativeWarp.value(s("style")).toString());
    if(!warpName.isEmpty()){
        warp[s("warpStyle")]=tagged("enum",s("warpStyle.")+warpName);
        warp[s("warpValue")]=nativeWarp.value(s("bend"));
        warp[s("warpPerspective")]=nativeWarp.value(s("horizontal"));
        warp[s("warpPerspectiveOther")]=nativeWarp.value(s("vertical"));
        warnings.append(QStringLiteral("「%1」保留文字变形参数，其他排版引擎的曲线外观可能略有差异。").arg(p.value(s("name")).toString()));
    }
    return packBlock([&](Writer &w){w.u16(1);for(const auto &v:matrix)w.f64(v.toDouble());w.u16(50);versionDescriptor(w,text);w.u16(1);versionDescriptor(w,warp);const auto size=layerSize(layer);w.f32(0);w.f32(0);w.f32(float(size.width()));w.f32(float(size.height()));});
}

static const QMap<QString,QString> EffectKeys{{s("patternOverlay"),s("patternFill")},{s("colorOverlay"),s("SoFi")},{s("gradientOverlay"),s("GrFl")},{s("stroke"),s("FrFX")},{s("dropShadow"),s("DrSh")},{s("innerShadow"),s("IrSh")},{s("outerGlow"),s("OrGl")},{s("innerGlow"),s("IrGl")},{s("bevel"),s("ebbl")},{s("satin"),s("ChFX")}};
static const QMap<QString,QString> AgEffects{{s("patternOverlay"),s("patternOverlay")},{s("colorOverlay"),s("solidFill")},{s("gradientOverlay"),s("gradientOverlay")},{s("stroke"),s("stroke")},{s("dropShadow"),s("dropShadow")},{s("innerShadow"),s("innerShadow")},{s("outerGlow"),s("outerGlow")},{s("innerGlow"),s("innerGlow")},{s("bevel"),s("bevel")},{s("satin"),s("satin")}};
static void importEffects(Layer &layer,const QJsonObject &desc,double resolution,QStringList &warnings){QJsonObject styles,original{{s("disabled"),!desc.value(s("masterFXSwitch")).toBool(true)},{s("scale"),numeric(desc.value(s("Scl ")),100)/100}};// Effect distances are already stored in document units. Scl is retained for export.
    for(auto it=EffectKeys.begin();it!=EffectKeys.end();++it){QJsonValue value=desc.value(it.value());{static const QHash<QString,QString> multi{{s("dropShadow"),s("dropShadowMulti")},{s("innerShadow"),s("innerShadowMulti")},{s("colorOverlay"),s("solidFillMulti")},{s("gradientOverlay"),s("gradientFillMulti")},{s("stroke"),s("frameFXMulti")}};if(desc.contains(multi.value(it.key())))value=desc.value(multi.value(it.key()));}if(value.isUndefined())continue;const auto list=value.isArray()?value.toArray():QJsonArray{value};QJsonArray originals,instances;QJsonObject effect;for(const auto &v:list){const auto e=v.toObject();auto out=defaults("effects",it.key());const auto pixel=[&](const char *key,double fallback=0){const auto v=e.value(s(key));const auto units=v.toObject().value(s("units")).toString();return numeric(v,fallback)*(units==s("#Pnt")?resolution/72:(units==s("#In ")||units==s("RrIn"))?resolution:units==s("RrCm")?resolution/2.54:units==s("#Mlm")?resolution/25.4:1);};out[s("enabled")]=e.value(s("enab")).toBool(true);out[s("opacity")]=std::clamp(numeric(e.value(s("Opct")),out.value(s("opacity")).toDouble(1)*100)/100,0.,1.);const auto blend=canvasBlend(enumValue(e.value(s("Md  "))));if(QStringList{s("source-over"),s("multiply"),s("screen"),s("overlay"),s("darken"),s("lighten"),s("difference"),s("soft-light"),s("hard-light"),s("color-dodge"),s("color-burn"),s("linear-dodge"),s("linear-burn"),s("darker-color"),s("lighter-color"),s("vivid-light"),s("linear-light"),s("pin-light"),s("hard-mix"),s("exclusion"),s("subtract"),s("divide"),s("hue"),s("saturation"),s("color"),s("luminosity")}.contains(blend))out[s("blend")]=blend;out[s("color")]=hex(e.value(s("Clr ")),QColor(out.value(s("color")).toString()));out[s("size")]=std::clamp(pixel(it.key()==s("stroke")?"Sz  ":"blur",out.value(s("size")).toDouble()),0.,250.);out[s("angle")]=std::clamp(numeric(e.value(s("lagl")),numeric(e.value(s("Angl")),out.value(s("angle")).toDouble())), -360.,360.);out[s("distance")]=std::clamp(pixel("Dstn"),0.,1000.);out[s("spread")]=std::clamp(pixel("Ckmt"),0.,100.);QJsonObject ag{{s("enabled"),out.value(s("enabled"))},{s("opacity"),out.value(s("opacity"))},{s("blendMode"),agBlend(out.value(s("blend")).toString())},{s("color"),agColor(e.value(s("Clr ")))},{s("size"),QJsonObject{{s("units"),s("Pixels")},{s("value"),pixel(it.key()==s("stroke")?"Sz  ":"blur")}}},{s("angle"),out.value(s("angle"))},{s("distance"),QJsonObject{{s("units"),s("Pixels")},{s("value"),pixel("Dstn")}}},{s("choke"),QJsonObject{{s("units"),s("Pixels")},{s("value"),pixel("Ckmt")}}}};
        if(it.key()==s("stroke")){out[s("strokeFill")]=enumValue(e.value(s("PntT")))==s("Ptrn")?s("pattern"):s("color");const auto pos=enumValue(e.value(s("Styl")));out[s("position")]=pos==s("InsF")?s("inside"):pos==s("CtrF")?s("center"):s("outside");ag[s("position")]=out.value(s("position"));ag[s("fillType")]=s("color");}if(it.key()==s("innerGlow")){out[s("source")]=enumValue(e.value(s("glwS")))==s("SrcC")?s("center"):s("edge");ag[s("source")]=out.value(s("source"));}if(it.key()==s("satin")){out[s("invert")]=e.value(s("Invr")).toBool(true);ag[s("invert")]=out.value(s("invert"));}
        if(it.key()==s("bevel")){out[s("color")]=hex(e.value(s("hglC")),Qt::white);out[s("color2")]=hex(e.value(s("sdwC")));out[s("opacity")]=numeric(e.value(s("hglO")),75)/100;out[s("shadowOpacity")]=numeric(e.value(s("sdwO")),75)/100;out[s("depth")]=std::clamp(numeric(e.value(s("srgR")),100),0.,1000.);out[s("altitude")]=std::clamp(numeric(e.value(s("Lald")),30),0.,90.);out[s("direction")]=enumValue(e.value(s("bvlD")))==s("Out ")?s("down"):s("up");ag[s("highlightColor")]=agColor(e.value(s("hglC")));ag[s("shadowColor")]=agColor(e.value(s("sdwC")));ag[s("highlightOpacity")]=out.value(s("opacity"));ag[s("shadowOpacity")]=out.value(s("shadowOpacity"));ag[s("strength")]=out.value(s("depth")).toDouble()/100;ag[s("altitude")]=out.value(s("altitude"));ag[s("direction")]=out.value(s("direction"));ag[s("style")]=s("inner bevel");ag[s("technique")]=s("smooth");}
        if(it.key()==s("gradientOverlay")||(it.key()==s("stroke")&&enumValue(e.value(s("PntT")))==s("GrFl"))){out[s("strokeFill")]=s("gradient");const auto stops=gradientStops(e.value(s("Grad")).toObject());if(stops.size()<2||stops.size()>32){out[s("enabled")]=false;warnings.append(QStringLiteral("外部噪点渐变未重现。"));}else{out[s("color")]=stops[0].toObject().value(s("color"));out[s("color2")]=stops.last().toObject().value(s("color"));out[s("gradientType")]=gradientType(e.value(s("Type")))==s("radial")?s("radial"):s("linear");out[s("gradient")]=QJsonObject{{s("type"),gradientType(e.value(s("Type")))},{s("stops"),stops}};out[s("reverse")]=e.value(s("Rvrs")).toBool();QJsonArray colors,opacity;for(const auto &v:stops){const auto stop=v.toObject();colors.append(QJsonObject{{s("color"),agColor(rgb(stop.value(s("color")).toString()))},{s("location"),stop.value(s("position"))},{s("midpoint"),.5}});opacity.append(QJsonObject{{s("opacity"),stop.value(s("opacity"))},{s("location"),stop.value(s("position"))},{s("midpoint"),.5}});}ag[s("gradient")]=QJsonObject{{s("type"),s("solid")},{s("name"),s("Compositor")},{s("smoothness"),1},{s("colorStops"),colors},{s("opacityStops"),opacity}};ag[s("type")]=gradientType(e.value(s("Type")));ag[s("reverse")]=out.value(s("reverse"));}}
        if(e.contains(s("Ptrn"))){out[s("pattern")]=s("image");out[s("patternAngle")]=numeric(e.value(s("Angl")));out[s("patternId")]=e.value(s("Ptrn")).toObject().value(s("Idnt"));out[s("patternScale")]=std::clamp(numeric(e.value(s("Scl ")),100),1.,1000.);const auto phase=e.value(s("phase")).toObject();out[s("phaseX")]=numeric(phase.value(s("Hrzn")));out[s("phaseY")]=numeric(phase.value(s("Vrtc")));}
        out[s("noise")]=std::clamp(numeric(e.value(s("Nose"))),0.,100.);out[s("range")]=std::clamp(numeric(e.value(s("Inpr")),100),1.,100.);out[s("soften")]=std::clamp(pixel("Sftn"),0.,250.);
        out[s("gradientScale")]=std::clamp(numeric(e.value(s("Scl ")),100),1.,1000.);const auto offset=e.value(s("Ofst")).toObject();out[s("offsetX")]=std::clamp(numeric(offset.value(s("Hrzn"))),-100.,100.);out[s("offsetY")]=std::clamp(numeric(offset.value(s("Vrtc"))),-100.,100.);
        const auto contour=e.value(it.key()==s("satin")?s("MpgS"):s("TrnS")).toObject();QJsonArray curve;double previousX=0;for(const auto &value:contour.value(s("Crv ")).toArray()){const auto point=value.toObject();const double cx=std::clamp(numeric(point.value(s("Hrzn")))/255.,previousX,1.),cy=std::clamp(numeric(point.value(s("Vrtc")))/255.,0.,1.);previousX=cx;curve.append(QJsonObject{{s("x"),cx},{s("y"),cy}});}if(curve.size()>=2&&curve.size()<=256)out[s("fxContour")]=curve;
        if(it.key()==s("bevel")){out[s("highlightBlend")]=canvasBlend(enumValue(e.value(s("hglM"))));out[s("shadowBlend")]=canvasBlend(enumValue(e.value(s("sdwM"))));out[s("bevelStyle")]=enumValue(e.value(s("bvlS")));out[s("texture")]=e.value(s("useTexture")).toBool();out[s("textureDepth")]=std::clamp(numeric(e.value(s("textureDepth")),100),0.,100.);}
        out[s("_baseline")]=out;out[s("_psd")]=e;instances.append(out);originals.append(ag);}
        if(instances.isEmpty())continue;effect=instances.takeAt(0).toObject();if(!instances.isEmpty())effect[s("additional")]=instances;styles[it.key()]=effect;const auto agKey=AgEffects.value(it.key());original[agKey]=QStringList{s("solidFill"),s("gradientOverlay"),s("stroke"),s("dropShadow"),s("innerShadow")}.contains(agKey)?QJsonValue(originals):originals[0];}
    layer.properties[s("styles")]=styles;layer.properties[s("stylesEnabled")]=!original.value(s("disabled")).toBool();layer.properties[s("psdEffects")]=parseEffectDefinitions(desc);
}
static QJsonObject effectDescriptor(const QString &kind,const QJsonObject &style){QJsonObject e{{s("_classID"),EffectKeys.value(kind,s("null"))},{s("enab"),style.value(s("enabled")).toBool()},{s("present"),true},{s("showInDialog"),true},{s("uglg"),false},{s("AntA"),true},{s("Md  "),blendEnum(style.value(s("blend")).toString())},{s("Opct"),unit(std::round(style.value(s("opacity")).toDouble(1)*100),"#Prc")},{s("Clr "),rgb(style.value(s("color")).toString(s("#000000")))},{s("blur"),unit(style.value(s("size")).toDouble())},{s("lagl"),unit(style.value(s("angle")).toDouble(),"#Ang")},{s("Dstn"),unit(style.value(s("distance")).toDouble())},{s("Ckmt"),unit(style.value(s("spread")).toDouble())}};if(kind==s("stroke")){const auto position=style.value(s("position")).toString();e[s("Styl")]=enumeration(position==s("inside")?"FStl.InsF":position==s("center")?"FStl.CtrF":"FStl.OutF");e[s("PntT")]=enumeration("FrFl.SClr");e[s("Sz  ")]=unit(style.value(s("size")).toDouble());}if(kind==s("innerGlow")){e[s("glwS")]=enumeration(style.value(s("source"))==s("center")?"IGSr.SrcC":"IGSr.SrcE");e[s("GlwT")]=enumeration("BETE.SfBL");}if(kind==s("dropShadow"))e[s("TrnS")]=QJsonObject{{s("_classID"),s("ShpC")},{s("Nm  "),QString()},{s("Crv "),QJsonArray()}};if(kind==s("satin"))e[s("Invr")]=style.value(s("invert")).toBool(true);
    if(kind==s("bevel")){e[s("bvlS")]=enumeration("BESl.InrB");e[s("bvlT")]=enumeration("bvlT.SfBL");e[s("bvlD")]=enumeration(style.value(s("direction"))==s("down")?"BESs.Out ":"BESs.In  ");e[s("srgR")]=unit(style.value(s("depth")).toDouble(100),"#Prc");e[s("Lald")]=unit(style.value(s("altitude")).toDouble(30),"#Ang");e[s("hglM")]=enumeration("BlnM.Scrn");e[s("sdwM")]=enumeration("BlnM.Mltp");e[s("hglC")]=rgb(style.value(s("color")).toString(s("#ffffff")));e[s("sdwC")]=rgb(style.value(s("color2")).toString(s("#000000")));e[s("hglO")]=unit(std::round(style.value(s("opacity")).toDouble(.75)*100),"#Prc");e[s("sdwO")]=unit(std::round(style.value(s("shadowOpacity")).toDouble(.75)*100),"#Prc");e[s("Sftn")]=unit(0);e[s("useTexture")]=false;e[s("useShape")]=false;}
    if(kind==s("gradientOverlay")||(kind==s("stroke")&&style.value(s("strokeFill"))==s("gradient"))){if(kind==s("stroke"))e[s("PntT")]=enumeration("FrFl.GrFl");const auto gradient=style.value(s("gradient")).toObject();QJsonArray stops=gradient.isEmpty()?twoStops(style):gradient.value(s("stops")).toArray();QJsonArray adjusted;for(int i=0;i<stops.size();++i){auto stop=stops[gradient.value(s("reverse")).toBool()?stops.size()-1-i:i].toObject();if(gradient.value(s("reverse")).toBool())stop[s("position")]=1-stop.value(s("position")).toDouble();if(!gradient.value(s("useOpacity")).toBool(true))stop[s("opacity")]=1;adjusted.append(stop);}e[s("Grad")]=gradientDescriptor(adjusted);e[s("Type")]=gradientTypeEnum(gradient.value(s("type")).toString(style.value(s("gradientType")).toString(s("linear"))));e[s("Angl")]=unit(style.value(s("angle")).toDouble(),"#Ang");e[s("Rvrs")]=style.value(s("reverse")).toBool();e[s("Algn")]=true;e[s("Scl ")]=unit(100,"#Prc");}if(style.contains(s("patternId"))&&(kind!=s("patternOverlay")||style.value(s("pattern"))==s("image"))&&(kind!=s("stroke")||(style.value(s("strokeFill"))!=s("color")&&style.value(s("strokeFill"))!=s("gradient")))){if(style.contains(s("patternAngle")))e[s("Angl")]=unit(style.value(s("patternAngle")).toDouble(),"#Ang");e[s("Ptrn")]=QJsonObject{{s("_classID"),s("Ptrn")},{s("Nm  "),QStringLiteral("Pattern")},{s("Idnt"),style.value(s("patternId"))}};e[s("Scl ")]=unit(style.value(s("patternScale")).toDouble(100),"#Prc");e[s("phase")]=QJsonObject{{s("_classID"),s("Pnt ")},{s("Hrzn"),style.value(s("phaseX")).toDouble()},{s("Vrtc"),style.value(s("phaseY")).toDouble()}};if(kind==s("stroke"))e[s("PntT")]=enumeration("FrFl.Ptrn");}
    for(const auto &[key,field]:{std::pair{"noise","Nose"},std::pair{"range","Inpr"},std::pair{"soften","Sftn"}})if(style.contains(s(key)))e[s(field)]=unit(style.value(s(key)).toDouble(),s(key)==s("soften")?"#Pxl":"#Prc");
    if(style.contains(s("fxContour"))){QJsonArray points;for(const auto &value:style.value(s("fxContour")).toArray()){const auto p=value.toObject();points.append(QJsonObject{{s("_classID"),s("CrPt")},{s("Hrzn"),p.value(s("x")).toDouble()*255},{s("Vrtc"),p.value(s("y")).toDouble()*255}});}e[kind==s("satin")?s("MpgS"):s("TrnS")]=QJsonObject{{s("_classID"),s("ShpC")},{s("Nm  "),QStringLiteral("Custom")},{s("Crv "),points}};}
    if(kind==s("gradientOverlay")||(kind==s("stroke")&&style.value(s("strokeFill"))==s("gradient"))){if(style.contains(s("gradientScale")))e[s("Scl ")]=unit(style.value(s("gradientScale")).toDouble(),"#Prc");if(style.contains(s("offsetX"))||style.contains(s("offsetY")))e[s("Ofst")]=QJsonObject{{s("_classID"),s("Pnt ")},{s("Hrzn"),unit(style.value(s("offsetX")).toDouble(),"#Prc")},{s("Vrtc"),unit(style.value(s("offsetY")).toDouble(),"#Prc")}};}
    if(kind==s("bevel")){if(style.contains(s("texture")))e[s("useTexture")]=style.value(s("texture")).toBool();if(style.contains(s("textureDepth")))e[s("textureDepth")]=unit(style.value(s("textureDepth")).toDouble(),"#Prc");if(style.contains(s("highlightBlend")))e[s("hglM")]=blendEnum(style.value(s("highlightBlend")).toString());if(style.contains(s("shadowBlend")))e[s("sdwM")]=blendEnum(style.value(s("shadowBlend")).toString());if(style.contains(s("bevelStyle")))e[s("bvlS")]=tagged("enum",s("BESl.")+style.value(s("bevelStyle")).toString());}
    return e;
}
// Adjustment block encoding is isolated from layer topology and channel decoding.
void importAdjustment(Layer &layer,const Blocks &blocks,QStringList &warnings);
Blocks exportAdjustment(const Layer &layer);
// PSD vector masks use 8.24 fixed-point coordinates relative to the canvas,
// with the vertical component first. Support closed, additive solid paths.
struct Knot {QPointF before,at,after;};
static QByteArray vectorMask(const Layer &layer,QSize canvas){
    const auto shape=layer.properties.value(s("shape")).toObject();
    if(layer.type()!=s("shape")||canvas.isEmpty()||!layer.mask.isNull()||shape.contains(s("meshColors"))||
       shape.contains(s("paint"))||shape.contains(s("coloredPaths"))||shape.value(s("stroke"))!=s("none")||
       !QColor(shape.value(s("fill")).toString()).isValid())return {};
    auto path=layerTransform(layer.properties).map(shapePath(shape));
    if(path.elementCount()>30000||path.isEmpty())return {};
    auto b=path.controlPointRect();
    if(!QRectF(-4.*canvas.width(),-4.*canvas.height(),8.*canvas.width(),8.*canvas.height()).contains(b))return {};
    QList<QList<Knot>> contours;
    for(int i=0;i<path.elementCount();++i){
        auto e=path.elementAt(i);QPointF v(e.x,e.y);
        if(e.isMoveTo())contours.emplaceBack();
        if(contours.isEmpty())return {};
        auto &knots=contours.last();
        if(e.isCurveTo()){
            auto control=path.elementAt(++i),end=path.elementAt(++i);
            knots.last().after=v;QPointF p(end.x,end.y);
            knots.append({QPointF(control.x,control.y),p,p});
        }else knots.append({v,v,v});
    }
    // Compound even-odd paths use PSD's exclude-overlap operation. Winding
    // paths can have either signed holes or overlaps, so preserve their pixels.
    if(contours.size()>1&&path.fillRule()!=Qt::OddEvenFill)return {};
    for(auto &knots:contours){
        if(knots.size()<3)return {};
        if(knots.first().at==knots.last().at){knots.first().before=knots.last().before;knots.removeLast();}
    }
    return packBlock([&](Writer &w){
        w.u32(3);w.u32(0);
        w.u16(6);w.zeros(24);w.u16(8);w.u16(0);w.zeros(22);
        for(const auto &knots:contours){
            w.u16(0);w.u16(quint16(knots.size()));w.i16(contours.size()>1?0:1);w.zeros(20);
            for(const auto &k:knots){
                w.u16(2);
                for(auto p:{k.before,k.at,k.after}){
                    w.i32(qRound(p.y()*16777216./canvas.height()));
                    w.i32(qRound(p.x()*16777216./canvas.width()));
                }
            }
        }
    });
}
static bool restoreShape(Layer &layer,const Blocks &blocks,QSize canvas){
    if(!blocks.contains("SoCo")||blocks.contains("vstk")||blocks.contains("SoLd")||layer.type()!=s("raster"))return false;
    QBuffer buf;buf.setData(blocks.value("vmsk",blocks.value("vsms")));
    if(buf.size()<8||buf.size()>1024*1024||!buf.open(QIODevice::ReadOnly))return false;
    Reader r(buf);if(r.u32()!=3||r.u32()!=0)return false;
    const auto read=[&]{
        double y=r.i32()/16777216.*canvas.height(),x=r.i32()/16777216.*canvas.width();
        return QPointF(std::round(x*1000)/1000,std::round(y*1000)/1000);
    };
    QPainterPath path;
    int total=0;
    while(r.left()>=26){
        auto code=r.u16();
        if(code==6){r.skip(24);continue;}
        if(code==8){if(r.u16()!=0)return false;r.skip(22);continue;}
        if(code!=0)return false;
        const int count=r.u16(),op=r.i16();r.skip(20);
        if(count<2||count>30000-total||count*26>r.left()||op<0||op>3)return false;
        total+=count;
        QList<Knot> knots;
        for(int i=0;i<count;++i){
            auto type=r.u16();if(type!=1&&type!=2)return false;
            knots.append({read(),read(),read()});
        }
        QPainterPath part;part.moveTo(knots.front().at);
        for(int i=0;i<knots.size();++i){
            auto &a=knots[i];auto &b=knots[(i+1)%knots.size()];
            if(a.at==a.after&&b.at==b.before)part.lineTo(b.at);
            else part.cubicTo(a.after,b.before,b.at);
        }
        part.closeSubpath();
        if(op==0){path.setFillRule(Qt::OddEvenFill);path.addPath(part);}
        else if(op==1)path=path.united(part);
        else if(op==2)path=path.subtracted(part);
        else path=path.intersected(part);
        if(path.elementCount()>100000)return false;
    }
    if(path.isEmpty()||r.left())return false;
    auto box=path.boundingRect();
    if(box.isEmpty()||box.width()>16384||box.height()>16384)return false;
    auto paint=readDescriptor(blocks.value("SoCo"));
    if(!paint.contains(s("Clr ")))return false;
    auto shape=shapeSettings(s("rect"),box.size(),hex(paint.value(s("Clr "))));
    shape[s("geometry")]=encodePath(path.translated(-box.topLeft()));
    auto &p=layer.properties;
    p[s("type")]=s("shape");p[s("shape")]=shape;p[s("x")]=box.x();p[s("y")]=box.y();layer.pixels={};
    return true;
}
void importMetadata(Layer &layer,const Blocks &blocks,QSize canvas,double resolution,QStringList &warnings,bool &confirmation){auto &p=layer.properties;if(blocks.contains("iOpa")&&!blocks.value("iOpa").isEmpty())p[s("fillOpacity")]=quint8(blocks.value("iOpa")[0])/255.;if(blocks.contains("lspf")){QBuffer b;b.setData(blocks.value("lspf"));b.open(QIODevice::ReadOnly);Reader r(b);p[s("locked")]=p.value(s("locked")).toBool()||bool(r.u32()&7);}for(auto key:{"TySh","lfx2","lmfx","SoCo","GdFl","artb"})if(blocks.contains(key)){try{if(QByteArray(key)=="TySh")importText(layer,blocks.value(key),warnings);else if(QByteArray(key)=="lfx2"||QByteArray(key)=="lmfx")importEffects(layer,readDescriptor(blocks.value(key),4),resolution,warnings);else if(QByteArray(key)=="SoCo"||QByteArray(key)=="GdFl"){if(blocks.contains("vmsk")||blocks.contains("vsms"))continue;const auto d=readDescriptor(blocks.value(key));QJsonObject fill{{s("kind"),s("solid")},{s("color"),hex(d.value(s("Clr ")))},{s("color2"),s("#ffffff")},{s("angle"),0},{s("scale"),100},{s("pattern"),s("checker")}};if(QByteArray(key)=="GdFl"){const auto stops=gradientStops(d.value(s("Grad")).toObject());if(stops.size()!=2||gradientType(d.value(s("Type")))!=s("linear")){warnings.append(QStringLiteral("复杂 PSD 渐变填充使用此图层的缓存像素。"));confirmation=true;continue;}fill[s("kind")]=s("gradient");fill[s("color")]=stops[0].toObject().value(s("color"));fill[s("color2")]=stops[1].toObject().value(s("color"));fill[s("angle")]=-numeric(d.value(s("Angl")));}p[s("type")]=s("fill");p[s("fill")]=fill;p[s("width")]=canvas.width();p[s("height")]=canvas.height();p[s("x")]=0;p[s("y")]=0;layer.pixels={};}else if(QByteArray(key)=="artb"){const auto d=readDescriptor(blocks.value(key)),rect=d.value(s("artboardRect")).toObject();if(p.value(s("parentId")).toString().isEmpty()){p[s("x")]=numeric(rect.value(s("Left")));p[s("y")]=numeric(rect.value(s("Top ")));p[s("artboard")]=QJsonObject{{s("width"),numeric(rect.value(s("Rght")))-numeric(rect.value(s("Left")))},{s("height"),numeric(rect.value(s("Btom")))-numeric(rect.value(s("Top ")))},{s("background"),numeric(d.value(s("artboardBackgroundType")))==3?s("transparent"):hex(d.value(s("Clr ")),Qt::white)}};}else{warnings.append(QStringLiteral("嵌套画板的外观可能不同。"));confirmation=true;}}}catch(const Unsupported &){warnings.append(QStringLiteral("「%1」包含暂未解析的 PSD 元数据，保留此层缓存像素。").arg(p.value(s("name")).toString()));confirmation=true;}}
    importAdjustment(layer,blocks,warnings);
    try{if(restoreShape(layer,blocks,canvas))return;}catch(const std::exception &){/* Preserve the raster preview below. */}
    for(auto key:{"vmsk","vsms","vstk","PtFl"})if(blocks.contains(key)){warnings.append(QStringLiteral("「%1」的矢量、图案或智能对象保留为独立缓存像素层。").arg(p.value(s("name")).toString()));confirmation=true;}
}
Blocks exportMetadata(const Layer &layer,double,QStringList &warnings,QSize canvas){
    Blocks blocks=exportAdjustment(layer);
    auto vector=vectorMask(layer,canvas);
    if(!vector.isEmpty()){
        blocks["vmsk"]=vector;
        auto fill=layer.properties.value(s("shape")).toObject().value(s("fill")).toString();
        blocks["SoCo"]=writeDescriptor(QJsonObject{{s("_classID"),s("null")},{s("Clr "),rgb(fill)}});
    }
    const auto &p=layer.properties;if(p.contains(s("fillOpacity")))blocks["iOpa"]=QByteArray(1,char(std::round(p.value(s("fillOpacity")).toDouble(1)*255)));if(p.value(s("locked")).toBool())blocks["lspf"]=packBlock([](Writer &w){w.u32(7);});if(p.contains(s("flowPath")))warnings.append(QStringLiteral("路径文字保留像素外观"));else if(layer.type()==s("text")){const auto bytes=exportText(layer,warnings);if(!bytes.isEmpty())blocks["TySh"]=bytes;}
    if(layer.type()==s("fill")){const auto fill=p.value(s("fill")).toObject();if(fill.value(s("kind"))==s("solid"))blocks["SoCo"]=writeDescriptor(QJsonObject{{s("_classID"),s("null")},{s("Clr "),rgb(fill.value(s("color")).toString())}});else if(fill.value(s("kind"))==s("gradient"))blocks["GdFl"]=writeDescriptor(QJsonObject{{s("_classID"),s("null")},{s("Grad"),gradientDescriptor(twoStops(fill))},{s("Angl"),unit(-fill.value(s("angle")).toDouble(),"#Ang")},{s("Type"),enumeration("GrdT.Lnr ")},{s("Algn"),true},{s("Scl "),unit(100,"#Prc")}});else warnings.append(QStringLiteral("「%1」的图案填充作为独立像素层导出。").arg(p.value(s("name")).toString()));}
    if(p.contains(s("styles"))||p.contains(s("psdEffects"))){const auto original=p.value(s("psdEffects")).toObject();const bool originalUnchanged=!original.isEmpty()&&!p.value(s("stylesModified")).toBool();QJsonObject desc;
        if(originalUnchanged&&p.value(s("styles")).toObject().isEmpty())desc=effectDefinitionsDescriptor(original);
        else{desc={{s("_classID"),s("null")},{s("Scl "),unit(original.value(s("scale")).toDouble(1)*100,"#Prc")}};const auto styles=p.value(s("styles")).toObject();for(auto it=EffectKeys.begin();it!=EffectKeys.end();++it)if(styles.contains(it.key())){QJsonArray encoded;for(const auto &value:effectInstances(styles.value(it.key()).toObject())){const auto current=value.toObject();auto item=current.value(s("_psd")).toObject();const auto generated=effectDescriptor(it.key(),current),before=effectDescriptor(it.key(),current.value(s("_baseline")).toObject());if(item.isEmpty())item=generated;else for(auto field=generated.begin();field!=generated.end();++field)if(field.value()!=before.value(field.key()))item[field.key()]=field.value();encoded.append(item);}static const QHash<QString,QString> multi{{s("dropShadow"),s("dropShadowMulti")},{s("innerShadow"),s("innerShadowMulti")},{s("colorOverlay"),s("solidFillMulti")},{s("gradientOverlay"),s("gradientFillMulti")},{s("stroke"),s("frameFXMulti")}};if(encoded.size()>1&&multi.contains(it.key()))desc[multi.value(it.key())]=encoded;else if(!encoded.isEmpty())desc[it.value()]=encoded[0];}}
        desc[s("masterFXSwitch")]=p.value(s("stylesEnabled")).toBool(true);blocks["lmfx"]=writeDescriptor(desc,0);
    }
    if(p.contains(s("artboard"))){const auto artboard=p.value(s("artboard")).toObject();blocks["artb"]=writeDescriptor(QJsonObject{{s("_classID"),s("artboard")},{s("artboardRect"),QJsonObject{{s("_classID"),s("classFloatRect")},{s("Left"),p.value(s("x"))},{s("Top "),p.value(s("y"))},{s("Rght"),p.value(s("x")).toDouble()+artboard.value(s("width")).toDouble()},{s("Btom"),p.value(s("y")).toDouble()+artboard.value(s("height")).toDouble()}}},{s("artboardBackgroundType"),tagged("long",artboard.value(s("background"))==s("transparent")?3:4)},{s("Clr "),rgb(artboard.value(s("background"))==s("transparent")?s("#ffffff"):artboard.value(s("background")).toString())}});}
    return blocks;
}
}
