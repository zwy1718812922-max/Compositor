#include "pipe.h"
#include <QByteArray>
#include <QJsonDocument>
#include <QPointer>
#include <QRegularExpression>
#include <QtEndian>
#include <atomic>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#include <sddl.h>
#endif

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static QJsonObject failure(const char *code,const char *message){return {{s("ok"),false},{s("code"),s(code)},{s("error"),s(message)}};}
#ifdef Q_OS_WIN
struct AutomationPipe::Impl {
    HANDLE stop=CreateEventW(nullptr,TRUE,FALSE,nullptr),pipe=INVALID_HANDLE_VALUE;
    QString name;QByteArray token;QObject *owner=nullptr;Dispatch dispatch;std::thread worker;
    struct Pending {HANDLE ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);QByteArray response;~Pending(){if(ready)CloseHandle(ready);}};
    Impl(QObject *parent,const QString &pipeName,const QString &secret,Dispatch callback):name(pipeName),token(secret.toLatin1()),owner(parent),dispatch(std::move(callback)){
        if(!stop)throw std::runtime_error("Cannot create automation stop event");
        try{pipe=create();worker=std::thread([this]{serve();});}catch(...){if(pipe!=INVALID_HANDLE_VALUE)CloseHandle(pipe);CloseHandle(stop);if(!token.isEmpty())SecureZeroMemory(token.data(),size_t(token.size()));throw;}
    }
    ~Impl(){SetEvent(stop);if(worker.joinable())worker.join();if(pipe!=INVALID_HANDLE_VALUE){CloseHandle(pipe);pipe=INVALID_HANDLE_VALUE;}CloseHandle(stop);if(!token.isEmpty())SecureZeroMemory(token.data(),size_t(token.size()));}
    HANDLE create(){HANDLE processToken=nullptr;if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&processToken))throw std::runtime_error("Cannot read current user token");DWORD size=0;GetTokenInformation(processToken,TokenUser,nullptr,0,&size);std::vector<BYTE> bytes(size);const BOOL read=GetTokenInformation(processToken,TokenUser,bytes.data(),size,&size);CloseHandle(processToken);if(!read)throw std::runtime_error("Cannot read current user SID");LPWSTR sid=nullptr;if(!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(bytes.data())->User.Sid,&sid))throw std::runtime_error("Cannot format current user SID");
        const auto sddl=QStringLiteral("D:P(D;;GA;;;NU)(A;;GA;;;")+QString::fromWCharArray(sid)+QLatin1Char(')');LocalFree(sid);PSECURITY_DESCRIPTOR descriptor=nullptr;if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(reinterpret_cast<LPCWSTR>(sddl.utf16()),SDDL_REVISION_1,&descriptor,nullptr))throw std::runtime_error("Cannot create automation ACL");SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES),descriptor,FALSE};const auto full=QStringLiteral("\\\\.\\pipe\\")+name;
        HANDLE handle=CreateNamedPipeW(reinterpret_cast<LPCWSTR>(full.utf16()),PIPE_ACCESS_DUPLEX|FILE_FLAG_OVERLAPPED|FILE_FLAG_FIRST_PIPE_INSTANCE,PIPE_TYPE_BYTE|PIPE_READMODE_BYTE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS,1,4096,4096,0,&attributes);LocalFree(descriptor);if(handle==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot own automation named pipe");return handle;
    }
    bool wait(OVERLAPPED &overlapped,DWORD &transferred,DWORD timeout=35000){HANDLE handles[2]{stop,overlapped.hEvent};const auto status=WaitForMultipleObjects(2,handles,FALSE,timeout);if(status!=WAIT_OBJECT_0+1){CancelIoEx(pipe,&overlapped);GetOverlappedResult(pipe,&overlapped,&transferred,TRUE);return false;}return GetOverlappedResult(pipe,&overlapped,&transferred,FALSE);}
    bool transfer(QByteArray &bytes,bool write,DWORD timeout=35000){qsizetype at=0;while(at<bytes.size()){OVERLAPPED overlapped{};overlapped.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!overlapped.hEvent)return false;DWORD count=0;const BOOL done=write?WriteFile(pipe,bytes.constData()+at,DWORD(bytes.size()-at),&count,&overlapped):ReadFile(pipe,bytes.data()+at,DWORD(bytes.size()-at),&count,&overlapped);const auto error=GetLastError();const bool ok=done||(error==ERROR_IO_PENDING&&wait(overlapped,count,timeout));CloseHandle(overlapped.hEvent);if(!ok||!count)return false;at+=count;}return true;}
    QJsonObject request(const QByteArray &bytes){QJsonParseError error;const auto parsed=QJsonDocument::fromJson(bytes,&error);if(error.error!=QJsonParseError::NoError||!parsed.isObject())return failure("INVALID_REQUEST","Request must be a JSON object");const auto input=parsed.object();const auto supplied=input.value(s("token")).toString().toLatin1();quint32 difference=quint32(supplied.size()^token.size());for(qsizetype i=0;i<token.size();++i)difference|=quint8(i<supplied.size()?supplied[i]:0)^quint8(token[i]);if(difference)return failure("UNAUTHORIZED","Invalid automation token");
        if(input.value(s("version"))!=1||!input.value(s("method")).isString()||!input.value(s("args")).isObject())return failure("INVALID_REQUEST","Invalid automation protocol");
        auto pending=std::make_shared<Pending>();if(!pending->ready)return failure("HOST_CLOSED","Host unavailable");const auto method=input.value(s("method")).toString();const auto args=input.value(s("args")).toObject();auto *context=owner;const auto callback=dispatch;
        if(!context||WaitForSingleObject(stop,0)==WAIT_OBJECT_0)return failure("HOST_CLOSED","Host closed");const bool queued=QMetaObject::invokeMethod(context,[pending,callback,method,args]{QJsonObject result;try{result=callback(method,args);}catch(const std::exception &e){result=failure("AUTOMATION_ERROR","Native command failed");result[s("error")]=QString::fromUtf8(e.what());}catch(...){result=failure("AUTOMATION_ERROR","Native command failed");}pending->response=QJsonDocument(result).toJson(QJsonDocument::Compact);SetEvent(pending->ready);},Qt::QueuedConnection);
        if(!queued)return failure("HOST_CLOSED","Host closed");HANDLE handles[2]{stop,pending->ready};const auto result=WaitForMultipleObjects(2,handles,FALSE,30000);if(result==WAIT_OBJECT_0)return failure("HOST_CLOSED","Host closed");if(result!=WAIT_OBJECT_0+1)return failure("OUTCOME_UNKNOWN","Read the document or retry the original operationId");return QJsonDocument::fromJson(pending->response).object();
    }
    void serve(){while(WaitForSingleObject(stop,0)!=WAIT_OBJECT_0){OVERLAPPED connection{};connection.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!connection.hEvent)break;DWORD count=0;const BOOL connected=ConnectNamedPipe(pipe,&connection);const auto error=GetLastError();const bool ready=connected||error==ERROR_PIPE_CONNECTED||(error==ERROR_IO_PENDING&&wait(connection,count,INFINITE));CloseHandle(connection.hEvent);
            if(ready){QByteArray prefix(4,'\0');if(transfer(prefix,false)){const auto length=qFromLittleEndian<quint32>(prefix.constData());if(length>=2&&length<=128*1024){QByteArray body(length,'\0');if(transfer(body,false)){auto response=QJsonDocument(request(body)).toJson(QJsonDocument::Compact);if(response.size()>8*1024*1024)response=QJsonDocument(failure("LIMIT_EXCEEDED","Response exceeds limit")).toJson(QJsonDocument::Compact);qToLittleEndian(quint32(response.size()),prefix.data());if(transfer(prefix,true)&&transfer(response,true)){QByteArray clientClosed(1,'\0');transfer(clientClosed,false,2000);}}}}}
            DisconnectNamedPipe(pipe);
        }if(pipe!=INVALID_HANDLE_VALUE){CloseHandle(pipe);pipe=INVALID_HANDLE_VALUE;}}
};
#else
struct AutomationPipe::Impl {};
#endif
std::unique_ptr<AutomationPipe> AutomationPipe::fromEnvironment(QObject *owner,Dispatch dispatch){const auto name=qEnvironmentVariable("COMPOSITOR_AUTOMATION_PIPE"),token=qEnvironmentVariable("COMPOSITOR_AUTOMATION_TOKEN");qunsetenv("COMPOSITOR_AUTOMATION_PIPE");qunsetenv("COMPOSITOR_AUTOMATION_TOKEN");if(name.isEmpty()&&token.isEmpty())return {};static const QRegularExpression namePattern(QStringLiteral("^compositor-[a-zA-Z0-9-]{1,64}$")),tokenPattern(QStringLiteral("^[a-f0-9]{64}$"));if(!namePattern.match(name).hasMatch()||!tokenPattern.match(token).hasMatch())throw std::runtime_error("Invalid opt-in automation environment");return std::unique_ptr<AutomationPipe>(new AutomationPipe(owner,name,token,std::move(dispatch)));}
AutomationPipe::AutomationPipe(QObject *owner,const QString &name,const QString &token,Dispatch dispatch){
#ifdef Q_OS_WIN
    impl_=std::make_unique<Impl>(owner,name,token,std::move(dispatch));
#else
    Q_UNUSED(owner);Q_UNUSED(name);Q_UNUSED(token);Q_UNUSED(dispatch);throw std::runtime_error("Native automation pipe requires Windows");
#endif
}
AutomationPipe::~AutomationPipe()=default;
}
