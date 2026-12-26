#include "document.h"
#include "layer-commands.h"
#include "schema.h"
#include <QJsonArray>
#include <QSet>
#include <QFileInfo>
#include <QTemporaryFile>
#include <cmath>
#include <stdexcept>

namespace compositor {
static void require(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
static QString s(const char *value) { return QString::fromLatin1(value); }
void setLayerAttachment(Layer &layer,const QString &name,const QByteArray &data){
    if(layer.attachments.value(name)==data)return;
    if(data.size()>=4LL*1024*1024){auto file=std::make_unique<QTemporaryFile>();if(file->open()&&file->write(data)==data.size()&&file->flush())if(auto *mapped=file->map(0,data.size())){auto owner=std::shared_ptr<QTemporaryFile>(file.release(),[mapped](QTemporaryFile *owned){owned->unmap(mapped);delete owned;});layer.attachments[name]=QByteArray::fromRawData(reinterpret_cast<const char *>(mapped),data.size());layer.attachmentStorage[name]=std::move(owner);return;}}
    layer.attachments[name]=QByteArray(data.constData(),data.size());layer.attachmentStorage.remove(name);
}
QSize Snapshot::size() const { return {properties.value(s("width")).toInt(), properties.value(s("height")).toInt()}; }
Layer *Snapshot::find(const QString &id) {
    for (auto &layer : layers) if (layer.id() == id) return &layer;
    return nullptr;
}
const Layer *Snapshot::find(const QString &id) const {
    for (const auto &layer : layers) if (layer.id() == id) return &layer;
    return nullptr;
}
static bool number(const QJsonValue &value, double low, double high) {
    return value.isDouble() && std::isfinite(value.toDouble()) && value.toDouble() >= low && value.toDouble() <= high;
}
void validateMetadata(const QJsonObject &p) {
    const int version = p.value(s("version")).toInt();
    require(p.value(s("format")) == s("com.compositor.windows") && version >= 1 && version <= 19, "Unsupported project format");
    const int limit = version == 1 ? 4096 : 16384;
    for (auto key : {"width", "height"}) require(number(p.value(s(key)), 1, limit) && p.value(s(key)).toDouble() == p.value(s(key)).toInt(), "Invalid canvas size");
    if (version >= 2) require(number(p.value(s("resolution")), 1, 9600) && p.value(s("colorSpace")) == s("sRGB"), "Invalid resolution or color space");
    if (version >= 6) require(p.value(s("colorMode")) == s("RGB") || p.value(s("colorMode")) == s("CMYK"), "Invalid color mode");
    if (p.value(s("colorMode")) == s("CMYK")) {
        const auto profile = p.value(s("colorProfile")).toObject();
        const auto bytes = QByteArray::fromBase64(profile.value(s("data")).toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
        require(bytes.size() >= 128 && bytes.size() <= 4 * 1024 * 1024 && bytes.mid(36, 4) == "acsp" && bytes.mid(16, 4) == "CMYK", "Invalid CMYK profile");
    }
    const auto layers = p.value(s("layers")).toArray();
    require(!layers.isEmpty(), "Project needs a layer");
    QHash<QString, QJsonObject> byId;
    const QStringList blends{s("source-over"),s("multiply"),s("screen"),s("overlay"),s("darken"),s("lighten"),s("difference"),s("soft-light"),s("hard-light"),s("color-dodge"),s("color-burn"),s("linear-dodge"),s("linear-light"),s("exclusion"),s("hue"),s("saturation"),s("color"),s("luminosity")};
    for (const auto &value : layers) {
        const auto l = value.toObject();
        const auto id = l.value(s("id")).toString(), type = l.value(s("type")).toString();
        require(!id.isEmpty() && id.size() <= 200 && !byId.contains(id), "Invalid or duplicate layer ID");
        byId[id] = l;
        require(l.value(s("name")).isString() && l.value(s("name")).toString().size() <= 200, "Invalid layer name");
        require(QStringList{s("raster"),s("text"),s("group"),s("shape"),s("fill"),s("adjustment")}.contains(type), "Unsupported layer type");
        for (auto key : {"visible", "locked"}) require(l.value(s(key)).isBool(), "Invalid layer flag");
        require(number(l.value(s("x")), -100000, 100000) && number(l.value(s("y")), -100000, 100000)
             && number(l.value(s("scale")), .01, 100) && number(l.value(s("rotation")), -36000, 36000)
             && number(l.value(s("opacity")), 0, 1), "Invalid transform or opacity");
        require(blends.contains(l.value(s("blend")).toString()) || (type == s("group") && l.value(s("blend")) == s("pass-through")), "Invalid blend");
        if (l.contains(s("scaleY"))) require(number(l.value(s("scaleY")), .01, 100), "Invalid Y scale");
        if (l.contains(s("skew"))) require(number(l.value(s("skew")), -100, 100), "Invalid skew");
        if (type == s("text")) require(l.value(s("text")).isString() && l.value(s("text")).toString().size() <= 10000
            && l.value(s("font")).isString() && number(l.value(s("fontSize")), 1, 1000) && QColor(l.value(s("color")).toString()).isValid(), "Invalid text");
        validateLayerDetails(l,version);
    }
    require(byId.contains(p.value(s("activeId")).toString()), "Active layer missing");
    for (auto it = byId.cbegin(); it != byId.cend(); ++it) {
        QSet<QString> chain{it.key()};
        auto parent = it.value().value(s("parentId")).toString();
        while (!parent.isEmpty()) {
            require(byId.contains(parent) && !chain.contains(parent) && byId[parent].value(s("type")) == s("group") && chain.size() < 11, "Invalid layer hierarchy");
            chain.insert(parent); parent = byId[parent].value(s("parentId")).toString();
        }
    }
    validateProjectDetails(p);
}
QJsonObject baseLayer(const QString &type, const QString &name) {
    return {{s("id"), QUuid::createUuid().toString(QUuid::WithoutBraces)}, {s("name"),name}, {s("type"),type},
            {s("x"),0}, {s("y"),0}, {s("scale"),1}, {s("rotation"),0}, {s("opacity"),1},
            {s("visible"),true}, {s("locked"),false}, {s("blend"),s("source-over")}};
}
Snapshot blankDocument(QSize size, std::shared_ptr<PagePool> pool) {
    Snapshot result;
    Layer background{baseLayer(s("raster"), QStringLiteral("背景")), TiledImage(size.width(), size.height(), std::move(pool)), {}};
    result.properties = {{s("format"),s("com.compositor.windows")},{s("version"),19},{s("width"),size.width()},{s("height"),size.height()},
        {s("resolution"),300},{s("colorSpace"),s("sRGB")},{s("colorMode"),s("RGB")},{s("activeId"),background.id()}};
    result.layers.push_back(std::move(background));
    return result;
}
Document::Document(Snapshot initial, bool dirty) : current_(std::move(initial)) { if (dirty) savedContent_ = 0; }
void Document::setHistoryLimit(int limit){require(limit>=1&&limit<=1000,"Invalid history limit");historyLimit_=size_t(limit);if(undo_.size()>historyLimit_)undo_.erase(undo_.begin(),undo_.end()-historyLimit_);if(redo_.size()>historyLimit_)redo_.erase(redo_.begin(),redo_.end()-historyLimit_);}
QString Document::displayName()const{if(!path_.isEmpty())return QFileInfo(path_).completeBaseName();return displayName_.isEmpty()?QStringLiteral("未命名"):displayName_;}
void Document::begin(const QString &label) {
    require(!before_, "Transaction already active");
    before_ = std::make_unique<Entry>(Entry{current_, content_, label,sessionSelection});++transactionSerial_;label_ = label;changed_ = false;
}
void Document::preview(const std::function<void(Snapshot &)> &change) {
    require(bool(before_), "Transaction required");
    auto candidate = current_;
    change(candidate);
    // Shared page furniture is synchronized in the same undo entry as the
    // edit. Never transfer page-specific positions, IDs, locks or attachments.
    const auto &masterId=current_.activeId();
    auto *original=current_.find(masterId);
    auto *changed=candidate.find(masterId);
    if(original&&changed&&changed->properties.value(s("sharedBackground")).toBool()){
        const auto background=changed->properties.value(s("artboard")).toObject().value(s("background"));
        if(background.isString()&&background!=original->properties.value(s("artboard")).toObject().value(s("background"))){
            for(auto &other:candidate.layers){
                auto &p=other.properties;
                if(other.id()==masterId||!p.value(s("sharedBackground")).toBool()||!p.contains(s("artboard"))||layerLocked(candidate,other))continue;
                auto spec=p.value(s("artboard")).toObject();
                spec[s("background")]=background;p[s("artboard")]=spec;
            }
        }
    }
    if(original&&changed&&changed->type()==s("text")&&changed->properties.value(s("pageMaster")).toBool()){
        const auto role=changed->properties.value(s("masterRole")).toString();
        auto &props=changed->properties;const auto &before=original->properties;
        const bool textChanged=props.value(s("text"))!=before.value(s("text"));
        if(textChanged){
            auto text=props.value(s("text")).toString();auto pattern=before.value(s("pageTemplate")).toString();
            int page=0;
            for(auto &l:candidate.layers)if(l.properties.contains(s("artboard"))){++page;if(l.id()==props.value(s("parentId")).toString())break;}
            if(pattern.contains(s("{n}"))&&text.endsWith(QString::number(page)))
                text=text.chopped(QString::number(page).size())+s("{n}");
            props[s("pageTemplate")]=text;
        }
        QMap<QString,int> pages;int page=0;
        for(auto &l:candidate.layers)if(l.properties.contains(s("artboard")))pages[l.id()]=++page;
        if(!role.isEmpty())for(auto &other:candidate.layers){
            auto &p=other.properties;const auto parent=p.value(s("parentId")).toString();
            if(!pages.contains(parent)||other.id()==masterId||other.type()!=s("text")||!p.value(s("pageMaster")).toBool()||
               p.value(s("masterRole"))!=role||layerLocked(candidate,other))continue;
            if(textChanged){
                p[s("pageTemplate")]=props.value(s("pageTemplate"));
                p[s("text")]=props.value(s("pageTemplate")).toString().replace(s("{n}"),QString::number(pages[parent]));
                p.remove(s("textRuns"));
            }
            for(auto key:{"font","color","fontSize","bold","italic","letterSpacing","align","lineHeight"})
                if(props.value(s(key))!=before.value(s(key)))p[s(key)]=props.value(s(key));
        }
    }
    const auto equal=[](const Snapshot &a,const Snapshot &b){if(a.properties!=b.properties||a.layers.size()!=b.layers.size()||a.colorProfile!=b.colorProfile)return false;for(size_t i=0;i<a.layers.size();++i){const auto &x=a.layers[i],&y=b.layers[i];if(x.properties!=y.properties||!x.pixels.sameContent(y.pixels)||!x.mask.sameContent(y.mask)||x.attachments!=y.attachments)return false;}return true;};
    if(equal(candidate,current_))return;
    current_ = std::move(candidate);++visualRevision_;
    changed_ = !equal(current_, before_->snapshot);
}
bool Document::commit() {
    require(bool(before_), "Transaction required");
    if (!changed_) { before_.reset(); return false; }
    undo_.push_back(*before_);if(sessionSelection.identity()!=before_->pixels.identity())++selectionRevision_;if(undo_.size()>historyLimit_)undo_.erase(undo_.begin()); redo_.clear(); before_.reset();
    const auto attachmentBytes=[&]{QSet<const char *> seen;qint64 total=0;const auto count=[&](const Snapshot &state){for(const auto &layer:state.layers)for(const auto &data:layer.attachments)if(!seen.contains(data.constData())){seen.insert(data.constData());total+=data.size();}};count(current_);for(const auto &entry:undo_)count(entry.snapshot);return total;};
    while(undo_.size()>1&&attachmentBytes()>512LL*1024*1024)undo_.erase(undo_.begin());
    content_ = ++nextContent_; ++revision_; changed_ = false;
    return true;
}
void Document::cancel() {
    if (!before_) return;
    sessionSelection=before_->pixels;current_ = before_->snapshot; content_ = before_->content; before_.reset(); changed_ = false;++visualRevision_;++selectionRevision_;
}
bool Document::edit(const QString &label, const std::function<void(Snapshot &)> &change) {
    begin(label);
    try { preview(change); return commit(); } catch (...) { cancel(); throw; }
}
void Document::selectPixels(Selection next){
    require(!inTransaction(),"Finish the current edit before changing selection");
    if(next.isEmpty()&&sessionSelection.isEmpty())return;
    undo_.push_back({current_,content_,QStringLiteral("选区"),sessionSelection});if(undo_.size()>historyLimit_)undo_.erase(undo_.begin());redo_.clear();sessionSelection=std::move(next);++revision_;++selectionRevision_;
}
bool Document::undo() {
    if (!canUndo()) return false;
    auto entry = undo_.back(); undo_.pop_back(); redo_.push_back({current_, content_, entry.label,sessionSelection});
    sessionSelection=entry.pixels;current_ = std::move(entry.snapshot); content_ = entry.content; ++revision_;++visualRevision_;++selectionRevision_; return true;
}
bool Document::redo() {
    if (!canRedo()) return false;
    auto entry = redo_.back(); redo_.pop_back(); undo_.push_back({current_, content_, entry.label,sessionSelection});
    sessionSelection=entry.pixels;current_ = std::move(entry.snapshot); content_ = entry.content; ++revision_;++visualRevision_;++selectionRevision_; return true;
}
Document::SaveToken Document::beginSave() {
    require(!inTransaction(), "Cannot save an unfinished transaction");
    pendingSave_ = ++saveSerial_; return {id_, pendingSave_, content_, revision_, current_};
}
bool Document::completeSave(const SaveToken &token, const QString &path) {
    if (token.owner != id_ || token.serial != pendingSave_ || !pendingSave_) return false;
    savedContent_ = token.content; path_ = path; pendingSave_ = 0; return true;
}
void Document::cancelSave(const SaveToken &token) {
    if (token.owner == id_ && token.serial == pendingSave_) pendingSave_ = 0;
}
}
