#pragma once
#include <QtGlobal>
namespace compositor {
qint64 pixelPageBudget();
void configurePixelBudget(qint64 requested);
}
