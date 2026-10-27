#pragma once
#include <QJsonObject>
#include <QString>
#include <functional>
namespace compositor {
struct AiConfiguration {QString root,scripts,cache;};
QJsonObject runAi(const AiConfiguration &configuration,QJsonObject job,const std::function<bool()> &cancelled={},const std::function<void(QJsonObject)> &progress={});
}
