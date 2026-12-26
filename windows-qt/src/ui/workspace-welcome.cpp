#include <QCryptographicHash>
#include "panel-workspace.h"
#include <QPainter>
#include <QStyledItemDelegate>
#include <QToolBar>
#include <QStatusBar>
#include <QStackedWidget>
#include <QDateTime>
#include <QScrollBar>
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
    QDialog dialog(parent);dialog.setObjectName(s("about-dialog"));dialog.setWindowTitle(QStringLiteral("关于 Prism Photo Studio"));dialog.resize(450,270);auto *layout=new QVBoxLayout(&dialog);
    auto *title=new QLabel(QStringLiteral("Prism Photo Studio"),&dialog);title->setStyleSheet(s("font-size:24px;font-weight:600;background:transparent;"));layout->addWidget(title);layout->addWidget(new QLabel(QStringLiteral("独立 C++ / Qt 图像编辑器"),&dialog));
    const auto version=QCoreApplication::applicationVersion();layout->addWidget(new QLabel(QStringLiteral("版本 %1 · Qt %2").arg(version.isEmpty()?QStringLiteral("开发构建"):version,QString::fromLatin1(qVersion())),&dialog));
    auto *description=new QLabel(QStringLiteral("用于图层合成、图像编辑、蒙版、文字和矢量形状创作。"),&dialog);description->setWordWrap(true);layout->addWidget(description);layout->addStretch();auto *footer=new QHBoxLayout;layout->addLayout(footer);auto *licenses=new QPushButton(QStringLiteral("第三方许可…"),&dialog);footer->addWidget(licenses);footer->addStretch();auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close,&dialog);buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));footer->addWidget(buttons);QObject::connect(licenses,&QPushButton::clicked,&dialog,[&]{showLicenses(&dialog);});QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);prepareLegacyDialog(dialog);dialog.exec();
}

