#include "psd-binary.h"
#include <QJsonDocument>

namespace compositor::psd {
static QJsonValue readValue(Reader &r,const QByteArray &type,int depth){
    require(depth<=32,"PSD descriptor nesting limit exceeded");
    if(type=="Objc"||type=="GlbO")return descriptor(r,depth+1);
    if(type=="ObAr"){
        const auto version=r.u32();require(version==16,"Unsupported PSD object array version");const auto name=r.unicode(),kind=r.id();const auto count=r.u32();require(count<=64,"PSD object array too large");QJsonArray items;
        for(quint32 i=0;i<count;++i){const auto axis=r.id();require(r.bytes(4)=="UnFl","Invalid PSD object array field");const auto units=r.bytes(4);const auto length=r.u32();require(length<=65536&&qint64(length)*8<=r.left(),"PSD mesh array too large");QJsonArray values;for(quint32 j=0;j<length;++j){const auto n=r.f64();require(std::isfinite(n),"Invalid PSD mesh coordinate");values.append(n);}items.append(QJsonObject{{s("type"),axis},{s("units"),QString::fromLatin1(units)},{s("values"),values}});}
        return QJsonObject{{s("_type"),s("ObAr")},{s("_name"),name},{s("_classID"),kind},{s("items"),items}};
    }
    if(type=="VlLs"){const auto count=r.u32();require(count<=65536,"PSD descriptor list too large");QJsonArray result;for(quint32 i=0;i<count;++i){const auto t=r.bytes(4);result.append(readValue(r,t,depth+1));}return result;}
    if(type=="TEXT")return r.unicode();
    if(type=="doub"){const auto n=r.f64();require(std::isfinite(n),"Non-finite PSD descriptor number");return n;}
    if(type=="long")return tagged("long",r.i32());
    if(type=="bool")return bool(r.u8());
    if(type=="enum"){const auto kind=r.id(),name=r.id();return tagged("enum",kind+QLatin1Char('.')+name);}
    if(type=="UntF"||type=="UnFl"){const auto units=r.bytes(4);const auto number=type=="UntF"?r.f64():r.f32();require(std::isfinite(number),"Non-finite PSD unit");return unit(number,units.constData());}
    if(type=="tdta"||type=="alis"){const auto count=r.u32();require(count<=16*1024*1024,"PSD descriptor raw data too large");return tagged("tdta",QString::fromLatin1(r.bytes(count).toBase64()));}
    if(type=="comp"){const auto a=r.u32(),b=r.u32();return QJsonObject{{s("_type"),s("comp")},{s("low"),double(a)},{s("high"),double(b)}};}
    if(type=="type"||type=="GlbC"){const auto name=r.unicode(),id=r.id();return QJsonObject{{s("_type"),s("type")},{s("_name"),name},{s("_classID"),id}};}
    throw Unsupported("Unsupported PSD descriptor value type");
}
QJsonObject descriptor(Reader &r,int depth){require(depth<=32,"PSD descriptor nesting limit exceeded");const auto name=r.unicode(),id=r.id();QJsonObject result{{s("_name"),name},{s("_classID"),id}};const auto count=r.u32();require(count<=65536,"PSD descriptor item count too large");for(quint32 i=0;i<count;++i){const auto key=r.id();require(!result.contains(key),"Duplicate PSD descriptor key");const auto type=r.bytes(4);result[key]=readValue(r,type,depth+1);}return result;}
static void writeValue(Writer &w,const QJsonValue &value,int depth){require(depth<=32,"PSD descriptor nesting limit exceeded");
    if(value.isBool()){w.bytes("bool");w.u8(value.toBool());}
    else if(value.isDouble()){w.bytes("doub");w.f64(value.toDouble());}
    else if(value.isString()){w.bytes("TEXT");w.unicode(value.toString());}
    else if(value.isArray()){w.bytes("VlLs");const auto list=value.toArray();w.u32(list.size());for(const auto &v:list)writeValue(w,v,depth+1);}
    else{const auto object=value.toObject();const auto type=object.value(s("_type")).toString();
        if(type.isEmpty()){w.bytes("Objc");descriptor(w,object,depth+1);}
        else if(type==s("ObAr")){w.bytes("ObAr");w.u32(16);w.unicode(object.value(s("_name")).toString());w.id(object.value(s("_classID")).toString());const auto items=object.value(s("items")).toArray();require(items.size()<=64,"PSD object array too large");w.u32(items.size());for(const auto &item:items){const auto o=item.toObject();w.id(o.value(s("type")).toString());w.bytes("UnFl");const auto units=o.value(s("units")).toString(s("#Pxl")).toLatin1();require(units.size()==4,"Invalid PSD mesh unit");w.bytes(units);const auto values=o.value(s("values")).toArray();require(values.size()<=65536,"PSD mesh array too large");w.u32(values.size());for(const auto &v:values){require(v.isDouble()&&std::isfinite(v.toDouble()),"Invalid PSD mesh coordinate");w.f64(v.toDouble());}}}
        else if(type==s("enum")){w.bytes("enum");const auto text=object.value(s("value")).toString();const auto dot=text.indexOf(QLatin1Char('.'));require(dot>0,"Invalid PSD enum");w.id(text.left(dot));w.id(text.mid(dot+1));}
        else if(type==s("UntF")){w.bytes("UntF");const auto units=object.value(s("units")).toString().toLatin1();require(units.size()==4,"Invalid PSD unit code");w.bytes(units);w.f64(numeric(object));}
        else if(type==s("long")){w.bytes("long");w.i32(qint32(numeric(object)));}
        else if(type==s("tdta")){w.bytes("tdta");const auto b=QByteArray::fromBase64(object.value(s("value")).toString().toLatin1());w.u32(b.size());w.bytes(b);}
        else if(type==s("comp")){w.bytes("comp");w.u32(quint32(object.value(s("low")).toDouble()));w.u32(quint32(object.value(s("high")).toDouble()));}
        else if(type==s("type")){w.bytes("type");w.unicode(object.value(s("_name")).toString());w.id(object.value(s("_classID")).toString());}
        else throw std::runtime_error("Unsupported PSD output descriptor type");
    }
}
void descriptor(Writer &w,const QJsonObject &object,int depth){require(depth<=32,"PSD descriptor nesting limit exceeded");w.unicode(object.value(s("_name")).toString());w.id(object.value(s("_classID")).toString(s("null")));int count=0;for(auto it=object.begin();it!=object.end();++it)if(!it.key().startsWith(QLatin1Char('_')))++count;w.u32(count);for(auto it=object.begin();it!=object.end();++it)if(!it.key().startsWith(QLatin1Char('_'))){w.id(it.key());writeValue(w,it.value(),depth+1);}}

class EngineParser {
    QByteArrayView b_;qsizetype at_=0;int count_=0;
    void space(){while(at_<b_.size()&&(b_[at_]==' '||b_[at_]=='\n'||b_[at_]=='\r'||b_[at_]=='\t'||b_[at_]==0))++at_;}
    QByteArray token(){static const QByteArray delimiters(" \n\r\t[]<>()");space();const auto start=at_;while(at_<b_.size()&&!delimiters.contains(b_[at_]))++at_;require(at_>start,"Invalid PSD text token");return b_.sliced(start,at_-start).toByteArray();}
    QJsonValue value(int depth){require(depth<=32&&++count_<=200000,"PSD text engine complexity exceeded");space();require(at_<b_.size(),"Truncated PSD text engine");const auto c=b_[at_++];
        if(c=='<'&&at_<b_.size()&&b_[at_++]=='<'){QJsonObject o;for(;;){space();require(at_+1<b_.size(),"Unclosed PSD text dictionary");if(b_[at_]=='>'&&b_[at_+1]=='>'){at_+=2;return o;}require(b_[at_++]=='/',"Invalid PSD text key");const auto key=QString::fromLatin1(token());require(!o.contains(key),"Duplicate PSD text key");o[key]=value(depth+1);}}
        if(c=='['){QJsonArray a;for(;;){space();require(at_<b_.size(),"Unclosed PSD text array");if(b_[at_]==']'){++at_;return a;}a.append(value(depth+1));}}
        if(c=='('){QByteArray bytes;bool closed=false;while(at_<b_.size()){char byte=b_[at_++];if(byte==')'){closed=true;break;}if(byte=='\\'){require(at_<b_.size(),"Truncated PSD text escape");byte=b_[at_++];}bytes.append(byte);}require(closed,"Unclosed PSD text string");if(bytes.startsWith(QByteArray::fromHex("feff"))){require(bytes.size()%2==0,"Invalid UTF16 PSD text");QString text;for(qsizetype i=2;i<bytes.size();i+=2)text+=QChar(qFromBigEndian<quint16>(bytes.constData()+i));return text;}return QString::fromLatin1(bytes);}
        --at_;const auto text=token();if(text=="true")return true;if(text=="false")return false;if(text=="/nil")return QJsonValue();if(text.startsWith('/'))return QString::fromLatin1(text);bool ok=false;const auto number=text.toDouble(&ok);require(ok&&std::isfinite(number),"Invalid PSD text number");return number;
    }
public:
    explicit EngineParser(QByteArrayView bytes):b_(bytes){require(bytes.size()<=8*1024*1024,"PSD text engine data too large");}
    QJsonValue parse(){const auto result=value(0);space();require(at_==b_.size(),"Trailing PSD text engine data");return result;}
};
QJsonValue parseEngine(QByteArrayView bytes){return EngineParser(bytes).parse();}
static void engineValue(QByteArray &out,const QJsonValue &v,int depth){require(depth<=32,"PSD text engine nesting exceeded");if(v.isObject()){out+="<<\n";const auto o=v.toObject();for(auto it=o.begin();it!=o.end();++it){out+='/';out+=it.key().toLatin1();out+=' ';engineValue(out,it.value(),depth+1);out+='\n';}out+=">>";}else if(v.isArray()){out+='[';for(const auto &item:v.toArray()){engineValue(out,item,depth+1);out+=' ';}out+=']';}else if(v.isString()){out+='(';QByteArray bytes=QByteArray::fromHex("feff");for(auto c:v.toString()){char b[2];qToBigEndian(c.unicode(),b);bytes.append(b,2);}for(char c:bytes){if(c=='('||c==')'||c=='\\')out+='\\';out+=c;}out+=')';}else if(v.isBool())out+=v.toBool()?"true":"false";else if(v.isDouble()){require(std::isfinite(v.toDouble()),"Invalid non-finite PSD text number");out+=QByteArray::number(v.toDouble(),'g',15);}else out+="/nil";require(out.size()<=8*1024*1024,"PSD text engine data too large");}
QByteArray writeEngine(const QJsonValue &value){QByteArray out;engineValue(out,value,0);return out;}
}
