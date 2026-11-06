#include "brush-library.h"
#include "brush-studio.h"
#include "pressure-feedback.h"
#include "interop/brush-import.h"
#include <QFileDialog>
#include <QFileInfo>
#include <QScrollArea>
#include <QDialogButtonBox>
#include <QProgressDialog>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QCryptographicHash>
#include <stdexcept>
#include <atomic>
#include "canvas-view.h"
#include "editor-icons.h"
#include "editor-theme.h"
#include <QStyledItemDelegate>
#include <QPainter>
#include <QVBoxLayout>
#include <QPushButton>
#include <QToolButton>
#include <QJsonDocument>
#include <QJsonArray>
#include <QMenu>
#include <QInputDialog>
#include <QMessageBox>
#include <QUuid>
#include <QTimer>
#include <QScopedValueRollback>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
class BrushDelegate:public QStyledItemDelegate {
public:using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p,const QStyleOptionViewItem &o,const QModelIndex &index)const override{
        p->save();p->setRenderHint(QPainter::Antialiasing);const auto r=QRectF(o.rect).adjusted(2,3,-2,-3);const bool selected=o.state&QStyle::State_Selected;
        p->setPen(QPen(QColor(selected?s("#aab7c6"):s("#515151")),selected?1.2:.6));p->setBrush(QColor(selected?s("#505860"):(o.state&QStyle::State_MouseOver)?s("#535353"):s("#414141")));p->drawRoundedRect(r,7,7);
        const auto image=qvariant_cast<QImage>(index.data(Qt::UserRole+1));if(!image.isNull())p->drawImage(QRectF(r.x()+12,r.y()+25,r.width()-24,32),image);
        QFont font=o.font;font.setPixelSize(12);font.setWeight(selected?QFont::DemiBold:QFont::Normal);p->setFont(font);p->setPen(QColor(s("#eeeeeb")));p->drawText(QRectF(r.x()+12,r.y()+3,r.width()-58,22),Qt::AlignLeft|Qt::AlignVCenter,index.data().toString());if(index.data(Qt::UserRole+2).toBool()){p->setPen(QColor(s("#e2c998")));p->drawText(QRectF(r.right()-32,r.y()+3,20,22),Qt::AlignCenter,QStringLiteral("★"));}p->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &)const override{return {200,66};}
};
BrushLibrary::BrushLibrary(QSettings *settings,QWidget *parent):QWidget(parent),settings_(settings),profiles_(builtinBrushes()){
    setObjectName(s("brush-library"));auto *layout=new QVBoxLayout(this);layout->setContentsMargins(8,8,8,8);layout->setSpacing(7);
    const auto saved=QJsonDocument::fromJson(settings_->value(s("brushLibrary/profiles")).toByteArray()).array();for(const auto &entry:saved){auto p=BrushProfile::fromJson(entry.toObject());auto found=std::find_if(profiles_.begin(),profiles_.end(),[&](const auto &v){return v.id==p.id;});if(found!=profiles_.end())*found=p;else if(p.id.startsWith(s("user-"))&&profiles_.size()<256)profiles_.push_back(p);}
    devices_=PressureDevices::fromJson(QJsonDocument::fromJson(settings_->value(s("brushLibrary/devices")).toByteArray()).object());
    favorites_=settings_->value(s("brushLibrary/favorites")).toStringList();recent_=settings_->value(s("brushLibrary/recent")).toStringList();currentId_=settings_->value(s("brushLibrary/brush"),s("round-hard")).toString();currentId_=current().id;
    auto *head=new QHBoxLayout;auto *title=new QLabel(QStringLiteral("画笔库"),this);title->setStyleSheet(s("font-size:14px;font-weight:600;color:#f0efeb;"));head->addWidget(title);head->addStretch();count_=new QLabel(this);count_->setStyleSheet(s("color:#b4b4b4;font-size:11px;"));head->addWidget(count_);auto *more=new QToolButton(this);more->setText(QStringLiteral("···"));more->setToolTip(QStringLiteral("管理当前画笔"));head->addWidget(more);connect(more,&QToolButton::clicked,this,[this]{menu(list_->visualItemRect(list_->currentItem()).center());});// The dock already supplies the title; keep the library compact in short panels.
    title->hide();more->setParent(this);count_->setParent(this);delete head;
    search_=new QLineEdit(this);search_->setObjectName(s("brush-search"));search_->setPlaceholderText(QStringLiteral("搜索画笔"));search_->setToolTip(QStringLiteral("按名称或分类搜索"));search_->setMinimumWidth(0);search_->setClearButtonEnabled(true);search_->setMinimumHeight(28);
    category_=new QComboBox(this);category_->setObjectName(s("brush-category"));category_->addItems({QStringLiteral("全部画笔"),QStringLiteral("收藏"),QStringLiteral("最近使用"),QStringLiteral("基础"),QStringLiteral("素描"),QStringLiteral("墨线"),QStringLiteral("书法"),QStringLiteral("绘画"),QStringLiteral("喷涂"),QStringLiteral("纹理"),QStringLiteral("装饰"),QStringLiteral("我的画笔")});auto *filters=new QHBoxLayout;filters->setSpacing(6);filters->addWidget(search_,1);category_->setSizeAdjustPolicy(QComboBox::AdjustToContents);category_->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);filters->addWidget(category_);auto *import=new QPushButton(QStringLiteral("导入"),this);import->setObjectName(s("brush-import"));import->setFixedWidth(48);import->setMinimumHeight(28);import->setToolTip(QStringLiteral("导入 ABR、MYB、GBR 或 PNG 笔尖"));connect(import,&QPushButton::clicked,this,&BrushLibrary::importBrushes);filters->addWidget(import);layout->addLayout(filters);
    list_=new QListWidget(this);list_->setObjectName(s("brush-list"));list_->setItemDelegate(new BrushDelegate(list_));list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);list_->setStyleSheet(s("QListWidget{background:transparent;border:0;}"));list_->setContextMenuPolicy(Qt::CustomContextMenu);layout->addWidget(list_,1);
    feedback_=new PressureFeedback(this);feedback_->profile=[this]{return devices_.apply(canvas_?canvas_->brushProfile:current());};feedback_->deviceChanged=[this](const QPointingDevice *device){devices_.observe(device);};feedback_->enabled=[this]{return canvas_&&(canvas_->tool==s("brush")||canvas_->tool==s("eraser"));};layout->addWidget(feedback_);
    auto *edit=new QPushButton(QStringLiteral("画笔工作室…"),this);edit->setObjectName(s("brush-studio-open"));edit->setMinimumHeight(32);edit->setIcon(editorIcon(s("brush")));auto *footer=new QHBoxLayout;footer->addWidget(edit,1);footer->addWidget(count_);footer->addWidget(more);layout->addLayout(footer);
    connect(edit,&QPushButton::clicked,this,&BrushLibrary::editCurrent);connect(search_,&QLineEdit::textChanged,this,[this]{rebuild();});connect(category_,&QComboBox::currentIndexChanged,this,[this]{rebuild();});connect(list_,&QListWidget::currentItemChanged,this,[this](QListWidgetItem *item){if(item&&!rebuilding_)selectBrush(item->data(Qt::UserRole).toString());});connect(list_,&QListWidget::itemDoubleClicked,this,[this]{editCurrent();});connect(list_,&QListWidget::customContextMenuRequested,this,&BrushLibrary::menu);
    rebuild();queuePreviews();
}
BrushProfile BrushLibrary::current()const{for(const auto &p:profiles_)if(p.id==currentId_)return p;return profiles_.front();}
void BrushLibrary::initialize(CanvasView *view){const QPointer<BrushLibrary> self(this);view->calibratedBrush=[self](const BrushProfile &profile,const QPointingDevice *device){if(!self)return profile;return self->devices_.apply(profile,self->devices_.observe(device));};view->brushProfile=current();view->diameter=view->brushProfile.diameter;view->hardness=view->brushProfile.hardness;view->opacity=view->brushProfile.opacity;}
void BrushLibrary::sync(CanvasView *view){
    if(applying_)return;
    const auto nextMode=view&&view->tool==s("eraser")?s("eraser"):s("brush");const bool switched=canvas_!=view||mode_!=nextMode;canvas_=view;feedback_->watch(view);if(!view)return;
    if(switched){mode_=nextMode;currentId_=settings_->value(s("brushLibrary/")+mode_,s("round-hard")).toString();currentId_=current().id;apply();rebuild();return;}
    auto p=current();if(p.diameter!=view->diameter||p.hardness!=view->hardness||p.opacity!=view->opacity){p.diameter=view->diameter;p.hardness=view->hardness;p.opacity=view->opacity;storeCurrent(p);}
}
void BrushLibrary::apply(){const QScopedValueRollback<bool> applying(applying_,true);feedback_->reset();if(canvas_){canvas_->cancelGesture();canvas_->brushProfile=current();canvas_->diameter=current().diameter;canvas_->hardness=current().hardness;canvas_->opacity=current().opacity;canvas_->update();}}
void BrushLibrary::selectBrush(const QString &id){
    if(std::none_of(profiles_.begin(),profiles_.end(),[&](const auto &p){return p.id==id;}))return;currentId_=id;recent_.removeAll(id);recent_.prepend(id);while(recent_.size()>12)recent_.removeLast();settings_->setValue(s("brushLibrary/")+mode_,id);persist();apply();if(canvas_&&canvas_->tool!=s("brush")&&canvas_->tool!=s("eraser"))canvas_->changeTool(s("brush"));if(changed)changed();
}
void BrushLibrary::storeCurrent(const BrushProfile &profile){for(auto &p:profiles_)if(p.id==currentId_){p=profile;break;}previews_.remove(currentId_);if(canvas_)canvas_->brushProfile=profile;persist();queuePreviews();}
void BrushLibrary::persist(){QJsonArray array;for(const auto &p:profiles_)array.append(p.toJson());settings_->setValue(s("brushLibrary/profiles"),QJsonDocument(array).toJson(QJsonDocument::Compact));settings_->setValue(s("brushLibrary/devices"),QJsonDocument(devices_.toJson()).toJson(QJsonDocument::Compact));settings_->setValue(s("brushLibrary/favorites"),favorites_);settings_->setValue(s("brushLibrary/recent"),recent_);settings_->sync();}
void BrushLibrary::rebuild(){
    rebuilding_=true;list_->clear();int visible=0;const auto group=category_->currentText(),query=search_->text().trimmed();for(const auto &p:profiles_){if(!query.isEmpty()&&!p.name.contains(query,Qt::CaseInsensitive)&&!p.category.contains(query)&&!p.id.contains(query,Qt::CaseInsensitive))continue;const int filter=category_->currentIndex();if(filter==1&&!favorites_.contains(p.id))continue;if(filter==2&&!recent_.contains(p.id))continue;if(filter>2&&p.category!=group)continue;auto *item=new QListWidgetItem(p.name,list_);item->setData(Qt::UserRole,p.id);item->setData(Qt::UserRole+1,previews_.value(p.id));item->setData(Qt::UserRole+2,favorites_.contains(p.id));item->setToolTip(p.category+QStringLiteral(" · 双击编辑，右键管理"));if(p.id==currentId_)list_->setCurrentItem(item);++visible;}count_->setText(QStringLiteral("%1 支").arg(visible));rebuilding_=false;
}
void BrushLibrary::queuePreviews(){
    QTimer::singleShot(20,this,[this]{auto ordered=profiles_;const auto current=std::find_if(ordered.begin(),ordered.end(),[this](const auto &p){return p.id==currentId_;});if(current!=ordered.end())std::rotate(ordered.begin(),current,current+1);for(const auto &profile:ordered)if(!previews_.contains(profile.id)){try{previews_.insert(profile.id,brushPreview(profile));}catch(...){previews_.insert(profile.id,QImage(1,1,QImage::Format_ARGB32_Premultiplied));}for(int i=0;i<list_->count();++i)if(list_->item(i)->data(Qt::UserRole).toString()==profile.id)list_->item(i)->setData(Qt::UserRole+1,previews_.value(profile.id));queuePreviews();break;}});
}
void BrushLibrary::editCurrent(){
    if(canvas_)canvas_->cancelGesture();BrushStudio dialog(current(),window(),devices_);if(dialog.exec()!=QDialog::Accepted)return;devices_=dialog.resultDevices();auto profile=dialog.resultProfile();if(dialog.saveCopy()){profile.id=s("user-")+QUuid::createUuid().toString(QUuid::WithoutBraces);profile.category=QStringLiteral("我的画笔");profiles_.push_back(profile);currentId_=profile.id;settings_->setValue(s("brushLibrary/")+mode_,currentId_);}else storeCurrent(profile);persist();apply();rebuild();queuePreviews();if(changed)changed();
}
void BrushLibrary::setPressureDevices(PressureDevices devices){devices_=std::move(devices);persist();feedback_->update();}
int BrushLibrary::addImportedProfiles(const std::vector<BrushProfile> &profiles){
    auto next=profiles_;int count=0;qint64 bytes=0;for(const auto &p:next)bytes+=p.tipPng.size()+p.source.size();
    for(auto profile:profiles){const auto fingerprint=QCryptographicHash::hash(profile.tipPng+profile.source+profile.name.toUtf8(),QCryptographicHash::Sha256).toHex();profile.id=s("user-import-")+QString::fromLatin1(fingerprint);if(std::any_of(next.begin(),next.end(),[&](const auto &p){return p.id==profile.id;}))continue;if(next.size()>=256)throw std::runtime_error("画笔库最多保存 256 支画笔，请先删除不需要的自定义画笔");bytes+=profile.tipPng.size()+profile.source.size();if(bytes>32LL*1024*1024)throw std::runtime_error("画笔库素材超过 32 MiB，请减少本次导入数量");profile.category=QStringLiteral("我的画笔");next.push_back(std::move(profile));++count;}
    if(!count)return 0;profiles_=std::move(next);currentId_=profiles_.back().id;settings_->setValue(s("brushLibrary/")+mode_,currentId_);persist();apply();{QSignalBlocker first(category_),second(search_);category_->setCurrentText(QStringLiteral("我的画笔"));search_->clear();}rebuild();queuePreviews();if(changed)changed();return count;
}
void BrushLibrary::importBrushes(){
    const auto paths=QFileDialog::getOpenFileNames(window(),QStringLiteral("导入画笔"),{},QStringLiteral("支持的画笔 (*.abr *.myb *.gbr *.png);;Photoshop 笔尖 (*.abr);;MyPaint (*.myb);;GIMP (*.gbr);;PNG 笔尖 (*.png)"));if(paths.isEmpty())return;importBrushPaths(paths);
}
void BrushLibrary::importBrushPaths(const QStringList &paths){
    if(paths.isEmpty())return;
    if(paths.size()>32){QMessageBox::information(window(),QStringLiteral("导入画笔"),QStringLiteral("每次最多选择 32 个文件。"));return;}
    QProgressDialog progress(QStringLiteral("读取画笔与笔尖…"),QStringLiteral("取消"),0,0,window());progress.setWindowModality(Qt::WindowModal);progress.setMinimumDuration(0);auto canceled=std::make_shared<std::atomic_bool>(false);connect(&progress,&QProgressDialog::canceled,&progress,[canceled]{*canceled=true;});QFutureWatcher<BrushImportResult> watcher;connect(&watcher,&QFutureWatcher<BrushImportResult>::finished,&progress,&QDialog::accept);
    watcher.setFuture(QtConcurrent::run([paths,canceled]{BrushImportResult batch;qint64 bytes=0;for(const auto &path:paths){if(*canceled)break;try{auto imported=importBrushFile(path);qint64 added=0;for(const auto &p:imported.profiles)added+=p.tipPng.size()+p.source.size();if(batch.profiles.size()+imported.profiles.size()>256||bytes+added>32LL*1024*1024)throw std::runtime_error("本次导入超过 256 支或 32 MiB 素材上限");bytes+=added;batch.profiles.insert(batch.profiles.end(),imported.profiles.begin(),imported.profiles.end());batch.notes+=imported.notes;}catch(const std::exception &e){batch.notes<<QFileInfo(path).fileName()+QStringLiteral("：")+QString::fromUtf8(e.what());}}batch.notes.removeDuplicates();return batch;}));progress.exec();if(progress.wasCanceled()||!watcher.isFinished())return;const auto imported=watcher.result();
    if(imported.profiles.empty()){QMessageBox::information(window(),QStringLiteral("没有可导入的画笔"),imported.notes.join(QLatin1Char('\n')));return;}
    QDialog dialog(window());dialog.setObjectName(s("brush-import-preview"));dialog.setWindowTitle(QStringLiteral("选择要导入的画笔"));dialog.resize(660,560);dialog.setMinimumSize(560,400);prepareEditorWindow(dialog);dialog.setStyleSheet(editorDialogStyle()+s("QDialog#brush-import-preview{background:#3e3e3e;} QListWidget{background:#35393d;border:1px solid #565b60;border-radius:6px;} QLabel{color:#e5e5e2;} QScrollArea{border:0;background:transparent;}"));auto *layout=new QVBoxLayout(&dialog);auto *title=new QLabel(QStringLiteral("发现 %1 支画笔 · 勾选后导入").arg(imported.profiles.size()),&dialog);layout->addWidget(title);auto *list=new QListWidget(&dialog);list->setObjectName(s("brush-import-list"));list->setIconSize({160,48});layout->addWidget(list,1);
    for(const auto &p:imported.profiles){auto *item=new QListWidgetItem(p.name,list);item->setFlags(item->flags()|Qt::ItemIsUserCheckable);item->setCheckState(Qt::Checked);item->setSizeHint({200,56});QImage preview;if(!p.tipPng.isEmpty())preview=QImage::fromData(p.tipPng,"PNG");else preview=brushPreview(p,{160,48});QImage card(160,48,QImage::Format_ARGB32_Premultiplied);card.fill(QColor(s("#30363b")));{QPainter painter(&card);painter.setRenderHint(QPainter::SmoothPixmapTransform);if(!p.tipPng.isEmpty())painter.drawImage(QRect(58,2,44,44),preview);else painter.drawImage(0,0,preview);}item->setIcon(QPixmap::fromImage(card));}
    auto *selection=new QHBoxLayout;auto *all=new QPushButton(QStringLiteral("全选"),&dialog),*none=new QPushButton(QStringLiteral("全不选"),&dialog);selection->addWidget(all);selection->addWidget(none);selection->addStretch();layout->addLayout(selection);connect(all,&QPushButton::clicked,&dialog,[list]{for(int i=0;i<list->count();++i)list->item(i)->setCheckState(Qt::Checked);});connect(none,&QPushButton::clicked,&dialog,[list]{for(int i=0;i<list->count();++i)list->item(i)->setCheckState(Qt::Unchecked);});
    auto *notes=new QLabel(imported.notes.join(QLatin1Char('\n')),&dialog);notes->setWordWrap(true);notes->setTextInteractionFlags(Qt::TextSelectableByMouse);auto *noteScroll=new QScrollArea(&dialog);noteScroll->setWidgetResizable(true);noteScroll->setWidget(notes);noteScroll->setMaximumHeight(130);layout->addWidget(noteScroll);auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("导入所选"));buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);if(dialog.exec()!=QDialog::Accepted)return;
    std::vector<BrushProfile> selected;for(int i=0;i<list->count();++i)if(list->item(i)->checkState()==Qt::Checked)selected.push_back(imported.profiles[size_t(i)]);if(selected.empty())return;
    try{const int count=addImportedProfiles(selected);QMessageBox::information(window(),QStringLiteral("导入完成"),QStringLiteral("新增 %1 支画笔，跳过 %2 支重复画笔。可在“我的画笔”中试画并调整。").arg(count).arg(selected.size()-count));}catch(const std::exception &e){QMessageBox::information(window(),QStringLiteral("未导入"),QString::fromUtf8(e.what()));}
}
void BrushLibrary::menu(QPoint position){
    auto *item=list_->itemAt(position);if(item)list_->setCurrentItem(item);QMenu menu(this);auto *import=menu.addAction(QStringLiteral("导入画笔…"));menu.addSeparator();auto *favorite=menu.addAction(favorites_.contains(currentId_)?QStringLiteral("取消收藏"):QStringLiteral("收藏画笔"));auto *edit=menu.addAction(QStringLiteral("编辑画笔…"));auto *duplicate=menu.addAction(QStringLiteral("复制为我的画笔"));auto *rename=menu.addAction(QStringLiteral("重命名…"));menu.addSeparator();auto *reset=menu.addAction(QStringLiteral("恢复默认设置"));reset->setEnabled(!currentId_.startsWith(s("user-")));auto *remove=menu.addAction(QStringLiteral("删除自定义画笔"));remove->setEnabled(currentId_.startsWith(s("user-")));const auto *choice=menu.exec(list_->viewport()->mapToGlobal(position));if(!choice)return;
    if(choice==import){importBrushes();return;}if(choice==edit){editCurrent();return;}if(choice==favorite){if(favorites_.contains(currentId_))favorites_.removeAll(currentId_);else favorites_.append(currentId_);}else if(choice==duplicate){auto p=current();p.id=s("user-")+QUuid::createUuid().toString(QUuid::WithoutBraces);p.category=QStringLiteral("我的画笔");p.name+=QStringLiteral(" 副本");profiles_.push_back(p);currentId_=p.id;}else if(choice==rename){bool ok=false;const auto name=QInputDialog::getText(this,QStringLiteral("画笔名称"),QStringLiteral("名称"),QLineEdit::Normal,current().name,&ok).trimmed();if(ok&&!name.isEmpty()){auto p=current();p.name=name.left(60);storeCurrent(p);}}else if(choice==reset){for(const auto &p:builtinBrushes())if(p.id==currentId_)storeCurrent(p);}else if(choice==remove){if(QMessageBox::question(this,QStringLiteral("删除画笔"),QStringLiteral("删除“%1”？此操作不影响已绘制的内容。").arg(current().name))!=QMessageBox::Yes)return;const auto old=currentId_;std::erase_if(profiles_,[&](const auto &p){return p.id==old;});favorites_.removeAll(old);recent_.removeAll(old);currentId_=s("round-hard");}settings_->setValue(s("brushLibrary/")+mode_,currentId_);persist();apply();rebuild();queuePreviews();if(changed)changed();
}
}
