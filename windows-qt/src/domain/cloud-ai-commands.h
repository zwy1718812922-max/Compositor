#pragma once
#include "document.h"
#include "platform/cloud-ai.h"
namespace compositor {
CloudAiRequest prepareCloudAiRequest(const QString &prompt,QSize size,const Layer *source,const std::function<bool()> &cancelled={});
struct CloudAiEdit {
    CloudAiRequest request;
    QRect sourceRect,contentRect;
    QSize paddedSize;
    QImage selectionAlpha;
};
QRect cloudAiEditRect(const Layer &source,const Selection *selection=nullptr);
CloudAiEdit prepareCloudAiEdit(const QString &prompt,QSize size,const Layer &source,const Selection *selection=nullptr,const std::function<bool()> &cancelled={});
TiledImage completeCloudAiEdit(const Layer &source,const CloudAiEdit &edit,const TiledImage &generated,const std::function<bool()> &cancelled={});
TiledImage decodeCloudAiImage(const QByteArray &bytes,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
// Inserts immediately above sourceId, or the captured activeId for text generation.
// Applies to the current document, never replaces it with the captured snapshot.
QString insertCloudAiLayer(Document &document,const Snapshot &source,quint64 revision,const QString &sourceId,TiledImage pixels);
}
