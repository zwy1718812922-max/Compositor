#pragma once
#include <QIODevice>
#include <QJsonObject>
#include <QJsonArray>
#include <QtEndian>
#include <bit>
#include <cmath>
#include <functional>
#include <stdexcept>

namespace compositor::psd {
inline QString s(const char *value){return QString::fromLatin1(value);}
inline void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
class Reader {
public:
    QIODevice &io; qint64 end;
    explicit Reader(QIODevice &device,qint64 limit=-1):io(device),end(limit<0?device.size():limit){require(end<=device.size()&&end>=io.pos(),"Invalid PSD section boundary");}
    qint64 left()const{return end-io.pos();}
    QByteArray bytes(qint64 count){require(count>=0&&count<=left()&&count<=512LL*1024*1024,"Truncated or oversized PSD data");auto value=io.read(count);require(value.size()==count,"PSD read failed");return value;}
    void skip(qint64 count){require(count>=0&&count<=left()&&io.seek(io.pos()+count),"Invalid PSD section seek");}
    quint8 u8(){return quint8(bytes(1)[0]);}
    quint16 u16(){const auto b=bytes(2);return qFromBigEndian<quint16>(b.constData());}
    qint16 i16(){return qint16(u16());}
    quint32 u32(){const auto b=bytes(4);return qFromBigEndian<quint32>(b.constData());}
    qint32 i32(){return qint32(u32());}
    float f32(){return std::bit_cast<float>(u32());}
    double f64(){const auto b=bytes(8);return std::bit_cast<double>(qFromBigEndian<quint64>(b.constData()));}
    QString unicode(){const auto count=u32();require(count<=1048576,"PSD string too large");const auto b=bytes(qint64(count)*2);QString value;value.reserve(count);for(quint32 i=0;i<count;++i)value+=QChar(qFromBigEndian<quint16>(b.constData()+i*2));while(value.endsWith(QChar(0)))value.chop(1);return value;}
    QString id(){auto count=u32();if(!count)count=4;require(count<=4096,"PSD identifier too large");return QString::fromLatin1(bytes(count));}
    Reader section(){const auto length=u32();require(length<=left(),"PSD section extends outside its parent");return Reader(io,io.pos()+length);}
};
class Writer {
public:
    QIODevice &io;
    explicit Writer(QIODevice &device):io(device){}
    void bytes(QByteArrayView value){require(io.write(value.data(),value.size())==value.size(),"PSD write failed");}
    void zeros(int count){bytes(QByteArray(count,0));}
    void u8(quint8 value){const char b=char(value);bytes(QByteArrayView(&b,1));}
    void u16(quint16 value){char b[2];qToBigEndian(value,b);bytes(QByteArrayView(b,2));}
    void i16(qint16 value){u16(quint16(value));}
    void u32(quint32 value){char b[4];qToBigEndian(value,b);bytes(QByteArrayView(b,4));}
    void i32(qint32 value){u32(quint32(value));}
    void f32(float value){u32(std::bit_cast<quint32>(value));}
    void f64(double value){char b[8];qToBigEndian(std::bit_cast<quint64>(value),b);bytes(QByteArrayView(b,8));}
    void unicode(const QString &value){u32(value.size());for(const auto c:value)u16(c.unicode());}
    void id(const QString &value){const auto b=value.toLatin1();u32(b.size()==4?0:b.size());bytes(b);}
    void section(const std::function<void()> &body,int alignment=1){const auto start=io.pos();u32(0);body();while((io.pos()-start-4)%alignment)u8(0);const auto finish=io.pos();require(finish-start-4<=0xffffffffLL,"PSD section exceeds 4 GiB");require(io.seek(start),"PSD output must support seeking");u32(quint32(finish-start-4));require(io.seek(finish),"PSD output seek failed");}
};
struct Unsupported:std::runtime_error{using std::runtime_error::runtime_error;};
QJsonObject descriptor(Reader &reader,int depth=0);
void descriptor(Writer &writer,const QJsonObject &object,int depth=0);
inline QJsonObject tagged(const char *type,const QJsonValue &value){return {{s("_type"),s(type)},{s("value"),value}};}
inline QJsonObject enumeration(const char *value){return tagged("enum",s(value));}
inline QJsonObject unit(double value,const char *units="#Pxl"){return {{s("_type"),s("UntF")},{s("units"),s(units)},{s("value"),value}};}
inline double numeric(const QJsonValue &value,double fallback=0){return value.isObject()?value.toObject().value(s("value")).toDouble(fallback):value.toDouble(fallback);}
inline QString enumValue(const QJsonValue &value){return value.toObject().value(s("value")).toString().section(QLatin1Char('.'),-1);}
inline QJsonObject versionDescriptor(Reader &reader){require(reader.u32()==16,"Invalid PSD descriptor version");return descriptor(reader);}
inline void versionDescriptor(Writer &writer,const QJsonObject &object){writer.u32(16);descriptor(writer,object);}
QJsonValue parseEngine(QByteArrayView bytes);
QByteArray writeEngine(const QJsonValue &value);
}
