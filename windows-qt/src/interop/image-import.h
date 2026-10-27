#pragma once
#include "domain/document.h"
#include <QImage>
#include <functional>

namespace compositor {
struct ImageSource {QString path,name;QImage image;QSize expectedSize;};
qint64 imageImportReservation(const std::vector<ImageSource> &sources);
Snapshot importImages(Snapshot snapshot,const std::vector<ImageSource> &sources,std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled={});
}
