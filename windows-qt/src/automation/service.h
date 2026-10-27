#pragma once
#include "domain/document.h"
#include <QJsonObject>
#include <QHash>
#include <deque>

namespace compositor {
class AutomationService {
public:
    struct Adapter {
        std::function<std::vector<std::shared_ptr<Document>>()> documents;
        std::function<QString()> current;
        std::function<bool()> busy;
        std::function<bool(const QString &)> activate;
        std::function<void(const QJsonObject &)> create;
        std::function<void()> changed;
    };
    explicit AutomationService(Adapter adapter):adapter_(std::move(adapter)){}
    QJsonObject invoke(const QString &method,const QJsonObject &args);
private:
    struct Completed { QByteArray signature; QJsonObject result; };
    Adapter adapter_;
    bool running_ = false;
    QHash<QString,Completed> completed_;
    std::deque<QString> completedOrder_;
    QJsonObject describe(const std::shared_ptr<Document> &document) const;
};
void applyAutomationOperations(Document &document,const QJsonArray &operations);
}
