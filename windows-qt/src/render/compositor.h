#pragma once
#include "domain/document.h"
#include "domain/affine.h"
#include <QPainter>
#include <QTransform>
#include <QHash>

namespace compositor {
QSizeF layerSize(const Layer &layer);
QPainter::CompositionMode blendMode(const QString &name);
struct NativeLayerSurface { QImage pixels; QRect rectangle; };
// A prepared table must belong to this exact snapshot at density 1. It is used
// only by interactive native rendering at scale 1; other calls retain normal caching.
QImage render(const Snapshot &snapshot, QRect rectangle, double scale = 1,bool proof = true,bool whiteBackground=false,bool interactive=false,QRect outputClip={},bool cacheNativeSurfaces=true,const QHash<QString,NativeLayerSurface> *preparedSurfaces=nullptr);
TiledImage renderTiled(const Snapshot &snapshot,QRect rectangle,std::shared_ptr<PagePool> pool,bool proof=true,const std::function<bool()> &cancelled={},bool whiteBackground=false);
// Exact region sampling with the same bounded effect-page cache as presentation.
QImage renderRetouchRegion(const Snapshot &snapshot,QRect rectangle);
QImage renderSampleRegion(const Snapshot &snapshot,QRect rectangle,std::shared_ptr<PagePool> pool,bool proof,const std::function<bool()> &cancelled={});
void clearEffectCache();
struct SourcePresentationStats {bool reused=false,incremental=false;double warmMs=0,composeMs=0,rawLayersMs=0,effectsMs=0,finalTilesMs=0;QRect damage;QHash<QString,QPair<TiledImage,QRect>> layerSurfaces;};
TiledImage renderPresentationSource(const Snapshot &snapshot,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={},SourcePresentationStats *stats=nullptr,const Snapshot *previous=nullptr,const TiledImage *previousPixels=nullptr,double displayDensity=1);
QByteArray presentationIdentity(const Snapshot &snapshot);
bool hasLayerEffects(const Snapshot &snapshot);
bool layerIsRendered(const Snapshot &snapshot,const Layer &layer);
qint64 renderReservation(const Snapshot &snapshot,QSize tileSize=QSize(512,512),QSize outputSize={},bool projectedEffects=false);
QPainterPath shapePath(const QJsonObject &shape);
QImage renderMask(const Layer &layer,QRect rectangle,double scale=1);
// The rectangle is relative to the layer position; pixels include mask/effects.
// Large surfaces use a cached density sufficient for the requested display scale.
NativeLayerSurface nativeLayerSurface(const Layer &layer,double minimumScale=1);
QImage renderLayerContent(const Layer &layer,QRect rectangle);
}
