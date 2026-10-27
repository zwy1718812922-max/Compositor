#pragma once
#include <QJsonObject>

namespace compositor {
class LayerDefaults {
public:
    explicit LayerDefaults(QJsonObject values={}):values_(std::move(values)){}
    const QJsonObject &values()const{return values_;}
    void clear(){values_={};}
    bool remember(const QJsonObject &layer);
    QJsonObject apply(QJsonObject layer)const;
    QJsonObject applyMask(QJsonObject mask)const;
    QJsonObject applyCurve(QJsonObject shape)const;
    QJsonObject artboard()const;
private:
    QJsonObject values_;
};
}
