#include "main-window.h"
#include "domain/layer-commands.h"
#include "render/compositor.h"
#include "raster/pixel-read-scope.h"
#include "editor-icons.h"
#include "domain/layer-commands.h"
#include <QMenu>
#include <QStatusBar>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QMouseEvent>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTreeWidgetItemIterator>
#include <QDockWidget>
#include <QApplication>
#include <QSignalBlocker>
#include <QtMath>
#include <QScrollBar>
#include <QTimer>
#include <QScopedValueRollback>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
class LayerThumbnailDelegate final:public QStyledItemDelegate {
public:
    std::function<void(QString,bool)> selectTarget;
    std::function<void(QString,bool,Qt::KeyboardModifiers)> loadSelection;
    std::function<void(QString)> openContents;
    using QStyledItemDelegate::QStyledItemDelegate;
    bool hitThumbnail(const QTreeWidget *tree,const QModelIndex &index,QPoint pos,bool &mask)const{
        if(!tree||!index.isValid())return false;
        QStyleOptionViewItem styled;styled.initFrom(tree);styled.rect=tree->visualRect(index);styled.decorationSize=tree->iconSize();
        if(!index.data(Qt::UserRole+6).toString().isEmpty())styled.rect.adjust(6,0,0,0);
        initStyleOption(&styled,index);
        const auto rectangle=tree->style()->subElementRect(QStyle::SE_ItemViewItemDecoration,&styled,tree);
        if(!rectangle.contains(pos))return false;
        mask=pos.x()-rectangle.x()>=38;
        return !mask||index.data(Qt::UserRole+2).toBool();
    }
    static QColor labelTagColor(const QString &tag){
        if(tag==s("red"))return QColor(QStringLiteral("#e05252"));
        if(tag==s("orange"))return QColor(QStringLiteral("#e58a3c"));
        if(tag==s("yellow"))return QColor(QStringLiteral("#d9be3f"));
        if(tag==s("green"))return QColor(QStringLiteral("#4aa96c"));
        if(tag==s("blue"))return QColor(QStringLiteral("#4b8be8"));
        if(tag==s("purple"))return QColor(QStringLiteral("#9d6be0"));
        return {};
    }
    void paint(QPainter *painter,const QStyleOptionViewItem &option,const QModelIndex &index)const override{
        auto content=option;const bool locked=index.data(Qt::UserRole+5).toBool();
        const QColor tag=labelTagColor(index.data(Qt::UserRole+6).toString());
        if(locked||tag.isValid()){auto background=option;background.text.clear();background.icon={};background.features={};QApplication::style()->drawPrimitive(QStyle::PE_PanelItemViewItem,&background,painter,option.widget);}
        if(tag.isValid())content.rect.adjust(6,0,0,0);
        if(locked)content.rect.adjust(0,0,-22,0);
        QStyledItemDelegate::paint(painter,content,index);
        if(tag.isValid()){painter->save();painter->setRenderHint(QPainter::Antialiasing,true);painter->setPen(Qt::NoPen);painter->setBrush(tag);painter->drawRoundedRect(QRectF(option.rect.left()+1,option.rect.top()+3,4,std::max(4,option.rect.height()-6)),2,2);painter->restore();}
        if(locked)editorIcon(s("lock")).paint(painter,QRect(option.rect.right()-19,option.rect.center().y()-8,16,16));
    }
    bool editorEvent(QEvent *event,QAbstractItemModel *model,const QStyleOptionViewItem &option,const QModelIndex &index)override{
        if(event->type()==QEvent::MouseButtonDblClick&&index.data(Qt::UserRole+4).toBool()&&openContents){auto *mouse=static_cast<QMouseEvent *>(event);QStyleOptionViewItem styled(option);initStyleOption(&styled,index);const auto rectangle=styled.widget->style()->subElementRect(QStyle::SE_ItemViewItemDecoration,&styled,styled.widget);if(mouse->button()==Qt::LeftButton&&rectangle.contains(mouse->position().toPoint())&&mouse->position().x()-rectangle.x()<32){openContents(index.data(Qt::UserRole).toString());return true;}}
        if(event->type()==QEvent::MouseButtonRelease){auto *mouse=static_cast<QMouseEvent *>(event);QStyleOptionViewItem styled(option);initStyleOption(&styled,index);const auto rectangle=styled.widget->style()->subElementRect(QStyle::SE_ItemViewItemDecoration,&styled,styled.widget);if(mouse->button()==Qt::LeftButton&&rectangle.contains(mouse->position().toPoint())){const bool mask=mouse->position().x()-rectangle.x()>=38;if(!mask||index.data(Qt::UserRole+2).toBool()){if(mouse->modifiers().testFlag(Qt::ControlModifier))return true;if(selectTarget){selectTarget(index.data(Qt::UserRole).toString(),mask);return true;}}}}return QStyledItemDelegate::editorEvent(event,model,option,index);
    }
};
class LayerThumbnailCtrlFilter final:public QObject {
public:
    LayerThumbnailCtrlFilter(QTreeWidget *tree,LayerThumbnailDelegate *delegate,QObject *parent):QObject(parent),tree_(tree),delegate_(delegate){}
protected:
    bool eventFilter(QObject *,QEvent *event)override{
        if(event->type()!=QEvent::MouseButtonPress)return false;
        auto *mouse=static_cast<QMouseEvent *>(event);
        if(mouse->button()!=Qt::LeftButton||!mouse->modifiers().testFlag(Qt::ControlModifier)||!delegate_->loadSelection)return false;
        const auto pos=mouse->position().toPoint();
        const auto index=tree_->indexAt(pos);
        bool mask=false;
        if(!delegate_->hitThumbnail(tree_,index,pos,mask))return false;
        delegate_->loadSelection(index.data(Qt::UserRole).toString(),mask,mouse->modifiers());
        return true;
    }
private:
    QTreeWidget *tree_=nullptr;
    LayerThumbnailDelegate *delegate_=nullptr;
};
void MainWindow::setupLayerThumbnails(){
    layers_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(layers_,&QWidget::customContextMenuRequested,this,[this](QPoint point){
        auto *view=canvas();auto *row=layers_->itemAt(point);if(!view||!row||view->document()->inTransaction())return;
        const auto id=row->data(0,Qt::UserRole).toString();auto document=view->document();
        if(!document->snapshot().selectedLayers.contains(id)){document->selectLayer(id);view->setMaskTarget(false,false);refresh();}
        const auto state=document->snapshot();const auto *active=state.find(id);if(!active)return;
        auto ids=state.selectedLayers;if(ids.isEmpty())ids.insert(id);bool locked=false,ownLocked=false;
        for(const auto &selected:ids)if(const auto *layer=state.find(selected)){locked|=layerLocked(state,*layer);ownLocked|=layer->properties.value(s("locked")).toBool();}
        QMenu menu(layers_);menu.setObjectName(s("layer-context-menu"));
        menu.addAction(QStringLiteral("重命名图层…"),this,[this,id]{for(QTreeWidgetItemIterator it(layers_);*it;++it)if((*it)->data(0,Qt::UserRole).toString()==id){layers_->editItem(*it,0);break;}})->setEnabled(!locked&&ids.size()==1);
        const auto command=[&](const QString &key,const QString &label,bool enabled){auto *entry=menu.addAction(label,this,[this,document,key]{run([&]{applyLayerCommand(*document,key);});});entry->setObjectName(key);entry->setEnabled(enabled);};
        command(s("duplicate"),QStringLiteral("复制图层"),!locked);command(s("deleteLayer"),QStringLiteral("删除图层"),!locked);menu.addSeparator();
        menu.addAction(ownLocked?QStringLiteral("解锁图层"):QStringLiteral("锁定图层"),this,[this,document,ids,ownLocked]{run([&]{document->edit(ownLocked?QStringLiteral("解锁图层"):QStringLiteral("锁定图层"),[&](Snapshot &snapshot){for(const auto &selected:ids)if(auto *layer=snapshot.find(selected))layer->properties[s("locked")]=!ownLocked;});});});
        command(s("group"),QStringLiteral("编组"),!locked);command(s("ungroup"),QStringLiteral("取消编组"),!locked&&ids.size()==1&&active->type()==s("group"));menu.addSeparator();
        menu.addAction(QStringLiteral("图层样式…"),this,[this]{if(auto *entry=findChild<QAction *>(s("layerStyles")))entry->trigger();})->setEnabled(!locked&&ids.size()==1);
        auto *copyStyleAction=menu.addAction(QStringLiteral("拷贝图层样式"),this,[this,id]{run([&]{if(!canvas())return;copiedLayerStyle_=copyLayerStyle(canvas()->document()->snapshot(),id);statusBar()->showMessage(QStringLiteral("已拷贝图层样式。"),6000);});});
        copyStyleAction->setObjectName(s("contextCopyLayerStyle"));
        copyStyleAction->setEnabled(ids.size()==1&&!active->properties.value(s("styles")).toObject().isEmpty());
        auto *pasteStyleAction=menu.addAction(QStringLiteral("粘贴图层样式"),this,[this]{run([&]{if(canvas()&&pasteLayerStyle(*canvas()->document(),copiedLayerStyle_))statusBar()->showMessage(QStringLiteral("已粘贴图层样式。"),6000);});});
        pasteStyleAction->setObjectName(s("contextPasteLayerStyle"));
        pasteStyleAction->setEnabled(!locked&&!copiedLayerStyle_.isEmpty());
        auto *colorMenu=menu.addMenu(QStringLiteral("颜色标签"));colorMenu->setObjectName(s("layer-color-tag-menu"));colorMenu->setEnabled(!locked);
        const QString currentTag=active->properties.value(s("labelColor")).toString();
        for(const auto &[tag,label]:std::vector<std::pair<QString,QString>>{{QString(),QStringLiteral("无颜色")},{s("red"),QStringLiteral("红色")},{s("orange"),QStringLiteral("橙色")},{s("yellow"),QStringLiteral("黄色")},{s("green"),QStringLiteral("绿色")},{s("blue"),QStringLiteral("蓝色")},{s("purple"),QStringLiteral("紫色")}}){
            auto *tagAction=colorMenu->addAction(label,this,[this,document,ids,tag]{run([&]{setLayerLabelColor(*document,ids,tag);});});
            tagAction->setObjectName(s("layer-tag-")+ (tag.isEmpty()?s("none"):tag));
            tagAction->setCheckable(true);tagAction->setChecked(ids.size()==1&&currentTag==tag);
            const QColor swatch=LayerThumbnailDelegate::labelTagColor(tag);
            if(swatch.isValid()){QPixmap dot(12,12);dot.fill(Qt::transparent);QPainter p(&dot);p.setRenderHint(QPainter::Antialiasing,true);p.setPen(Qt::NoPen);p.setBrush(swatch);p.drawEllipse(1,1,10,10);tagAction->setIcon(QIcon(dot));}
        }
        menu.addSeparator();
        menu.addAction(QStringLiteral("载入图层选区"),this,[this,id]{run([&]{if(canvas())canvas()->loadLayerSelection(id,false,s("replace"));});})->setObjectName(s("contextLoadLayerSelection"));
        if(!active->mask.isNull())menu.addAction(QStringLiteral("载入蒙版选区"),this,[this,id]{run([&]{if(canvas())canvas()->loadLayerSelection(id,true,s("replace"));});})->setObjectName(s("contextLoadMaskSelection"));
        menu.exec(layers_->viewport()->mapToGlobal(point));
    });auto *delegate=new LayerThumbnailDelegate(layers_);layers_->setItemDelegate(delegate);layers_->setIconSize({72,32});layers_->viewport()->installEventFilter(new LayerThumbnailCtrlFilter(layers_,delegate,layers_));auto *refreshTimer=new QTimer(layers_);refreshTimer->setSingleShot(true);connect(refreshTimer,&QTimer::timeout,this,[this]{refreshLayerThumbnails();});const auto schedule=[refreshTimer]{refreshTimer->start();};connect(layers_->verticalScrollBar(),&QScrollBar::valueChanged,this,schedule);connect(layers_->verticalScrollBar(),&QScrollBar::rangeChanged,this,schedule);connect(layers_,&QTreeWidget::itemExpanded,this,schedule);connect(layers_,&QTreeWidget::itemCollapsed,this,schedule);delegate->openContents=[this](const QString &id){run([&]{if(!canvas())return;canvas()->document()->selectLayer(id);editSmartObject();});};delegate->loadSelection=[this](const QString &id,bool mask,Qt::KeyboardModifiers modifiers){run([&]{if(!canvas())return;const QString mode=modifiers.testFlag(Qt::ShiftModifier)&&modifiers.testFlag(Qt::AltModifier)?s("intersect"):modifiers.testFlag(Qt::ShiftModifier)?s("add"):modifiers.testFlag(Qt::AltModifier)?s("subtract"):s("replace");canvas()->loadLayerSelection(id,mask,mode);});};delegate->selectTarget=[this](const QString &id,bool mask){if(!canvas())return;auto *view=canvas();view->finishText(true);view->cancelGesture();view->document()->selectLayer(id);view->setMaskTarget(mask);refresh();if(mask){showPanel(s("mask-dock"));}};}
