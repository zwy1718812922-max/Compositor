#pragma once
#include "platform/ai-process.h"
#include "jobs/scheduler.h"
class QWidget;
namespace compositor {
void prepareAiComponents(QWidget *parent,Scheduler &scheduler,const AiConfiguration &configuration,bool beauty);
}
