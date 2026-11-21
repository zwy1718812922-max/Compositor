#include "png-stream.h"
#include <QtEndian>
#include <array>
#include <cmath>
#include <stdexcept>
#include <zlib.h>

namespace compositor {
static void require(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
static QByteArray be32(quint32 value) {
    QByteArray bytes(4, '\0'); qToBigEndian(value, bytes.data()); return bytes;
}
quint32 crc32Bytes(QByteArrayView bytes, quint32 previous) {
    static const auto table = [] {
        std::array<quint32, 256> values{};
        for (quint32 i = 0; i < 256; ++i) {
            auto c = i; for (int bit = 0; bit < 8; ++bit) c = c & 1 ? 0xedb88320U ^ (c >> 1) : c >> 1;
            values[i] = c;
        } return values;
    }();
    auto c = previous ^ 0xffffffffU;
    for (const auto byte : bytes) c = table[(c ^ quint8(byte)) & 255] ^ (c >> 8);
    return c ^ 0xffffffffU;
}
static void write(QIODevice &device, QByteArrayView bytes) {
    qsizetype at = 0;
    while (at < bytes.size()) {
        const auto count = device.write(bytes.data() + at, bytes.size() - at);
        require(count > 0, "PNG write failed"); at += count;
    }
}
static void chunk(QIODevice &device, const QByteArray &type, const QByteArray &bytes) {
    write(device, be32(quint32(bytes.size()))); write(device, type); write(device, bytes);
    write(device, be32(crc32Bytes(bytes, crc32Bytes(type))));
}
void writePng(QIODevice &device, QSize size, const std::function<QImage(int)> &row,
              double resolution, const QByteArray &icc, const std::function<bool()> &cancelled,int compression) {
    require(size.width() > 0 && size.height() > 0 && size.width() <= 16384 && size.height() <= 16384 && std::isfinite(resolution) && resolution >= 1 && resolution <= 9600, "Invalid PNG size");
    write(device, QByteArray::fromHex("89504e470d0a1a0a"));
    chunk(device, QByteArrayLiteral("IHDR"), be32(size.width()) + be32(size.height()) + QByteArray::fromHex("0806000000"));
    const auto perMeter = quint32(qRound(resolution / .0254));
    chunk(device, QByteArrayLiteral("pHYs"), be32(perMeter) + be32(perMeter) + QByteArray(1, '\1'));
    if (!icc.isEmpty()) {
        const auto compressed = qCompress(icc, 6).mid(4);
        chunk(device, QByteArrayLiteral("iCCP"), QByteArrayLiteral("Compositor") + QByteArray(2, '\0') + compressed);
    }
    require(compression>=0&&compression<=9,"Invalid PNG compression level");
    struct Deflater {z_stream stream{};~Deflater(){if(stream.state)deflateEnd(&stream);}} deflater;
    require(deflateInit(&deflater.stream,compression)==Z_OK,"Cannot create PNG deflater");
    QByteArray compressed(64*1024,'\0');
    auto encode=[&](QByteArrayView raw,int mode){auto &stream=deflater.stream;stream.next_in=reinterpret_cast<Bytef *>(const_cast<char *>(raw.data()));stream.avail_in=uInt(raw.size());int status;
        do{stream.next_out=reinterpret_cast<Bytef *>(compressed.data());stream.avail_out=uInt(compressed.size());status=deflate(&stream,mode);if(status==Z_BUF_ERROR&&mode==Z_NO_FLUSH&&stream.avail_in==0)break;require(status==Z_OK||status==Z_STREAM_END,"PNG compression failed");const auto count=compressed.size()-stream.avail_out;if(count)chunk(device,QByteArrayLiteral("IDAT"),compressed.first(count));}while(stream.avail_in||stream.avail_out==0||(mode==Z_FINISH&&status!=Z_STREAM_END));};
    for (int y = 0; y < size.height(); ++y) {
        if (cancelled && cancelled()) throw std::runtime_error("PNG export cancelled");
        const auto image = row(y).convertToFormat(QImage::Format_RGBA8888);
        require(image.width() == size.width() && image.height() == 1, "PNG row provider size mismatch");
        QByteArray raw(1, '\0'); raw.append(reinterpret_cast<const char *>(image.constBits()), size.width() * 4);
        encode(raw,Z_NO_FLUSH);
    }
    encode({},Z_FINISH);
    chunk(device, QByteArrayLiteral("IEND"), {});
}
void validatePng(QIODevice &device, qint64 offset, qint64 length, QSize expected,const std::function<bool()> &cancelled) {
    const auto check=[&]{if(cancelled&&cancelled())throw std::runtime_error("PNG validation canceled");};check();
    require(length >= 45 && length <= 512LL * 1024 * 1024 && offset >= 0 && device.seek(offset), "Invalid PNG range");
    require(device.read(8) == QByteArray::fromHex("89504e470d0a1a0a"), "Invalid PNG signature");
    qint64 consumed = 8;
    bool header = false, data = false, ended = false;
    while (consumed < length) {
        check();
        require(length - consumed >= 12, "PNG chunk header truncated");
        const auto bytes = device.read(8); require(bytes.size() == 8, "PNG chunk truncated");
        const auto count = qFromBigEndian<quint32>(bytes.constData()); const auto type = bytes.mid(4, 4);
        require(count <= quint64(length - consumed - 12), "PNG chunk out of bounds");
        if (!header) {
            require(type == QByteArrayLiteral("IHDR") && count == 13, "PNG header missing");
        } else require(type != QByteArrayLiteral("IHDR"), "Duplicate PNG header");
        quint32 crc = crc32Bytes(type); qint64 remaining = count; QByteArray first;
        while (remaining) {
            check();
            const auto part = device.read(std::min<qint64>(remaining, 1024 * 1024));
            require(!part.isEmpty(), "PNG data truncated"); if (!header) first += part;
            crc = crc32Bytes(part, crc); remaining -= part.size();
        }
        const auto checksum = device.read(4);
        require(checksum.size() == 4 && qFromBigEndian<quint32>(checksum.constData()) == crc, "PNG CRC mismatch");
        if (!header) {
            require(qFromBigEndian<quint32>(first.constData()) == quint32(expected.width())
                 && qFromBigEndian<quint32>(first.constData() + 4) == quint32(expected.height()), "PNG dimensions mismatch");
            header = true;
        }
        if (type == QByteArrayLiteral("IDAT")) data = true;
        consumed += count + 12;
        if (type == QByteArrayLiteral("IEND")) { require(count == 0 && data && consumed == length, "Invalid PNG end"); ended = true; break; }
    }
    require(ended && consumed == length, "PNG incomplete");
}
}
