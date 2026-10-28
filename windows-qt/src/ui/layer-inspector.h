#pragma once
#include "domain/document.h"
#include <QFormLayout>
#include <QPointer>
#include <QScrollArea>
#include <functional>

namespace compositor {
class LayerInspector : public QScrollArea {
public:
    explicit LayerInspector(QWidget *parent=nullptr,bool maskOnly=false);
    ~LayerInspector() override;
    void setDocument(std::shared_ptr<Document> document,bool force=false);
    void setToolPanel(QWidget *panel);
    std::function<void()> changed;
    std::function<void(bool,const QString &)> scrubChanged;
    std::function<void()> resetDefaults;
    std::function<void(QPointF)> coordinatesShifted;
    std::function<void(const QString &)> error;
    std::function<QColor()> foreground;
private:
    struct Binding {QWidget *widget;QString path;double multiplier;QJsonValue fallback;};
    std::shared_ptr<Document> document_;
    QString owner_,layer_,type_,shapeSignature_;
    QWidget *body_=nullptr;
    QPointer<QWidget> toolPanel_;
    QFormLayout *form_=nullptr;
    std::vector<Binding> bindings_;
    bool refreshing_=false;
    bool maskOnly_=false;
    QHash<QString,bool> sections_;
    bool dimensionsLinked_=true;
    std::shared_ptr<Document> scrubDocument_;
    quint64 scrubSerial_=0;
    void arrangeProperties();
    void refreshDimensions();
    void resizeDimension(bool width,double value);
    void maskFields(const Layer &layer);
    void rebuild();
    void write(const QString &path,const QJsonValue &value);
    void editLayerFill();
    void number(const QString &label,const QString &path,double low,double high,double fallback=0,double multiplier=1);
    void choice(const QString &label,const QString &path,const QStringList &labels,const QStringList &values,const QString &fallback={});
    void flag(const QString &label,const QString &path,bool fallback=false);
    void color(const QString &label,const QString &path,const QString &fallback);
};
}
