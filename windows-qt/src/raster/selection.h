#pragma once
#include "tiled-image.h"
#include <QPainterPath>
#include <QJsonObject>
#include <functional>
#include <QMetaType>

namespace compositor {
// Session selection. Rectangles and their boolean combinations stay vector;
// sampled alpha uses the same bounded, copy-on-write pages as image pixels.
class Selection {
public:
    Selection()=default;
    Selection(QRect rectangle);
    Selection(int x,int y,int width,int height):Selection(QRect(x,y,width,height)){}
    static Selection fromPath(const QPainterPath &path);
    static Selection fromAlpha(TiledImage pixels,QPoint origin={});
    bool isEmpty()const{return bounds_.isEmpty();}
    std::shared_ptr<const char> identity()const{return identity_;}
    bool sampled()const{return !pixels_.isNull();}
    QRect bounds()const{return bounds_;}
    QImage region(QRect documentRect)const;
    QImage localRegion(QRect rectangle,const QTransform &localToDocument)const;
    QPainterPath path(QRect documentRect={})const;
    QPainterPath outline(QRect documentRect={})const;
    Selection combined(const Selection &other,const QString &mode,QSize documentSize,std::shared_ptr<PagePool> pool)const;
private:
    std::shared_ptr<const char> identity_=std::make_shared<const char>(0);
    QRect bounds_;
    QPainterPath vector_;
    TiledImage pixels_;
};
struct ColorRangeOptions {
    QString preset=QStringLiteral("sampled"); // sampled, highlights, midtones, shadows, reds, yellows, greens, cyans, blues, magentas
    std::vector<QColor> samples;
    int fuzziness=45;
    bool invert=false;
};
struct RefineEdgeOptions {
    int smooth=0;
    double feather=0.;
    int contrast=0;
    int shiftEdge=0;
    bool decontaminate=false;
    int decontaminateAmount=60;
    QString outputMode=QStringLiteral("selection"); // selection, mask, newLayer
};
QByteArray colorSelection(const QImage &source,const std::vector<QPointF> &seeds,int tolerance,bool contiguous,const std::function<bool()> &cancelled={});
QByteArray colorRangeMask(const QImage &source,const ColorRangeOptions &options,const std::function<bool()> &cancelled={});
TiledImage scaleSelectionAlpha(const QByteArray &alpha,QSize sourceSize,QSize targetSize,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
Selection modifySelectionMask(const Selection &input,QSize documentSize,const QString &operation,int radius,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
QImage refineMaskAlpha(const QImage &maskInput,const RefineEdgeOptions &options,const std::function<bool()> &cancelled={});
Selection refineSelectionMask(const Selection &input,QSize documentSize,const RefineEdgeOptions &options,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
QImage decontaminateEdgePixels(const QImage &source,const QImage &maskInput,int amount,const std::function<bool()> &cancelled={});
QJsonObject encodeSavedSelection(const QString &name,const Selection &selection);
Selection decodeSavedSelection(const QJsonObject &entry,std::shared_ptr<PagePool> pool);
}
Q_DECLARE_METATYPE(compositor::Selection)