class RecentGrid final:public QListWidget {
public:
    explicit RecentGrid(QWidget *parent=nullptr):QListWidget(parent){
        // Keep the viewport width stable when wrapping adds/removes a row.
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
protected:
    void resizeEvent(QResizeEvent *event)override{
        const int available=std::max(1,viewport()->width()-1);
        const int columns=std::clamp(available/290,1,4);
        // QListView can wrap the final item at an exact right-edge fit. Leave
        // one logical pixel and install the new grid before its resize layout.
        const QSize next(std::max(1,available/columns),308);const bool changed=next!=gridSize();
        if(changed)setGridSize(next);
        QListWidget::resizeEvent(event);
        if(changed)doItemsLayout();
    }
};
class RecentCardDelegate final:public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &)const override{return qobject_cast<QListWidget *>(parent())->gridSize();}
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index)const override{
        p->save();p->setRenderHint(QPainter::Antialiasing);const auto box=QRectF(option.rect).adjusted(0,0,-16,-16);QPainterPath clip;clip.addRoundedRect(box,7,7);p->setClipPath(clip);p->fillRect(box,QColor(s("#494949")));auto imageBox=box.adjusted(0,0,0,-68);p->fillRect(imageBox,QColor(s("#3b3b3b")));
        const auto icon=qvariant_cast<QIcon>(index.data(Qt::DecorationRole));auto pixmap=icon.pixmap(QSize(250,184),p->device()->devicePixelRatioF());auto size=pixmap.size()/pixmap.devicePixelRatio();size.scale(imageBox.size().toSize()-QSize(34,30),Qt::KeepAspectRatio);p->drawPixmap(QRectF(imageBox.center()-QPointF(size.width()/2.,size.height()/2.),size),pixmap,pixmap.rect());p->setClipping(false);
        p->setPen(QColor(option.state.testFlag(QStyle::State_MouseOver)?s("#a0a0a0"):s("#676767")));p->setBrush(Qt::NoBrush);p->drawRoundedRect(box.adjusted(.5,.5,-.5,-.5),7,7);
        auto font=option.font;font.setPixelSize(13);p->setFont(font);p->setPen(QColor(s("#ededed")));p->drawText(box.adjusted(16,box.height()-57,-16,-31),Qt::AlignVCenter,p->fontMetrics().elidedText(index.data().toString(),Qt::ElideRight,int(box.width()-32)));
        font.setPixelSize(11);p->setFont(font);p->setPen(QColor(s("#b8b8b8")));p->drawText(box.adjusted(16,box.height()-31,-16,-12),Qt::AlignLeft|Qt::AlignVCenter,index.data(Qt::UserRole+1).toString());p->drawText(box.adjusted(16,box.height()-31,-16,-12),Qt::AlignRight|Qt::AlignVCenter,index.data(Qt::UserRole+2).toString());p->restore();
    }
};
void MainWindow::setupWorkspaceWelcome(){
    auto *welcome=new WelcomePanel(this);welcome_=welcome;welcome->hide();welcome->setAttribute(Qt::WA_StyledBackground);welcome->setStyleSheet(s("#empty-workspace{background:#505050;}QLabel{color:#ededed;background:transparent;}QPushButton{min-height:34px;border-radius:6px;}QListWidget{background:transparent;border:0;}QLineEdit{min-height:30px;border-radius:5px;background:#484848;}"));
    auto *outer=new QHBoxLayout(welcome);outer->setContentsMargins(0,0,0,0);outer->setSpacing(0);auto *sidebar=new QWidget(welcome);sidebar->setObjectName(s("home-sidebar"));sidebar->setFixedWidth(238);sidebar->setStyleSheet(s("#home-sidebar{background:#454545;border-right:1px solid #3e3e3e;}"));outer->addWidget(sidebar);auto *side=new QVBoxLayout(sidebar);side->setContentsMargins(22,36,22,20);side->setSpacing(12);
    auto *brand=new QHBoxLayout;auto *logo=new QLabel(sidebar);logo->setPixmap(applicationIcon().pixmap(36,36));brand->addWidget(logo);auto *words=new QVBoxLayout;auto *name=new QLabel(s("Prism"));name->setStyleSheet(s("font-size:20px;font-weight:600;"));words->addWidget(name);auto *subtitle=new QLabel(QStringLiteral("Photo Studio"));subtitle->setStyleSheet(s("color:#b6b6b6;font-size:11px;"));words->addWidget(subtitle);brand->addLayout(words);brand->addStretch();side->addLayout(brand);side->addSpacing(22);
    const auto commandButton=[this](QBoxLayout *layout,const QString &id,const QString &label,const QString &icon){auto *button=new QPushButton(editorIcon(icon),label);button->setObjectName(s("welcome-")+id);button->setIconSize({17,17});button->setToolTip(id==s("new")?QStringLiteral("新建文档（Ctrl+N）"):QStringLiteral("打开文件（Ctrl+O）"));layout->addWidget(button);connect(button,&QPushButton::clicked,this,[this,id]{if(auto *command=findChild<QAction *>(id))command->trigger();});return button;};
    commandButton(side,s("new"),QStringLiteral("新建文档    Ctrl N"),s("square-plus"))->setStyleSheet(s("background:#dedede;color:#303030;border-color:#dedede;font-weight:600;"));commandButton(side,s("open"),QStringLiteral("打开文件    Ctrl O"),s("folder"));side->addSpacing(22);auto *recentLabel=new QLabel(QStringLiteral("  最近项目"));recentLabel->setFixedHeight(38);recentLabel->setStyleSheet(s("background:#575757;border:1px solid #6b6b6b;border-radius:6px;padding:0 10px;"));side->addWidget(recentLabel);auto *hint=new QLabel(QStringLiteral("从最近的项目继续，\n或打开一个新的文件。"));hint->setStyleSheet(s("font-size:12px;color:#bcbcbc;padding:10px;"));side->addWidget(hint);side->addStretch();
    auto *resume=new QPushButton(QStringLiteral("返回正在编辑的文档"));resume->setObjectName(s("welcome-resume"));side->addWidget(resume);connect(resume,&QPushButton::clicked,this,[this]{setHomeVisible(false);});
    for(const auto &entry:std::vector<std::pair<QString,QString>>{{s("preferences"),QStringLiteral("首选项")},{s("language"),QStringLiteral("中文 / English")},{s("help"),QStringLiteral("帮助与快捷键")},{s("openDiagnostics"),QStringLiteral("打开诊断文件夹")}}){auto *button=new QPushButton(entry.second);button->setObjectName(s("welcome-")+entry.first);button->setStyleSheet(s("text-align:left;border:0;background:transparent;padding:0 12px;font-size:12px;"));side->addWidget(button);connect(button,&QPushButton::clicked,this,[this,key=entry.first]{findChild<QAction *>(key)->trigger();});}
    auto *version=new QLabel(QStringLiteral("Prism · ")+QCoreApplication::applicationVersion());version->setStyleSheet(s("font-size:11px;color:#aaa;padding:12px;"));side->addWidget(version);
    auto *body=new QWidget;outer->addWidget(body,1);auto *layout=new QVBoxLayout(body);layout->setContentsMargins(60,55,60,24);layout->setSpacing(12);auto *title=new QLabel(QStringLiteral("开始创作"));title->setStyleSheet(s("font-size:28px;font-weight:600;"));layout->addWidget(title);auto *description=new QLabel(QStringLiteral("创建新作品，或继续上次的编辑。"));description->setStyleSheet(s("font-size:13px;color:#c1c1c1;"));layout->addWidget(description);layout->addSpacing(24);
    auto *pages=new QStackedWidget;pages->setObjectName(s("welcome-pages"));layout->addWidget(pages,1);auto *recentPage=new QWidget;auto *recentLayout=new QVBoxLayout(recentPage);recentLayout->setContentsMargins(0,0,0,0);recentLayout->setSpacing(20);auto *header=new QHBoxLayout;auto *count=new QLabel(QStringLiteral("最近项目"));count->setObjectName(s("welcome-count"));header->addWidget(count);header->addStretch();auto *search=new QLineEdit;search->setObjectName(s("welcome-search"));search->setPlaceholderText(QStringLiteral("搜索最近项目"));search->setFixedWidth(212);header->addWidget(search);header->addWidget(new QLabel(QStringLiteral("最近打开")));recentLayout->addLayout(header);
    auto *list=new RecentGrid;list->setObjectName(s("welcome-recents"));list->setViewMode(QListView::IconMode);list->setResizeMode(QListView::Adjust);list->setMovement(QListView::Static);list->setWrapping(true);list->setUniformItemSizes(true);list->setMouseTracking(true);list->setGridSize({306,278});list->setItemDelegate(new RecentCardDelegate(list));recentLayout->addWidget(list,1);connect(list,&QListWidget::itemClicked,this,[this](QListWidgetItem *item){const auto path=item->data(Qt::UserRole).toString();if(!path.isEmpty())run([&]{openPath(path);});});connect(search,&QLineEdit::textChanged,this,[list](const QString &value){for(int i=0;i<list->count();++i)list->item(i)->setHidden(!list->item(i)->text().contains(value,Qt::CaseInsensitive));});
    auto *drop=new QLabel(QStringLiteral("将文件拖到这里打开\n支持 Prism Photo Studio 项目、PSD / PSB 和常用图片格式"));drop->setAlignment(Qt::AlignCenter);drop->setMinimumHeight(78);drop->setStyleSheet(s("border:1px dashed #7b7b7b;border-radius:8px;font-size:12px;color:#c8c8c8;"));recentLayout->addWidget(drop);pages->addWidget(recentPage);
    auto *empty=new QWidget;auto *emptyLayout=new QVBoxLayout(empty);emptyLayout->addStretch();auto *emptyIcon=new QLabel;emptyIcon->setPixmap(editorIcon(s("document")).pixmap(52,52));emptyIcon->setAlignment(Qt::AlignCenter);emptyLayout->addWidget(emptyIcon);emptyLayout->addSpacing(16);auto *emptyTitle=new QLabel(QStringLiteral("从第一份作品开始"));emptyTitle->setAlignment(Qt::AlignCenter);emptyTitle->setStyleSheet(s("font-size:20px;"));emptyLayout->addWidget(emptyTitle);auto *emptyText=new QLabel(QStringLiteral("新建一个文档，或将已有文件拖入窗口。\n最近打开的项目会显示在这里。"));emptyText->setAlignment(Qt::AlignCenter);emptyText->setStyleSheet(s("font-size:13px;color:#c2c2c2;padding:12px;"));emptyLayout->addWidget(emptyText);auto *emptyActions=new QHBoxLayout;emptyActions->addStretch();commandButton(emptyActions,s("new"),QStringLiteral("新建文档"),s("square-plus"))->setStyleSheet(s("background:#dedede;color:#303030;border-color:#dedede;padding:0 18px;"));commandButton(emptyActions,s("open"),QStringLiteral("打开文件"),s("folder"));emptyActions->addStretch();emptyLayout->addLayout(emptyActions);emptyLayout->addStretch();pages->addWidget(empty);
    auto *footer=new QLabel(QStringLiteral("Ctrl + N 新建文档　 /　 Ctrl + O 打开文件"));footer->setStyleSheet(s("font-size:11px;color:#aaa;"));layout->addWidget(footer);
    for(auto *entry:menuBar()->actions())if(auto *menu=entry->menu();menu&&menu->title().contains(QStringLiteral("帮助"))){menu->addSeparator();menu->addAction(action(s("about"),QStringLiteral("关于 Prism Photo Studio…"),{},[this]{showAbout(this);}));menu->addAction(action(s("licenses"),QStringLiteral("第三方许可…"),{},[this]{showLicenses(this);}));break;}
    for(const auto &id:{s("new"),s("open"),s("preferences"),s("help")})if(auto *command=findChild<QAction *>(id))welcome->addAction(command);
}
void MainWindow::setHomeVisible(bool visible){
    if(!welcome_)return;visible|=tabs_->count()==0;
    if(homeVisible_!=visible){homeVisible_=visible;
        if(visible){for(auto *bar:findChildren<QToolBar *>())if(!bar->isHidden()){homeHiddenChrome_.append(bar);bar->hide();}menuBar()->hide();statusBar()->hide();if(panelWorkspace_)panelWorkspace_->setHomeMode(true);}
        else{welcome_->hide();menuBar()->show();statusBar()->show();for(auto &widget:homeHiddenChrome_)if(widget)widget->show();homeHiddenChrome_.clear();if(panelWorkspace_)panelWorkspace_->setHomeMode(false);refresh();if(canvas())canvas()->setFocus();}
    }
    welcome_->setVisible(visible);if(visible){welcome_->setGeometry(rect());welcome_->raise();refreshWorkspaceWelcome();}
}
void MainWindow::refreshWorkspaceWelcome(bool showHome){
    if(!welcome_)return;if(showHome||tabs_->count()==0){if(!homeVisible_){setHomeVisible(true);return;}}if(!homeVisible_)return;
    welcome_->findChild<QPushButton *>(s("welcome-resume"))->setVisible(tabs_->count()>0);
    const auto paths=settings_->value(s("recentProjects")).toStringList();auto *pages=welcome_->findChild<QStackedWidget *>(s("welcome-pages"));pages->setCurrentIndex(paths.isEmpty()?1:0);if(paths==homeRecentPaths_)return;homeRecentPaths_=paths;
    auto *list=welcome_->findChild<QListWidget *>(s("welcome-recents"));list->clear();const auto times=settings_->value(s("recentOpenedAt")).toMap();for(const auto &path:paths){const auto absolute=QFileInfo(path).absoluteFilePath();const auto thumbnail=QFileInfo(settings_->fileName()).absolutePath()+s("/thumbnails/")+QString::fromLatin1(QCryptographicHash::hash(absolute.toUtf8(),QCryptographicHash::Sha256).toHex())+s(".png");auto *item=new QListWidgetItem(QFileInfo::exists(thumbnail)?QIcon(thumbnail):editorIcon(s("document")),QFileInfo(path).completeBaseName(),list);item->setData(Qt::UserRole,path);item->setData(Qt::UserRole+1,QFileInfo(path).suffix().toUpper());const auto stamp=QDateTime::fromMSecsSinceEpoch(times.value(absolute).toLongLong());item->setData(Qt::UserRole+2,times.contains(absolute)?stamp.toString(QStringLiteral("MM月dd日 HH:mm")):QString());item->setToolTip(path);if(!QFileInfo::exists(path)){item->setText(item->text()+QStringLiteral("（文件已移动）"));item->setFlags(Qt::NoItemFlags);}}
    welcome_->findChild<QLabel *>(s("welcome-count"))->setText(QStringLiteral("最近项目   %1 个项目").arg(paths.size()));const auto search=welcome_->findChild<QLineEdit *>(s("welcome-search"))->text();for(int i=0;i<list->count();++i)list->item(i)->setHidden(!list->item(i)->text().contains(search,Qt::CaseInsensitive));
}
}
