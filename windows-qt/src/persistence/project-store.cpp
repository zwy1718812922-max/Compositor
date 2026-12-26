#include "project-store.h"
#include "project-cache.h"
#include "interop/png-stream.h"
#include "interop/png-reader.h"
#include <QBuffer>
#include <QCache>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QDir>
#include <QMutex>
#include <QMutexLocker>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QtEndian>
#include <algorithm>
#include <future>
#include <utility>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <bcrypt.h>
#endif
#include <deque>
#include <thread>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v) { return QString::fromLatin1(v); }
static QByteArray assetDigest(const QByteArray &bytes){
#ifdef Q_OS_WIN
    // Use the operating system's optimized SHA-256 implementation on large buffers.
    QByteArray result(32,Qt::Uninitialized);
    if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
                  reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.constData())),ULONG(bytes.size()),
                  reinterpret_cast<PUCHAR>(result.data()),32)==0)return result;
#endif
    return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);
}
static void require(bool v, const char *message) { if (!v) throw std::runtime_error(message); }
static thread_local std::shared_ptr<std::atomic_int> currentProgress;
ProjectStore::Progress::Progress(std::shared_ptr<std::atomic_int> percent)
    :previous(std::exchange(currentProgress,std::move(percent))){}
ProjectStore::Progress::~Progress(){currentProgress=std::move(previous);}
static void report(int value){if(currentProgress)currentProgress->store(std::clamp(value,0,100));}
struct WriteTicket::State{QMutex mutex;quint64 serial=0;};
QString ProjectStore::pathKey(const QString &path){const QFileInfo file(path);auto key=file.canonicalFilePath();if(key.isEmpty()){const auto parent=file.dir().canonicalPath();key=QDir::cleanPath(parent.isEmpty()?file.absoluteFilePath():parent+QLatin1Char('/')+file.fileName());}
#ifdef Q_OS_WIN
    key=key.toCaseFolded();
#endif
    return key;
}
QByteArray ProjectStore::diskVersion(const QString &path){
    QFile file(path);
    if(!QFileInfo::exists(path))return QByteArrayLiteral("missing");
    if(!file.open(QIODevice::ReadOnly))return {};
    const QFileInfo info(file);
    const auto size=file.size();
    if(!file.seek(std::max<qint64>(0,size-48)))return {};
    // A container footer includes the digest of the manifest and all asset hashes.
    return QByteArray::number(size)+'/'+QByteArray::number(info.lastModified().toMSecsSinceEpoch())+'/'+file.read(48);
}
void WriteTicket::protectDestination(const QString &path,const QByteArray &version){
    protectedPath_=path;protectedVersion_=version;
}
WriteTicket ProjectStore::beginWrite(const QString &path){
    static QMutex registryMutex;static QHash<QString,std::weak_ptr<WriteTicket::State>> registry;
    QMutexLocker guard(&registryMutex);const auto key=pathKey(path);
    auto state=registry.value(key).lock();if(!state){state=std::make_shared<WriteTicket::State>();registry[key]=state;}WriteTicket ticket;ticket.state_=state;{QMutexLocker lock(&state->mutex);ticket.serial_=++state->serial;}for(auto it=registry.begin();it!=registry.end();)if(it.value().expired())it=registry.erase(it);else ++it;return ticket;
}
bool WriteTicket::current()const{if(!state_)return false;QMutexLocker guard(&state_->mutex);return state_->serial==serial_;}
bool WriteTicket::commit(QSaveFile &file)const{require(bool(state_),"Invalid output write ticket");QMutexLocker guard(&state_->mutex);require(state_->serial==serial_,"Save superseded by a newer request");if(!protectedPath_.isEmpty())require(!protectedVersion_.isEmpty()&&protectedVersion_==ProjectStore::diskVersion(protectedPath_),"磁盘上的工程已更改，未覆盖文件。请另存副本或重新打开。");
    return file.commit();
}
static QByteArray digest(QIODevice &file, qint64 offset, qint64 length,const std::function<bool()> &cancelled={}) {
    require(file.seek(offset), "Seek failed"); QCryptographicHash hash(QCryptographicHash::Sha256);
    while (length) {
        if(cancelled&&cancelled())throw std::runtime_error("Project I/O canceled");
        const auto bytes = file.read(std::min<qint64>(length, 1024 * 1024));
        require(!bytes.isEmpty(), "Truncated asset"); hash.addData(bytes); length -= bytes.size();
    } return hash.result();
}
QJsonObject ProjectStore::metadata(const Snapshot &snapshot) {
    auto result = snapshot.properties; QJsonArray layers;
    for (const auto &layer : snapshot.layers) layers.append(layer.properties);
    result[s("layers")] = layers; return result;
}
static TiledImage decode(QByteArray bytes, QSize size, const std::shared_ptr<PagePool> &pool,const std::function<bool()> &cancelled) {
    QBuffer buffer(&bytes); buffer.open(QIODevice::ReadOnly);
    return readPng(buffer,0,bytes.size(),size,pool,cancelled);
}
qint64 ProjectStore::loadReservation(const QString &path){
    QFile file(path);require(file.open(QIODevice::ReadOnly),"Cannot open project");const auto signature=file.read(8);
    if(signature=="CCOMP16\n"||signature=="CCOMP17\n"||signature=="CCOMP18\n"||signature=="CCOMP19\n"||(signature=="CCOMP20\n"||signature=="CCOMP21\n"||signature=="CCOMP22\n"||signature=="CCOMP23\n")){
        require(file.size()>=56&&file.seek(file.size()-48),"Truncated container");const auto footer=file.read(48);require(footer.size()==48,"Truncated footer");const auto bytes=qFromLittleEndian<quint64>(footer.constData());require(bytes<=32LL*1024*1024,"Manifest exceeds workspace");
        // Reserve 96 MiB extra for bounded parallel PNG input and row bands on large files.
        const auto normal=96LL*1024*1024+qint64(bytes)*6+(file.size()>=32LL*1024*1024?96LL*1024*1024:0);
        return (signature=="CCOMP20\n"||signature=="CCOMP21\n"||signature=="CCOMP22\n"||signature=="CCOMP23\n")?std::min<qint64>(512LL*1024*1024,normal+256LL*1024*1024):normal;
    }
    require(file.size()<=1024LL*1024*1024,"Legacy project exceeds workspace");return 96LL*1024*1024+file.size()*6;
}
// The COW page identity changes on pixel edits. Metadata-only saves can
// reuse a compressed stream, while every commit remains a complete file.
static QMutex encodedLock;
static QCache<QByteArray,QByteArray> encodedPages(64*1024*1024);
static QByteArray streamKey(const TiledImage &pixels,double dpi){
    return pixels.contentIdentity()+QByteArray::number(dpi,'g',17);
}
// Reuse only the project writer's RGBA stream layout and resolution. Do not
// carry arbitrary ancillary chunks or metadata into a newly saved project.
static bool canReusePng(const QByteArray &data,double dpi){
    if(data.size()<66||data.mid(12,4)!="IHDR"||data.mid(24,5)!=QByteArray::fromHex("0806000000")||
        data.mid(37,4)!="pHYs"||qFromBigEndian<quint32>(data.constData()+33)!=9||data[49]!=1)return false;
    const auto expected=quint32(qRound(dpi/.0254));
    for(int i:{41,45})if(qFromBigEndian<quint32>(data.constData()+i)!=expected)return false;
    for(qsizetype i=54;i<=data.size()-12;){
        auto size=qFromBigEndian<quint32>(data.constData()+i);
        auto name=data.mid(i+4,4);
        if(name=="IEND")return !size&&i==data.size()-12;
        if(name!="IDAT")return false;
        i+=12+qsizetype(size);
    }
    return false;
}
static void rememberEncoding(const TiledImage &pixels,double dpi,const QByteArray &data){
    if(data.size()>16*1024*1024||data.isEmpty())return;
    auto key=streamKey(pixels,dpi);
    QMutexLocker lock(&encodedLock);
    encodedPages.insert(key,new QByteArray(data),int(data.size()));
}
Snapshot ProjectStore::load(const QString &path, std::shared_ptr<PagePool> pool,const std::function<bool()> &cancelled) {
    const auto check=[&]{if(cancelled&&cancelled())throw std::runtime_error("Project load canceled");};check();
    QFile file(path); require(file.open(QIODevice::ReadOnly), "Cannot open project");
    const auto signature=file.read(8);
    const bool container = signature == QByteArrayLiteral("CCOMP16\n") || signature == QByteArrayLiteral("CCOMP17\n") || signature == QByteArrayLiteral("CCOMP18\n") || signature == QByteArrayLiteral("CCOMP19\n") || signature == QByteArrayLiteral("CCOMP20\n") || signature == QByteArrayLiteral("CCOMP21\n") || signature=="CCOMP22\n" || signature=="CCOMP23\n";
    const int containerVersion=signature=="CCOMP23\n"?23:signature=="CCOMP22\n"?22:signature=="CCOMP21\n"?21:signature==QByteArrayLiteral("CCOMP20\n")?20:signature==QByteArrayLiteral("CCOMP19\n")?19:signature==QByteArrayLiteral("CCOMP18\n")?18:signature==QByteArrayLiteral("CCOMP17\n")?17:16;
    QJsonObject project; QHash<QString, QJsonObject> assets;
    const bool parallel=container&&file.size()>=32LL*1024*1024;
    QSet<QString> deferred;
    if (container) {
        require(file.size() >= 56 && file.seek(file.size() - 48), "Truncated container");
        const auto footer = file.read(48); require(footer.size() == 48, "Truncated footer"); const auto length = qFromLittleEndian<quint64>(footer.constData());
        require(footer.mid(40) == (QByteArray("CCEND")+QByteArray::number(containerVersion)+"\n") && length >= 2 && length <= 32 * 1024 * 1024
             && length <= quint64(file.size() - 56), "Invalid container footer");
        const qint64 start = file.size() - 48 - qint64(length); require(file.seek(start), "Invalid manifest offset");
        const auto bytes = file.read(length);
        require(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256) == footer.mid(8, 32), "Manifest SHA256 mismatch");
        QJsonParseError error; const auto manifest = QJsonDocument::fromJson(bytes, &error).object();
        require(error.error == QJsonParseError::NoError && manifest.value(s("format")) == s("com.compositor.container")
             && manifest.value(s("version")) == 1 && manifest.value(s("assets")).isArray(), "Invalid container manifest");
        project = manifest.value(s("project")).toObject(); require(project.value(s("version")) == containerVersion, "Invalid container project version");
        std::vector<std::pair<qint64,qint64>> ranges;
        for (const auto &value : manifest.value(s("assets")).toArray()) {
            check();
            const auto entry = value.toObject(); const auto id = entry.value(s("id")).toString();
            const auto offset = entry.value(s("offset")).toDouble(-1), count = entry.value(s("length")).toDouble(-1);
            require(id.size() == 64 && QByteArray::fromHex(id.toLatin1()).size() == 32 && id == id.toLower() && !assets.contains(id)
                 && std::isfinite(offset) && std::isfinite(count) && offset >= 8 && offset <= double(start) && offset == std::floor(offset)
                 && count >= 1 && count <= double(512LL * 1024 * 1024) && count == std::floor(count)
                 && qint64(offset) <= start - qint64(count), "Invalid asset index");
            const QSize size(entry.value(s("width")).toInt(), entry.value(s("height")).toInt());
            const bool blob=entry.value(s("kind"))==s("blob");
            require(!blob||project.value(s("version")).toInt()>=17,"Binary attachments require v17");
            require(blob||(size.width() > 0 && size.height() > 0 && size.width() <= 16384 && size.height() <= 16384), "Invalid asset dimensions");
            ranges.emplace_back(qint64(offset), qint64(offset + count));
            if(parallel&&!blob)deferred.insert(id);
            else{
                if(!blob)validatePng(file,qint64(offset),qint64(count),size,cancelled);
                require(digest(file,qint64(offset),qint64(count),cancelled).toHex()==id.toLatin1(),"Asset SHA256 mismatch");
            }
            assets[id] = entry;
        }
        std::sort(ranges.begin(), ranges.end());
        for (size_t i = 1; i < ranges.size(); ++i) require(ranges[i - 1].second <= ranges[i].first, "Overlapping assets");
    } else {
        require(file.size() <= 1024LL * 1024 * 1024 && file.seek(0), "Legacy project exceeds workspace");
        QJsonParseError error; project = QJsonDocument::fromJson(file.readAll(), &error).object();
        require(error.error == QJsonParseError::NoError && project.value(s("version")).toInt() <= 15, "Invalid legacy JSON");
    }
    const bool extended=container&&containerVersion>=21;
    if(extended)project[s("version")]=19;
    if(container&&(containerVersion==20||(extended&&project.take(s("selectionAssets")).toBool()))){
        auto entries=project.value(s("savedSelections")).toArray();
        require(!entries.isEmpty()&&entries.size()<=64,"Invalid saved selection count");
        QHash<QString,QString> decoded;
        qint64 total=0,all=0;
        for(int i=0;i<entries.size();++i){
            check();
            auto entry=entries.at(i).toObject();
            const auto id=entry.take(s("maskAsset")).toString();
            const auto asset=assets.value(id);
            const auto length=asset.value(s("length")).toInteger();
            require(length>0&&length<=12LL*1024*1024,"Invalid saved selection asset");
            all+=4*((length+2)/3);
            require(all<=128LL*1024*1024,"Selection assets exceed workspace");
            if(!decoded.contains(id)){
                total+=length;
                require(total<=96LL*1024*1024&&file.seek(asset.value(s("offset")).toInteger()),"Selection assets exceed workspace");
                auto bytes=file.read(length);require(bytes.size()==length,"Truncated selection");
                decoded[id]=QString::fromLatin1(bytes.toBase64());
            }
            entry[s("png")]=decoded.value(id);entries[i]=entry;
        }
        project[s("savedSelections")]=entries;
        project[s("version")]=19;
    }
    check();validateMetadata(project);check();
    Snapshot result; result.properties = project; result.properties.remove(s("layers"));QHash<QString,TiledImage> loadedPixels;QHash<QString,QByteArray> loadedAttachments;QMap<QString,std::shared_ptr<QTemporaryFile>> loadedStorage;
    // Decompress independent PNGs on bounded workers. Keep QFile and the
    // caller's cancellation callback on this thread, including while waiting.
    report(5);
    if(parallel){
        QStringList ids;
        for(auto value:project.value(s("layers")).toArray()){
            const auto layer=value.toObject();
            for(auto props:{layer,layer.value(s("mask")).toObject()}){
                auto id=props.value(s("asset")).toObject().value(s("id")).toString();
                if(!id.isEmpty()&&assets.contains(id)&&assets.value(id).value(s("kind"))!=s("blob"))ids<<id;
            }
        }
        ids.removeDuplicates();
        auto length=[&](const QString &id){return assets.value(id).value(s("length")).toInteger();};
        std::sort(ids.begin(),ids.end(),[&](const auto &a,const auto &b){return length(a)>length(b);});
        const size_t limit=std::clamp(std::thread::hardware_concurrency()/2,1u,8u);
        struct Pending {QString id;qint64 cost;std::future<TiledImage> pixels;};
        std::atomic_bool abort=false;
        std::deque<Pending> pending;qint64 reserved=0;
        auto finish=[&]{
            // The first stream is often a large background. Refill the worker
            // slots as soon as any smaller foreground asset completes.
            for(;;){
                check();
                for(auto it=pending.begin();it!=pending.end();++it){
                    if(it->pixels.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)continue;
                    loadedPixels.insert(it->id,it->pixels.get());reserved-=it->cost;pending.erase(it);
                    report(5+int(75*loadedPixels.size()/std::max<qsizetype>(1,ids.size())));return;
                }
                pending.front().pixels.wait_for(std::chrono::milliseconds(1));
            }
        };
        try{
            for(const auto &id:ids){
                const auto entry=assets.value(id);
                const auto size=QSize(entry.value(s("width")).toInt(),entry.value(s("height")).toInt());
                const auto bytes=length(id);
                const qint64 cost=bytes+size.width()*qint64(std::min(size.height(),512))*4+2*1024*1024;
                if(cost>64LL*1024*1024)continue; // Keep very large streams on the banded reader.
                while(!pending.empty()&&(pending.size()>=limit||reserved+cost>96LL*1024*1024))finish();
                check();require(file.seek(entry.value(s("offset")).toInteger()),"PNG read seek failed");
                auto data=file.read(bytes);require(data.size()==bytes,"PNG read failed");
                deferred.remove(id);
                auto job=std::async(std::launch::async,[pool,size,id,dpi=project.value(s("resolution")).toDouble(300),cache=DecodeCache::entry(id,size),data=std::move(data),&abort]()mutable{
                    QBuffer input(&data);input.open(QIODevice::ReadOnly);
                    const auto stop=[&abort]{return abort.load();};
                    validatePng(input,0,data.size(),size,stop);
                    require(assetDigest(data).toHex()==id.toLatin1(),"Asset SHA256 mismatch");
                    auto pixels=cache.decode(input,data.size(),size,pool,stop);
                    if(!cache.path.isEmpty()&&canReusePng(data,dpi))rememberEncoding(pixels,dpi,data);
                    return pixels;
                });
                pending.push_back({id,cost,std::move(job)});reserved+=cost;
            }
            for(const auto &id:deferred){
                const auto entry=assets.value(id);
                const QSize size(entry.value(s("width")).toInt(),entry.value(s("height")).toInt());
                auto offset=entry.value(s("offset")).toInteger();
                validatePng(file,offset,length(id),size,cancelled);
                require(digest(file,offset,length(id),cancelled).toHex()==id.toLatin1(),"Asset SHA256 mismatch");
            }
            while(!pending.empty())finish();
        }catch(...){abort.store(true);throw;}
    }
    const auto layerEntries=project.value(s("layers")).toArray();
    for (const auto &value : layerEntries) {
        report((parallel?80:5)+int((parallel?19:94)*result.layers.size()/std::max<qsizetype>(1,layerEntries.size())));
        check();
        Layer layer{value.toObject(), {}, {}};
        auto loadPixels = [&](QJsonObject object) -> TiledImage {
            QByteArray bytes; QSize size;
            if (object.contains(s("asset"))) {
                require(container, "Binary assets require v16"); const auto ref = object.value(s("asset")).toObject();
                const auto id = ref.value(s("id")).toString(); require(assets.contains(id), "Missing asset");
                const auto entry = assets[id]; require(entry.value(s("kind"))==s("blob")||(ref.value(s("width")) == entry.value(s("width")) && ref.value(s("height")) == entry.value(s("height"))), "Asset reference mismatch");
                size = QSize(ref.value(s("width")).toInt(), ref.value(s("height")).toInt());
                if(!loadedPixels.contains(id))loadedPixels[id]=readPng(file,entry.value(s("offset")).toInteger(),entry.value(s("length")).toInteger(),size,pool,cancelled);
                require(loadedPixels[id].size()==size,"Asset reference dimensions mismatch");return loadedPixels[id];
            } else {
                const auto data = object.value(s("data")).toString(); require(data.startsWith(s("data:image/png;base64,")), "Missing PNG data");
                bytes = QByteArray::fromBase64(data.mid(22).toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
                require(bytes.size() >= 24 && bytes.size() <= 128 * 1024 * 1024, "Legacy PNG size invalid");
                size = QSize(qFromBigEndian<quint32>(bytes.constData() + 16), qFromBigEndian<quint32>(bytes.constData() + 20));
            }
            return decode(std::move(bytes), size, pool,cancelled);
        };
        if (layer.type() == s("raster") || layer.properties.value(s("textRasterCache")).toBool()) layer.pixels = loadPixels(layer.properties);
        if (layer.properties.value(s("mask")).isObject()) layer.mask = loadPixels(layer.properties.value(s("mask")).toObject());
        const auto attachments=layer.properties.value(s("attachments")).toObject();
        for(auto it=attachments.begin();it!=attachments.end();++it){const auto id=it.value().toString();const auto entry=assets.value(id);require(!entry.isEmpty(),"Missing binary attachment");if(!loadedAttachments.contains(id)){require(file.seek(entry.value(s("offset")).toInteger()),"Attachment seek failed");const auto length=entry.value(s("length")).toInteger();
            if(length>=4LL*1024*1024){auto storage=std::make_unique<QTemporaryFile>();require(storage->open(),"Cannot create attachment storage");qint64 left=length;while(left){check();const auto part=file.read(std::min<qint64>(left,1024*1024));require(!part.isEmpty()&&storage->write(part)==part.size(),"Attachment copy failed");left-=part.size();}require(storage->flush(),"Cannot flush attachment storage");auto *mapped=storage->map(0,length);require(mapped,"Cannot map attachment storage");auto owner=std::shared_ptr<QTemporaryFile>(storage.release(),[mapped](QTemporaryFile *owned){owned->unmap(mapped);delete owned;});loadedAttachments[id]=QByteArray::fromRawData(reinterpret_cast<const char *>(mapped),length);loadedStorage[id]=std::move(owner);}
            else{const auto data=file.read(length);require(data.size()==length,"Attachment read failed");loadedAttachments[id]=data;}}layer.attachments[it.key()]=loadedAttachments[id];if(loadedStorage.contains(id))layer.attachmentStorage[it.key()]=loadedStorage.value(id);}
        layer.properties.remove(s("attachments"));
        auto object=layer.properties.value(s("smartObject")).toObject();
        auto link=object.value(s("linkedFile")).toString();
        if(link.startsWith(s("Links/"))&&!link.mid(6).contains(u'/')&&!link.contains(u'\\')&&!link.contains(u':')){
            object[s("linkedFile")]=QFileInfo(path).dir().absoluteFilePath(link);
            layer.properties[s("smartObject")]=object;
        }
        layer.properties.remove(s("data")); layer.properties.remove(s("asset"));
        if (layer.properties.contains(s("mask"))) {
            auto mask = layer.properties.value(s("mask")).toObject(); mask.remove(s("data")); mask.remove(s("asset")); layer.properties[s("mask")] = mask;
        }
        result.layers.push_back(std::move(layer));
    }
    result.properties[s("version")] = 19;
    if (!result.properties.contains(s("resolution"))) result.properties[s("resolution")] = 72;
    result.properties[s("colorSpace")] = s("sRGB");
    if (!result.properties.contains(s("colorMode"))) result.properties[s("colorMode")] = s("RGB");
    if(result.properties.value(s("colorMode"))==s("CMYK"))result.colorProfile=ColorProfile::create(QByteArray::fromBase64(result.properties.value(s("colorProfile")).toObject().value(s("data")).toString().toLatin1()));
    check();report(100);return result;
}
void ProjectStore::clearSaveCache(){QMutexLocker lock(&encodedLock);encodedPages.clear();}
int ProjectStore::saveCacheBytes(){QMutexLocker lock(&encodedLock);return encodedPages.totalCost();}
void ProjectStore::save(const QString &path, const Snapshot &snapshot, bool legacy, const std::function<bool()> &cancelled,const WriteTicket &requestedTicket) {
    const auto ticket=requestedTicket.valid()?requestedTicket:beginWrite(path);
    const auto stopped=[&]{return (cancelled&&cancelled())||!ticket.current();};
    if(legacy){
        const QStringList modes{s("source-over"),s("multiply"),s("screen"),s("overlay"),s("darken"),s("lighten"),s("difference"),s("soft-light"),s("hard-light")};
        require(snapshot.properties.value(s("savedSelections")).toArray().isEmpty(),"命名选区需要 .ccompx 工程。");
        for(const auto &layer:snapshot.layers){
            const auto blend=layer.properties.value(s("blend")).toString();
            require(modes.contains(blend)||(layer.type()==s("group")&&blend==s("pass-through")),"旧版不支持该混合模式，请保存为 .ccompx。");
            const auto adjustment=layer.properties.value(s("adjustment")).toObject();
            const auto values=adjustment.value(s("values")).toObject();
            require(!layer.properties.contains(s("textWarp"))&&!QStringList{s("whiteBalance"),s("colorGrading"),s("hslMixer")}.contains(adjustment.value(s("kind")).toString())&&
                !(adjustment.value(s("kind"))==s("gradientMap")&&(values.contains(s("midColor"))||values.value(s("reverse")).toBool())),"高级文字或调色功能需要 .ccompx 工程。");
        }
    }
    if(legacy)for(const auto &layer:snapshot.layers)require(layer.attachments.isEmpty()&&!layer.properties.contains(s("smartObject"))&&!layer.properties.contains(s("textRuns"))&&!layer.properties.contains(s("textBlendGamma"))&&!layer.properties.contains(s("textOptions")),"Smart objects and advanced text require .ccompx; rasterize them before saving legacy .ccomp");

    if(legacy)for(const auto &layer:snapshot.layers)for(const auto &value:layer.properties.value(s("styles")).toObject()){const auto effect=value.toObject();require(!effect.contains(s("additional"))&&!effect.contains(s("_psd"))&&!effect.contains(s("fxContour"))&&!effect.contains(s("strokeFill"))&&!effect.contains(s("gradientScale"))&&!effect.contains(s("noise")),"Advanced layer effects require .ccompx; legacy .ccomp cannot retain their appearance");}
    if(legacy)for(const auto &layer:snapshot.layers){require(layer.properties.value(s("adjustment")).toObject().value(s("values")).toObject().value(s("interpolation"))!=s("smooth"),"Smooth curves require .ccompx; legacy .ccomp would change their appearance");for(const auto &filter:layer.properties.value(s("filters")).toArray())require(filter.toObject().value(s("values")).toObject().value(s("interpolation"))!=s("smooth"),"Smooth curves require .ccompx");}
    auto project = metadata(snapshot); project[s("version")] = legacy ? 15 : 19; validateMetadata(project);
    QSaveFile output(path); output.setDirectWriteFallback(false); require(output.open(QIODevice::WriteOnly), "Cannot create atomic project output");
    auto write = [&](const QByteArray &bytes) { for(qsizetype at=0;at<bytes.size();){if(stopped())throw std::runtime_error("Save canceled");const auto count=std::min<qsizetype>(1024*1024,bytes.size()-at);require(output.write(bytes.constData()+at,count)==count,"Project write failed");at+=count;} };
    auto selections=project.value(s("savedSelections")).toArray();
    qint64 encodedSize=0;
    for(const auto &item:selections)encodedSize+=item.toObject().value(s("png")).toString().size();
    // Preserve v19 compatibility for ordinary projects. Large masks live outside the bounded manifest.
    const bool studio=snapshot.properties.contains(s("layerComps"))||std::any_of(snapshot.layers.begin(),snapshot.layers.end(),[](const Layer &l){
        auto p=l.properties;
        return p.contains(s("flowPath"))||p.contains(s("cjkRules"))||p.contains(s("frameBox"))||p.contains(s("filterAlpha"))||p.contains(s("filterRegion"))||p.contains(s("liveLiquify"))||
            p.value(s("shape")).toObject().contains(s("geometry"))||p.value(s("shape")).toObject().contains(s("meshColors"));
    });
    const bool professional=std::any_of(snapshot.layers.begin(),snapshot.layers.end(),[](const Layer &l){
        const auto p=l.properties,shape=p.value(s("shape")).toObject();
        return p.contains(s("sharedBackground"))||p.contains(s("masterRole"))||p.contains(s("filterAlpha"))||l.attachments.contains(s("liquifySelection"))||l.attachments.contains(s("frameSource"))||
            shape.contains(s("coloredPaths"))||shape.contains(s("meshX"))||shape.contains(s("meshY"))||
            shape.value(s("meshColors")).toArray().size()>4;
    });
    require(!legacy||(!studio&&!professional),"These editable features require .ccompx");
    const bool assetSelections=!legacy&&encodedSize>8LL*1024*1024;
    const bool extended=std::any_of(snapshot.layers.begin(),snapshot.layers.end(),[](const Layer &l){
        return l.properties.contains(s("textRuns"))||l.properties.value(s("smartObject")).toObject().contains(s("linkedFile"));
    });
    if (!legacy) write(professional?QByteArrayLiteral("CCOMP23\n"):studio?QByteArrayLiteral("CCOMP22\n"):extended?QByteArrayLiteral("CCOMP21\n"):assetSelections?QByteArrayLiteral("CCOMP20\n"):QByteArrayLiteral("CCOMP19\n"));
    QJsonArray index, layers; QHash<QByteArray, QJsonObject> stored;
    for (const auto &layer : snapshot.layers) {
        report(int(98*layers.size()/std::max<size_t>(1,snapshot.layers.size())));
        auto props = layer.properties;
        auto store = [&](const TiledImage &pixels, QJsonObject object) {
            const auto dpi=project.value(s("resolution")).toDouble(300);
            QByteArray key,bytes;
            if(!legacy){
                key=streamKey(pixels,dpi);
                QMutexLocker lock(&encodedLock);
                if(auto *cached=encodedPages.object(key))bytes=*cached;
            }
            QBuffer memory(&bytes);
            QTemporaryFile spool;
            if(bytes.isEmpty()){
                require(spool.open(),"Cannot create PNG spool");
                writePng(spool, pixels.size(), [&](int y) { return pixels.region(QRect(0,y,pixels.width(),1)); },
                     dpi, {}, stopped,1);
                if(!legacy&&spool.size()<=16*1024*1024&&spool.seek(0)){
                    bytes=spool.readAll();
                    if(bytes.size()!=spool.size())bytes.clear();
                    else rememberEncoding(pixels,dpi,bytes);
                }
            }
            if(!bytes.isEmpty())memory.open(QIODevice::ReadOnly);
            QIODevice &png=bytes.isEmpty()?static_cast<QIODevice&>(spool):static_cast<QIODevice&>(memory);
            require(png.size() <= (legacy ? 128LL : 512LL) * 1024 * 1024, "PNG exceeds format workspace");
            if (legacy) { png.seek(0); object[s("data")] = s("data:image/png;base64,") + QString::fromLatin1(png.readAll().toBase64()); object.remove(s("asset")); }
            else {
                const auto hash = (bytes.isEmpty()?digest(png,0,png.size(),stopped):assetDigest(bytes)).toHex();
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
        QJsonObject attachments;for(auto it=layer.attachments.begin();it!=layer.attachments.end();++it){const auto &data=it.value();require(!data.isEmpty()&&data.size()<=512LL*1024*1024,"Binary attachment exceeds workspace");QCryptographicHash attachmentHash(QCryptographicHash::Sha256);for(qsizetype at=0;at<data.size();at+=1024*1024){if(stopped())throw std::runtime_error("Save canceled");attachmentHash.addData(QByteArrayView(data.constData()+at,std::min<qsizetype>(1024*1024,data.size()-at)));}const auto hash=attachmentHash.result().toHex();if(!stored.contains(hash)){QJsonObject entry{{s("id"),QString::fromLatin1(hash)},{s("kind"),s("blob")},{s("offset"),output.pos()},{s("length"),data.size()}};index.append(entry);stored[hash]=entry;write(data);}attachments[it.key()]=QString::fromLatin1(hash);}if(!attachments.isEmpty())props[s("attachments")]=attachments;
        layers.append(props);
    }
    project[s("layers")] = layers; validateMetadata(project);
    if(assetSelections){
        qint64 total=0;
        for(int i=0;i<selections.size();++i){
            auto entry=selections.at(i).toObject();
            const auto data=QByteArray::fromBase64(entry.take(s("png")).toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
            require(!data.isEmpty()&&data.size()<=12LL*1024*1024,"Invalid selection data");
            const auto hash=QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex();
            if(!stored.contains(hash)){
                total+=data.size();require(total<=96LL*1024*1024,"Selection assets exceed workspace");
                QJsonObject asset{{s("id"),QString::fromLatin1(hash)},{s("kind"),s("blob")},{s("offset"),output.pos()},{s("length"),data.size()}};
                index.append(asset);stored[hash]=asset;write(data);
            }
            entry[s("maskAsset")]=QString::fromLatin1(hash);selections[i]=entry;
        }
        project[s("savedSelections")]=selections;project[s("version")]=20;
    }
    if(extended||studio||professional){project[s("version")]=professional?23:studio?22:21;if(assetSelections)project[s("selectionAssets")]=true;}
    if (legacy) write(QJsonDocument(project).toJson(QJsonDocument::Compact));
    else {
        const auto manifest = QJsonDocument(QJsonObject{{s("format"),s("com.compositor.container")},{s("version"),1},{s("project"),project},{s("assets"),index}}).toJson(QJsonDocument::Compact);
        require(manifest.size() <= 32 * 1024 * 1024, "Manifest exceeds workspace"); write(manifest);
        QByteArray footer(48, '\0'); qToLittleEndian(quint64(manifest.size()), footer.data());
        const auto hash = QCryptographicHash::hash(manifest,QCryptographicHash::Sha256); memcpy(footer.data() + 8, hash.constData(),32);
        memcpy(footer.data() + 40,professional?"CCEND23\n":studio?"CCEND22\n":extended?"CCEND21\n":assetSelections?"CCEND20\n":"CCEND19\n",8); write(footer);
    }
    if (stopped()) throw std::runtime_error("Save cancelled");
    require(ticket.commit(output), "Atomic project replacement failed");report(100);
}
}
