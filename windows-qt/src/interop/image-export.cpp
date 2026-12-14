#include "render/cancellation.h"
#include "render/filtered-raster.h"
#include "image-export.h"
#include "png-stream.h"
#include "jpeg-stream.h"
#include "domain/artboards.h"
#include "domain/layer-commands.h"
#include "persistence/project-store.h"
#include "raster/resample.h"
#include "render/compositor.h"
#include <QBuffer>
#include <QDir>
#include <QImageWriter>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTemporaryFile>
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
bool supportsWebpExport(){
    static const bool supported=QImageWriter::supportedImageFormats().contains(QByteArrayLiteral("webp"));
    return supported;
}
QImage renderImageExportStrip(const Snapshot &scene,QRect rectangle,bool proof,bool white){
    const auto key=[](const char *value){return QString::fromLatin1(value);};bool filtered=false;int padding=2;
    for(const auto &layer:scene.layers){if(!layerIsRendered(scene,layer))continue;for(const auto &entry:layer.properties.value(key("filters")).toArray()){const auto f=entry.toObject();filtered|=f.value(key("enabled")).toBool(true)&&f.value(key("strength")).toDouble(1)>0;}int halo=0;const Layer *current=&layer;while(current){const auto mask=current->properties.value(key("mask")).toObject();if(!current->mask.isNull()&&mask.value(key("enabled")).toBool(true))halo+=int(std::ceil(mask.value(key("feather")).toDouble()*3));current=scene.find(current->properties.value(key("parentId")).toString());}padding=std::max(padding,halo+2);}
    if(!filtered)return render(scene,rectangle,1,proof,white);
    // Match the existing exporter's 512x64 document grid and padded windows.
    // Antialiasing a rotated image depends on the raster window's clip bounds.
    QImage output(rectangle.size(),QImage::Format_ARGB32_Premultiplied);output.fill(Qt::transparent);
    for(int y=rectangle.top();y<=rectangle.bottom();){const int bottom=std::min(rectangle.bottom()+1,(y/64+1)*64);for(int x=rectangle.left();x<=rectangle.right();){checkRenderCancellation();const int right=std::min(rectangle.right()+1,(x/512+1)*512);const QRect grid(x/512*512,y/64*64,std::min(512,scene.size().width()-x/512*512),std::min(64,scene.size().height()-y/64*64)),window=grid.adjusted(-padding,-padding,padding,padding).intersected(QRect({},scene.size()));const auto image=render(scene,window,1,proof,white);for(int row=y;row<bottom;++row)memcpy(output.scanLine(row-rectangle.y())+(x-rectangle.x())*4,image.constScanLine(row-window.y())+(x-window.x())*4,size_t(right-x)*4);x=right;}y=bottom;}return output;
}
void writeRenderedImage(QIODevice &device,const Snapshot &snapshot,const ImageExportOptions &options,const std::function<bool()> &cancelled){
    const RenderCancellationScope cancellation(cancelled);checkRenderCancellation();
    const FilterRenderSession filterSession;
    const auto format=options.format.toLower();
    if(format!=s("png")&&format!=s("jpeg")&&format!=s("webp"))throw std::runtime_error("Unsupported rendered output format");
    if(format==s("webp")&&!supportsWebpExport())throw std::runtime_error("WebP image plugin is unavailable");
    const auto &scene=snapshot;const bool white=format==s("jpeg");
    const QSize target=options.targetSize.isValid()?options.targetSize:scene.size();
    if(target.width()<1||target.height()<1||target.width()>16384||target.height()>16384)throw std::runtime_error("Export dimensions must be between 1 and 16384 pixels");
    if(format==s("webp")&&(target.width()>16383||target.height()>16383))throw std::runtime_error("WebP export supports dimensions up to 16383 pixels");
    const bool scaled=target!=scene.size();
    const double resolution=scene.properties.value(s("resolution")).toDouble(300);
    auto pool=std::make_shared<PagePool>();
    TiledImage composed;
    if(scaled||hasLayerEffects(scene)||format==s("webp")){
        composed=renderTiled(scene,QRect({},scene.size()),pool,options.proof,cancelled,white);
        if(scaled)composed=resample(composed,target,s("bicubic"),cancelled);
    }
    if(format==s("webp")){
        if(qint64(target.width())*target.height()>64LL*1024*1024)throw std::runtime_error("WebP export exceeds the 64 MP memory budget; export a smaller size or use PNG/JPEG");
        QImage flat(target,QImage::Format_RGBA8888);
        if(flat.isNull())throw std::runtime_error("Cannot allocate WebP export image");
        for(int y=0;y<target.height();y+=256){
            checkRenderCancellation();
            const QRect band(0,y,target.width(),std::min(256,target.height()-y));
            const auto tile=composed.region(band);
            for(int row=0;row<band.height();++row)std::memcpy(flat.scanLine(y+row),tile.constScanLine(row),size_t(target.width())*4);
        }
        const int dpm=std::max(1,qRound(resolution*100./2.54));
        flat.setDotsPerMeterX(dpm);flat.setDotsPerMeterY(dpm);
        QImageWriter writer(&device,QByteArrayLiteral("webp"));
        writer.setQuality(options.webpLossless?100:std::clamp(options.quality,10,99));
        if(!writer.write(flat))throw std::runtime_error((s("WebP export failed: ")+writer.errorString()).toStdString());
        return;
    }
    QImage strip;int first=-1;
    const auto row=[&](int y){
        if(cancelled&&cancelled())throw std::runtime_error("Image export cancelled");
        if(first<0||y>=first+strip.height()){
            first=y;
            const QRect region(0,y,target.width(),std::min(64,target.height()-y));
            strip=composed.isNull()?renderImageExportStrip(scene,region,options.proof,white):composed.region(region);
        }
        return strip.copy(0,y-first,strip.width(),1);
    };
    if(format==s("png"))writePng(device,target,row,resolution,{},cancelled);
    else writeJpeg(device,target,row,std::clamp(options.quality,10,100),resolution,{},cancelled);
}
void writeRenderedImage(QIODevice &device,const Snapshot &snapshot,const QString &format,int quality,bool proof,const std::function<bool()> &cancelled){
    writeRenderedImage(device,snapshot,ImageExportOptions{format,quality,false,{},proof},cancelled);
}
Snapshot selectedLayersExportSnapshot(const Snapshot &snapshot,const QSet<QString> &selectedIds,bool trimTransparent,const std::function<bool()> &cancelled){
    const RenderCancellationScope scope(cancelled);checkRenderCancellation();
    QSet<QString> roots=selectedIds;
    if(roots.isEmpty()&&!snapshot.activeId().isEmpty())roots.insert(snapshot.activeId());
    if(roots.isEmpty())throw std::runtime_error("Select at least one layer to export");
    // Drop redundant descendants when an ancestor group is already selected.
    QSet<QString> topRoots;
    for(const auto &id:roots){
        const auto *layer=snapshot.find(id);if(!layer)continue;
        bool ancestorSelected=false;
        auto parentId=layer->properties.value(s("parentId")).toString();
        QSet<QString> seen;
        while(!parentId.isEmpty()){
            if(seen.contains(parentId))break;seen.insert(parentId);
            if(roots.contains(parentId)){ancestorSelected=true;break;}
            const auto *parent=snapshot.find(parentId);if(!parent)break;
            parentId=parent->properties.value(s("parentId")).toString();
        }
        if(!ancestorSelected)topRoots.insert(id);
    }
    QSet<QString> included;
    for(const auto &layer:snapshot.layers){
        const Layer *current=&layer;QSet<QString> seen;
        while(current&&!topRoots.contains(current->id())){
            if(seen.contains(current->id()))break;seen.insert(current->id());
            current=snapshot.find(current->properties.value(s("parentId")).toString());
        }
        if(current)included.insert(layer.id());
    }
    QSet<QString> clippedWithBase;
    // Include clipping layers directly clipped to an included base layer.
    for(size_t i=0;i<snapshot.layers.size();++i){
        const auto &layer=snapshot.layers[i];
        if(layer.properties.value(s("clipping")).toBool()||!included.contains(layer.id()))continue;
        const auto parent=layer.properties.value(s("parentId")).toString();
        for(size_t j=i+1;j<snapshot.layers.size();++j){
            const auto &next=snapshot.layers[j];
            if(next.properties.value(s("parentId")).toString()!=parent||!next.properties.value(s("clipping")).toBool())break;
            included.insert(next.id());clippedWithBase.insert(next.id());
        }
    }
    Snapshot slice{snapshot.properties,{},snapshot.colorProfile,{}};
    for(const auto &layer:snapshot.layers){
        if(!included.contains(layer.id()))continue;
        Layer copy=layer;
        if(!included.contains(copy.properties.value(s("parentId")).toString())){
            copy.properties[s("parentId")]=QJsonValue();
            if(!clippedWithBase.contains(copy.id()))copy.properties[s("clipping")]=false;
        }
        slice.layers.push_back(std::move(copy));
    }
    if(slice.layers.empty())throw std::runtime_error("No selected layers found to export");
    slice.properties[s("activeId")]=slice.layers.back().id();
    slice.selectedLayers={slice.layers.back().id()};
    canonicalizeLayers(slice);
    if(!trimTransparent){validateMetadata(ProjectStore::metadata(slice));return slice;}
    auto pool=std::make_shared<PagePool>();
    const auto composed=renderTiled(slice,QRect({},slice.size()),pool,false,cancelled,false);
    QRect tight;
    for(int y=0;y<composed.height();y+=512)for(int x=0;x<composed.width();x+=512){
        checkRenderCancellation();
        const QRect part=QRect(x,y,512,512).intersected(QRect({},composed.size()));
        const auto tile=composed.region(part);
        for(int yy=0;yy<tile.height();++yy){
            const uchar *row=tile.constScanLine(yy);
            for(int xx=0;xx<tile.width();++xx)if(row[xx*4+3]>0){
                int last=tile.width()-1;while(last>xx&&!row[last*4+3])--last;
                tight=tight.united(QRect(x+xx,y+yy,last-xx+1,1));break;
            }
        }
    }
    if(tight.isEmpty())throw std::runtime_error("Selected layers have no visible opaque pixels");
    if(tight==QRect({},slice.size())){validateMetadata(ProjectStore::metadata(slice));return slice;}
    // Shift every layer and mask in the slice by -tight.topLeft() and shrink canvas to tight.size().
    const double dx=-double(tight.x()),dy=-double(tight.y());
    for(auto &layer:slice.layers){
        if(layer.type()!=s("group")||layer.properties.contains(s("artboard"))){
            layer.properties[s("x")]=layer.properties.value(s("x")).toDouble()+dx;
            layer.properties[s("y")]=layer.properties.value(s("y")).toDouble()+dy;
        }
        if(layer.properties.contains(s("mask"))){
            auto mask=layer.properties.value(s("mask")).toObject();
            mask[s("x")]=mask.value(s("x")).toDouble()+dx;
            mask[s("y")]=mask.value(s("y")).toDouble()+dy;
            layer.properties[s("mask")]=mask;
        }
    }
    slice.properties[s("width")]=tight.width();
    slice.properties[s("height")]=tight.height();
    validateMetadata(ProjectStore::metadata(slice));
    return slice;
}
qint64 estimateExportBytes(const QImage &previewSample,QSize targetSize,const ImageExportOptions &options){
    if(previewSample.isNull()||!targetSize.isValid())return 0;
    const auto format=options.format.toLower();
    if(format!=s("png")&&format!=s("jpeg")&&format!=s("webp"))return 0;
    QImage sample=previewSample;
    if(format==s("jpeg")){
        QImage opaque(sample.size(),QImage::Format_RGB32);opaque.fill(Qt::white);
        QPainter p(&opaque);p.drawImage(0,0,sample);sample=opaque;
    }else sample=sample.convertToFormat(QImage::Format_RGBA8888);
    QByteArray encoded;QBuffer buffer(&encoded);buffer.open(QIODevice::WriteOnly);
    if(format==s("webp")&&!supportsWebpExport())return 0;
    QImageWriter writer(&buffer,format.toLatin1());
    if(format==s("jpeg"))writer.setQuality(std::clamp(options.quality,10,100));
    else if(format==s("webp"))writer.setQuality(options.webpLossless?100:std::clamp(options.quality,10,99));
    if(!writer.write(sample)||encoded.isEmpty())return 0;
    const double samplePixels=std::max(1.,double(sample.width())*sample.height());
    const double targetPixels=std::max(1.,double(targetSize.width())*targetSize.height());
    const double ratio=targetPixels/samplePixels;
    // Larger images compress slightly better per pixel than small thumbnails.
    const double scaleFactor=ratio>1.?std::pow(ratio,format==s("png")?0.88:0.92):ratio;
    return std::max<qint64>(256,qRound64(encoded.size()*scaleFactor));
}
QString sanitizeExportFileName(QString name){
    name=name.trimmed();
    name.replace(QRegularExpression(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]+")),QStringLiteral("_"));
    name.replace(QRegularExpression(QStringLiteral("\\s+")),QStringLiteral(" "));
    while(name.endsWith(QLatin1Char('.'))||name.endsWith(QLatin1Char(' ')))name.chop(1);
    if(name.isEmpty())name=QStringLiteral("export");
    return name.left(120);
}
BatchExportResult executeBatchExport(const Snapshot &snapshot,const BatchExportPlan &plan,const std::function<void(int,int,const QString &)> &progress,const std::function<bool()> &cancelled){
    const RenderCancellationScope scope(cancelled);
    checkRenderCancellation();
    if(plan.items.empty())throw std::runtime_error("Select at least one artboard or layer to export");
    if(plan.scales.empty())throw std::runtime_error("Select at least one export scale");
    if(plan.outputDir.trimmed().isEmpty())throw std::runtime_error("Choose an output directory");
    const QString fmt=plan.format.toLower();
    if(fmt!=s("png")&&fmt!=s("jpeg")&&fmt!=s("webp"))throw std::runtime_error("Unsupported batch export format");
    if(fmt==s("webp")&&!supportsWebpExport())throw std::runtime_error("WebP export plugin is unavailable");
    QDir dir(plan.outputDir);
    if(!dir.exists()&&!dir.mkpath(s(".")))throw std::runtime_error("Cannot create output directory");
    const QString ext=fmt==s("jpeg")?s("jpg"):fmt;
    const QString safePrefix=plan.prefix.isEmpty()?QString():sanitizeExportFileName(plan.prefix);
    const QString safeSuffix=plan.suffix.isEmpty()?QString():sanitizeExportFileName(plan.suffix);
    const int total=int(plan.items.size()*plan.scales.size());
    int done=0;
    // Include existing names even on case-sensitive filesystems.
    QSet<QString> usedPaths;
    for(const auto &name:dir.entryList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot))usedPaths.insert(dir.filePath(name).toLower());
    BatchExportResult result;
    const auto formatScaleTag=[&](double scale){
        if(plan.scales.size()==1&&std::abs(scale-1.)<1e-6)return QString();
        QString num=QString::number(scale,'f',2);
        while(num.endsWith(QLatin1Char('0')))num.chop(1);
        if(num.endsWith(QLatin1Char('.')))num.chop(1);
        return s("@")+num+s("x");
    };
    for(const auto &item:plan.items){
        checkRenderCancellation();
        Snapshot itemSnap=item.isArtboard
            ?artboardProject(snapshot,item.id)
            :selectedLayersExportSnapshot(snapshot,{item.id},plan.trimTransparent,cancelled);
        const QString baseName=sanitizeExportFileName(item.name);
        for(double rawScale:plan.scales){
            checkRenderCancellation();
            const double scale=std::clamp(rawScale,0.1,8.);
            const QSize baseSize=itemSnap.size();
            const int limit=fmt==s("webp")?16383:16384;
            const double actualScale=std::min(scale,double(limit)/std::max(baseSize.width(),baseSize.height()));
            const QSize targetSize(std::max(1,qRound(baseSize.width()*actualScale)),std::max(1,qRound(baseSize.height()*actualScale)));
            const QString scaleTag=actualScale<scale?QStringLiteral("@%1x%2px").arg(targetSize.width()).arg(targetSize.height()):formatScaleTag(scale);
            QString stem=safePrefix+baseName+safeSuffix+scaleTag;
            QString fileName=stem+s(".")+ext;
            QString fullPath=dir.filePath(fileName);
            int dup=2;
            while(usedPaths.contains(fullPath.toLower())||QFileInfo::exists(fullPath)){
                fileName=stem+s("-")+QString::number(dup++)+s(".")+ext;
                fullPath=dir.filePath(fileName);
            }
            usedPaths.insert(fullPath.toLower());
            if(progress)progress(done,total,fileName);
            ImageExportOptions opts;
            opts.format=fmt;
            opts.quality=std::clamp(plan.quality,10,100);
            opts.webpLossless=plan.webpLossless;
            opts.targetSize=targetSize;
            opts.proof=true;
            // Publish the completed sibling only if the destination is still free.
            QTemporaryFile file(dir.filePath(s(".prism-export-XXXXXX")));
            if(!file.open())throw std::runtime_error("Cannot open batch export file");
            writeRenderedImage(file,itemSnap,opts,cancelled);
            if(!file.flush())throw std::runtime_error("Cannot flush batch export file");
            file.close();
            for(;;){
                if(cancelled&&cancelled())throw std::runtime_error("Export cancelled");
                if(file.rename(fullPath)){file.setAutoRemove(false);break;}
                if(!QFileInfo::exists(fullPath))throw std::runtime_error("Cannot publish batch export file");
                do{
                    fileName=stem+s("-")+QString::number(dup++)+s(".")+ext;
                    fullPath=dir.filePath(fileName);
                }while(usedPaths.contains(fullPath.toLower())||QFileInfo::exists(fullPath));
                usedPaths.insert(fullPath.toLower());
            }
            ++done;
            result.exportedFiles=done;
            result.writtenPaths.append(fullPath);
            if(progress)progress(done,total,fileName);
        }
    }
    return result;
}
}
