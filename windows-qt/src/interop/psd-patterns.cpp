#include "psd-patterns.h"
#include "render/effects.h"
#include <QBuffer>
#include <QImage>
#include <QSet>

namespace compositor {
using namespace psd;
namespace {
QByteArray plane(Reader &r,int width,int height,int compression){
    require(width>0&&height>0&&qint64(width)*height<=64LL*1024*1024,"Pattern plane too large");
    if(compression==0)return r.bytes(qint64(width)*height);
    require(compression==1,"Unsupported pattern compression");QList<int> sizes;for(int y=0;y<height;++y)sizes.append(r.u16());QByteArray output;output.reserve(width*height);
    for(int length:sizes){const auto data=r.bytes(length);int at=0;QByteArray row;while(at<data.size()){const auto n=qint8(data[at++]);if(n>=0){require(at+n+1<=data.size()&&row.size()+n+1<=width,"Invalid pattern RLE");row+=data.mid(at,n+1);at+=n+1;}else if(n!=-128){require(at<data.size()&&row.size()+1-n<=width,"Invalid pattern repeat");row+=QByteArray(1-n,data[at++]);}}require(row.size()==width,"Truncated pattern row");output+=row;}return output;
}
}
QMap<QString,PsdPattern> readPsdPatterns(const Blocks &blocks,QStringList &warnings){
    QMap<QString,PsdPattern> result;
    for(const auto key:{"Patt","Pat2","Pat3"}){auto data=blocks.value(key);if(data.isEmpty())continue;QBuffer buffer(&data);buffer.open(QIODevice::ReadOnly);Reader all(buffer);
        while(all.left()>=4){const auto begin=buffer.pos();const auto length=all.u32();const auto end=buffer.pos()+length;require(length<=all.left(),"Truncated PSD pattern");Reader r(buffer,end);
            try{require(r.u32()==1,"Unsupported PSD pattern version");const auto mode=r.u32();require(mode==3||mode==1||mode==2,"Unsupported PSD pattern color mode");r.skip(4);r.unicode();const auto id=QString::fromLatin1(r.bytes(r.u8()));QByteArray palette;if(mode==2){palette=r.bytes(768);if(buffer.peek(4)!=QByteArray::fromHex("00000003"))r.skip(4);}require(r.u32()==3,"Invalid PSD pattern array");const auto arrayLength=r.u32();require(arrayLength<=r.left(),"Invalid PSD pattern array length");const qint64 top=r.i32(),left=r.i32(),bottom=r.i32(),right=r.i32(),width=right-left,height=bottom-top;const auto count=r.u32();require(width>0&&height>0&&width<=8192&&height<=8192&&width*height<=16LL*1024*1024&&count<=64,"PSD pattern exceeds decode workspace");QImage image(int(width),int(height),QImage::Format_RGBA8888);require(!image.isNull(),"Cannot allocate PSD pattern");image.fill(Qt::black);int channel=0;const int colors=mode==3?3:1;
                for(quint32 i=0;i<count+2&&r.left()>=4;++i){if(!r.u32())continue;auto record=r.section();if(!record.left())continue;require(record.left()>=23,"Truncated PSD pattern channel");const auto depth=record.u32();const qint64 ct=record.i32(),cl=record.i32(),cb=record.i32(),cr=record.i32(),cw=cr-cl,ch=cb-ct,ox=cl-left,oy=ct-top;const auto bits=record.u16();const auto compression=record.u8();require(depth==8&&bits==8&&ct>=top&&cl>=left&&cb<=bottom&&cr<=right&&cw>=0&&ch>=0,"Unsupported PSD pattern channel");const auto bytes=plane(record,int(cw),int(ch),compression);const int target=channel<colors?channel:channel==colors?3:-1;++channel;if(target>=0)for(int y=0;y<int(ch);++y){auto *row=image.scanLine(y+int(oy));for(int x=0;x<int(cw);++x){const auto value=quint8(bytes[y*int(cw)+x]);auto *pixel=row+(x+int(ox))*4;if(target==3||mode==3)pixel[target]=value;else if(mode==1)pixel[0]=pixel[1]=pixel[2]=value;else{pixel[0]=quint8(palette[value*3]);pixel[1]=quint8(palette[value*3+1]);pixel[2]=quint8(palette[value*3+2]);}}}record.skip(record.left());}
                QByteArray png;QBuffer encoded(&png);encoded.open(QIODevice::WriteOnly);require(image.save(&encoded,"PNG"),"Cannot encode PSD pattern");const auto padded=std::min(qint64(data.size()),end+((-qint64(length))&3));result[id]={data.mid(begin,padded-begin),png};
            }catch(const std::exception &e){warnings.append(QStringLiteral("图案资源未解码：%1；保留原图层和效果定义。").arg(QString::fromUtf8(e.what())));}
            require(buffer.seek(end),"Invalid PSD pattern end");const auto pad=(-qint64(length))&3;if(pad<=all.left())all.skip(pad);
        }
    }return result;
}
void importPsdPatterns(Layer &layer,const QMap<QString,PsdPattern> &patterns,QStringList &warnings){
    const auto styles=layer.properties.value(s("styles")).toObject();QSet<QString> ids;for(auto it=styles.begin();it!=styles.end();++it)for(const auto &entry:effectInstances(it.value().toObject())){const auto e=entry.toObject();const auto id=e.value(s("_psd")).toObject().value(s("Ptrn")).toObject().value(s("Idnt")).toString();if(!id.isEmpty())ids.insert(id);}
    for(const auto &id:ids){if(!patterns.contains(id)){warnings.append(QStringLiteral("图案源 %1 未内嵌；保留效果定义，替换图案后可预览。").arg(id));continue;}setLayerAttachment(layer,s("pattern/")+id,patterns.value(id).png);setLayerAttachment(layer,s("psdPattern/")+id,patterns.value(id).definition);}
}
QByteArray encodePsdPattern(const QString &id,const QString &name,const QImage &source){
    const auto image=source.convertToFormat(QImage::Format_RGBA8888);require(!image.isNull()&&image.width()<=8192&&image.height()<=8192&&qint64(image.width())*image.height()<=16LL*1024*1024,"Pattern image exceeds decode workspace");const auto encoded=id.toLatin1();require(encoded.size()<=255,"Pattern identifier too long");QByteArray result;QBuffer b(&result);b.open(QIODevice::WriteOnly);Writer w(b);w.section([&]{w.u32(1);w.u32(3);w.i16(0);w.i16(0);w.unicode(name+QChar(0));w.u8(encoded.size());w.bytes(encoded);w.u32(3);w.section([&]{w.i32(0);w.i32(0);w.i32(image.height());w.i32(image.width());w.u32(24);for(int i=0;i<26;++i){const int channel=i<3?i:i==25?3:-1;w.u32(channel>=0?1:0);if(channel<0)continue;w.section([&]{w.u32(8);w.i32(0);w.i32(0);w.i32(image.height());w.i32(image.width());w.u16(8);w.u8(0);for(int y=0;y<image.height();++y){QByteArray row(image.width(),0);const auto *pixels=image.constScanLine(y);for(int x=0;x<image.width();++x)row[x]=char(pixels[x*4+channel]);w.bytes(row);}});}});},4);return result;
}
QByteArray exportPsdPatterns(const Snapshot &snapshot){QByteArray output;QSet<QString> ids;for(const auto &layer:snapshot.layers)for(auto it=layer.attachments.begin();it!=layer.attachments.end();++it)if(it.key().startsWith(s("psdPattern/"))&&!ids.contains(it.key())){ids.insert(it.key());output+=it.value();}return output;}
}
