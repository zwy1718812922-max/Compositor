#pragma once
#include "raster/tiled-image.h"
#include "platform/ai-process.h"
#include "jobs/scheduler.h"
#include <optional>
class QWidget;
namespace compositor {
std::optional<QJsonObject> editBeautyValues(QWidget *parent,const TiledImage &source,QJsonObject values,Scheduler &scheduler,const AiConfiguration &configuration);
}