void MainWindow::refreshLayerThumbnails(){
    if(thumbnailsRefreshing_||!layers_||!tabs_||(canvas()&&canvas()->interacting()))return;
    const QScopedValueRollback<bool> thumbnailGuard(thumbnailsRefreshing_,true),refreshGuard(refreshing_,true);
    const QSignalBlocker block(layers_);auto *view=canvas();if(!view||!view->property("firstFrameVisual").isValid())return;const auto document=view->document();const auto owner=document->id();if(layerThumbnails_.size()>256)layerThumbnails_.clear();for(QTreeWidgetItemIterator it(layers_);*it;++it){auto *item=*it;const auto *layer=document->snapshot().find(item->data(0,Qt::UserRole).toString());if(!layer)continue;item->setData(0,Qt::UserRole+2,!layer->mask.isNull());item->setData(0,Qt::UserRole+4,layer->properties.contains(s("smartObject")));if(layer->properties.contains(s("smartObject")))item->setToolTip(0,QStringLiteral("智能对象：双击左侧缩略图编辑内容；Ctrl+点击缩略图载入选区；Ctrl+S 更新父文档。"));else item->setToolTip(0,QStringLiteral("按住 Ctrl 点击缩略图载入选区（Shift 加选，Alt 减选，Shift+Alt 交叉）。"));if(!layers_->visualItemRect(item).intersects(layers_->viewport()->rect()))continue;auto properties=layer->properties;for(const auto &field:{s("name"),s("x"),s("y"),s("locked"),s("visible"),s("parentId"),s("collapsed")})properties.remove(field);auto bytes=QJsonDocument(properties).toJson(QJsonDocument::Compact)+layer->pixels.contentIdentity()+layer->mask.contentIdentity();const auto key=owner+s("/")+layer->id()+s("/")+QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());item->setData(0,Qt::UserRole+3,key);if(layerThumbnails_.contains(key)){item->setIcon(0,layerThumbnails_.value(key));continue;}if(pendingThumbnails_.contains(key)||pendingThumbnails_.size()>=4)continue;pendingThumbnails_.insert(key);const Layer captured=*layer;auto result=std::make_shared<QImage>();const auto snapshot=document->snapshot();try{jobs_.submit(owner,QStringLiteral("图层缩略图"),24LL*1024*1024,[captured,snapshot,result](const Scheduler::Cancellation &cancel)->QVariant{
        const PixelReadScope reads(true);
        QImage image(72,32,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);QPainter painter(&image);for(int y=0;y<32;y+=4)for(int x=0;x<32;x+=4)painter.fillRect(x,y,4,4,(x/4+y/4)%2?QColor(130,130,130):QColor(190,190,190));
        const auto sample=[&](const TiledImage &source){
            QImage small(32,32,QImage::Format_ARGB32_Premultiplied);small.fill(Qt::transparent);const auto fit=source.size().scaled(30,30,Qt::KeepAspectRatio);const QPoint offset((32-fit.width())/2,(32-fit.height())/2);
            const auto sampleX=[&](int x){return std::min(source.width()-1,int((x+.5)*source.width()/fit.width()));};const auto sampleY=[&](int y){return std::min(source.height()-1,int((y+.5)*source.height()/fit.height()));};
            // Visit each sampled tile once; keep only one tile outside the pixel pool.
            for(int firstY=0;firstY<fit.height();){const int tileY=sampleY(firstY)/TiledImage::TileSize*TiledImage::TileSize;int endY=firstY+1;while(endY<fit.height()&&sampleY(endY)<tileY+TiledImage::TileSize)++endY;
                for(int firstX=0;firstX<fit.width();){if(cancel->load())return small;const int tileX=sampleX(firstX)/TiledImage::TileSize*TiledImage::TileSize;int endX=firstX+1;while(endX<fit.width()&&sampleX(endX)<tileX+TiledImage::TileSize)++endX;
                    const auto tile=source.region(QRect(tileX,tileY,std::min(TiledImage::TileSize,source.width()-tileX),std::min(TiledImage::TileSize,source.height()-tileY)));
                    for(int y=firstY;y<endY;++y)for(int x=firstX;x<endX;++x)small.setPixelColor(offset.x()+x,offset.y()+y,tile.pixelColor(sampleX(x)-tileX,sampleY(y)-tileY));firstX=endX;
                }firstY=endY;
            }return small;
        };
        if(!captured.pixels.isNull())painter.drawImage(0,0,sample(captured.pixels));else{auto scene=snapshot;auto layer=captured;const auto size=layerSize(layer);layer.mask={};for(const auto &key:{s("parentId"),s("filters"),s("styles")})layer.properties.remove(key);layer.properties[s("visible")]=true;layer.properties[s("x")]=0;layer.properties[s("y")]=0;layer.properties[s("scale")]=1;layer.properties[s("scaleY")]=1;layer.properties[s("rotation")]=0;layer.properties[s("skew")]=0;scene.layers={layer};const QRect rectangle(0,0,std::max(1,qCeil(size.width())),std::max(1,qCeil(size.height())));const auto content=compositor::render(scene,rectangle,std::min(30./rectangle.width(),30./rectangle.height()),false);painter.drawImage(QPoint((32-content.width())/2,(32-content.height())/2),content);}
        if(captured.properties.contains(s("smartObject"))){painter.fillRect(22,21,10,11,QColor(55,55,55));painter.setPen(QColor(220,220,220));painter.drawRect(24,23,6,7);painter.drawLine(25,25,28,25);painter.drawLine(25,27,28,27);}painter.setPen(QColor(180,180,180));painter.drawRect(0,0,31,31);if(!captured.mask.isNull()){painter.fillRect(40,0,32,32,Qt::white);painter.drawImage(40,0,sample(captured.mask));painter.drawRect(40,0,31,31);}painter.end();*result=image;return true;
    },[this,key,result,owner](const Scheduler::Result &outcome){const QScopedValueRollback<bool> thumbnailGuard(thumbnailsRefreshing_,true),refreshGuard(refreshing_,true);const QSignalBlocker block(layers_);pendingThumbnails_.remove(key);if(outcome.cancelled||!outcome.error.isEmpty()||result->isNull())return;layerThumbnails_[key]=QIcon(QPixmap::fromImage(*result));if(!canvas()||canvas()->document()->id()!=owner)return;for(QTreeWidgetItemIterator it(layers_);*it;++it)if((*it)->data(0,Qt::UserRole+3)==key)(*it)->setIcon(0,layerThumbnails_.value(key));QTimer::singleShot(0,this,[this]{refreshLayerThumbnails();});},Scheduler::Priority::Background);
        }catch(const std::exception &){
            pendingThumbnails_.remove(key);
            if(!property("thumbnailRetry").toBool()){
                setProperty("thumbnailRetry",true);
                QTimer::singleShot(180,this,[this]{setProperty("thumbnailRetry",false);refreshLayerThumbnails();});
            }
            break;
        }}
}
}
