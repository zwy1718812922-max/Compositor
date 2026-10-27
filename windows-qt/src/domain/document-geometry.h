#pragma once
#include "document.h"

namespace compositor {
Snapshot resizeCanvas(Snapshot snapshot,QSize size,QPointF anchor={.5,.5});
Snapshot cropCanvas(Snapshot snapshot,QRect rectangle);
}
