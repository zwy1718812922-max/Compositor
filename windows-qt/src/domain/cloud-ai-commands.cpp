#include "cloud-ai-commands.h"
#include "document-geometry.h"
#include "layer-commands.h"
#include "render/compositor.h"
#include "affine.h"
#include "persistence/project-store.h"
#include <QBuffer>
#include <QImageReader>
#include <QColorSpace>
#include <QPainter>
#include <algorithm>
#include <numeric>
#include <cmath>
#include <stdexcept>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void require(bool condition,const char *message){if(!condition)throw std::runtime_error(message);}
static void checkCancelled(const std::function<bool()> &cancelled){if(cancelled&&cancelled())throw std::runtime_error("Cancelled");}
static QByteArray encodeReference(const QImage &image){QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);require(image.save(&buffer,"PNG"),"Cannot encode AI reference image");require(bytes.size()<=8*1024*1024,"AI reference exceeds 8 MiB; no automatic quality reduction was applied");return bytes;}
QRect cloudAiEditRect(const Layer &source,const Selection *selection){
    require(source.type()==s("raster")&&!source.pixels.isNull(),"Please select a raster image layer");const QRect bounds({},source.pixels.size());
    const auto transform=layerTransform(source.properties);
    if(selection){
        require(!selection->isEmpty(),"请先圈选要修改的区域。");bool invertible=false;const auto inverse=transform.inverted(&invertible);require(invertible,"Invalid layer transform");
        auto selected=inverse.mapRect(QRectF(selection->bounds())).toAlignedRect().intersected(bounds);require(!selected.isEmpty(),"选区没有覆盖当前素材，请检查选区和图层。");
        const int context=std::clamp(qRound(std::max(selected.width(),selected.height())*.08),16,128);return selected.adjusted(-context,-context,context,context).intersected(bounds);
    }
    return bounds;
}
QSize cloudAiOutpaintSize(const Layer &source,CloudAiOutpaintMargins margins){
    require(source.type()==s("raster")&&!source.pixels.isNull(),"Please select a raster image layer");
    require(margins.left>=0&&margins.top>=0&&margins.right>=0&&margins.bottom>=0,"扩图边距不能为负数。");
    require(margins.left<=2048&&margins.top<=2048&&margins.right<=2048&&margins.bottom<=2048,"单边扩图边距不能超过 2048 像素。");
    require(!margins.empty(),"请至少在一侧设置大于 0 的扩图像素。");
    const qint64 width=qint64(source.pixels.width())+margins.left+margins.right;
    const qint64 height=qint64(source.pixels.height())+margins.top+margins.bottom;
    require(width<=16384&&height<=16384&&width*height<=16777216,"扩图后的尺寸超过 1600 万像素限制，请调小扩展像素；不会自动压缩原图。");
    return QSize(int(width),int(height));
}
CloudAiEdit prepareCloudAiOutpaint(const QString &prompt,QSize size,const Layer &source,CloudAiOutpaintMargins margins,const std::function<bool()> &cancelled){
    require(size.width()>0&&size.height()>0,"Invalid AI output size");checkCancelled(cancelled);
    const QSize expanded=cloudAiOutpaintSize(source,margins);
    CloudAiEdit edit;edit.sourceRect=QRect({},source.pixels.size());edit.outpaintMargins=margins;edit.expandedSize=expanded;
    const double ratio=double(size.width())/size.height();
    const qint64 width=std::max<qint64>({16,expanded.width(),qint64(std::ceil(std::max(16,expanded.height())*ratio))});
    const qint64 height=std::max<qint64>({16,expanded.height(),qint64(std::ceil(width/ratio-1e-9))});
    require(width<=16384&&height<=16384&&width*height<=16777216,"补边后的扩图参考超过 1600 万像素，请调小扩展像素或选择更接近的输出比例；不会自动压缩原图。");
    edit.paddedSize=QSize(int(width),int(height));
    edit.contentRect=QRect(QPoint((edit.paddedSize.width()-expanded.width())/2,(edit.paddedSize.height()-expanded.height())/2),expanded);
    QImage reference(edit.paddedSize,QImage::Format_RGBA8888);require(!reference.isNull(),"Cannot allocate AI outpaint reference");reference.fill(Qt::transparent);reference.setColorSpace(QColorSpace::SRgb);
    {QPainter painter(&reference);painter.setCompositionMode(QPainter::CompositionMode_Source);painter.drawImage(edit.contentRect.topLeft()+QPoint(margins.left,margins.top),source.pixels.region(edit.sourceRect));}
    edit.request={prompt,size,encodeReference(reference),reference.size(),{}};reference=QImage();checkCancelled(cancelled);
    // Grayscale guide: white = newly expanded outer border to synthesize, black = keep original / ratio padding.
    QImage guide(edit.paddedSize,QImage::Format_RGB32);require(!guide.isNull(),"Cannot allocate AI outpaint guide");guide.fill(Qt::black);
    const QRect origInPadded(edit.contentRect.topLeft()+QPoint(margins.left,margins.top),edit.sourceRect.size());
    {QPainter painter(&guide);painter.fillRect(edit.contentRect,Qt::white);painter.fillRect(origInPadded,Qt::black);}
    edit.request.regionGuidePng=encodeReference(guide);guide=QImage();
    require(edit.request.png.size()+edit.request.regionGuidePng.size()<=8*1024*1024,"扩图参考图超过 8 MiB，请调小扩展像素或选择较小的素材；不会自动降低画质。");
    edit.request.prompt=QStringLiteral("第一张图片中已有画面的位置与内容必须完整保留，周围透明外圈是需要向外自然延展补全的扩图区域。第二张黑白图片仅说明扩图范围：白色区域需要向外自然延伸补全画面，黑色区域保持原样。不要将范围示意、黑白蒙版或边框画入结果。自然延续原图的光照、构图、透视与材质，返回完整画幅。用户要求：\n")+prompt;
    return edit;
}
TiledImage completeCloudAiOutpaint(const Layer &source,const CloudAiEdit &edit,const TiledImage &generated,const std::function<bool()> &cancelled){
    require(!generated.isNull()&&!edit.paddedSize.isEmpty()&&!edit.expandedSize.isEmpty()&&!edit.outpaintMargins.empty(),"Invalid AI outpaint result");
    const qint64 difference=std::abs(qint64(generated.width())*edit.request.size.height()-qint64(generated.height())*edit.request.size.width());
    require(difference<=std::max(edit.request.size.width(),edit.request.size.height())+std::max(generated.width(),generated.height()),"AI 返回的图片比例与请求不符，已保留原图，未改变尺寸。请调整处理要求后再试。");checkCancelled(cancelled);
    QImage output(edit.expandedSize,QImage::Format_RGBA8888);require(!output.isNull(),"Cannot allocate AI outpaint result");output.fill(Qt::transparent);
    const double sx=double(generated.width())/edit.paddedSize.width(),sy=double(generated.height())/edit.paddedSize.height();
    const QRectF outputRect(edit.contentRect.x()*sx,edit.contentRect.y()*sy,edit.contentRect.width()*sx,edit.contentRect.height()*sy);
    {QPainter painter(&output);painter.setCompositionMode(QPainter::CompositionMode_Source);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.drawImage(QRectF({},output.size()),generated.region(QRect({},generated.size())),outputRect);}
    // Restore original interior pixels byte-for-byte (straight RGBA8888) so the original artwork is 100% preserved.
    const auto &m=edit.outpaintMargins;const QRect origBounds({},source.pixels.size());
    for(int y=0;y<origBounds.height();y+=512)for(int x=0;x<origBounds.width();x+=512){
        checkCancelled(cancelled);
        const QRect tile=QRect(x,y,512,512).intersected(origBounds);
        const QImage srcTile=source.pixels.region(tile);
        for(int yy=0;yy<tile.height();++yy)std::copy_n(srcTile.constScanLine(yy),size_t(tile.width())*4,output.scanLine(m.top+tile.y()+yy)+size_t(m.left+tile.x())*4);
    }
    return TiledImage::fromImage(output,source.pixels.pool(),cancelled);
}
CloudAiEdit prepareCloudAiEdit(const QString &prompt,QSize size,const Layer &source,const Selection *selection,const std::function<bool()> &cancelled){
    require(size.width()>0&&size.height()>0,"Invalid AI output size");checkCancelled(cancelled);CloudAiEdit edit;edit.sourceRect=cloudAiEditRect(source,selection);const auto transform=layerTransform(source.properties);
    const double ratio=double(size.width())/size.height();const qint64 width=std::max<qint64>({16,edit.sourceRect.width(),qint64(std::ceil(std::max(16,edit.sourceRect.height())*ratio))}),height=std::max<qint64>({16,edit.sourceRect.height(),qint64(std::ceil(width/ratio-1e-9))});
    require(width<=16384&&height<=16384&&width*height<=16777216,"补边后的参考图超过 1600 万像素，请选择更接近素材比例的输出尺寸或缩小选区；不会自动压缩原图。");
    edit.paddedSize=QSize(int(width),int(height));edit.contentRect=QRect(QPoint((edit.paddedSize.width()-edit.sourceRect.width())/2,(edit.paddedSize.height()-edit.sourceRect.height())/2),edit.sourceRect.size());
    QImage reference(edit.paddedSize,QImage::Format_RGBA8888);require(!reference.isNull(),"Cannot allocate AI reference");reference.fill(Qt::transparent);reference.setColorSpace(QColorSpace::SRgb);
    {QPainter painter(&reference);painter.setCompositionMode(QPainter::CompositionMode_Source);painter.drawImage(edit.contentRect.topLeft(),source.pixels.region(edit.sourceRect));}
    edit.request={prompt,size,encodeReference(reference),reference.size(),{}};reference=QImage();checkCancelled(cancelled);
    if(selection){
        edit.selectionAlpha=selection->localRegion(edit.sourceRect,transform);bool hasCoverage=false;
        QImage guide(edit.paddedSize,QImage::Format_RGB32);guide.fill(Qt::black);
        for(int y=0;y<edit.selectionAlpha.height();++y){checkCancelled(cancelled);const auto *mask=edit.selectionAlpha.constScanLine(y);auto *row=reinterpret_cast<QRgb *>(guide.scanLine(y+edit.contentRect.y()));for(int x=0;x<edit.selectionAlpha.width();++x){const int alpha=mask[x*4+3];hasCoverage|=alpha!=0;row[x+edit.contentRect.x()]=qRgb(alpha,alpha,alpha);}}
        require(hasCoverage,"选区没有覆盖当前素材，请检查选区和图层。");edit.request.regionGuidePng=encodeReference(guide);
        require(edit.request.png.size()+edit.request.regionGuidePng.size()<=8*1024*1024,"参考图超过 8 MiB，请缩小选区；不会自动降低画质。");
        edit.request.prompt=QStringLiteral("第一张图片是待修改的素材，第二张黑白图片仅说明修改范围：白色区域修改，黑色区域保持，灰色是过渡边缘。不要将范围示意、黑白蒙版或标记画入结果。保持第一张图片的构图、主体位置和整体比例，返回完整的第一张图片。用户要求：\n")+prompt;
    }else edit.request.prompt=QStringLiteral("保持参考图的整体比例、构图和主体位置。参考图四周可能有用于适配比例的补边，请保留该空间布局，返回完整画幅。用户要求：\n")+prompt;
    return edit;
}
TiledImage completeCloudAiEdit(const Layer &source,const CloudAiEdit &edit,const TiledImage &generated,const std::function<bool()> &cancelled){
    require(!generated.isNull()&&!edit.paddedSize.isEmpty()&&!edit.sourceRect.isEmpty(),"Invalid AI edit result");
    const qint64 difference=std::abs(qint64(generated.width())*edit.request.size.height()-qint64(generated.height())*edit.request.size.width());
    require(difference<=std::max(edit.request.size.width(),edit.request.size.height())+std::max(generated.width(),generated.height()),"AI 返回的图片比例与请求不符，已保留原图，未改变尺寸。请调整处理要求后再试。");checkCancelled(cancelled);
    QImage patch(edit.sourceRect.size(),QImage::Format_RGBA8888);require(!patch.isNull(),"Cannot allocate AI edit result");patch.fill(Qt::transparent);
    const double sx=double(generated.width())/edit.paddedSize.width(),sy=double(generated.height())/edit.paddedSize.height();
    const QRectF outputRect(edit.contentRect.x()*sx,edit.contentRect.y()*sy,edit.contentRect.width()*sx,edit.contentRect.height()*sy);
    {QPainter painter(&patch);painter.setCompositionMode(QPainter::CompositionMode_Source);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.drawImage(QRectF({},patch.size()),generated.region(QRect({},generated.size())),outputRect);}
    if(edit.selectionAlpha.isNull()){require(edit.sourceRect==QRect({},source.pixels.size()),"Invalid full-image edit geometry");return TiledImage::fromImage(patch,source.pixels.pool(),cancelled);}
    require(edit.selectionAlpha.size()==patch.size(),"Invalid selection mask geometry");auto result=source.pixels;
    // Copy-on-write tiles and straight-alpha blending keep every unselected byte
    // intact, including hidden RGB values in transparent source pixels.
    for(int y=0;y<patch.height();y+=512)for(int x=0;x<patch.width();x+=512){
        checkCancelled(cancelled);const QRect area=QRect(x,y,512,512).intersected(QRect({},patch.size()));auto tile=source.pixels.region(area.translated(edit.sourceRect.topLeft()));bool changed=false;
        for(int yy=0;yy<area.height();++yy){auto *dest=tile.scanLine(yy);const auto *generatedRow=patch.constScanLine(y+yy)+x*4,*mask=edit.selectionAlpha.constScanLine(y+yy)+x*4;
            for(int xx=0;xx<area.width();++xx){const int coverage=mask[xx*4+3];if(!coverage)continue;changed=true;auto *d=dest+xx*4;const auto *g=generatedRow+xx*4;
                if(coverage==255){std::copy_n(g,4,d);continue;}const int oldWeight=d[3]*(255-coverage),newWeight=g[3]*coverage,total=oldWeight+newWeight;
                for(int channel=0;channel<3;++channel)d[channel]=uchar(total?(int(d[channel])*oldWeight+int(g[channel])*newWeight+total/2)/total:0);d[3]=uchar((total+127)/255);
            }
        }if(changed)result.replaceRegion(area.topLeft()+edit.sourceRect.topLeft(),tile,cancelled);
    }return result;
}
CloudAiRequest prepareCloudAiRequest(const QString &prompt,QSize size,const Layer *source,const std::function<bool()> &cancelled){
    CloudAiRequest request{prompt,size,{},{}};if(!source)return request;
    require(source->type()==s("raster")&&!source->pixels.isNull(),"Please select a raster image layer");
    require(qint64(source->pixels.width())*source->pixels.height()<=16777216,"AI reference exceeds 16 MP; no automatic quality reduction was applied");
    if(cancelled&&cancelled())throw std::runtime_error("Cancelled");
    auto image=source->pixels.region(QRect({},source->pixels.size()));image.setColorSpace(QColorSpace::SRgb);QBuffer buffer(&request.png);buffer.open(QIODevice::WriteOnly);require(image.save(&buffer,"PNG"),"Cannot encode AI reference image");
    require(request.png.size()<=8*1024*1024,"AI reference PNG exceeds 8 MiB; no automatic quality reduction was applied");request.inputSize=image.size();return request;
}
void attachCloudAiExtraReferences(CloudAiRequest &request,const Snapshot &snapshot,const QStringList &layerIds,const std::function<bool()> &cancelled){
    if(layerIds.isEmpty())return;
    require(layerIds.size()<=2,"最多同时选择 2 个参考图层。");
    qint64 totalBytes=request.png.size()+request.regionGuidePng.size();
    for(const auto &id:layerIds){
        checkCancelled(cancelled);
        const auto *layer=snapshot.find(id);
        require(layer&&layer->type()==s("raster")&&!layer->pixels.isNull()&&layerVisible(snapshot,*layer),"参考图层必须是可见的普通图像图层。");
        require(qint64(layer->pixels.width())*layer->pixels.height()<=16777216,"参考图层超过 1600 万像素限制；不会自动缩小。");
        // Send the isolated, visible image. Keep ancestor masks, never include sibling content.
        Snapshot isolated=snapshot;
        QSet<QString> keep;
        for(const Layer *p=layer;p;p=snapshot.find(p->properties.value(s("parentId")).toString())){
            require(!keep.contains(p->id())&&!p->properties.value(s("clipping")).toBool(),"剪贴图层请先合并可见内容为独立参考图。");
            keep.insert(p->id());
        }
        std::erase_if(isolated.layers,[&](const Layer &item){return !keep.contains(item.id());});
        isolated.properties[s("activeId")]=id;
        isolated.selectedLayers={id};
        for(auto &item:isolated.layers){
            item.properties[s("stylesEnabled")]=false;
            auto board=item.properties.value(s("artboard")).toObject();
            if(!board.isEmpty()){board[s("background")]=s("transparent");item.properties[s("artboard")]=board;}
        }
        const auto bounds=layerTransform(layer->properties).mapRect(QRectF({},layer->pixels.size())).toAlignedRect().intersected(QRect({},snapshot.size()));
        require(!bounds.isEmpty()&&qint64(bounds.width())*bounds.height()<=16777216,"参考图层超出画布或尺寸限制。");
        auto image=render(isolated,bounds,1,false,false,false).convertToFormat(QImage::Format_RGBA8888);
        require(!image.isNull(),"无法生成参考图。");
        for(int y=0;y<image.height();++y){
            checkCancelled(cancelled);
            auto *row=image.scanLine(y);
            for(int x=0;x<image.width();++x)if(!row[x*4+3])row[x*4]=row[x*4+1]=row[x*4+2]=0;
        }
        image.setColorSpace(QColorSpace::SRgb);
        auto bytes=encodeReference(image);
        totalBytes+=bytes.size();
        require(totalBytes<=16*1024*1024,"参考图总大小超过 16 MiB，请减少参考图或选择较小的图层；不会自动降低画质。");
        request.extraReferencePngs.push_back(std::move(bytes));
    }
    const int count=int(request.extraReferencePngs.size());
    if(request.png.isEmpty())request.prompt=QStringLiteral("附带的 %1 张图片是风格、色调或元素参考图，请融合参考图特点完成生成。用户要求：\n").arg(count)+request.prompt;
    else request.prompt=QStringLiteral("第一张图片是主素材图，后续附带的 %1 张图片是额外风格/元素参考图；保持主素材的构图和比例并融合参考图特点。用户要求：\n").arg(count)+request.prompt;
}
TiledImage decodeCloudAiImage(const QByteArray &bytes,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled){
    require(!bytes.isEmpty()&&bytes.size()<=32*1024*1024,"Invalid AI image size");QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);const auto format=reader.format();require(format==QByteArray("png")||format==QByteArray("jpeg")||format==QByteArray("webp"),"Unsupported AI image format");const auto size=reader.size();require(size.isValid()&&size.width()<=16384&&size.height()<=16384&&qint64(size.width())*size.height()<=16777216,"AI output exceeds 16 MP");
    auto image=reader.read();require(!image.isNull()&&image.size()==size,"Cannot decode AI output");if(image.colorSpace().isValid()&&image.colorSpace()!=QColorSpace(QColorSpace::SRgb))image.convertToColorSpace(QColorSpace::SRgb);return TiledImage::fromImage(image,std::move(pool),cancelled);
}
QString insertCloudAiLayer(Document &document,const Snapshot &source,quint64 revision,const QString &sourceId,TiledImage pixels){
    require(!document.inTransaction(),"Finish the current canvas operation first");require(!pixels.isNull(),"AI output is empty");
    const auto *original=sourceId.isEmpty()?nullptr:source.find(sourceId);require(sourceId.isEmpty()||original,"AI source is missing");
    const auto anchorId=sourceId.isEmpty()?source.activeId():sourceId;
    require(document.snapshot().find(anchorId),"原图层已删除，生成结果已保留，可作为新工程打开。");
    const bool stale=original&&document.visualRevision()!=revision;Layer result{baseLayer(s("raster"),QStringLiteral("AI 生成")),std::move(pixels),{}};
    if(original){const auto id=result.id();result.properties=original->properties;result.properties[s("id")]=id;result.properties[s("name")]=(QStringLiteral("AI · ")+original->properties.value(s("name")).toString()+(stale?QStringLiteral("（基于先前版本）"):QString())).left(200);result.properties[s("locked")]=false;result.properties.remove(s("smartObject"));result.mask=original->mask;
        for(auto it=original->attachments.cbegin();it!=original->attachments.cend();++it)if(it.key()!=s("smartSource"))result.attachments[it.key()]=it.value();
        for(auto it=original->attachmentStorage.cbegin();it!=original->attachmentStorage.cend();++it)if(it.key()!=s("smartSource"))result.attachmentStorage[it.key()]=it.value();
        require(result.pixels.size()==original->pixels.size(),"改图结果尺寸异常，已保留原图。");
        if(stale){result.properties[s("visible")]=false;result.properties[s("clipping")]=false;}
    }else{result.properties[s("x")]=(source.size().width()-result.pixels.width())/2.;result.properties[s("y")]=(source.size().height()-result.pixels.height())/2.;}
    const auto id=result.id();document.edit(QStringLiteral("AI 新图层"),[&](Snapshot &state){
        auto *anchor=state.find(anchorId);require(anchor,"原图层已删除，生成结果已保留，可作为新工程打开。");
        if(original&&!stale){require(!layerLocked(state,*anchor),"AI source is no longer editable");anchor->properties[s("visible")]=false;}
        const auto parent=anchor->properties.value(s("parentId")).toString();if(parent.isEmpty())result.properties.remove(s("parentId"));else result.properties[s("parentId")]=parent;
        const auto where=std::find_if(state.layers.begin(),state.layers.end(),[&](const Layer &l){return l.id()==anchorId;})+1;
        state.layers.insert(where,result);state.properties[s("activeId")]=id;state.selectedLayers={id};canonicalizeLayers(state);validateMetadata(ProjectStore::metadata(state));
    });return id;
}
QString insertCloudAiOutpaintLayer(Document &document,const Snapshot &source,quint64 revision,const QString &sourceId,TiledImage pixels,CloudAiOutpaintMargins margins,bool expandCanvas){
    require(!document.inTransaction(),"Finish the current canvas operation first");require(!pixels.isNull(),"AI output is empty");
    require(!sourceId.isEmpty()&&!margins.empty(),"Invalid AI outpaint parameters");
    const auto *original=source.find(sourceId);require(original,"AI source is missing");
    const QSize expectedSize=cloudAiOutpaintSize(*original,margins);
    require(pixels.size()==expectedSize,"扩图结果尺寸异常，已保留原图。");
    require(document.snapshot().find(sourceId),"原图层已删除，生成结果已保留，可作为新工程打开。");
    const bool stale=document.visualRevision()!=revision;
    Layer result{baseLayer(s("raster"),QStringLiteral("AI 扩图")),std::move(pixels),{}};
    const auto id=result.id();
    result.properties=original->properties;result.properties[s("id")]=id;
    result.properties[s("name")]=(QStringLiteral("AI 扩图 · ")+original->properties.value(s("name")).toString()+(stale?QStringLiteral("（基于先前版本）"):QString())).left(200);
    result.properties[s("locked")]=false;result.properties.remove(s("smartObject"));result.mask=original->mask;
    for(auto it=original->attachments.cbegin();it!=original->attachments.cend();++it)if(it.key()!=s("smartSource"))result.attachments[it.key()]=it.value();
    for(auto it=original->attachmentStorage.cbegin();it!=original->attachmentStorage.cend();++it)if(it.key()!=s("smartSource"))result.attachmentStorage[it.key()]=it.value();
    // Shift local origin by (-left, -top) in original's local space so interior pixels align exactly with original.
    const QPointF shiftedOrigin=layerTransform(original->properties).map(QPointF(-margins.left,-margins.top));
    require(std::isfinite(shiftedOrigin.x())&&std::isfinite(shiftedOrigin.y())&&std::abs(shiftedOrigin.x())<=100000&&std::abs(shiftedOrigin.y())<=100000,"扩图后图层坐标超出可编辑范围。");
    result.properties[s("x")]=shiftedOrigin.x();result.properties[s("y")]=shiftedOrigin.y();
    if(stale){result.properties[s("visible")]=false;result.properties[s("clipping")]=false;}
    document.edit(QStringLiteral("AI 智能扩图"),[&](Snapshot &state){
        auto *anchor=state.find(sourceId);require(anchor,"原图层已删除，生成结果已保留，可作为新工程打开。");
        if(!stale){require(!layerLocked(state,*anchor),"AI source is no longer editable");anchor->properties[s("visible")]=false;}
        const auto parent=anchor->properties.value(s("parentId")).toString();if(parent.isEmpty())result.properties.remove(s("parentId"));else result.properties[s("parentId")]=parent;
        const auto where=std::find_if(state.layers.begin(),state.layers.end(),[&](const Layer &l){return l.id()==sourceId;})+1;
        state.layers.insert(where,result);state.properties[s("activeId")]=id;state.selectedLayers={id};
        if(expandCanvas&&!stale){
            const QRectF expandedWorld=layerTransform(result.properties).mapRect(QRectF({},QSizeF(result.pixels.size())));
            const QRect currentCanvas({},state.size());
            const QRect needed=currentCanvas.united(expandedWorld.toAlignedRect());
            if(needed!=currentCanvas)state=cropCanvas(std::move(state),needed);
        }
        canonicalizeLayers(state);validateMetadata(ProjectStore::metadata(state));
    });
    return id;
}
}
