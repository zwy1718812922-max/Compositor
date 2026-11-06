#pragma once
#include "raster/tiled-image.h"
#include "raster/selection.h"
#include "color-profile.h"
#include <QJsonObject>
#include <QString>
#include <QUuid>
#include <QSet>
#include <functional>
#include <vector>
class QTemporaryFile;

namespace compositor {
struct Layer {
    QJsonObject properties;
    TiledImage pixels, mask;
    QMap<QString, QByteArray> attachments;
    QMap<QString, std::shared_ptr<QTemporaryFile>> attachmentStorage;
    QString id() const { return properties.value(QStringLiteral("id")).toString(); }
    QString type() const { return properties.value(QStringLiteral("type")).toString(); }
};
void setLayerAttachment(Layer &layer,const QString &name,const QByteArray &data);
struct Snapshot {
    QJsonObject properties;
    std::vector<Layer> layers;
    std::shared_ptr<ColorProfile> colorProfile;
    QSet<QString> selectedLayers;
    QSize size() const;
    Layer *find(const QString &id);
    const Layer *find(const QString &id) const;
    QString activeId() const { return properties.value(QStringLiteral("activeId")).toString(); }
};
void validateMetadata(const QJsonObject &project);
QJsonObject baseLayer(const QString &type, const QString &name);
Snapshot blankDocument(QSize size, std::shared_ptr<PagePool> pool);

class Document {
public:
    explicit Document(Snapshot initial, bool dirty = false);
    const Snapshot &snapshot() const { return current_; }
    const QString &id() const { return id_; }
    quint64 revision() const { return revision_; }
    quint64 selectionRevision()const{return selectionRevision_;}
    quint64 visualRevision() const { return visualRevision_; }
    bool dirty() const { return content_ != savedContent_; }
    bool inTransaction() const { return bool(before_); }
    quint64 transactionSerial()const{return transactionSerial_;}
    bool isSaving() const {return pendingSave_!=0;}
    bool canUndo() const { return !inTransaction() && !undo_.empty(); }
    void setHistoryLimit(int limit);
    QStringList historyLabels()const{QStringList labels{QStringLiteral("可用历史起点")};for(const auto &entry:undo_)labels.append(entry.label);for(auto it=redo_.rbegin();it!=redo_.rend();++it)labels.append(it->label);return labels;}
    int historyPosition()const{return int(undo_.size());}
    bool canRedo() const { return !inTransaction() && !redo_.empty(); }
    void begin(const QString &label);
    void preview(const std::function<void(Snapshot &)> &change);
    bool commit();
    void cancel();
    bool edit(const QString &label, const std::function<void(Snapshot &)> &change);
    Selection sessionSelection;
    void selectPixels(Selection next);
    bool undo();
    bool redo();
    void selectLayer(const QString &id) { selectLayers({id},id); }
    void selectLayers(const QSet<QString> &ids,const QString &active){if(inTransaction())return;QSet<QString> selected;for(const auto &id:ids)if(current_.find(id))selected.insert(id);if(current_.find(active)){selected.insert(active);current_.properties[QStringLiteral("activeId")]=active;}current_.selectedLayers=selected;++selectionRevision_;}
    struct SaveToken { QString owner; quint64 serial, content, revision; Snapshot snapshot; };
    SaveToken beginSave();
    bool completeSave(const SaveToken &token, const QString &path);
    void cancelSave(const SaveToken &token);
    QString path() const { return path_; }
    QString displayName() const;
    void setDisplayName(const QString &name){displayName_=name.left(200);}
    void setOpenedPath(const QString &path) { path_ = path; }
private:
    quint64 selectionRevision_=0;
    struct Entry { Snapshot snapshot; quint64 content; QString label; Selection pixels; };
    Snapshot current_;
    QString id_ = QUuid::createUuid().toString(QUuid::WithoutBraces), path_, label_,displayName_;
    quint64 content_ = 1, savedContent_ = 1, nextContent_ = 1, revision_ = 0,visualRevision_=0;
    quint64 saveSerial_ = 0, pendingSave_ = 0;
    quint64 transactionSerial_=0;
    bool changed_ = false;
    std::unique_ptr<Entry> before_;
    std::vector<Entry> undo_, redo_;
    size_t historyLimit_=25;
};
}
