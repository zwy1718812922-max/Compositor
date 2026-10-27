#include "dock-activation.h"
#include "main-window.h"
#include "layer-inspector.h"
#include "editor-icons.h"
#include <QAction>
#include <QDockWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QMenuBar>
#include <QSignalBlocker>
#include <QFrame>
#include <QStatusBar>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
void MainWindow::setupPanelRail(){
    auto *properties=findChild<QDockWidget *>(s("properties-dock"));
    auto *history=new QDockWidget(QStringLiteral("历史记录"),this);history->setObjectName(s("history-dock"));history->setProperty("railAuxiliary",true);auto *entries=new QListWidget(history);entries->setObjectName(s("history-list"));history->setWidget(entries);addDockWidget(Qt::RightDockWidgetArea,history);tabifyDockWidget(properties,history);history->hide();connect(entries,&QListWidget::itemClicked,this,[this,entries](QListWidgetItem *item){if(!canvas())return;auto document=canvas()->document();if(document->inTransaction())return;const int target=entries->row(item);while(document->historyPosition()>target)if(!document->undo())break;while(document->historyPosition()<target)if(!document->redo())break;refresh();});
    auto *information=new QDockWidget(QStringLiteral("信息"),this);information->setObjectName(s("information-dock"));information->setProperty("railAuxiliary",true);auto *label=new QLabel(information);label->setObjectName(s("document-information"));label->setWordWrap(true);label->setAlignment(Qt::AlignTop|Qt::AlignLeft);label->setMargin(10);label->setTextInteractionFlags(Qt::TextSelectableByMouse);information->setWidget(label);addDockWidget(Qt::RightDockWidgetArea,information);tabifyDockWidget(properties,information);information->hide();

}
void MainWindow::refreshPanelRail(){
    auto *view=canvas();for(const auto &name:{s("character-inspector"),s("paragraph-inspector")})if(auto *editor=dynamic_cast<LayerInspector *>(findChild<QWidget *>(name)))editor->setDocument(view?view->document():nullptr);if(auto *label=findChild<QLabel *>(s("document-information"))){if(!view)label->setText(QStringLiteral("没有打开的文档"));else{const auto &snapshot=view->document()->snapshot();const auto *layer=snapshot.find(snapshot.activeId());label->setText(QStringLiteral("%1\n\n画布　%2 × %3 像素\n分辨率　%4 像素/英寸\n颜色　%5 · 8 位/通道\n图层　%6\n\n当前图层　%7\n\n%8").arg(view->document()->displayName()).arg(snapshot.size().width()).arg(snapshot.size().height()).arg(snapshot.properties.value(s("resolution")).toDouble(300)).arg(snapshot.properties.value(s("colorMode")).toString(s("RGB"))).arg(snapshot.layers.size()).arg(layer?layer->properties.value(s("name")).toString():QString()).arg(view->document()->path().isEmpty()?QStringLiteral("尚未保存"):view->document()->path()));}}
    if(auto *list=findChild<QListWidget *>(s("history-list"))){const QSignalBlocker guard(list);list->clear();if(view){const auto document=view->document();list->addItems(document->historyLabels());list->setCurrentRow(document->historyPosition());list->setEnabled(!document->inTransaction());}else list->setEnabled(false);}
}
}
