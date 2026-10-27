#pragma once
#include "document.h"
#include "raster/selection.h"
#include "platform/ai-process.h"
namespace compositor {
QString aiImageData(const TiledImage &pixels,const std::function<bool()> &cancelled={});
TiledImage refinedSubjectMask(const Snapshot &source,const QString &layerId,const QImage &mask,double feather,int edge,bool combine,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
Snapshot applySubjectMask(Snapshot source,const QString &layerId,TiledImage mask);
Selection subjectSelection(const Snapshot &source,const QString &layerId,const TiledImage &mask,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
}
