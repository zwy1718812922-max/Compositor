#pragma once
#include <QJsonObject>
#include <QPainterPath>
#include <QPointF>
#include <QTransform>
#include <array>
#include <vector>

namespace compositor {
using Cubic = std::array<QPointF,4>;
struct CurveParameters {std::vector<std::pair<double,double>> spans;std::vector<double> nodes;};
std::vector<Cubic> curveSegments(const QJsonObject &shape,CurveParameters *parameters=nullptr);
QPointF cubicPoint(const Cubic &segment,double t);
QPainterPath curvePath(const QJsonObject &shape);
QJsonObject curveSettings(const QString &mode,const std::vector<QPointF> &points);
void validateCurve(const QJsonObject &shape);
struct FramedCurve {QJsonObject shape;QPointF origin;};
FramedCurve frameCurve(const QJsonObject &shape);
QJsonObject rebuildCurve(const QJsonObject &shape,int count,int degree);
QJsonObject connectCurves(const QJsonObject &a,const QJsonObject &b,bool reverseA=false,bool reverseB=false,bool smooth=false);
double curveDeviation(const QJsonObject &a,const QJsonObject &b);
QJsonObject curveAsBezier(const QJsonObject &shape,const QTransform &transform={});
struct CurveHit {double distance;int insertIndex;};
CurveHit nearestCurve(const QJsonObject &shape,QPointF point,const QTransform &transform={});
}
