#pragma once
#include "document.h"
#include "platform/cloud-ai.h"
namespace compositor {
CloudAiRequest prepareCloudAiRequest(const QString &prompt,QSize size,const Layer *source,const std::function<bool()> &cancelled={});
void attachCloudAiExtraReferences(CloudAiRequest &request,const Snapshot &snapshot,const QStringList &layerIds,const std::function<bool()> &cancelled={});
struct CloudAiOutpaintMargins {
    int left=0,top=0,right=0,bottom=0;
    bool empty()const{return left<=0&&top<=0&&right<=0&&bottom<=0;}
};
struct CloudAiEdit {
    CloudAiRequest request;
    QRect sourceRect,contentRect;
    QSize paddedSize;
    QImage selectionAlpha;
    CloudAiOutpaintMargins outpaintMargins;
    QSize expandedSize;
};
QRect cloudAiEditRect(const Layer &source,const Selection *selection=nullptr);
QSize cloudAiOutpaintSize(const Layer &source,CloudAiOutpaintMargins margins);
CloudAiEdit prepareCloudAiEdit(const QString &prompt,QSize size,const Layer &source,const Selection *selection=nullptr,const std::function<bool()> &cancelled={});
TiledImage completeCloudAiEdit(const Layer &source,const CloudAiEdit &edit,const TiledImage &generated,const std::function<bool()> &cancelled={});
CloudAiEdit prepareCloudAiOutpaint(const QString &prompt,QSize size,const Layer &source,CloudAiOutpaintMargins margins,const std::function<bool()> &cancelled={});
TiledImage completeCloudAiOutpaint(const Layer &source,const CloudAiEdit &edit,const TiledImage &generated,const std::function<bool()> &cancelled={});
TiledImage decodeCloudAiImage(const QByteArray &bytes,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
// Inserts immediately above sourceId, or the captured activeId for text generation.
// Applies to the current document, never replaces it with the captured snapshot.
QString insertCloudAiLayer(Document &document,const Snapshot &source,quint64 revision,const QString &sourceId,TiledImage pixels);
QString insertCloudAiOutpaintLayer(Document &document,const Snapshot &source,quint64 revision,const QString &sourceId,TiledImage pixels,CloudAiOutpaintMargins margins,bool expandCanvas);
}
