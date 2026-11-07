#pragma once
#include "document.h"
#include <QTransform>
namespace compositor {
QTransform layerTransform(const QJsonObject &properties);
QJsonObject decomposeTransform(const QTransform &transform);
bool transformProperty(const QString &key);
void transformLayerProperties(Layer &layer,const QJsonObject &values);
void translateSelection(Snapshot &snapshot,QPointF delta,bool maskOnly=false);
// Own an immutable, validated gesture baseline. Each result changes only the
// selected transforms; unchanged project metadata needs no per-event validation.
class TranslationPlan {
public:
    explicit TranslationPlan(Snapshot baseline,bool maskOnly=false);
    Snapshot translated(QPointF delta)const;
private:
    Snapshot baseline_;
    std::vector<size_t> moving_;
    bool maskOnly_=false;
};
}
