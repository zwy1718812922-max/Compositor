#include "image-import.h"
#include "domain/layer-commands.h"
#include "raster/resample.h"
#include "persistence/project-store.h"
#include <QImageReader>
#include <QColorSpace>
#include <QFileInfo>
#include <cmath>
#include <algorithm>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void check(const std::function<bool()> &cancelled){if(cancelled&&cancelled())throw std::runtime_error("Image import cancelled");}
static void validateSize(QSize size){if(size.width()<1||size.height()<1||size.width()>16384||size.height()>16384)throw std::runtime_error("Image dimensions must be 1 to 16384 pixels");}
qint64 imageImportReservation(const std::vector<ImageSource> &sources){
    if(sources.empty()||sources.size()>200)throw std::runtime_error("Import 1 to 200 images at a time");qint64 largest=0;
    for(const auto &source:sources){auto size=source.expectedSize;qint64 bytes=source.image.sizeInBytes();if(!source.path.isEmpty()){QImageReader reader(source.path);if(size.isEmpty())size=reader.size();validateSize(size);const int bits=QImage::toPixelFormat(reader.imageFormat()).bitsPerPixel();bytes=qint64(size.width())*size.height()*std::max(4,(bits+7)/8);}else if(size.isEmpty())size=source.image.size();validateSize(size);largest=std::max({largest,bytes,qint64(size.width())*size.height()*4});}return largest+64LL*1024*1024;
}
Snapshot importImages(Snapshot snapshot,const std::vector<ImageSource> &sources,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    imageImportReservation(sources);check(cancelled);const auto *active=snapshot.find(snapshot.activeId());if(!active)throw std::runtime_error("Import document has no active layer");QString parent=active->type()==s("group")?active->id():active->properties.value(s("parentId")).toString();const Layer *board=active;while(board&&!board->properties.contains(s("artboard"))){const auto id=board->properties.value(s("parentId")).toString();board=id.isEmpty()?nullptr:snapshot.find(id);}const QRectF area=board?QRectF(board->properties.value(s("x")).toDouble(),board->properties.value(s("y")).toDouble(),board->properties.value(s("artboard")).toObject().value(s("width")).toDouble(),board->properties.value(s("artboard")).toObject().value(s("height")).toDouble()):QRectF({},snapshot.size());
    for(const auto &source:sources){check(cancelled);QImage image=source.image;if(!source.path.isEmpty()){QImageReader reader(source.path);reader.setAllocationLimit(1100);reader.setAutoTransform(true);image=reader.read();if(image.isNull())throw std::runtime_error((s("Image decoding failed: ")+reader.errorString()).toStdString());}validateSize(image.size());if(!source.expectedSize.isEmpty()&&qint64(image.width())*image.height()!=qint64(source.expectedSize.width())*source.expectedSize.height())throw std::runtime_error("Image dimensions changed during import");
        if(image.colorSpace().isValid()&&image.colorSpace()!=QColorSpace(QColorSpace::SRgb))image.convertToColorSpace(QColorSpace::SRgb);image.convertTo(QImage::Format_RGBA8888);check(cancelled);auto pixels=TiledImage::fromImage(image,pool,cancelled);image={};const double ratio=std::min({1.,area.width()/pixels.width(),area.height()/pixels.height()});if(ratio<1)pixels=resample(pixels,{std::max(1,qRound(pixels.width()*ratio)),std::max(1,qRound(pixels.height()*ratio))},s("bilinear"),cancelled);
        auto name=source.name;if(name.isEmpty())name=source.path.isEmpty()?QStringLiteral("剪贴板图片"):QFileInfo(source.path).completeBaseName();Layer layer{baseLayer(s("raster"),name.left(200)),std::move(pixels),{}};layer.properties[s("x")]=area.x()+std::floor((area.width()-layer.pixels.width())/2+.5);layer.properties[s("y")]=area.y()+std::floor((area.height()-layer.pixels.height())/2+.5);layer.properties[s("parentId")]=parent.isEmpty()?QJsonValue():QJsonValue(parent);snapshot.properties[s("activeId")]=layer.id();snapshot.selectedLayers={layer.id()};snapshot.layers.push_back(std::move(layer));
    }
    canonicalizeLayers(snapshot);validateMetadata(ProjectStore::metadata(snapshot));check(cancelled);return snapshot;
}
}
