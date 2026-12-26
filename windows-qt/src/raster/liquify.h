#pragma once
#include "selection.h"
#include "tiled-image.h"
#include <QImage>
#include <QPointF>
#include <QSize>
#include <QTransform>
#include <functional>
#include <vector>

namespace compositor {
enum class LiquifyTool { Push, Bloat, Pucker, Reconstruct };

class LiquifyField {
public:
    LiquifyField()=default;
    explicit LiquifyField(QSize fullSize,int maxGrid=256);
    bool isValid()const{return fullSize_.isValid()&&gridW_>=2&&gridH_>=2;}
    QSize fullSize()const{return fullSize_;}
    bool isModified()const{return modified_;}
    void reset();
    QByteArray serialize()const;
    void restore(const QByteArray &bytes);
    // All coordinates and radius are in full-image pixel space.
    void stroke(LiquifyTool tool,QPointF from,QPointF to,double radius,double pressure,double density=0.5);
    QImage renderPreview(const QImage &previewSource)const;
    TiledImage apply(const TiledImage &source,const Selection &selection={},const QTransform &localToDocument={},const std::function<bool()> &cancelled={})const;
private:
    QSize fullSize_;
    int gridW_=0,gridH_=0;
    double stepX_=1.,stepY_=1.;
    std::vector<float> dx_,dy_;
    bool modified_=false;
    void applyDab(LiquifyTool tool,QPointF center,QPointF delta,double radius,double pressure,double density);
    QPointF sampleOffset(double x,double y)const;
};
}
