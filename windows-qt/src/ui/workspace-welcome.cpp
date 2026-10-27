#include <QCryptographicHash>
#include "main-window.h"
#include "dialog-layout.h"
#include "editor-icons.h"
#include <QApplication>
#include <QAction>
#include <QDialogButtonBox>
#include <QDialog>
#include <QLineEdit>
#include <QDir>
#include <QDirIterator>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMenuBar>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
class WelcomePanel final:public QWidget {
public:
    explicit WelcomePanel(QWidget *parent):QWidget(parent){setObjectName(s("empty-workspace"));parent->installEventFilter(this);setGeometry(parent->rect());}
    bool eventFilter(QObject *object,QEvent *event)override{if(object==parentWidget()&&event->type()==QEvent::Resize)setGeometry(parentWidget()->rect());return QWidget::eventFilter(object,event);}
};
static void showLicenses(QWidget *parent){
    QDialog dialog(parent);dialog.setObjectName(s("licenses-dialog"));dialog.setWindowTitle(QStringLiteral("第三方许可"));dialog.resize(800,540);
    auto *layout=new QVBoxLayout(&dialog);auto *search=new QLineEdit(&dialog);search->setPlaceholderText(QStringLiteral("搜索库或许可文件"));layout->addWidget(search);
    auto *row=new QHBoxLayout;layout->addLayout(row,1);auto *list=new QListWidget(&dialog);list->setMaximumWidth(230);row->addWidget(list);auto *content=new QTextBrowser(&dialog);content->setOpenExternalLinks(false);row->addWidget(content,1);
    QDir directory(QCoreApplication::applicationDirPath()+s("/licenses"));if(!directory.exists())directory=QDir(QCoreApplication::applicationDirPath()+s("/../../../licenses"));
    QDirIterator files(directory.absolutePath(),QDir::Files,QDirIterator::Subdirectories);while(files.hasNext()){const auto path=files.next();auto *item=new QListWidgetItem(directory.relativeFilePath(path),list);item->setData(Qt::UserRole,path);}list->sortItems();
    QObject::connect(list,&QListWidget::currentItemChanged,&dialog,[content](QListWidgetItem *item){if(!item)return;QFile file(item->data(Qt::UserRole).toString());content->setPlainText(file.open(QIODevice::ReadOnly)?QString::fromUtf8(file.readAll()):QStringLiteral("无法读取此许可文件。"));});
    QObject::connect(search,&QLineEdit::textChanged,&dialog,[list](const QString &text){for(int i=0;i<list->count();++i)list->item(i)->setHidden(!list->item(i)->text().contains(text,Qt::CaseInsensitive));});
    if(list->count())list->setCurrentRow(0);else content->setPlainText(QStringLiteral("当前目录未找到许可文件，请查看完整便携包中的 licenses 文件夹。"));
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close,&dialog);buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));layout->addWidget(buttons);QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);prepareLegacyDialog(dialog);dialog.exec();
}
static void showAbout(QWidget *parent){
    QDialog dialog(parent);dialog.setObjectName(s("about-dialog"));dialog.setWindowTitle(QStringLiteral("关于 Compositor"));dialog.resize(450,270);auto *layout=new QVBoxLayout(&dialog);
    auto *title=new QLabel(QStringLiteral("Compositor"),&dialog);title->setStyleSheet(s("font-size:24px;font-weight:600;background:transparent;"));layout->addWidget(title);layout->addWidget(new QLabel(QStringLiteral("独立 C++ / Qt 图像编辑器"),&dialog));
    const auto version=QCoreApplication::applicationVersion();layout->addWidget(new QLabel(QStringLiteral("版本 %1 · Qt %2").arg(version.isEmpty()?QStringLiteral("开发构建"):version,QString::fromLatin1(qVersion())),&dialog));
    auto *description=new QLabel(QStringLiteral("用于图层合成、图像编辑、蒙版、文字和矢量形状创作。"),&dialog);description->setWordWrap(true);layout->addWidget(description);layout->addStretch();auto *footer=new QHBoxLayout;layout->addLayout(footer);auto *licenses=new QPushButton(QStringLiteral("第三方许可…"),&dialog);footer->addWidget(licenses);footer->addStretch();auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close,&dialog);buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));footer->addWidget(buttons);QObject::connect(licenses,&QPushButton::clicked,&dialog,[&]{showLicenses(&dialog);});QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);prepareLegacyDialog(dialog);dialog.exec();
}
void MainWindow::setupWorkspaceWelcome(){
    auto *welcome=new WelcomePanel(tabs_);auto *outer=new QVBoxLayout(welcome);outer->addStretch();auto *card=new QWidget(welcome);card->setMaximumWidth(500);auto *layout=new QVBoxLayout(card);layout->setContentsMargins(32,28,32,28);layout->setSpacing(16);
    auto *title=new QLabel(QStringLiteral("Compositor"),card);title->setStyleSheet(s("font-size:28px;font-weight:600;background:transparent;"));layout->addWidget(title);layout->addWidget(new QLabel(QStringLiteral("创建新作品，或继续最近的项目。"),card));auto *buttons=new QHBoxLayout;layout->addLayout(buttons);
    for(const auto &entry:std::vector<std::pair<QString,QString>>{{s("new"),QStringLiteral("新建文档")},{s("open"),QStringLiteral("打开项目")}}){auto *button=new QPushButton(entry.second,card);button->setObjectName(s("welcome-")+entry.first);button->setMinimumHeight(30);buttons->addWidget(button);connect(button,&QPushButton::clicked,this,[this,key=entry.first]{if(auto *command=findChild<QAction *>(key))command->trigger();});}
    layout->addWidget(new QLabel(QStringLiteral("最近项目"),card));auto *recent=new QListWidget(card);recent->setObjectName(s("welcome-recents"));recent->setMinimumSize(380,180);layout->addWidget(recent);connect(recent,&QListWidget::itemClicked,this,[this](QListWidgetItem *item){const auto path=item->data(Qt::UserRole).toString();if(!path.isEmpty())run([&]{openPath(path);});});outer->addWidget(card,0,Qt::AlignHCenter);outer->addStretch();
    for(auto *entry:menuBar()->actions())if(auto *menu=entry->menu();menu&&menu->title().contains(QStringLiteral("帮助"))){menu->addSeparator();menu->addAction(action(s("about"),QStringLiteral("关于 Compositor…"),{},[this]{showAbout(this);}));menu->addAction(action(s("licenses"),QStringLiteral("第三方许可…"),{},[this]{showLicenses(this);}));break;}
}
void MainWindow::refreshWorkspaceWelcome(bool showHome){
    auto *welcome=tabs_->findChild<QWidget *>(s("empty-workspace"));if(!welcome)return;welcome->setVisible(showHome||tabs_->count()==0);if(!showHome&&tabs_->count())return;welcome->raise();auto *list=welcome->findChild<QListWidget *>(s("welcome-recents"));list->clear();for(const auto &path:settings_->value(s("recentProjects")).toStringList()){const auto thumbnail=QFileInfo(settings_->fileName()).absolutePath()+s("/thumbnails/")+QString::fromLatin1(QCryptographicHash::hash(QFileInfo(path).absoluteFilePath().toUtf8(),QCryptographicHash::Sha256).toHex())+s(".png");list->setIconSize({96,64});auto *item=new QListWidgetItem(QFileInfo::exists(thumbnail)?QIcon(thumbnail):editorIcon(s("photo")),QFileInfo(path).fileName(),list);item->setData(Qt::UserRole,path);item->setToolTip(path);}if(!list->count()){auto *empty=new QListWidgetItem(QStringLiteral("暂无最近项目"),list);empty->setFlags(Qt::NoItemFlags);}
}
}
