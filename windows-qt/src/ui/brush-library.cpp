#include "brush-library.h"
#include "brush-studio.h"
#include "pressure-feedback.h"
#include "canvas-view.h"
#include "editor-icons.h"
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
    favorites_=settings_->value(s("brushLibrary/favorites")).toStringList();recent_=settings_->value(s("brushLibrary/recent")).toStringList();currentId_=settings_->value(s("brushLibrary/brush"),s("round-hard")).toString();currentId_=current().id;
    auto *head=new QHBoxLayout;auto *title=new QLabel(QStringLiteral("画笔库"),this);title->setStyleSheet(s("font-size:14px;font-weight:600;color:#f0efeb;"));head->addWidget(title);head->addStretch();count_=new QLabel(this);count_->setStyleSheet(s("color:#b4b4b4;font-size:11px;"));head->addWidget(count_);auto *more=new QToolButton(this);more->setText(QStringLiteral("···"));more->setToolTip(QStringLiteral("管理当前画笔"));head->addWidget(more);connect(more,&QToolButton::clicked,this,[this]{menu(list_->visualItemRect(list_->currentItem()).center());});// The dock already supplies the title; keep the library compact in short panels.
    title->hide();more->setParent(this);count_->setParent(this);delete head;
    search_=new QLineEdit(this);search_->setObjectName(s("brush-search"));search_->setPlaceholderText(QStringLiteral("搜索名称或分类"));search_->setClearButtonEnabled(true);search_->setMinimumHeight(28);
    category_=new QComboBox(this);category_->setObjectName(s("brush-category"));category_->addItems({QStringLiteral("全部画笔"),QStringLiteral("收藏"),QStringLiteral("最近使用"),QStringLiteral("基础"),QStringLiteral("素描"),QStringLiteral("墨线"),QStringLiteral("书法"),QStringLiteral("绘画"),QStringLiteral("喷涂"),QStringLiteral("纹理"),QStringLiteral("装饰"),QStringLiteral("我的画笔")});auto *filters=new QHBoxLayout;filters->setSpacing(6);filters->addWidget(search_,1);category_->setFixedWidth(88);filters->addWidget(category_);layout->addLayout(filters);
    list_=new QListWidget(this);list_->setObjectName(s("brush-list"));list_->setItemDelegate(new BrushDelegate(list_));list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);list_->setStyleSheet(s("QListWidget{background:transparent;border:0;}"));list_->setContextMenuPolicy(Qt::CustomContextMenu);layout->addWidget(list_,1);
    feedback_=new PressureFeedback(this);feedback_->profile=[this]{return canvas_?canvas_->brushProfile:current();};feedback_->enabled=[this]{return canvas_&&(canvas_->tool==s("brush")||canvas_->tool==s("eraser"));};layout->addWidget(feedback_);
    auto *edit=new QPushButton(QStringLiteral("画笔工作室…"),this);edit->setObjectName(s("brush-studio-open"));edit->setMinimumHeight(32);edit->setIcon(editorIcon(s("brush")));auto *footer=new QHBoxLayout;footer->addWidget(edit,1);footer->addWidget(count_);footer->addWidget(more);layout->addLayout(footer);
    connect(edit,&QPushButton::clicked,this,&BrushLibrary::editCurrent);connect(search_,&QLineEdit::textChanged,this,[this]{rebuild();});connect(category_,&QComboBox::currentIndexChanged,this,[this]{rebuild();});connect(list_,&QListWidget::currentItemChanged,this,[this](QListWidgetItem *item){if(item&&!rebuilding_)selectBrush(item->data(Qt::UserRole).toString());});connect(list_,&QListWidget::itemDoubleClicked,this,[this]{editCurrent();});connect(list_,&QListWidget::customContextMenuRequested,this,&BrushLibrary::menu);
    rebuild();queuePreviews();
}
BrushProfile BrushLibrary::current()const{for(const auto &p:profiles_)if(p.id==currentId_)return p;return profiles_.front();}
void BrushLibrary::initialize(CanvasView *view){view->brushProfile=current();view->diameter=view->brushProfile.diameter;view->hardness=view->brushProfile.hardness;view->opacity=view->brushProfile.opacity;}
void BrushLibrary::sync(CanvasView *view){
    const auto nextMode=view&&view->tool==s("eraser")?s("eraser"):s("brush");const bool switched=canvas_!=view||mode_!=nextMode;canvas_=view;feedback_->watch(view);if(!view)return;
    if(switched){mode_=nextMode;currentId_=settings_->value(s("brushLibrary/")+mode_,s("round-hard")).toString();currentId_=current().id;apply();rebuild();return;}
    auto p=current();if(p.diameter!=view->diameter||p.hardness!=view->hardness||p.opacity!=view->opacity){p.diameter=view->diameter;p.hardness=view->hardness;p.opacity=view->opacity;storeCurrent(p);}
}
void BrushLibrary::apply(){feedback_->reset();if(canvas_){canvas_->cancelGesture();canvas_->brushProfile=current();canvas_->diameter=current().diameter;canvas_->hardness=current().hardness;canvas_->opacity=current().opacity;canvas_->update();}}
void BrushLibrary::selectBrush(const QString &id){
    if(std::none_of(profiles_.begin(),profiles_.end(),[&](const auto &p){return p.id==id;}))return;currentId_=id;recent_.removeAll(id);recent_.prepend(id);while(recent_.size()>12)recent_.removeLast();settings_->setValue(s("brushLibrary/")+mode_,id);persist();apply();if(canvas_&&canvas_->tool!=s("brush")&&canvas_->tool!=s("eraser"))canvas_->changeTool(s("brush"));if(changed)changed();
}
void BrushLibrary::storeCurrent(const BrushProfile &profile){for(auto &p:profiles_)if(p.id==currentId_){p=profile;break;}previews_.remove(currentId_);if(canvas_)canvas_->brushProfile=profile;persist();queuePreviews();}
void BrushLibrary::persist(){QJsonArray array;for(const auto &p:profiles_)array.append(p.toJson());settings_->setValue(s("brushLibrary/profiles"),QJsonDocument(array).toJson(QJsonDocument::Compact));settings_->setValue(s("brushLibrary/favorites"),favorites_);settings_->setValue(s("brushLibrary/recent"),recent_);settings_->sync();}
void BrushLibrary::rebuild(){
    rebuilding_=true;list_->clear();int visible=0;const auto group=category_->currentText(),query=search_->text().trimmed();for(const auto &p:profiles_){if(!query.isEmpty()&&!p.name.contains(query,Qt::CaseInsensitive)&&!p.category.contains(query)&&!p.id.contains(query,Qt::CaseInsensitive))continue;const int filter=category_->currentIndex();if(filter==1&&!favorites_.contains(p.id))continue;if(filter==2&&!recent_.contains(p.id))continue;if(filter>2&&p.category!=group)continue;auto *item=new QListWidgetItem(p.name,list_);item->setData(Qt::UserRole,p.id);item->setData(Qt::UserRole+1,previews_.value(p.id));item->setData(Qt::UserRole+2,favorites_.contains(p.id));item->setToolTip(p.category+QStringLiteral(" · 双击编辑，右键管理"));if(p.id==currentId_)list_->setCurrentItem(item);++visible;}count_->setText(QStringLiteral("%1 支").arg(visible));rebuilding_=false;
}
void BrushLibrary::queuePreviews(){
    QTimer::singleShot(20,this,[this]{for(const auto &profile:profiles_)if(!previews_.contains(profile.id)){try{previews_.insert(profile.id,brushPreview(profile));}catch(...){previews_.insert(profile.id,QImage(1,1,QImage::Format_ARGB32_Premultiplied));}for(int i=0;i<list_->count();++i)if(list_->item(i)->data(Qt::UserRole).toString()==profile.id)list_->item(i)->setData(Qt::UserRole+1,previews_.value(profile.id));queuePreviews();break;}});
}
void BrushLibrary::editCurrent(){
    if(canvas_)canvas_->cancelGesture();BrushStudio dialog(current(),window());if(dialog.exec()!=QDialog::Accepted)return;auto profile=dialog.resultProfile();if(dialog.saveCopy()){profile.id=s("user-")+QUuid::createUuid().toString(QUuid::WithoutBraces);profile.category=QStringLiteral("我的画笔");profiles_.push_back(profile);currentId_=profile.id;settings_->setValue(s("brushLibrary/")+mode_,currentId_);}else storeCurrent(profile);persist();apply();rebuild();queuePreviews();if(changed)changed();
}
void BrushLibrary::menu(QPoint position){
    auto *item=list_->itemAt(position);if(item)list_->setCurrentItem(item);QMenu menu(this);auto *favorite=menu.addAction(favorites_.contains(currentId_)?QStringLiteral("取消收藏"):QStringLiteral("收藏画笔"));auto *edit=menu.addAction(QStringLiteral("编辑画笔…"));auto *duplicate=menu.addAction(QStringLiteral("复制为我的画笔"));auto *rename=menu.addAction(QStringLiteral("重命名…"));menu.addSeparator();auto *reset=menu.addAction(QStringLiteral("恢复默认设置"));reset->setEnabled(!currentId_.startsWith(s("user-")));auto *remove=menu.addAction(QStringLiteral("删除自定义画笔"));remove->setEnabled(currentId_.startsWith(s("user-")));const auto *choice=menu.exec(list_->viewport()->mapToGlobal(position));if(!choice)return;
    if(choice==edit){editCurrent();return;}if(choice==favorite){if(favorites_.contains(currentId_))favorites_.removeAll(currentId_);else favorites_.append(currentId_);}else if(choice==duplicate){auto p=current();p.id=s("user-")+QUuid::createUuid().toString(QUuid::WithoutBraces);p.category=QStringLiteral("我的画笔");p.name+=QStringLiteral(" 副本");profiles_.push_back(p);currentId_=p.id;}else if(choice==rename){bool ok=false;const auto name=QInputDialog::getText(this,QStringLiteral("画笔名称"),QStringLiteral("名称"),QLineEdit::Normal,current().name,&ok).trimmed();if(ok&&!name.isEmpty()){auto p=current();p.name=name.left(60);storeCurrent(p);}}else if(choice==reset){for(const auto &p:builtinBrushes())if(p.id==currentId_)storeCurrent(p);}else if(choice==remove){if(QMessageBox::question(this,QStringLiteral("删除画笔"),QStringLiteral("删除“%1”？此操作不影响已绘制的内容。").arg(current().name))!=QMessageBox::Yes)return;const auto old=currentId_;std::erase_if(profiles_,[&](const auto &p){return p.id==old;});favorites_.removeAll(old);recent_.removeAll(old);currentId_=s("round-hard");}settings_->setValue(s("brushLibrary/")+mode_,currentId_);persist();apply();rebuild();queuePreviews();if(changed)changed();
}
}
