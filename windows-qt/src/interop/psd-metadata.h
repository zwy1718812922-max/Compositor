#pragma once
#include "psd-binary.h"
#include "domain/document.h"
#include <QMap>

namespace compositor::psd {
using Blocks=QMap<QByteArray,QByteArray>;
void importMetadata(Layer &layer,const Blocks &blocks,QSize canvas,double resolution,QStringList &warnings,bool &confirmation);
Blocks exportMetadata(const Layer &layer,double resolution,QStringList &warnings,QSize canvas={});
QByteArray packBlock(const std::function<void(Writer &)> &body);
}
