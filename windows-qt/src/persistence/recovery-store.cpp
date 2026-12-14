#include "recovery-store.h"
#include "project-store.h"
#include <QCryptographicHash>
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutexLocker>
#include <QSaveFile>
#include <QTemporaryFile>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
static QByteArray sha(const QString &path){QFile file(path);if(!file.open(QIODevice::ReadOnly))return {};QCryptographicHash hash(QCryptographicHash::Sha256);if(!hash.addData(&file))return {};return hash.result().toHex();}
static bool identifier(const QString &id){QUuid uuid(id);return !uuid.isNull()&&uuid.toString(QUuid::WithoutBraces)==id;}
static QJsonObject journal(const QString &path){QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>1024*1024)return {};const auto envelope=QJsonDocument::fromJson(file.readAll()).object();const auto payload=envelope.value(s("payload")).toObject();const auto bytes=QJsonDocument(payload).toJson(QJsonDocument::Compact);if(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()!=envelope.value(s("sha256")).toString().toLatin1())return {};return payload;}
RecoveryStore::RecoveryStore(const QString &profile,qint64 quota):quota_(quota){
    require(quota>0,"Invalid recovery quota");root_=QDir(profile).filePath(s("Recovery"));require(QDir().mkpath(root_),"Cannot create recovery root");
    session_=QDir(root_).filePath(QString::number(QCoreApplication::applicationPid())+QLatin1Char('-')+QUuid::createUuid().toString(QUuid::WithoutBraces));require(QDir().mkpath(session_),"Cannot create recovery session");lock_=std::make_unique<QLockFile>(QDir(session_).filePath(s("session.lock")));lock_->setStaleLockTime(0);require(lock_->tryLock(),"Cannot own recovery session");
}
RecoveryStore::~RecoveryStore(){
    if(lock_){lock_->unlock();lock_.reset();}
    if(!session_.isEmpty()&&QDir(session_).entryList({s("*.journal"),s("*.ccompx")},QDir::Files).isEmpty())QDir(session_).removeRecursively();
}
quint64 RecoveryStore::epoch(const QString &document){require(identifier(document),"Invalid recovery document ID");QMutexLocker guard(&mutex_);return epochs_[document];}
void RecoveryStore::invalidate(const QString &document){require(identifier(document),"Invalid recovery document ID");QMutexLocker guard(&mutex_);++epochs_[document];}
void RecoveryStore::checkpoint(const QString &document,const Snapshot &snapshot,quint64 expectedEpoch,const std::function<bool()> &cancelled){require(identifier(document),"Invalid recovery document ID");
    auto valid=[&]{QMutexLocker guard(&mutex_);return epochs_[document]==expectedEpoch&&!(cancelled&&cancelled());};require(valid(),"Checkpoint superseded");
    QTemporaryDir staging(QDir(session_).filePath(s("stage-XXXXXX")));require(staging.isValid(),"Cannot stage checkpoint");const auto staged=staging.filePath(s("checkpoint.ccompx"));ProjectStore::save(staged,snapshot,false,[&]{return !valid();});const auto stagedHash=sha(staged);require(stagedHash.size()==64&&valid(),"Checkpoint superseded");
    QMutexLocker guard(&mutex_);require(epochs_[document]==expectedEpoch&&!(cancelled&&cancelled()),"Late checkpoint rejected");const auto journalPath=QDir(session_).filePath(document+s(".journal"));const auto previous=journal(journalPath);const int next=1-previous.value(s("slot")).toInt(1);const auto target=QDir(session_).filePath(document+QLatin1Char('-')+QString::number(next)+s(".ccompx"));
    const auto stagePrefix=QDir::cleanPath(staging.path())+QLatin1Char('/');const auto targetClean=QDir::cleanPath(target);
    qint64 used=0;QDirIterator files(session_,QDir::Files|QDir::NoSymLinks,QDirIterator::Subdirectories);while(files.hasNext()){files.next();const auto p=QDir::cleanPath(files.filePath());if(p.startsWith(stagePrefix)||p==targetClean)continue;used+=files.fileInfo().size();}require(used+QFileInfo(staged).size()<=quota_,"Recovery session quota exceeded");
    QFile input(staged);require(input.open(QIODevice::ReadOnly),"Cannot read staged checkpoint");QSaveFile output(target);require(output.open(QIODevice::WriteOnly),"Cannot open checkpoint target");while(!input.atEnd()){require(!(cancelled&&cancelled()),"Checkpoint cancelled");const auto bytes=input.read(1024*1024);require(!bytes.isEmpty()&&output.write(bytes)==bytes.size(),"Checkpoint copy failed");}require(!(cancelled&&cancelled()),"Checkpoint cancelled");require(output.commit(),"Checkpoint replacement failed");
    QJsonObject payload{{s("document"),document},{s("slot"),next},{s("sha256"),QString::fromLatin1(stagedHash)},{s("previousSlot"),previous.value(s("slot"))},{s("previousSha256"),previous.value(s("sha256"))},{s("name"),snapshot.properties.value(s("name")).toString(QStringLiteral("未命名"))}};
    const auto bytes=QJsonDocument(payload).toJson(QJsonDocument::Compact);const auto envelope=QJsonDocument(QJsonObject{{s("payload"),payload},{s("sha256"),QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())}}).toJson(QJsonDocument::Compact);QSaveFile commit(journalPath);require(commit.open(QIODevice::WriteOnly)&&commit.write(envelope)==envelope.size()&&commit.commit(),"Checkpoint journal commit failed");
    // The receipt is an independent copy of the last committed generation and its hashes.
    QSaveFile receipt(journalPath+s(".receipt"));
    if(receipt.open(QIODevice::WriteOnly)&&receipt.write(envelope)==envelope.size())receipt.commit();
}
std::vector<RecoveryStore::Candidate> RecoveryStore::candidates() const {std::vector<Candidate> result;
    for(const auto &directory:QDir(root_).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks)){if(directory.absoluteFilePath()==session_)continue;QLockFile sessionLock(QDir(directory.absoluteFilePath()).filePath(s("session.lock")));sessionLock.setStaleLockTime(0);if(!sessionLock.tryLock())continue;
        const QDir session(directory.absoluteFilePath());
        QSet<QString> documents;
        for(const auto &name:session.entryList({s("*.journal"),s("*-0.ccompx"),s("*-1.ccompx")},QDir::Files|QDir::NoSymLinks)){
            const auto id=name.left(36);
            if(identifier(id)&&(name==id+s(".journal")||name==id+s("-0.ccompx")||name==id+s("-1.ccompx")))documents.insert(id);
        }
        for(const auto &document:documents){
            const QFileInfo entry(session.filePath(document+s(".journal")));
            if(entry.isSymLink())continue;
            QLockFile claim(QDir(directory.absoluteFilePath()).filePath(document+s(".claim.lock")));claim.setStaleLockTime(0);if(!claim.tryLock())continue;
            if(QFileInfo(entry.absoluteFilePath()+s(".receipt")).isSymLink())continue;
            auto record=journal(entry.absoluteFilePath());bool found=false;
            if(record.value(s("document"))!=document){
                const auto receipt=journal(entry.absoluteFilePath()+s(".receipt"));
                if(receipt.value(s("document"))==document){
                    const auto slot=receipt.value(s("slot")).toInt(-1);
                    const auto path=QDir(directory.absoluteFilePath()).filePath(document+QLatin1Char('-')+QString::number(slot)+s(".ccompx"));
                    const auto other=QDir(directory.absoluteFilePath()).filePath(document+QLatin1Char('-')+QString::number(1-slot)+s(".ccompx"));
                    if((slot==0||slot==1)&&!QFileInfo(path).isSymLink()&&!QFileInfo(other).isSymLink()&&
                       sha(path)==receipt.value(s("sha256")).toString().toLatin1()&&QFileInfo::exists(path)&&
                       (!QFileInfo::exists(other)||sha(other)==receipt.value(s("previousSha256")).toString().toLatin1()))record=receipt;
                }
            }
            if(record.value(s("document"))==document){for(int generation=0;generation<2;++generation){const auto key=generation?s("previousSlot"):s("slot");if(!record.value(key).isDouble())continue;const int slot=record.value(key).toInt(-1);if(slot<0||slot>1)continue;const auto path=QDir(directory.absoluteFilePath()).filePath(document+QLatin1Char('-')+QString::number(slot)+s(".ccompx"));const auto expected=record.value(generation?s("previousSha256"):s("sha256")).toString().toLatin1();if(expected.size()==64&&!QFileInfo(path).isSymLink()&&sha(path)==expected){result.push_back({directory.absoluteFilePath(),document,path,record.value(s("name")).toString(QStringLiteral("未命名")),generation==1});found=true;break;}}}
            if(!found)for(int slot=0;slot<2;++slot){
                const auto path=QDir(directory.absoluteFilePath()).filePath(document+QLatin1Char('-')+QString::number(slot)+s(".ccompx"));
                QLockFile lock(path+s(".claim.lock"));lock.setStaleLockTime(0);
                if(!QFileInfo(path).isFile()||QFileInfo(path).isSymLink()||!lock.tryLock())continue;
                try{
                    ProjectStore::load(path,std::make_shared<PagePool>());
                    result.push_back({directory.absoluteFilePath(),document,path,QStringLiteral("待核对的恢复副本 %1").arg(slot+1),true,slot});
                }catch(const std::exception &){}
            }
        }
    }return result;
}
#ifdef Q_OS_WIN
static constexpr Qt::CaseSensitivity RecoveryPathCase=Qt::CaseInsensitive;
#else
static constexpr Qt::CaseSensitivity RecoveryPathCase=Qt::CaseSensitive;
#endif
Snapshot RecoveryStore::recover(const Candidate &candidate,std::shared_ptr<PagePool> pool) const {const auto rootCanonical=QFileInfo(root_).canonicalFilePath();const auto canonicalSession=QFileInfo(candidate.session).canonicalFilePath();const auto canonicalPath=QFileInfo(candidate.path).canonicalFilePath();require(!rootCanonical.isEmpty()&&!canonicalSession.isEmpty()&&!canonicalPath.isEmpty()&&!QFileInfo(candidate.session).isSymLink()&&!QFileInfo(candidate.path).isSymLink()&&canonicalSession.startsWith(rootCanonical+QLatin1Char('/'),RecoveryPathCase)&&canonicalPath.startsWith(canonicalSession+QLatin1Char('/'),RecoveryPathCase)&&identifier(candidate.document),"Recovery path not owned");QLockFile sessionLock(QDir(candidate.session).filePath(s("session.lock")));sessionLock.setStaleLockTime(0);require(sessionLock.tryLock(),"Recovery session is active");
    const auto claimPath=candidate.unrankedSlot<0?QDir(candidate.session).filePath(candidate.document+s(".claim.lock")):candidate.path+s(".claim.lock");
    QMutexLocker guard(&mutex_);require(!claims_.contains(claimPath),"Recovery already claimed");auto claim=std::make_shared<QLockFile>(claimPath);claim->setStaleLockTime(0);require(claim->tryLock(),"Recovery already claimed");
    auto result=ProjectStore::load(candidate.path,std::move(pool));claims_[claimPath]=claim;return result;
}
void RecoveryStore::releaseRecovered(const Candidate &candidate,bool discard){QMutexLocker guard(&mutex_);const auto rootCanonical=QFileInfo(root_).canonicalFilePath();const auto canonicalSession=QFileInfo(candidate.session).canonicalFilePath();require(!rootCanonical.isEmpty()&&!canonicalSession.isEmpty()&&!QFileInfo(candidate.session).isSymLink()&&canonicalSession.startsWith(rootCanonical+QLatin1Char('/'),RecoveryPathCase)&&identifier(candidate.document),"Recovery path not owned");const auto claimPath=candidate.unrankedSlot<0?QDir(candidate.session).filePath(candidate.document+s(".claim.lock")):candidate.path+s(".claim.lock");require(claims_.contains(claimPath),"Recovery claim not owned");
    if(discard){QLockFile sessionLock(QDir(candidate.session).filePath(s("session.lock")));sessionLock.setStaleLockTime(0);require(sessionLock.tryLock(),"Recovery session became active");const QStringList suffixes=candidate.unrankedSlot<0?QStringList{s("-0.ccompx"),s("-1.ccompx"),s(".journal"),s(".journal.receipt")}:QStringList{QLatin1Char('-')+QString::number(candidate.unrankedSlot)+s(".ccompx")};
        for(const auto &suffix:suffixes){const auto path=QDir(candidate.session).filePath(candidate.document+suffix);require(!QFileInfo(path).isSymLink(),"Refuse recovery symlink");if(QFile::exists(path))require(QFile::remove(path),"Cannot clear recovered source");}}
    claims_.remove(claimPath);
}
void RecoveryStore::discardOwned(const QString &document){require(identifier(document),"Invalid recovery document ID");QMutexLocker guard(&mutex_);++epochs_[document];for(const auto &suffix:{s("-0.ccompx"),s("-1.ccompx"),s(".journal"),s(".journal.receipt")}){const auto path=QDir(session_).filePath(document+suffix);require(!QFileInfo(path).isSymLink(),"Refuse recovery symlink");if(QFile::exists(path))require(QFile::remove(path),"Cannot remove owned recovery file");}}
}
