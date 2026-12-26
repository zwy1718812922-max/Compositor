#include "cloud-ai.h"
#include <QCryptographicHash>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QRegularExpression>
#include <stdexcept>
#include <algorithm>
#include <cmath>
#include <limits>
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#include <wincred.h>
#endif

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void fail(const QString &message){throw std::runtime_error(message.toUtf8().constData());}
static void check(const std::function<bool()> &cancelled){if(cancelled&&cancelled())fail(QStringLiteral("任务已取消"));}
static bool imageFamily(const QString &model,const QString &name){return model==name||model.startsWith(name+s("-"));}
static bool extendedImage(const QString &model){for(const auto *name:{"gpt-image-2.5-sunburst","gpt-image-2.5-flare","gpt-image-2.6-sunburst","gpt-image-2.6-flare"})if(imageFamily(model,s(name)))return true;return false;}
bool cloudAiSupportsComplexity(const CloudAiConfig &c){return c.provider==s("openai")&&(imageFamily(c.model,s("gpt-image-2.6-sunburst"))||imageFamily(c.model,s("gpt-image-2.6-flare")));}
QStringList cloudAiQualities(const CloudAiConfig &c){if(c.provider!=s("openai"))return {};if(extendedImage(c.model))return {s("low"),s("medium"),s("high"),s("xhigh"),s("max"),s("auto")};if(imageFamily(c.model,s("gpt-image-2"))||imageFamily(c.model,s("gpt-image-1.5"))||imageFamily(c.model,s("gpt-image-1-mini")))return {s("low"),s("medium"),s("high"),s("auto")};return {};}
bool cloudAiSupportsBackground(const CloudAiConfig &c){return !cloudAiQualities(c).isEmpty();}
bool cloudAiSupportsMultiReference(const CloudAiConfig &c){return c.provider==s("ark")||c.provider==s("openai");}
struct ImageLimits {int edge=4096,minimumEdge=256; qint64 minimumPixels=65536,maximumPixels=16777216;double maximumRatio=16;};
static ImageLimits imageLimits(const CloudAiConfig &c){
    ImageLimits limits;
    if(c.provider==s("openai")){limits.edge=3840;limits.minimumPixels=655360;limits.maximumPixels=8294400;limits.maximumRatio=3;}
    else if(c.provider==s("ark")){limits.minimumPixels=3686400;if(c.model.contains(s("-4-0")))limits.minimumPixels=921600;else if(c.model.contains(s("-5-0-pro"))||c.model.contains(s("-5-0-flash"))){limits.minimumPixels=921600;limits.maximumPixels=4624220;}}
    else if(c.provider==s("hunyuan")&&c.model==s("hy-image-v3")){limits.edge=2048;limits.minimumEdge=512;limits.minimumPixels=262144;limits.maximumPixels=1048576;limits.maximumRatio=4;}
    return limits;
}
QSize cloudAiOutputSize(const CloudAiConfig &c,QSize reference,int longEdge){
    if(!reference.isValid())reference={1024,1024};const auto limits=imageLimits(c);const double ratio=std::clamp(double(reference.width())/reference.height(),1./limits.maximumRatio,limits.maximumRatio);
    const double desiredScale=longEdge>0?double(longEdge)/std::max(reference.width(),reference.height()):1.;const double preferredMinimum=c.provider==s("ark")&&limits.minimumPixels==3686400?4194304.:double(limits.minimumPixels);const double desiredPixels=std::clamp(double(reference.width())*reference.height()*desiredScale*desiredScale,preferredMinimum,double(limits.maximumPixels));
    double best=std::numeric_limits<double>::infinity();QSize result;
    const auto consider=[&](int width,int height){const qint64 pixels=qint64(width)*height;if(width<limits.minimumEdge||height<limits.minimumEdge||width>limits.edge||height>limits.edge||pixels<limits.minimumPixels||pixels>limits.maximumPixels||double(std::max(width,height))/std::min(width,height)>limits.maximumRatio)return;
        const double score=std::abs(std::log((double(width)/height)/ratio))*100+std::abs(std::log(double(pixels)/desiredPixels));if(score<best){best=score;result={width,height};}};
    if(c.provider==s("openai")&&!imageFamily(c.model,s("gpt-image-2"))&&!extendedImage(c.model)){for(auto size:{QSize(1024,1024),QSize(1536,1024),QSize(1024,1536)})consider(size.width(),size.height());}
    else for(int width=limits.minimumEdge;width<=limits.edge;width+=16){const int low=std::max(limits.minimumEdge,int(std::ceil(double(limits.minimumPixels)/width/16))*16),high=std::min(limits.edge,int(limits.maximumPixels/width/16)*16);if(low>high)continue;const int target=int(std::round(width/ratio/16))*16;for(int height:{target-16,target,target+16,low,high})consider(width,std::clamp(height,low,high));}
    if(!result.isValid())fail(QStringLiteral("无法为当前素材匹配合法的生成尺寸"));return result;
}
CloudAiConfig defaultCloudAiConfig(const QString &provider){
    if(provider==s("ark"))return {provider,s("https://ark.cn-beijing.volces.com/api/v3"),s("doubao-seedream-5-0-260128")};
    if(provider==s("hunyuan"))return {provider,s("https://tokenhub.tencentmaas.com/v1"),s("hy-image-v3.5-preview")};
    return {s("openai"),s("https://api.openai.com/v1"),s("gpt-image-2")};
}
CloudAiConfig loadCloudAiConfig(QSettings &settings,const QString &provider){auto c=defaultCloudAiConfig(provider);const auto prefix=s("cloudAi/")+c.provider+s("/");c.endpoint=settings.value(prefix+s("endpoint"),c.endpoint).toString();c.model=settings.value(prefix+s("model"),c.model).toString();return c;}
void saveCloudAiConfig(QSettings &settings,const CloudAiConfig &c){const auto prefix=s("cloudAi/")+c.provider+s("/");settings.setValue(prefix+s("endpoint"),c.endpoint);settings.setValue(prefix+s("model"),c.model);}
static bool isRestrictedHost(const QString &host){
    const auto lower=host.trimmed().toLower();
    if(lower==s("localhost")||lower.endsWith(s(".localhost"))||lower.endsWith(s(".local")))return true;
    QHostAddress address;if(!address.setAddress(lower))return false;
    return address.isLoopback()||address.isLinkLocal()||address.isUniqueLocalUnicast()||address.isMulticast()||address.isBroadcast()||address.isNull()||address.isInSubnet(QHostAddress(s("10.0.0.0")),8)||address.isInSubnet(QHostAddress(s("172.16.0.0")),12)||address.isInSubnet(QHostAddress(s("192.168.0.0")),16)||address.isInSubnet(QHostAddress(s("100.64.0.0")),10)||address.isInSubnet(QHostAddress(s("169.254.0.0")),16);
}
void validateCloudAiConfig(const CloudAiConfig &c,bool allowLoopback){
    const QUrl url(c.endpoint);const bool local=allowLoopback&&url.scheme()==s("http")&&(url.host()==s("127.0.0.1")||url.host()==s("::1"));
    if(!url.isValid()||url.host().isEmpty()||(!local&&(url.scheme()!=s("https")||isRestrictedHost(url.host())))||!url.userInfo().isEmpty()||url.hasQuery()||url.hasFragment())fail(QStringLiteral("接口地址必须是完整的 HTTPS 地址，不能包含密钥、查询参数或用户名。"));
    if(c.provider!=s("ark")&&c.provider!=s("hunyuan")&&c.provider!=s("openai"))fail(QStringLiteral("未知 AI 服务商"));
    if(c.model.trimmed().isEmpty()||c.model.size()>160)fail(QStringLiteral("请填写有效的 Model ID"));
    if(c.provider==s("hunyuan")&&c.model!=s("hy-image-v3")&&c.model!=s("hy-image-v3.5-preview"))fail(QStringLiteral("混元目前支持 hy-image-v3 和 hy-image-v3.5-preview。"));
}
QString cloudAiCredentialTarget(const QString &profile,const CloudAiConfig &c){auto endpoint=QUrl(c.endpoint).toString();while(endpoint.endsWith(QLatin1Char('/')))endpoint.chop(1);return s("PrismPhotoStudio/CloudAi/")+QString::fromLatin1(QCryptographicHash::hash(profile.toUtf8(),QCryptographicHash::Sha256).toHex())+s("/")+c.provider+s("/")+QString::fromLatin1(QCryptographicHash::hash(endpoint.toUtf8(),QCryptographicHash::Sha256).toHex());}
QByteArray readCloudAiCredential(const QString &target){
#ifdef Q_OS_WIN
    PCREDENTIALW credential=nullptr;if(!CredReadW(reinterpret_cast<LPCWSTR>(target.utf16()),CRED_TYPE_GENERIC,0,&credential)){if(GetLastError()==ERROR_NOT_FOUND)return {};fail(QStringLiteral("无法读取 Windows 凭据管理器"));}
    const QByteArray key(reinterpret_cast<const char *>(credential->CredentialBlob),credential->CredentialBlobSize);if(credential->CredentialBlob&&credential->CredentialBlobSize)SecureZeroMemory(credential->CredentialBlob,credential->CredentialBlobSize);CredFree(credential);return key;
#else
    Q_UNUSED(target);return {};
#endif
}
static bool validKeyBytes(const QByteArray &key){if(key.isEmpty()||key.size()>2560)return false;for(char ch:key)if(uchar(ch)<0x21||uchar(ch)>0x7e)return false;return true;}
void writeCloudAiCredential(const QString &target,const QByteArray &key){
    if(!validKeyBytes(key))fail(QStringLiteral("API Key 格式无效"));
#ifdef Q_OS_WIN
    CREDENTIALW credential{};credential.Type=CRED_TYPE_GENERIC;credential.TargetName=const_cast<LPWSTR>(reinterpret_cast<LPCWSTR>(target.utf16()));credential.CredentialBlobSize=DWORD(key.size());credential.CredentialBlob=reinterpret_cast<LPBYTE>(const_cast<char *>(key.constData()));credential.Persist=CRED_PERSIST_LOCAL_MACHINE;
    if(!CredWriteW(&credential,0))fail(QStringLiteral("无法保存到 Windows 凭据管理器，设置未完成。"));
#else
    Q_UNUSED(target);fail(QStringLiteral("此平台尚未接入安全凭据存储"));
#endif
}
void removeCloudAiCredential(const QString &target){
#ifdef Q_OS_WIN
    if(!CredDeleteW(reinterpret_cast<LPCWSTR>(target.utf16()),CRED_TYPE_GENERIC,0)&&GetLastError()!=ERROR_NOT_FOUND)fail(QStringLiteral("无法删除保存的密钥"));
#else
    Q_UNUSED(target);
#endif
}
CloudAiPayload cloudAiPayload(const CloudAiConfig &c,const CloudAiRequest &r){
    if(!r.background.isEmpty()&&(!cloudAiSupportsBackground(c)||!QStringList{s("auto"),s("opaque"),s("transparent")}.contains(r.background)))fail(QStringLiteral("当前模型不支持此背景选项，请选择支持透明背景的 OpenAI 图像模型。"));
    if(r.prompt.trimmed().isEmpty()||r.prompt.size()>8000)fail(QStringLiteral("请输入 1～8000 字的处理要求"));
    if(r.size.width()<256||r.size.height()<256||r.size.width()>4096||r.size.height()>4096||qint64(r.size.width())*r.size.height()>16777216)fail(QStringLiteral("输出尺寸超出支持范围"));
    if(r.png.size()+r.regionGuidePng.size()>8*1024*1024)fail(QStringLiteral("参考图 PNG 超过 8 MiB，请选择较小的素材；不会自动降低画质。"));
    if(!r.png.isEmpty()&&(!r.inputSize.isValid()||qint64(r.inputSize.width())*r.inputSize.height()>16777216))fail(QStringLiteral("参考图超过 1600 万像素限制；不会自动缩小。"));
    if(!r.extraReferencePngs.empty()){
        if(!cloudAiSupportsMultiReference(c))fail(QStringLiteral("当前服务商不支持多参考图融合，请切换至火山方舟 Seedream 或 OpenAI。"));
        if(r.extraReferencePngs.size()>2)fail(QStringLiteral("最多同时附带 2 张额外参考图。"));
        qint64 totalBytes=r.png.size()+r.regionGuidePng.size();
        for(const auto &extra:r.extraReferencePngs){
            if(extra.isEmpty())fail(QStringLiteral("参考图数据为空"));
            if(extra.size()>8*1024*1024)fail(QStringLiteral("单张额外参考图 PNG 超过 8 MiB，请选择较小的图层；不会自动降低画质。"));
            totalBytes+=extra.size();
        }
        if(totalBytes>16*1024*1024)fail(QStringLiteral("参考图总大小超过 16 MiB，请减少参考图或选择较小的图层；不会自动降低画质。"));
    }
    const QString data=r.png.isEmpty()?QString():s("data:image/png;base64,")+QString::fromLatin1(r.png.toBase64());
    QJsonArray references;if(!data.isEmpty())references.append(data);if(!r.regionGuidePng.isEmpty()){if(data.isEmpty())fail(QStringLiteral("局部修图缺少参考素材"));references.append(s("data:image/png;base64,")+QString::fromLatin1(r.regionGuidePng.toBase64()));}
    for(const auto &extra:r.extraReferencePngs)references.append(s("data:image/png;base64,")+QString::fromLatin1(extra.toBase64()));
    QJsonObject body{{s("model"),c.model},{s("prompt"),r.prompt},{s("size"),QString::number(r.size.width())+s("x")+QString::number(r.size.height())}};
    if(c.provider==s("ark")){body[s("response_format")]=s("b64_json");body[s("watermark")]=true;if(c.model.startsWith(s("doubao-seedream-5-0")))body[s("output_format")]=s("png");if(!c.model.contains(s("-pro"))&&!c.model.contains(s("-flash")))body[s("sequential_image_generation")]=s("disabled");if(!references.isEmpty())body[s("image")]=references.size()==1?references.at(0):QJsonValue(references);return {s("/images/generations"),body};}
    if(c.provider==s("hunyuan")){
        if(c.model==s("hy-image-v3")){if(qint64(r.size.width())*r.size.height()>1048576||r.size.width()<512||r.size.height()<512)fail(QStringLiteral("混元 v3 的输出不超过 100 万像素，请选择 1024 × 1024。"));if(!data.isEmpty())body[s("images")]=references;return {s("/wand/hunyuan-image/v3-generation"),body};}
        if(c.model!=s("hy-image-v3.5-preview"))fail(QStringLiteral("不支持此混元模型"));
        body.remove(s("prompt"));QJsonArray content{QJsonObject{{s("type"),s("text")},{s("text"),r.prompt}}};for(const auto &reference:references)content.append(QJsonObject{{s("type"),s("image_url")},{s("image_url"),QJsonObject{{s("url"),reference}}}});
        body[s("messages")]=QJsonArray{QJsonObject{{s("role"),s("user")},{s("content"),content}}};body[s("use_search_tool")]=QJsonObject{{s("value"),false}};if(!data.isEmpty())body[s("resize_max_pixels")]=r.inputSize.width()*r.inputSize.height();return {s("/wand/hunyuan-image/v35-generation"),body};
    }
    body[s("n")]=1;
    if(cloudAiSupportsBackground(c)){body[s("output_format")]=s("png");if(!r.background.isEmpty())body[s("background")]=r.background;
        if(r.background==s("transparent"))body[s("prompt")]=r.prompt+QStringLiteral("\n输出要求：使用真正透明的背景，保留透明和半透明边缘；不要绘制白色底、棋盘格图案或额外场景背景。保持主体的位置、比例和完整画幅。");
    }
    if(!r.quality.isEmpty()){if(!cloudAiQualities(c).contains(r.quality))fail(QStringLiteral("所选模型不支持此质量档位"));body[s("quality")]=r.quality;}
    if(!r.complexity.isEmpty()){if(!cloudAiSupportsComplexity(c)||!QStringList{s("low"),s("medium"),s("high")}.contains(r.complexity))fail(QStringLiteral("所选模型不支持此复杂度"));body[s("complexity")]=r.complexity;}
    if(imageFamily(c.model,s("gpt-image-2"))||extendedImage(c.model)){const auto limits=imageLimits(c);const qint64 pixels=qint64(r.size.width())*r.size.height();if(r.size.width()%16||r.size.height()%16||std::max(r.size.width(),r.size.height())>limits.edge||pixels<limits.minimumPixels||pixels>limits.maximumPixels||double(std::max(r.size.width(),r.size.height()))/std::min(r.size.width(),r.size.height())>3)fail(QStringLiteral("生成尺寸不符合当前 OpenAI 模型限制"));}
    if(r.automaticSize)body[s("size")]=s("auto");
    if(!references.isEmpty()){QJsonArray images;for(const auto &reference:references)images.append(QJsonObject{{s("image_url"),reference}});body[s("images")]=images;return {s("/images/edits"),body};}
    return {s("/images/generations"),body};
}
static CloudAiServiceFailure serviceFailure(int status,const QByteArray &bytes,const QByteArray &key,const QByteArray &requestBody){
    CloudAiServiceFailure result{status>=200&&status<300?QStringLiteral("服务返回业务错误，未自动重试。"):QStringLiteral("请求失败（HTTP %1），未自动重试。").arg(status),{}};
    if(status==401||status==403)result.summary=QStringLiteral("认证失败或模型无权限（HTTP %1）。").arg(status);
    if(status==429)result.summary=QStringLiteral("服务限流或额度不足（HTTP 429），未自动重试。");
    if(status==404)result.summary=QStringLiteral("接口或模型不存在（HTTP 404）；服务可能不支持此接口。");
    if(bytes.size()>256*1024)return result;
    const auto safeToken=[&](QString value,int limit){
        value=value.trimmed();
        if(value.isEmpty()||value.size()>limit||!QRegularExpression(s("^[A-Za-z0-9_.:-]{1,128}$")).match(value).hasMatch())return QString();
        if(value.startsWith(s("sk-"))||value.startsWith(s("ark-"))||(!key.isEmpty()&&value.contains(QString::fromUtf8(key))))return QString();
        return value;
    };
    const auto root=QJsonDocument::fromJson(bytes).object();
    const auto responseObj=root.value(s("Response")).toObject();
    auto error=root.value(s("error")).toObject();
    if(error.isEmpty())error=responseObj.value(s("Error")).toObject();
    auto code=safeToken(error.value(s("code")).toString(error.value(s("Code")).toString(root.value(s("code")).toString())),128);
    if(!code.isEmpty())result.summary+=s(" ")+code;
    const auto param=safeToken(error.value(s("param")).toString(),64);
    const auto type=safeToken(error.value(s("type")).toString(),64);
    const auto reqId=safeToken(root.value(s("request_id")).toString(responseObj.value(s("RequestId")).toString(error.value(s("request_id")).toString())),64);
    auto message=error.value(s("message")).toString(error.value(s("Message")).toString());if(message.isEmpty())message=root.value(s("message")).toString();
    if(!key.isEmpty())message.replace(QString::fromUtf8(key),QStringLiteral("[密钥已隐藏]"));
    message.replace(QRegularExpression(s("Bearer\\s+[A-Za-z0-9._~+/=-]+"),QRegularExpression::CaseInsensitiveOption),QStringLiteral("[密钥已隐藏]"));
    message=message.left(4096);
    const auto sent=QJsonDocument::fromJson(requestBody).object();QStringList prompts{sent.value(s("prompt")).toString()};for(const auto &entry:sent.value(s("messages")).toArray())for(const auto &part:entry.toObject().value(s("content")).toArray()){const auto text=part.toObject().value(s("text")).toString();if(!text.isEmpty())prompts.append(text);}for(const auto &prompt:prompts)if(!prompt.isEmpty()){message.replace(prompt,QStringLiteral("[提示词已隐藏]"));for(const auto &line:prompt.split(QLatin1Char('\n')))if(line.trimmed().size()>=4)message.replace(line.trimmed(),QStringLiteral("[提示词已隐藏]"));}
    message.replace(QRegularExpression(s("(?:https?://|data:image/)[^\\s\\\"<>]+")),QStringLiteral("[图片或地址已隐藏]"));
    message.replace(QRegularExpression(s("(?:sk-|ark-)[A-Za-z0-9_-]{12,}")),QStringLiteral("[密钥已隐藏]"));
    message.replace(QRegularExpression(s("[A-Za-z0-9+/=_-]{96,}")),QStringLiteral("[长数据已隐藏]"));
    QStringList extras;
    if(!param.isEmpty())extras<<QStringLiteral("param=%1").arg(param);
    if(!type.isEmpty()&&type!=code)extras<<QStringLiteral("type=%1").arg(type);
    if(!reqId.isEmpty())extras<<QStringLiteral("request_id=%1").arg(reqId);
    QString detail=message.simplified();
    if(!extras.isEmpty())detail=(detail.isEmpty()?QString():detail+s(" "))+s("(")+extras.join(s(", "))+s(")");
    result.detail=detail.left(900);return result;
}
static QByteArray request(const QUrl &url,const QByteArray &key,const QByteArray &body,const std::function<bool()> &cancelled,qint64 limit,int timeout){
    check(cancelled);QNetworkAccessManager manager;QNetworkRequest req(url);req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);req.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);req.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    if(!key.isEmpty()){if(!validKeyBytes(key))fail(QStringLiteral("API Key 格式无效"));req.setRawHeader("Authorization",QByteArray("Bearer ")+key);}if(!body.isEmpty())req.setHeader(QNetworkRequest::ContentTypeHeader,s("application/json"));
    auto *reply=body.isEmpty()?manager.get(req):manager.post(req,body);reply->setReadBufferSize(256*1024);QByteArray bytes;QString failure;QEventLoop loop;QTimer deadline,poll;deadline.setSingleShot(true);poll.setInterval(50);
    const auto abort=[&](const QString &error){if(failure.isEmpty())failure=error;reply->abort();};
    QObject::connect(reply,&QNetworkReply::readyRead,&loop,[&]{auto chunk=reply->readAll();if(bytes.size()+chunk.size()>limit){abort(QStringLiteral("服务返回的数据超过安全大小限制"));return;}bytes+=chunk;});
    QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    QObject::connect(&deadline,&QTimer::timeout,&loop,[&]{abort(QStringLiteral("请求超时，未自动重试；服务端可能仍在处理。"));});
    QObject::connect(&poll,&QTimer::timeout,&loop,[&]{if(cancelled&&cancelled())abort(QStringLiteral("任务已取消"));});deadline.start(timeout);poll.start();if(!reply->isFinished())loop.exec();
    if(failure.isEmpty()&&reply->bytesAvailable()>0){auto tail=reply->readAll();if(bytes.size()+tail.size()>limit)fail(QStringLiteral("服务返回的数据超过安全大小限制"));bytes+=tail;}
    check(cancelled);if(!failure.isEmpty())fail(failure);
    const auto statusAttr=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if(!statusAttr.isValid()){if(reply->error()==QNetworkReply::SslHandshakeFailedError)fail(QStringLiteral("TLS 安全连接校验失败，未自动重试。"));fail(QStringLiteral("网络连接中断，未自动重试。"));}
    const auto status=statusAttr.toInt();
    if(status<200||status>=300)throw CloudAiServiceError(serviceFailure(status,bytes,key,body));
    if(reply->error()!=QNetworkReply::NoError)fail(QStringLiteral("网络连接中断，未自动重试。"));return bytes;
}
void testCloudAiConnection(const CloudAiConfig &c,const QByteArray &key,const std::function<bool()> &cancelled,bool allowLoopback){validateCloudAiConfig(c,allowLoopback);if(key.isEmpty())fail(QStringLiteral("请先填写 API Key"));auto base=c.endpoint;while(base.endsWith(QLatin1Char('/')))base.chop(1);const auto bytes=request(QUrl(base+s("/models")),key,{},cancelled,2*1024*1024,15000);const auto json=QJsonDocument::fromJson(bytes);if(!json.isObject()||!json.object().value(s("data")).isArray())fail(QStringLiteral("接口返回了非标准模型列表，无法确认可用性。"));}
QByteArray generateCloudAi(const CloudAiConfig &c,const QByteArray &key,const CloudAiRequest &r,const std::function<bool()> &cancelled,bool allowLoopback,QJsonObject *usage){
    validateCloudAiConfig(c,allowLoopback);if(key.isEmpty())fail(QStringLiteral("请先到首选项 → AI 服务配置 API Key"));const auto payload=cloudAiPayload(c,r);auto base=c.endpoint;while(base.endsWith(QLatin1Char('/')))base.chop(1);
    const auto requestBody=QJsonDocument(payload.body).toJson(QJsonDocument::Compact);
    auto bytes=request(QUrl(base+payload.path),key,requestBody,cancelled,48LL*1024*1024,300000);check(cancelled);auto json=QJsonDocument::fromJson(bytes);if(!json.isObject())fail(QStringLiteral("服务返回了无效数据"));const auto object=json.object();
    if(object.value(s("error")).isObject()||object.value(s("Response")).toObject().value(s("Error")).isObject())throw CloudAiServiceError(serviceFailure(200,bytes,key,requestBody));
    if(usage){
        *usage={};const auto counts=object.value(s("usage")).toObject();
        for(auto name:{"input_tokens","output_tokens","total_tokens"}){
            const qint64 count=counts.value(s(name)).toInteger(-1);
            if(count>=0&&count<=1000000000)(*usage)[s(name)]=count;
        }
    }
    bytes.clear();
    const auto first=object.value(s("data")).toArray().at(0).toObject();const auto encoded=first.value(s("b64_json")).toString();if(!encoded.isEmpty()){const auto result=QByteArray::fromBase64Encoding(encoded.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);if(!result||result.decoded.size()>32*1024*1024)fail(QStringLiteral("服务返回的图片无效或过大"));return result.decoded;}
    auto url=first.value(s("url")).toString();if(c.provider==s("hunyuan")&&c.model==s("hy-image-v3.5-preview")){const auto choice=object.value(s("choices")).toArray().at(0).toObject();url=choice.value(s("delta")).toObject().value(s("image")).toObject().value(s("url")).toString();if(url.isEmpty())url=choice.value(s("message")).toObject().value(s("image")).toObject().value(s("url")).toString();}
    const QUrl download(url);const bool local=allowLoopback&&download.scheme()==s("http")&&(download.host()==s("127.0.0.1")||download.host()==s("::1"));if(!download.isValid()||download.host().isEmpty()||(!local&&(download.scheme()!=s("https")||isRestrictedHost(download.host())))||!download.userInfo().isEmpty())fail(QStringLiteral("服务未返回有效的图片地址"));
    // Image CDN requests intentionally carry no API credential.
    return request(download,{},{},cancelled,32LL*1024*1024,60000);
}
}
