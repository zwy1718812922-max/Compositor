#pragma once
#include <QImage>
#include <QIODevice>
#include <functional>

namespace compositor {
quint32 crc32Bytes(QByteArrayView bytes, quint32 previous = 0);
void validatePng(QIODevice &device, qint64 offset, qint64 length, QSize expected,const std::function<bool()> &cancelled={});
void writePng(QIODevice &device, QSize size, const std::function<QImage(int)> &row,
              double resolution = 300, const QByteArray &icc = {}, const std::function<bool()> &cancelled = {},int compression = 6);
}
