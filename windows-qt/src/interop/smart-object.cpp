#include "smart-object.h"
#include "psd-store.h"
#include "render/compositor.h"
#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QColorSpace>
#include <QTemporaryDir>
#include <QImageReader>
#include <QPainter>
#include <QPolygonF>

namespace compositor {
using namespace psd;
namespace {
quint64 u64(Reader &r) { const auto bytes=r.bytes(8); return qFromBigEndian<quint64>(bytes.constData()); }
void u64(Writer &w, quint64 value) { char bytes[8];qToBigEndian(value,bytes);w.bytes(QByteArrayView(bytes,8)); }
QPolygonF quad(const QJsonArray &values) {
    require(values.size()==8,"Invalid smart object quadrilateral");QPolygonF result;
    for(int i=0;i<8;i+=2){require(values[i].isDouble()&&values[i+1].isDouble()&&std::isfinite(values[i].toDouble())&&std::isfinite(values[i+1].toDouble()),"Invalid smart object coordinates");result.append({values[i].toDouble(),values[i+1].toDouble()});}return result;
}
}
EmbeddedSources readEmbeddedSources(const Blocks &blocks) {
    EmbeddedSources result;
    for(auto key:{"lnk2","lnk3","lnkD"}){
        auto bytes=blocks.value(key);if(bytes.isEmpty())continue;QBuffer buffer(&bytes);buffer.open(QIODevice::ReadOnly);Reader r(buffer);
        while(r.left()>=8){const auto length=u64(r);require(length<=quint64(r.left()),"Truncated embedded source");const auto start=buffer.pos(),end=start+qint64(length);Reader record(buffer,end);
            const auto type=record.bytes(4);const auto version=record.u32();require(version>=1&&version<=7,"Unsupported linked source version");const auto id=QString::fromLatin1(record.bytes(record.u8()));const auto name=record.unicode();record.skip(8);const auto size=u64(record);if(record.u8())versionDescriptor(record);
            if(type=="liFD"){require(size<=quint64(record.left())&&size<=512ULL*1024*1024,"Embedded source exceeds workspace");Layer holder;setLayerAttachment(holder,s("smartSource"),record.bytes(qint64(size)));result[id]={name,holder.attachments.value(s("smartSource")),holder.attachmentStorage.value(s("smartSource"))};}
            record.skip(record.left());const auto padding=(-qint64(length))&3;if(padding<=r.left())r.skip(padding);
        }
    }return result;
}
void importSmartObject(Layer &layer,const Blocks &blocks,const EmbeddedSources &sources,QStringList &warnings) {
    auto bytes=blocks.value("SoLd");if(bytes.isEmpty())bytes=blocks.value("SoLE");if(bytes.isEmpty()){if(blocks.contains("PlLd"))warnings.append(QStringLiteral("旧版置入对象缺少 SoLd 源定义，保留此层缓存像素。"));return;}
    try{QBuffer buffer(&bytes);buffer.open(QIODevice::ReadOnly);Reader r(buffer);require(r.bytes(4)=="soLD","Invalid smart object signature");const auto version=r.u32();require(version==4||version==5,"Unsupported smart object version");auto descriptor=versionDescriptor(r);const auto id=descriptor.value(s("Idnt")).toString();
        const auto source=sources.value(id);if(source.data.isEmpty()){warnings.append(QStringLiteral("「%1」缺少内嵌源内容，保留独立缓存；可使用替换内容重新连接。").arg(layer.properties.value(s("name")).toString()));}
        auto points=quad(descriptor.value(s("nonAffineTransform")).toArray().isEmpty()?descriptor.value(s("Trnf")).toArray():descriptor.value(s("nonAffineTransform")).toArray());QJsonArray local;const QPointF origin(layer.properties.value(s("x")).toDouble(),layer.properties.value(s("y")).toDouble());for(auto point:points){point-=origin;local.append(point.x());local.append(point.y());}
        layer.properties[s("smartObject")]=QJsonObject{{s("id"),id},{s("name"),source.name},{s("descriptor"),descriptor},{s("quad"),local},{s("version"),int(version)}};
        if(!source.data.isEmpty()){layer.attachments[s("smartSource")]=source.data;if(source.storage)layer.attachmentStorage[s("smartSource")]=source.storage;}
    }catch(const std::exception &error){warnings.append(QStringLiteral("「%1」智能对象元数据未解析：%2；保留缓存像素。").arg(layer.properties.value(s("name")).toString(),QString::fromUtf8(error.what())));}
}
QByteArray exportSmartObject(const Layer &layer) {
    const auto object=layer.properties.value(s("smartObject")).toObject();if(object.isEmpty()||layer.attachments.value(s("smartSource")).isEmpty())return {};
    auto descriptor=object.value(s("descriptor")).toObject();descriptor[s("placed")]=layer.id();QJsonArray points;const auto transform=layerTransform(layer.properties);for(auto point:quad(object.value(s("quad")).toArray())){point=transform.map(point);points.append(point.x());points.append(point.y());}descriptor[s("Trnf")]=points;descriptor[s("nonAffineTransform")]=points;
    return packBlock([&](Writer &w){w.bytes("soLD");w.u32(object.value(s("version")).toInt(4));versionDescriptor(w,descriptor);});
}
QByteArray exportEmbeddedSources(const Snapshot &snapshot) {
    return packBlock([&](Writer &w){QSet<QString> seen;for(const auto &layer:snapshot.layers){const auto object=layer.properties.value(s("smartObject")).toObject();const auto id=object.value(s("id")).toString();const auto data=layer.attachments.value(s("smartSource"));if(id.isEmpty()||data.isEmpty()||seen.contains(id))continue;seen.insert(id);
        const auto entry=packBlock([&](Writer &ew){ew.bytes("liFD");ew.u32(2);const auto encoded=id.toLatin1();require(encoded.size()<=255,"Smart object identifier too long");ew.u8(encoded.size());ew.bytes(encoded);ew.unicode(object.value(s("name")).toString());ew.bytes(data.startsWith("8BPS")?QByteArrayView("8BPS"):data.startsWith("\x89PNG")?QByteArrayView("png "):QByteArrayView("    "));ew.zeros(4);u64(ew,data.size());ew.u8(0);ew.bytes(data);});
        u64(w,entry.size());w.bytes(entry);w.zeros((-entry.size())&3);
    }});
}
Snapshot openSmartObject(const Layer &layer,std::shared_ptr<PagePool> pool) {
    const auto data=layer.attachments.value(s("smartSource"));require(!data.isEmpty(),"This smart object has no embedded content; replace its content first");
    if(data.startsWith("8BPS")){QTemporaryDir directory;require(directory.isValid(),"Cannot create smart object workspace");QFile file(directory.filePath(s("source.psd")));require(file.open(QIODevice::WriteOnly)&&file.write(data)==data.size(),"Cannot spool smart object source");file.close();return PsdStore::load(file.fileName(),pool).snapshot;}
    QBuffer buffer;buffer.setData(data);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);reader.setAllocationLimit(512);const auto size=reader.size();require(size.isValid()&&size.width()<=16384&&size.height()<=16384,"Unsupported smart object source image");auto image=reader.read();require(!image.isNull(),"Cannot decode smart object source image");if(image.colorSpace().isValid())image.convertToColorSpace(QColorSpace(QColorSpace::SRgb));auto snapshot=blankDocument(size,pool);snapshot.layers[0].pixels=TiledImage::fromImage(image,pool);return snapshot;
}
void replaceSmartObject(Snapshot &parent,const QString &layerId,const Snapshot &content,std::shared_ptr<PagePool> pool) {
    const auto *target=parent.find(layerId);require(target&&target->properties.contains(s("smartObject")),"Smart object no longer exists");const auto id=target->properties.value(s("smartObject")).toObject().value(s("id")).toString();
    QTemporaryDir directory;require(directory.isValid(),"Cannot create smart object workspace");const auto path=directory.filePath(s("content.psd"));PsdStore::save(path,content);QFile file(path);require(file.open(QIODevice::ReadOnly)&&file.size()<=512LL*1024*1024,"Smart object source exceeds workspace");const auto data=file.readAll();Layer binary;setLayerAttachment(binary,s("smartSource"),data);
    const auto composed=renderTiled(content,QRect({},content.size()),pool,false);const QPolygonF from{QPointF(0,0),QPointF(content.size().width(),0),QPointF(content.size().width(),content.size().height()),QPointF(0,content.size().height())};
    for(auto &layer:parent.layers){auto object=layer.properties.value(s("smartObject")).toObject();if(object.value(s("id")).toString()!=id)continue;const auto warp=object.value(s("descriptor")).toObject().value(s("warp")).toObject();require(enumValue(warp.value(s("warpStyle"))).isEmpty()||enumValue(warp.value(s("warpStyle")))==s("warpNone"),"Rasterize a warped smart object before replacing its content");QTransform transform;require(QTransform::quadToQuad(from,quad(object.value(s("quad")).toArray()),transform),"Smart object transform is singular");
        TiledImage cache(layer.pixels.width(),layer.pixels.height(),pool);for(int y=0;y<cache.height();y+=256)for(int x=0;x<cache.width();x+=256){const QRect part=QRect(x,y,256,256).intersected(QRect({},cache.size()));QImage image(part.size(),QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);QPainter painter(&image);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.translate(-part.x(),-part.y());painter.setTransform(transform,true);const auto source=transform.inverted().mapRect(QRectF(part)).toAlignedRect().adjusted(-2,-2,2,2).intersected(QRect({},content.size()));if(!source.isEmpty())painter.drawImage(source.topLeft(),composed.region(source));painter.end();cache.replaceRegion(part.topLeft(),image);}
        layer.pixels=std::move(cache);layer.attachments[s("smartSource")]=binary.attachments.value(s("smartSource"));if(binary.attachmentStorage.contains(s("smartSource")))layer.attachmentStorage[s("smartSource")]=binary.attachmentStorage.value(s("smartSource"));else layer.attachmentStorage.remove(s("smartSource"));object[s("name")]=QFileInfo(object.value(s("name")).toString()).completeBaseName()+s(".psd");auto descriptor=object.value(s("descriptor")).toObject();descriptor[s("Sz  ")]=QJsonObject{{s("_classID"),s("Pnt ")},{s("Wdth"),content.size().width()},{s("Hght"),content.size().height()}};auto updatedWarp=descriptor.value(s("warp")).toObject();if(!updatedWarp.isEmpty()){updatedWarp[s("bounds")]=QJsonObject{{s("_classID"),s("classFloatRect")},{s("Left"),0},{s("Top "),0},{s("Rght"),content.size().width()},{s("Btom"),content.size().height()}};descriptor[s("warp")]=updatedWarp;}object[s("descriptor")]=descriptor;layer.properties[s("smartObject")]=object;
    }
}
}
