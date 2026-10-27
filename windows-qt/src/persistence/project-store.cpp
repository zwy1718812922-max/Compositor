#include "project-store.h"
#include "interop/png-stream.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QMutex>
#include <QMutexLocker>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QtEndian>
#include <algorithm>
#include <stdexcept>

namespace compositor {
static QString s(const char *v) { return QString::fromLatin1(v); }
static void require(bool v, const char *message) { if (!v) throw std::runtime_error(message); }
struct WriteTicket::State{QMutex mutex;quint64 serial=0;};
WriteTicket ProjectStore::beginWrite(const QString &path){static QMutex registryMutex;static QHash<QString,std::weak_ptr<WriteTicket::State>> registry;QMutexLocker guard(&registryMutex);const QFileInfo file(path);auto key=file.canonicalFilePath();if(key.isEmpty())key=QDir::cleanPath(file.absoluteFilePath());
#ifdef Q_OS_WIN
    key=key.toCaseFolded();
#endif
    auto state=registry.value(key).lock();if(!state){state=std::make_shared<WriteTicket::State>();registry[key]=state;}WriteTicket ticket;ticket.state_=state;{QMutexLocker lock(&state->mutex);ticket.serial_=++state->serial;}for(auto it=registry.begin();it!=registry.end();)if(it.value().expired())it=registry.erase(it);else ++it;return ticket;
}
bool WriteTicket::current()const{if(!state_)return false;QMutexLocker guard(&state_->mutex);return state_->serial==serial_;}
bool WriteTicket::commit(QSaveFile &file)const{require(bool(state_),"Invalid output write ticket");QMutexLocker guard(&state_->mutex);require(state_->serial==serial_,"Save superseded by a newer request");return file.commit();}
static QByteArray digest(QIODevice &file, qint64 offset, qint64 length) {
    require(file.seek(offset), "Seek failed"); QCryptographicHash hash(QCryptographicHash::Sha256);
    while (length) {
        const auto bytes = file.read(std::min<qint64>(length, 1024 * 1024));
        require(!bytes.isEmpty(), "Truncated asset"); hash.addData(bytes); length -= bytes.size();
    } return hash.result();
}
QJsonObject ProjectStore::metadata(const Snapshot &snapshot) {
    auto result = snapshot.properties; QJsonArray layers;
    for (const auto &layer : snapshot.layers) layers.append(layer.properties);
    result[s("layers")] = layers; return result;
}
static TiledImage decode(QByteArray bytes, QSize size, const std::shared_ptr<PagePool> &pool) {
    QBuffer buffer(&bytes); buffer.open(QIODevice::ReadOnly);
    validatePng(buffer, 0, bytes.size(), size); buffer.seek(0);
    QImageReader reader(&buffer, "png"); reader.setAllocationLimit(1100);
    auto image = reader.read(); require(!image.isNull() && image.size() == size, "PNG decoding failed");
    return TiledImage::fromImage(image, pool);
}
Snapshot ProjectStore::load(const QString &path, std::shared_ptr<PagePool> pool) {
    QFile file(path); require(file.open(QIODevice::ReadOnly), "Cannot open project");
    const bool container = file.read(8) == QByteArrayLiteral("CCOMP16\n");
    QJsonObject project; QHash<QString, QJsonObject> assets;
    if (container) {
        require(file.size() >= 56 && file.seek(file.size() - 48), "Truncated container");
        const auto footer = file.read(48); const auto length = qFromLittleEndian<quint64>(footer.constData());
        require(footer.mid(40) == QByteArrayLiteral("CCEND16\n") && length >= 2 && length <= 32 * 1024 * 1024
             && length <= quint64(file.size() - 56), "Invalid container footer");
        const qint64 start = file.size() - 48 - qint64(length); require(file.seek(start), "Invalid manifest offset");
        const auto bytes = file.read(length);
        require(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256) == footer.mid(8, 32), "Manifest SHA256 mismatch");
        QJsonParseError error; const auto manifest = QJsonDocument::fromJson(bytes, &error).object();
        require(error.error == QJsonParseError::NoError && manifest.value(s("format")) == s("com.compositor.container")
             && manifest.value(s("version")) == 1 && manifest.value(s("assets")).isArray(), "Invalid container manifest");
        project = manifest.value(s("project")).toObject(); require(project.value(s("version")) == 16, "Invalid container project version");
        std::vector<std::pair<qint64,qint64>> ranges;
        for (const auto &value : manifest.value(s("assets")).toArray()) {
            const auto entry = value.toObject(); const auto id = entry.value(s("id")).toString();
            const auto offset = entry.value(s("offset")).toDouble(-1), count = entry.value(s("length")).toDouble(-1);
            require(id.size() == 64 && QByteArray::fromHex(id.toLatin1()).size() == 32 && id == id.toLower() && !assets.contains(id)
                 && offset >= 8 && offset == qint64(offset) && count >= 45 && count == qint64(count)
                 && count <= 512LL * 1024 * 1024 && offset + count <= start, "Invalid asset index");
            const QSize size(entry.value(s("width")).toInt(), entry.value(s("height")).toInt());
            require(size.width() > 0 && size.height() > 0 && size.width() <= 16384 && size.height() <= 16384, "Invalid asset dimensions");
            ranges.emplace_back(qint64(offset), qint64(offset + count));
            validatePng(file, qint64(offset), qint64(count), size);
            require(digest(file, qint64(offset), qint64(count)).toHex() == id.toLatin1(), "Asset SHA256 mismatch");
            assets[id] = entry;
        }
        std::sort(ranges.begin(), ranges.end());
        for (size_t i = 1; i < ranges.size(); ++i) require(ranges[i - 1].second <= ranges[i].first, "Overlapping assets");
    } else {
        require(file.size() <= 1024LL * 1024 * 1024 && file.seek(0), "Legacy project exceeds workspace");
        QJsonParseError error; project = QJsonDocument::fromJson(file.readAll(), &error).object();
        require(error.error == QJsonParseError::NoError && project.value(s("version")).toInt() <= 15, "Invalid legacy JSON");
    }
    validateMetadata(project);
    Snapshot result; result.properties = project; result.properties.remove(s("layers"));
    for (const auto &value : project.value(s("layers")).toArray()) {
        Layer layer{value.toObject(), {}, {}};
        auto loadPixels = [&](QJsonObject object) -> TiledImage {
            QByteArray bytes; QSize size;
            if (object.contains(s("asset"))) {
                require(container, "Binary assets require v16"); const auto ref = object.value(s("asset")).toObject();
                const auto id = ref.value(s("id")).toString(); require(assets.contains(id), "Missing asset");
                const auto entry = assets[id]; require(ref.value(s("width")) == entry.value(s("width")) && ref.value(s("height")) == entry.value(s("height")), "Asset reference mismatch");
                file.seek(entry.value(s("offset")).toInteger()); bytes = file.read(entry.value(s("length")).toInteger());
                size = QSize(ref.value(s("width")).toInt(), ref.value(s("height")).toInt());
            } else {
                const auto data = object.value(s("data")).toString(); require(data.startsWith(s("data:image/png;base64,")), "Missing PNG data");
                bytes = QByteArray::fromBase64(data.mid(22).toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
                require(bytes.size() >= 24 && bytes.size() <= 128 * 1024 * 1024, "Legacy PNG size invalid");
                size = QSize(qFromBigEndian<quint32>(bytes.constData() + 16), qFromBigEndian<quint32>(bytes.constData() + 20));
            }
            return decode(std::move(bytes), size, pool);
        };
        if (layer.type() == s("raster") || layer.properties.value(s("textRasterCache")).toBool()) layer.pixels = loadPixels(layer.properties);
        if (layer.properties.value(s("mask")).isObject()) layer.mask = loadPixels(layer.properties.value(s("mask")).toObject());
        layer.properties.remove(s("data")); layer.properties.remove(s("asset"));
        if (layer.properties.contains(s("mask"))) {
            auto mask = layer.properties.value(s("mask")).toObject(); mask.remove(s("data")); mask.remove(s("asset")); layer.properties[s("mask")] = mask;
        }
        result.layers.push_back(std::move(layer));
    }
    result.properties[s("version")] = 16;
    if (!result.properties.contains(s("resolution"))) result.properties[s("resolution")] = 72;
    result.properties[s("colorSpace")] = s("sRGB");
    if (!result.properties.contains(s("colorMode"))) result.properties[s("colorMode")] = s("RGB");
    if(result.properties.value(s("colorMode"))==s("CMYK"))result.colorProfile=ColorProfile::create(QByteArray::fromBase64(result.properties.value(s("colorProfile")).toObject().value(s("data")).toString().toLatin1()));
    return result;
}
void ProjectStore::save(const QString &path, const Snapshot &snapshot, bool legacy, const std::function<bool()> &cancelled,const WriteTicket &requestedTicket) {
    const auto ticket=requestedTicket.valid()?requestedTicket:beginWrite(path);
    const auto stopped=[&]{return (cancelled&&cancelled())||!ticket.current();};
    auto project = metadata(snapshot); project[s("version")] = legacy ? 15 : 16; validateMetadata(project);
    QSaveFile output(path); output.setDirectWriteFallback(false); require(output.open(QIODevice::WriteOnly), "Cannot create atomic project output");
    auto write = [&](const QByteArray &bytes) { require(output.write(bytes) == bytes.size(), "Project write failed"); };
    if (!legacy) write(QByteArrayLiteral("CCOMP16\n"));
    QJsonArray index, layers; QHash<QByteArray, QJsonObject> stored;
    const auto icc = QByteArray::fromBase64(snapshot.properties.value(s("colorProfile")).toObject().value(s("data")).toString().toLatin1());
    for (const auto &layer : snapshot.layers) {
        auto props = layer.properties;
        auto store = [&](const TiledImage &pixels, QJsonObject object) {
            QTemporaryFile png; require(png.open(), "Cannot create PNG spool");
            writePng(png, pixels.size(), [&](int y) { return pixels.region(QRect(0,y,pixels.width(),1)); },
                     project.value(s("resolution")).toDouble(300), {}, stopped,1);
            require(png.size() <= (legacy ? 128LL : 512LL) * 1024 * 1024, "PNG exceeds format workspace");
            if (legacy) { png.seek(0); object[s("data")] = s("data:image/png;base64,") + QString::fromLatin1(png.readAll().toBase64()); object.remove(s("asset")); }
            else {
                const auto hash = digest(png, 0, png.size()).toHex();
                QJsonObject ref{{s("id"),QString::fromLatin1(hash)},{s("width"),pixels.width()},{s("height"),pixels.height()}};
                if (!stored.contains(hash)) {
                    auto entry = ref; entry[s("offset")] = output.pos(); entry[s("length")] = png.size(); index.append(entry); stored[hash] = entry;
                    png.seek(0); while (!png.atEnd()) { if (stopped()) throw std::runtime_error("Save cancelled"); write(png.read(1024 * 1024)); }
                }
                object[s("asset")] = ref; object.remove(s("data"));
            } return object;
        };
        if (!layer.pixels.isNull()) props = store(layer.pixels, props);
        if (!layer.mask.isNull()) props[s("mask")] = store(layer.mask, props.value(s("mask")).toObject());
        layers.append(props);
    }
    project[s("layers")] = layers; validateMetadata(project);
    if (legacy) write(QJsonDocument(project).toJson(QJsonDocument::Compact));
    else {
        const auto manifest = QJsonDocument(QJsonObject{{s("format"),s("com.compositor.container")},{s("version"),1},{s("project"),project},{s("assets"),index}}).toJson(QJsonDocument::Compact);
        require(manifest.size() <= 32 * 1024 * 1024, "Manifest exceeds workspace"); write(manifest);
        QByteArray footer(48, '\0'); qToLittleEndian(quint64(manifest.size()), footer.data());
        const auto hash = QCryptographicHash::hash(manifest,QCryptographicHash::Sha256); memcpy(footer.data() + 8, hash.constData(),32);
        memcpy(footer.data() + 40,"CCEND16\n",8); write(footer);
    }
    if (stopped()) throw std::runtime_error("Save cancelled");
    require(ticket.commit(output), "Atomic project replacement failed");
}
}
