#pragma once
#include <QJsonObject>
#include <QObject>
#include <functional>
#include <memory>

namespace compositor {
class AutomationPipe {
public:
    using Dispatch=std::function<QJsonObject(const QString &,const QJsonObject &)>;
    static std::unique_ptr<AutomationPipe> fromEnvironment(QObject *owner,Dispatch dispatch);
    ~AutomationPipe();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    AutomationPipe(QObject *owner,const QString &name,const QString &token,Dispatch dispatch);
};
}
