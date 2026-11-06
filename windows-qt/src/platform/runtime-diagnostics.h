#pragma once
#include <QJsonObject>
#include <QString>
#include <memory>

namespace compositor {
// One process-wide session. Create before the main window and destroy after it.
class RuntimeDiagnostics final {
public:
    explicit RuntimeDiagnostics(const QString &profile);
    ~RuntimeDiagnostics();
    RuntimeDiagnostics(const RuntimeDiagnostics &)=delete;
    RuntimeDiagnostics &operator=(const RuntimeDiagnostics &)=delete;
    bool available() const;
    QString directory() const;
    static QString currentDirectory();
    static void record(const char *level,const char *event,const QString &message={},const QJsonObject &details={}) noexcept;
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
