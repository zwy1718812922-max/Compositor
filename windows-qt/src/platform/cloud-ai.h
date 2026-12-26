#pragma once
#include <QJsonObject>
#include <QSettings>
#include <QSize>
#include <QUrl>
#include <functional>
#include <stdexcept>
#include <vector>

namespace compositor {
struct CloudAiConfig { QString provider, endpoint, model; };
struct CloudAiRequest { QString prompt; QSize size; QByteArray png; QSize inputSize; QByteArray regionGuidePng; QString quality,complexity,background; std::vector<QByteArray> extraReferencePngs; bool automaticSize=false; };
struct CloudAiPayload { QString path; QJsonObject body; };
// Only the safe summary is exposed through what() and diagnostic logs. The
// redacted provider explanation is delivered to the requesting panel in memory.
struct CloudAiServiceFailure {QString summary,detail;};
class CloudAiServiceError : public std::runtime_error {
public:
    CloudAiServiceFailure failure;
    explicit CloudAiServiceError(CloudAiServiceFailure value):std::runtime_error(value.summary.toUtf8().constData()),failure(std::move(value)){}
};
QStringList cloudAiQualities(const CloudAiConfig &config);
bool cloudAiSupportsComplexity(const CloudAiConfig &config);
bool cloudAiSupportsBackground(const CloudAiConfig &config);
bool cloudAiSupportsMultiReference(const CloudAiConfig &config);
QSize cloudAiOutputSize(const CloudAiConfig &config,QSize reference,int longEdge=0);
CloudAiConfig defaultCloudAiConfig(const QString &provider);
CloudAiConfig loadCloudAiConfig(QSettings &settings,const QString &provider);
void saveCloudAiConfig(QSettings &settings,const CloudAiConfig &config);
QString cloudAiCredentialTarget(const QString &profile,const CloudAiConfig &config);
QByteArray readCloudAiCredential(const QString &target);
void writeCloudAiCredential(const QString &target,const QByteArray &key);
void removeCloudAiCredential(const QString &target);
void validateCloudAiConfig(const CloudAiConfig &config,bool allowLoopback=false);
CloudAiPayload cloudAiPayload(const CloudAiConfig &config,const CloudAiRequest &request);
// Blocking worker-only API. No retries, redirects, cookies or disk cache.
QByteArray generateCloudAi(const CloudAiConfig &config,const QByteArray &key,const CloudAiRequest &request,
    const std::function<bool()> &cancelled={},bool allowLoopback=false,QJsonObject *usage=nullptr);
void testCloudAiConnection(const CloudAiConfig &config,const QByteArray &key,
    const std::function<bool()> &cancelled={},bool allowLoopback=false);
}
