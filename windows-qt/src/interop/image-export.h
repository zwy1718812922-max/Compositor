#pragma once
#include "domain/document.h"
#include <QIODevice>

namespace compositor {
QImage renderImageExportStrip(const Snapshot &snapshot,QRect rectangle,bool proof,bool white=false);
void writeRenderedImage(QIODevice &device,const Snapshot &snapshot,const QString &format,int quality=92,bool proof=true,const std::function<bool()> &cancelled={});
}
