#include "ai-service-settings.h"
#include "platform/cloud-ai.h"
#include <QCheckBox>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <atomic>
#include <memory>
namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
AiServiceSettings::AiServiceSettings(QSettings *settings,QWidget *parent):QWidget(parent),settings_(settings){
    setObjectName(s("ai-service-settings"));auto *layout=new QVBoxLayout(this);auto *note=new QLabel(QStringLiteral("API Key 保存在本机 Windows 凭据管理器。切换接口地址需重新配置对应密钥。"),this);note->setWordWrap(true);layout->addWidget(note);auto *tabs=new QTabWidget(this);layout->addWidget(tabs);
    const QStringList providers{s("ark"),s("hunyuan"),s("openai")},names{QStringLiteral("火山方舟"),QStringLiteral("腾讯混元"),s("OpenAI")};
    for(int i=0;i<3;++i){auto &f=fields_[i];f.provider=providers[i];const auto config=loadCloudAiConfig(*settings_,f.provider);auto *page=new QWidget(tabs);auto *form=new QFormLayout(page);form->setRowWrapPolicy(QFormLayout::WrapAllRows);f.endpoint=new QLineEdit(config.endpoint,page);f.model=new QLineEdit(config.model,page);f.endpoint->setMaxLength(2048);f.model->setMaxLength(160);f.key=new QLineEdit(page);f.key->setEchoMode(QLineEdit::Password);f.key->setMaxLength(2560);f.key->setPlaceholderText(QStringLiteral("输入新密钥；留空保留当前地址的已存密钥"));f.endpoint->setObjectName(f.provider+s("-ai-endpoint"));f.model->setObjectName(f.provider+s("-ai-model"));f.key->setObjectName(f.provider+s("-ai-key"));form->addRow(QStringLiteral("接口地址"),f.endpoint);form->addRow(s("Model ID"),f.model);form->addRow(f.provider==s("hunyuan")?QStringLiteral("TokenHub API Key"):s("API Key"),f.key);f.remove=new QCheckBox(QStringLiteral("删除当前地址保存的密钥（确定后生效）"),page);form->addRow(f.remove);auto *test=new QPushButton(QStringLiteral("检查连接（只读模型列表，不生图）"),page);form->addRow(test);f.status=new QLabel(page);f.status->setWordWrap(true);f.status->setTextFormat(Qt::PlainText);form->addRow(f.status);tabs->addTab(page,names[i]);
        auto showSaved=[this,i]{auto &field=fields_[i];try{CloudAiConfig c{field.provider,field.endpoint->text().trimmed(),field.model->text().trimmed()};auto saved=readCloudAiCredential(cloudAiCredentialTarget(settings_->fileName(),c));const bool hasSaved=!saved.isEmpty();saved.fill('\0');field.status->setText(hasSaved?QStringLiteral("此地址已保存密钥"):QStringLiteral("此地址尚未保存密钥"));}catch(const std::exception &e){field.status->setText(QString::fromUtf8(e.what()));}};showSaved();connect(f.endpoint,&QLineEdit::editingFinished,this,showSaved);
        connect(f.key,&QLineEdit::textEdited,this,[this,i](const QString &text){if(!text.trimmed().isEmpty())fields_[i].remove->setChecked(false);});
        connect(f.remove,&QCheckBox::toggled,this,[this,i](bool checked){if(checked)fields_[i].key->clear();});
        connect(test,&QPushButton::clicked,this,[this,i,test]{auto &field=fields_[i];try{CloudAiConfig c{field.provider,field.endpoint->text().trimmed(),field.model->text().trimmed()};validateCloudAiConfig(c);auto key=field.key->text().trimmed().toUtf8();if(key.isEmpty()&&!field.remove->isChecked())key=readCloudAiCredential(cloudAiCredentialTarget(settings_->fileName(),c));if(key.isEmpty())throw std::runtime_error(QStringLiteral("请先填写 API Key").toUtf8().constData());test->setEnabled(false);field.status->setText(QStringLiteral("正在读取模型列表…"));auto cancel=std::make_shared<std::atomic_bool>(false);auto sharedKey=std::make_shared<QByteArray>(std::move(key));auto destroyedConn=connect(this,&QObject::destroyed,[cancel]{cancel->store(true);});auto *watcher=new QFutureWatcher<QString>(this);connect(watcher,&QFutureWatcher<QString>::finished,this,[this,i,test,watcher,destroyedConn]{disconnect(destroyedConn);fields_[i].status->setText(watcher->result());test->setEnabled(true);watcher->deleteLater();});watcher->setFuture(QtConcurrent::run([c,sharedKey,cancel]{const auto wipe=qScopeGuard([sharedKey]{sharedKey->fill('\0');});try{testCloudAiConnection(c,*sharedKey,[cancel]{return cancel->load();});return QStringLiteral("认证与模型列表接口可用。未执行生图，不能据此确认生成额度。");}catch(const std::exception &e){return QString::fromUtf8(e.what());}}));}catch(const std::exception &e){field.status->setText(QString::fromUtf8(e.what()));}});
    }
}
bool AiServiceSettings::save(){try{
    for(const auto &f:fields_){
        validateCloudAiConfig({f.provider,f.endpoint->text().trimmed(),f.model->text().trimmed()});
        if(!f.remove->isChecked()){
            auto raw=f.key->text().trimmed().toUtf8();
            const auto wipe=qScopeGuard([&]{raw.fill('\0');});
            if(raw.size()>2560)throw std::runtime_error("API Key length is invalid");
            for(char ch:raw)if(uchar(ch)<0x21||uchar(ch)>0x7e)throw std::runtime_error("API Key contains invalid characters");
        }
    }
    for(auto &f:fields_){const CloudAiConfig c{f.provider,f.endpoint->text().trimmed(),f.model->text().trimmed()};const auto target=cloudAiCredentialTarget(settings_->fileName(),c);if(f.remove->isChecked())removeCloudAiCredential(target);else if(!f.key->text().trimmed().isEmpty()){auto raw=f.key->text().trimmed().toUtf8();writeCloudAiCredential(target,raw);raw.fill('\0');}saveCloudAiConfig(*settings_,c);f.key->clear();}settings_->sync();if(settings_->status()!=QSettings::NoError)throw std::runtime_error("Cannot save AI settings");return true;
}catch(const std::exception &e){QMessageBox::warning(this,QStringLiteral("AI 配置未完成"),QString::fromUtf8(e.what()));return false;}}
}
