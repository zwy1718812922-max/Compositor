#pragma once
#include <QString>
class QApplication;
namespace compositor {
// Explicit local validation mode. It never uses the normal application profile.
int runUiBenchmark(QApplication &application,const QString &planPath);
}
