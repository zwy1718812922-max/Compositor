#include "brush-import.h"
#include <QFile>
#include <QFileInfo>
#include <QBuffer>
#include <QImageReader>
#include <QPainter>
#include <QJsonDocument>
#include <QJsonArray>
#include <QtEndian>
#include <cmath>
#include <stdexcept>

namespace compositor {
namespace {
void require(bool valid,const char *message){if(!valid)throw std::runtime_error(message);}
struct Reader {
    QByteArrayView data;qsizetype pos=0;
    qsizetype left()const{return data.size()-pos;}
    QByteArrayView bytes(qsizetype size){require(size>=0&&size<=left(),"画笔文件已截断或区块长度无效");auto part=data.sliced(pos,size);pos+=size;return part;}
    void skip(qsizetype size){bytes(size);}
    quint8 u8(){return quint8(bytes(1)[0]);}
    quint16 u16(){return qFromBigEndian<quint16>(bytes(2).data());}
    quint32 u32(){return qFromBigEndian<quint32>(bytes(4).data());}
    qint32 i32(){return qint32(u32());}
    Reader block(){const auto size=u32();return {bytes(size)};}
    QString unicode(){const auto count=u32();require(count<=4096,"画笔名称过长");const auto text=bytes(qsizetype(count)*2);QString result;for(quint32 i=0;i<count;++i)result+=QChar(qFromBigEndian<quint16>(text.data()+i*2));while(result.endsWith(QChar(0)))result.chop(1);return result;}
};
void dimensions(qint64 width,qint64 height){require(width>0&&height>0&&width<=8192&&height<=8192&&width*height<=16*1024*1024,"笔尖尺寸超出范围（最长边 8192，总像素不超过 1600 万）");}
BrushProfile tipProfile(QImage mask,const QString &name,double spacing=.12){
    require(!mask.isNull(),"无法读取笔尖图像");dimensions(mask.width(),mask.height());const int original=std::max(mask.width(),mask.height());
    if(original>512)mask=mask.scaled(512,512,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    const int side=std::max(mask.width(),mask.height());QImage square(side,side,QImage::Format_ARGB32_Premultiplied);square.fill(Qt::transparent);{QPainter p(&square);p.drawImage((side-mask.width())/2,(side-mask.height())/2,mask);}
    bool visible=false;for(int y=0;y<square.height()&&!visible;++y)for(int x=0;x<square.width();++x)if(qAlpha(square.pixel(x,y))){visible=true;break;}require(visible,"笔尖没有可见内容");
    BrushProfile profile;profile.name=name.left(60);profile.category=QStringLiteral("我的画笔");profile.pressureSize=true;profile.diameter=std::clamp(double(original),1.,1000.);profile.spacing=std::clamp(spacing,.03,2.);QBuffer buffer(&profile.tipPng);buffer.open(QIODevice::WriteOnly);require(square.save(&buffer,"PNG")&&profile.tipPng.size()<=1024*1024,"无法保存导入笔尖");return profile;
}
QImage alphaMask(QByteArrayView data,int width,int height,int channels){
    dimensions(width,height);require(qint64(width)*height*channels==data.size(),"笔尖像素数量不符");QImage image(width,height,QImage::Format_ARGB32_Premultiplied);require(!image.isNull(),"笔尖内存不足");for(int y=0;y<height;++y){auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));for(int x=0;x<width;++x){const int a=quint8(data[(qsizetype(y)*width+x)*channels+(channels==4?3:0)]);row[x]=qRgba(a,a,a,a);}}return image;
}
QImage abrPixels(Reader &reader){
    const qint64 top=reader.i32(),left=reader.i32(),bottom=reader.i32(),right=reader.i32();const auto depth=reader.u16();const auto compression=reader.u8();const auto width=right-left,height=bottom-top;dimensions(width,height);
    require(depth==8,"此 ABR 笔尖不是 8 位采样，暂不支持");require(compression<=1,"此 ABR 压缩方式暂不支持");
    if(compression==0)return alphaMask(reader.bytes(width*height),int(width),int(height),1);
    std::vector<quint16> lengths;lengths.reserve(size_t(height));for(int y=0;y<height;++y)lengths.push_back(reader.u16());
    QByteArray pixels(qsizetype(width*height),Qt::Uninitialized);for(int y=0;y<height;++y){Reader row{reader.bytes(lengths[size_t(y)])};qsizetype x=0;while(row.left()){const auto code=qint8(row.u8());if(code==-128)continue;const int count=code>=0?int(code)+1:1-int(code);require(x+count<=width,"ABR 压缩行超出笔尖宽度");if(code>=0){const auto run=row.bytes(count);std::copy(run.begin(),run.end(),pixels.begin()+y*width+x);}else{const auto value=char(row.u8());std::fill_n(pixels.begin()+y*width+x,count,value);}x+=count;}require(x==width,"ABR 压缩行不完整");}return alphaMask(pixels,int(width),int(height),1);
}
void appendTip(BrushImportResult &result,QImage image,const QString &name,double spacing){require(result.profiles.size()<256,"单次最多导入 256 支画笔");auto profile=tipProfile(std::move(image),name,spacing);qint64 bytes=profile.tipPng.size();for(const auto &p:result.profiles)bytes+=p.tipPng.size();require(bytes<=32LL*1024*1024,"笔尖素材超过 32 MiB");result.profiles.push_back(std::move(profile));}
BrushImportResult abr(QByteArrayView data,const QString &name){
    Reader reader{data};const auto version=reader.u16(),variant=reader.u16();BrushImportResult result;int skipped=0,index=0;
    if(version==1||version==2){require(variant<=4096,"ABR 画笔数量超出范围");for(int i=0;i<variant;++i){const auto type=reader.u16();auto record=reader.block();if(type!=2){++skipped;continue;}record.skip(4);const auto spacing=record.u16();const auto label=version==2?record.unicode():QString();record.skip(9);appendTip(result,abrPixels(record),label.isEmpty()?name+QStringLiteral(" %1").arg(++index):label,spacing/100.);}}
    else if((version==6||version==10)&&(variant==1||variant==2)){
        while(reader.left()){require(reader.bytes(4)==QByteArrayView("8BIM",4),"ABR 区块标识无效");const auto type=reader.bytes(4);auto section=reader.block();if(type!=QByteArrayView("samp",4))continue;
            while(section.left()){const auto size=section.u32();Reader record{section.bytes(size)};section.skip((4-size%4)%4);record.skip(variant==1?47:301);appendTip(result,abrPixels(record),name+QStringLiteral(" %1").arg(++index),.25);}
        }
    }else throw std::runtime_error("暂不支持此 ABR 版本；支持 1、2、6.1/6.2、10.1/10.2 的 8 位采样笔尖");
    require(!result.profiles.empty(),"此 ABR 没有可导入的采样笔尖；程序生成笔尖暂不支持");
    result.notes<<QStringLiteral("ABR 导入采样笔尖；Photoshop 的双重画笔、纹理、混色及动态曲线不会原样还原，使用本程序的画笔设置。新版 ABR 使用顺序名称和默认间距。")<<QStringLiteral("大于 512 像素的笔尖会等比缩小保存。");if(skipped)result.notes<<QStringLiteral("已跳过 %1 个非采样笔尖。").arg(skipped);return result;
}
BrushImportResult gbr(QByteArrayView data,const QString &fallback){
    Reader reader{data};const auto header=reader.u32(),version=reader.u32(),width=reader.u32(),height=reader.u32(),channels=reader.u32();dimensions(width,height);require((version==1||version==2)&&(channels==1||channels==4),"仅支持 GBR 1/2 的灰度或 RGBA 笔尖");double spacing=.25;if(version==2){require(reader.u32()==0x47494d50,"GBR 文件标识无效");spacing=reader.u32()/100.;}require(header>=reader.pos&&header<=reader.data.size(),"GBR 文件头长度无效");auto name=QString::fromUtf8(reader.bytes(header-reader.pos)).split(QChar(0)).front().trimmed();if(name.isEmpty())name=fallback;
    BrushImportResult result;appendTip(result,alphaMask(reader.bytes(qsizetype(width)*height*channels),int(width),int(height),int(channels)),name,spacing);result.notes<<QStringLiteral("GBR 导入笔尖形状，RGBA 笔尖使用透明度，绘制颜色跟随当前前景色。");return result;
}
BrushImportResult myb(const QByteArray &data,const QString &name){
    require(data.size()<=256*1024,"MYB 文件不能超过 256 KiB");QJsonParseError error;const auto json=QJsonDocument::fromJson(data,&error);const auto object=json.object(),settings=object.value(QStringLiteral("settings")).toObject();require(error.error==QJsonParseError::NoError&&!settings.isEmpty()&&object.value(QStringLiteral("version")).toInt()==3,"仅支持包含 settings 的 MyPaint v3 JSON 画笔");
    const auto base=[&](const char *key,double fallback){const auto value=settings.value(QString::fromLatin1(key)).toObject().value(QStringLiteral("base_value")).toDouble(fallback);require(std::isfinite(value),"MYB 参数包含无效数值");return value;};
    BrushProfile profile;profile.name=name.left(60);profile.category=QStringLiteral("我的画笔");profile.source=data;profile.pressureSize=true;profile.diameter=std::clamp(2*std::exp(std::clamp(base("radius_logarithmic",2),-2.,7.)),1.,1000.);profile.hardness=std::clamp(base("hardness",.8),0.,1.);
    BrushImportResult result;result.profiles.push_back(profile);result.notes<<QStringLiteral("MYB 保留本机引擎支持的参数；大小、压感与稳定由本程序的对应设置统一控制。");return result;
}
}
BrushImportResult importBrushFile(const QString &path){
    QFile file(path);require(file.open(QIODevice::ReadOnly),"无法打开画笔文件");require(file.size()>0&&file.size()<=64LL*1024*1024,"画笔文件为空或超过 64 MiB");const auto data=file.readAll();require(data.size()==file.size(),"画笔文件读取不完整");const QFileInfo info(path);const auto extension=info.suffix().toLower(),name=info.completeBaseName();
    if(extension==QStringLiteral("abr"))return abr(data,name);if(extension==QStringLiteral("gbr"))return gbr(data,name);if(extension==QStringLiteral("myb"))return myb(data,name);
    if(extension==QStringLiteral("png")){QBuffer buffer;buffer.setData(data);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer,"PNG");const auto size=reader.size();dimensions(size.width(),size.height());auto image=reader.read().convertToFormat(QImage::Format_ARGB32);require(!image.isNull(),"无法解码 PNG 笔尖");bool transparency=false;for(int y=0;y<image.height()&&!transparency;++y)for(int x=0;x<image.width();++x)if(qAlpha(image.pixel(x,y))<255){transparency=true;break;}for(int y=0;y<image.height();++y){auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));for(int x=0;x<image.width();++x){const int a=transparency?qAlpha(row[x]):255-qGray(row[x]);row[x]=qRgba(a,a,a,a);}}require(image.reinterpretAsFormat(QImage::Format_ARGB32_Premultiplied),"无法转换笔尖格式");
        BrushImportResult result;appendTip(result,image,name,.12);result.notes<<QStringLiteral("PNG 有透明像素时使用透明度；不透明图像使用黑色为墨、白色为背景。导入后跟随前景色，大于 512 像素等比缩小保存。");return result;}
    throw std::runtime_error("不支持此画笔格式；请选择 ABR、MYB、GBR 或 PNG");
}
}
