#pragma once
#include "ai-process.h"

namespace compositor {
QJsonObject prepareAiInstallation(const AiConfiguration &configuration,QJsonObject job,
    const std::function<bool()> &cancelled,const std::function<void(QJsonObject)> &progress,
    const std::function<QJsonObject(const AiConfiguration &,QJsonObject)> &execute);
}
