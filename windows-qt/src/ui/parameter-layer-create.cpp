#include "main-window.h"
#include "filter-dialog.h"
#include "domain/generated/parameter-schema.h"
#include "domain/layer-commands.h"
#include "domain/pixel-commands.h"
#include "persistence/project-store.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QStatusBar>
#include <algorithm>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
void MainWindow::createParameterLayer(const QString &type,const QString &kind,bool inlineEditor){
    if(!canvas())return;QPointer<CanvasView> view=canvas();view->finishText(true);view->cancelGesture();const auto document=view->document();const auto owner=document->id();if(pixelJobs_.contains(owner)){statusBar()->showMessage(QStringLiteral("请先等待或停止当前像素操作。"),10000);return;}const auto before=document->snapshot();const auto revision=document->revision(),visual=document->visualRevision(),selectionRevision=view->selectionRevision();const auto selection=view->selection;Layer layer{baseLayer(type,QStringLiteral("填充图层")),{},{}};const auto *active=before.find(before.activeId());const auto parent=active?(active->type()==s("group")?active->id():active->properties.value(s("parentId")).toString()):QString();if(const auto *group=before.find(parent);group&&layerLocked(before,*group))throw std::runtime_error("Unlock the destination group");if(!parent.isEmpty())layer.properties[s("parentId")]=parent;
    if(type==s("fill")){
        if(!QStringList{s("solid"),s("gradient"),s("pattern")}.contains(kind))throw std::runtime_error("Unknown fill type");layer.properties[s("width")]=before.size().width();layer.properties[s("height")]=before.size().height();layer.properties[s("fill")]=QJsonObject{{s("kind"),kind},{s("color"),lastUsedColor().name()},{s("color2"),view->backgroundColor.name()},{s("angle"),0},{s("scale"),100},{s("pattern"),s("checker")},{s("alpha"),1}};layer.properties=layerDefaults_.apply(layer.properties);auto fill=layer.properties.value(s("fill")).toObject();fill[s("color")]=lastUsedColor().name();
        if(kind==s("gradient")){auto gradient=view->gradientDefaults;if(gradient.isEmpty())gradient={{s("type"),s("linear")},{s("stops"),QJsonArray{QJsonObject{{s("position"),0},{s("color"),lastUsedColor().name()},{s("opacity"),1}},QJsonObject{{s("position"),1},{s("color"),view->backgroundColor.name()},{s("opacity"),1}}}}};gradient[s("start")]=QJsonObject{{s("x"),gradient.value(s("type"))==s("radial")?before.size().width()/2.:0},{s("y"),before.size().height()/2.}};gradient[s("end")]=QJsonObject{{s("x"),before.size().width()},{s("y"),before.size().height()/2.}};fill[s("gradient")]=gradient;fill[s("alpha")]=1;layer.properties[s("opacity")]=view->gradientOpacity;}layer.properties[s("fill")]=fill;
    }else if(type==s("adjustment")){
        const auto definition=QJsonDocument::fromJson(CompositorParameterSchema).object().value(s("adjustments")).toObject().value(kind).toObject();if(definition.isEmpty())throw std::runtime_error("Unknown adjustment type");layer.properties[s("name")]=definition.value(s("name"));auto values=editableAdjustmentValues(kind,definition.value(s("defaults")).toObject());const QJsonObject adjustment{{s("kind"),kind},{s("values"),values}};layer.properties[s("adjustment")]=adjustment;layer.properties=layerDefaults_.apply(layer.properties);if(kind==s("curves"))layer.properties[s("adjustment")]=adjustment;
    }else throw std::runtime_error("Unknown parameter layer type");
    auto prepared=std::make_shared<Snapshot>(before);const auto id=layer.id();const auto at=std::find_if(prepared->layers.begin(),prepared->layers.end(),[&](const Layer &item){return item.id()==before.activeId();});prepared->layers.insert(at==prepared->layers.end()?at:at+1,std::move(layer));canonicalizeLayers(*prepared);prepared->properties[s("activeId")]=id;prepared->selectedLayers={id};validateMetadata(ProjectStore::metadata(*prepared));
    const auto valid=[this,view,document,revision,visual,selectionRevision,active=before.activeId()]{return view&&!closingDocuments_.contains(document->id())&&canvas()==view&&document->revision()==revision&&document->visualRevision()==visual&&!document->inTransaction()&&document->snapshot().activeId()==active&&view->selectionRevision()==selectionRevision;};
    const auto open=[this,view,document,prepared,inlineEditor]{if(!view)return;if(inlineEditor){document->edit(QStringLiteral("新建调整图层"),[&](Snapshot &state){state=*prepared;});refresh();return;}editParameterLayer(this,document,*prepared,[this]{refresh();},[this,view]{return view&&canvas()==view;});};
    if(selection.isEmpty()){open();return;}
    const auto defaults=layerDefaults_;const auto pool=pool_;const auto reservation=pixelCommandReservation(*prepared,s("addMask"));const auto job=jobs_.submit(owner,QStringLiteral("准备选区蒙版"),reservation,[prepared,selection,pool,defaults](const Scheduler::Cancellation &cancel)->QVariant{*prepared=pixelCommand(*prepared,s("addMask"),selection,Qt::black,1,false,pool,[cancel]{return cancel->load();});auto *layer=prepared->find(prepared->activeId());layer->properties[s("mask")]=defaults.applyMask(layer->properties.value(s("mask")).toObject());return true;},[this,owner,prepared,valid,open](const Scheduler::Result &result){pixelJobs_.remove(owner);if(result.cancelled)return;if(!result.error.isEmpty()){statusBar()->showMessage(result.error,15000);return;}if(!valid()){statusBar()->showMessage(QStringLiteral("准备期间文档或选区已变化，请重新创建图层。"),12000);return;}open();});pixelJobs_.insert(owner,job);
}
}
