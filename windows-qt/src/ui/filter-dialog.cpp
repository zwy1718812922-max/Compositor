#include "editor-number.h"
#include "rounded-preview.h"
#include "dialog-layout.h"
#include "color-picker.h"
#include "filter-dialog.h"
#include "fill-dialog.h"
#include "domain/layer-commands.h"
#include "persistence/project-store.h"
#include "render/compositor.h"
#include "render/effects.h"
#include "jobs/scheduler.h"
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QScrollArea>
#include <QSettings>
#include <QScopeGuard>
#include <QSignalBlocker>
#include "domain/generated/parameter-schema.h"
#include "render/filters.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static QJsonObject schema(){static const auto data=QJsonDocument::fromJson(CompositorParameterSchema).object();return data;}
class CurveEditor : public QWidget {
public:
    QJsonObject points;QString channel=s("rgb");std::function<void()> changed;
    explicit CurveEditor(QWidget *parent=nullptr):QWidget(parent){setMinimumSize(260,260);setObjectName(s("curves-editor"));}
protected:
    void paintEvent(QPaintEvent *) override {QPainter p(this);p.setRenderHint(QPainter::Antialiasing);QPainterPath frame;frame.addRoundedRect(QRectF(rect()),6,6);p.setClipPath(frame);p.fillRect(rect(),QColor(s("#333333")));p.setPen(QColor(s("#595959")));for(int i=0;i<=4;++i){const int x=12+(width()-24)*i/4,y=12+(height()-24)*i/4;p.drawLine(x,12,x,height()-12);p.drawLine(12,y,width()-12,y);}const auto list=current();p.setRenderHint(QPainter::Antialiasing);QPainterPath path;for(int i=0;i<list.size();++i){const auto pair=list[i].toArray();const QPointF point=screen(pair[0].toDouble(),pair[1].toDouble());if(!i)path.moveTo(point);else path.lineTo(point);}p.setPen(QPen(QColor(s("#84b0ff")),2));p.drawPath(path);p.setBrush(Qt::white);for(const auto &value:list){const auto pair=value.toArray();p.drawEllipse(screen(pair[0].toDouble(),pair[1].toDouble()),4,4);}}
    void mousePressEvent(QMouseEvent *event) override {auto list=current();selected_=-1;double best=12;for(int i=0;i<list.size();++i){const auto pair=list[i].toArray();const double distance=QLineF(event->position(),screen(pair[0].toDouble(),pair[1].toDouble())).length();if(distance<best){best=distance;selected_=i;}}
        if(event->button()==Qt::RightButton){if(selected_>0&&selected_<list.size()-1){list.removeAt(selected_);points[channel]=list;emitChange();}return;}
        if(selected_<0&&list.size()<32){const auto value=coordinate(event->position());int index=1;while(index<list.size()-1&&list[index].toArray()[0].toDouble()<value.x())++index;const double low=list[index-1].toArray()[0].toDouble(),high=list[index].toArray()[0].toDouble();if(high-low>1){list.insert(index,QJsonArray{std::clamp(value.x(),low+.01,high-.01),value.y()});selected_=index;points[channel]=list;emitChange();}}}
    void mouseMoveEvent(QMouseEvent *event) override {if(!(event->buttons()&Qt::LeftButton)||selected_<0)return;auto list=current();const auto value=coordinate(event->position());const double x=selected_==0?0:selected_==list.size()-1?255:std::clamp(value.x(),list[selected_-1].toArray()[0].toDouble()+.01,list[selected_+1].toArray()[0].toDouble()-.01);list[selected_]=QJsonArray{x,value.y()};points[channel]=list;emitChange();}
private:
    int selected_=-1;
    QJsonArray current() const {return points.value(channel).toArray(QJsonArray{QJsonArray{0,0},QJsonArray{255,255}});}
    QPointF screen(double x,double y)const{return {12+x/255*(width()-24),height()-12-y/255*(height()-24)};}
    QPointF coordinate(QPointF point)const{return {std::clamp((point.x()-12)/(width()-24)*255,0.,255.),std::clamp((height()-12-point.y())/(height()-24)*255,0.,255.)};}
    void emitChange(){update();if(changed)changed();}
};
static QJsonObject parseCube(const QString &text,const QString &name){QJsonObject lut{{s("name"),name.left(200)},{s("size"),0},{s("min"),QJsonArray{0,0,0}},{s("max"),QJsonArray{1,1,1}}};QJsonArray data;bool seen=false;
    for(auto line:text.split(QLatin1Char('\n'))){line=line.section(QLatin1Char('#'),0,0).trimmed();if(line.isEmpty())continue;const auto parts=line.simplified().split(QLatin1Char(' '));const auto key=parts[0];
        if(key==s("TITLE")){const int first=line.indexOf(QLatin1Char('"')),last=line.lastIndexOf(QLatin1Char('"'));if(first<0||last<=first)throw std::runtime_error("Invalid LUT title");lut[s("name")]=line.mid(first+1,last-first-1).left(200);}
        else if(key==s("LUT_3D_SIZE")){if(seen||parts.size()!=2)throw std::runtime_error("Duplicate LUT size");seen=true;bool ok=false;const int size=parts[1].toInt(&ok);if(!ok||size<2||size>65)throw std::runtime_error("LUT size must be 2-65");lut[s("size")]=size;}
        else if(key==s("DOMAIN_MIN")||key==s("DOMAIN_MAX")){if(parts.size()!=4)throw std::runtime_error("Invalid LUT domain");QJsonArray range;for(int i=1;i<4;++i){bool ok=false;const double value=parts[i].toDouble(&ok);if(!ok||!std::isfinite(value)||value< -16||value>16)throw std::runtime_error("Invalid LUT range");range.append(value);}lut[key==s("DOMAIN_MIN")?s("min"):s("max")]=range;}
        else {if(!seen||parts.size()!=3)throw std::runtime_error("Only standard 3D cube LUT is supported");for(const auto &part:parts){bool ok=false;const double value=part.toDouble(&ok);if(!ok||!std::isfinite(value)||value< -16||value>16)throw std::runtime_error("Invalid LUT sample");data.append(value);}const int n=lut.value(s("size")).toInt();if(data.size()>n*n*n*3)throw std::runtime_error("Too many LUT samples");}}
    const int n=lut.value(s("size")).toInt();if(n<2||data.size()!=n*n*n*3)throw std::runtime_error("Incomplete LUT");const auto low=lut.value(s("min")).toArray(),high=lut.value(s("max")).toArray();for(int i=0;i<3;++i)if(high[i].toDouble()<=low[i].toDouble())throw std::runtime_error("Invalid LUT bounds");lut[s("data")]=data;return lut;
}
QJsonObject editableAdjustmentValues(const QString &kind,QJsonObject values){
    if(kind==s("curves")&&!values.contains(s("points"))){QJsonArray points;for(int i=0;i<=16;++i){const double input=std::round(i/16.*255),x=input/255,output=std::clamp(255*(x+values.value(s("amount")).toDouble()/100*(3*x*x-2*x*x*x-x)),0.,255.);points.append(QJsonArray{input,output});}values[s("points")]=QJsonObject{{s("rgb"),points}};}
    if(kind==s("photo")||kind==s("gradientMap")){if(!values.contains(s("color")))values[s("color")]=kind==s("gradientMap")?s("#000000"):s("#ec8d32");if(!values.contains(s("color2")))values[s("color2")]=s("#ffffff");}
    if(kind==s("selective")&&!values.contains(s("range")))values[s("range")]=s("neutrals");return values;
}
void adjustmentFields(QFormLayout *form,const QJsonObject &definition,QJsonObject values,const std::function<void(QJsonObject)> &change,const QString &kind){
    auto state=std::make_shared<QJsonObject>(editableAdjustmentValues(kind,std::move(values)));
    for(const auto &value:definition.value(s("fields")).toArray()){const auto field=value.toArray();if(kind==s("curves")&&field[0]==s("amount"))continue;auto *box=new EditorNumber;box->setObjectName(s("parameter-")+field[0].toString());box->setRange(field[3].toDouble(),field[4].toDouble());box->setSingleStep(field[5].toDouble(1));box->setDecimals(field[5].toDouble(1)<1?2:0);box->setValue(state->value(field[0].toString()).toDouble(field[2].toDouble()));form->addRow(field[1].toString(),box);QObject::connect(box,&QDoubleSpinBox::valueChanged,form,[state,change,key=field[0].toString()](double v){(*state)[key]=v;change(*state);});}
    if(state->contains(s("points"))){auto *editor=new CurveEditor;editor->points=state->value(s("points")).toObject();auto *channel=new QComboBox;channel->setObjectName(s("parameter-channel"));channel->addItem(QStringLiteral("RGB"),s("rgb"));channel->addItem(QStringLiteral("红"),s("red"));channel->addItem(QStringLiteral("绿"),s("green"));channel->addItem(QStringLiteral("蓝"),s("blue"));form->addRow(QStringLiteral("通道"),channel);form->addRow(editor);QObject::connect(channel,&QComboBox::currentIndexChanged,editor,[editor,channel]{editor->channel=channel->currentData().toString();editor->update();});editor->changed=[state,editor,change]{(*state)[s("points")]=editor->points;change(*state);};}
    if(kind==s("photo")||kind==s("gradientMap"))for(const auto &key:kind==s("gradientMap")?QStringList{s("color"),s("color2")}:QStringList{s("color")}){auto *button=new QPushButton;button->setObjectName(s("parameter-")+key);const auto sync=[state,button,key]{const auto color=state->value(key).toString();button->setText(color);button->setStyleSheet(s("QPushButton { border-left: 24px solid ")+color+s("; }"));};sync();form->addRow(key==s("color")?QStringLiteral("颜色"):QStringLiteral("终点颜色"),button);QObject::connect(button,&QPushButton::clicked,form,[state,change,key,button,sync]{const auto color=chooseNativeColor(QColor(state->value(key).toString()),button,QStringLiteral("选择调整颜色"),{},[state,change,key,sync](QColor color){(*state)[key]=color.name();sync();change(*state);});if(color.isValid()){(*state)[key]=color.name();sync();change(*state);}});}
    if(kind==s("selective")){auto *combo=new QComboBox;combo->setObjectName(s("parameter-range"));const QStringList labels{QStringLiteral("红色"),QStringLiteral("中性色"),QStringLiteral("黑色"),QStringLiteral("白色")},keys{s("reds"),s("neutrals"),s("blacks"),s("whites")};for(int i=0;i<keys.size();++i)combo->addItem(labels[i],keys[i]);combo->setCurrentIndex(std::max(0,combo->findData(state->value(s("range")).toString(s("neutrals")))));form->addRow(QStringLiteral("颜色范围"),combo);QObject::connect(combo,&QComboBox::currentIndexChanged,form,[state,change,combo]{(*state)[s("range")]=combo->currentData().toString();change(*state);});}
    if(kind==s("lookup")||kind==s("lut")||definition.value(s("name")).toString().contains(QStringLiteral("LUT"))||state->contains(s("lut"))){auto *button=new QPushButton(state->value(s("lut")).toObject().value(s("name")).toString(QStringLiteral("导入 .cube LUT…")));button->setObjectName(s("parameter-lut"));form->addRow(button);auto *error=new QLabel;error->setObjectName(s("parameter-lut-error"));error->setWordWrap(true);form->addRow(error);QObject::connect(button,&QPushButton::clicked,form,[state,change,button,error]{const auto path=QFileDialog::getOpenFileName(button,QStringLiteral("导入 LUT"),{},s("3D LUT (*.cube)"));if(path.isEmpty())return;try{QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>32*1024*1024)throw std::runtime_error("Cannot read LUT (maximum 32 MiB)");const auto lut=parseCube(QString::fromUtf8(file.readAll()),QFileInfo(path).fileName());(*state)[s("lut")]=lut;button->setText(lut.value(s("name")).toString());error->clear();change(*state);}catch(const std::exception &exception){error->setText(QStringLiteral("LUT 导入失败：")+QString::fromUtf8(exception.what()));}});}

}
bool editParameterLayer(QWidget *parent,std::shared_ptr<Document> document,Snapshot prepared,const std::function<void()> &notify,const std::function<bool()> &contextValid){
    const auto id=prepared.activeId();const auto *layer=prepared.find(id);if(!layer||(layer->type()!=s("fill")&&layer->type()!=s("adjustment")))throw std::runtime_error("Expected a prepared new fill or adjustment layer");validateMetadata(ProjectStore::metadata(prepared));const bool existing=document->snapshot().find(id)!=nullptr;const auto type=layer->type();const auto initial=layer->properties.value(type==s("fill")?s("fill"):s("adjustment")).toObject();const QPointer<QWidget> owner=parent;const bool hasOwner=parent!=nullptr;const auto update=[&]{if((!hasOwner||owner)&&notify)notify();};document->begin(existing?QStringLiteral("编辑填充或调整图层"):QStringLiteral("新建填充或调整图层"));const auto serial=document->transactionSerial(),revision=document->revision();bool done=false;const auto rollback=qScopeGuard([&]{if(!done&&document->inTransaction()&&document->transactionSerial()==serial){document->cancel();update();}});
    const auto preview=[&](const QJsonObject &params){if((hasOwner&&!owner)||!document->inTransaction()||document->transactionSerial()!=serial||document->revision()!=revision||(contextValid&&!contextValid()))throw std::runtime_error("The document changed during layer creation");document->preview([&](Snapshot &state){state=prepared;auto *layer=state.find(id);if(type==s("fill"))layer->properties[s("fill")]=params;else{auto adjustment=initial;adjustment[s("values")]=params;layer->properties[s("adjustment")]=adjustment;}validateMetadata(ProjectStore::metadata(state));});update();};
    bool accepted=false;if(type==s("fill")){preview(initial);const auto result=editFill(parent,initial,prepared.size(),false,preview,QColor(initial.value(s("color")).toString()));if(result){preview(*result);accepted=true;}}
    else{const auto definition=schema().value(s("adjustments")).toObject().value(initial.value(s("kind")).toString()).toObject();if(definition.isEmpty())throw std::runtime_error("Unknown adjustment");auto values=editableAdjustmentValues(initial.value(s("kind")).toString(),initial.value(s("values")).toObject());QPointer<QDialog> dialog=new QDialog(parent);const auto cleanup=qScopeGuard([&]{delete dialog.data();});dialog->setObjectName(s("adjustment-dialog"));dialog->setWindowTitle(definition.value(s("name")).toString());auto *layout=new QVBoxLayout(dialog);auto *form=new QFormLayout;layout->addLayout(form);adjustmentFields(form,definition,values,preview,initial.value(s("kind")).toString());auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,dialog);buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));layout->addWidget(buttons);QObject::connect(buttons,&QDialogButtonBox::accepted,dialog,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);preview(values);accepted=(prepareLegacyDialog(*dialog),dialog->exec())==QDialog::Accepted;}
    if(!document->inTransaction()||document->transactionSerial()!=serial||document->revision()!=revision||(contextValid&&!contextValid()))throw std::runtime_error("The document changed before layer creation completed");const bool committed=accepted?document->commit():false;if(!accepted)document->cancel();done=true;update();return committed;
}
void editStyles(QWidget *parent,Document &document,const std::function<void()> &notify,QSettings &settings,Scheduler &scheduler,QColor foreground){
    const auto id=document.snapshot().activeId();const auto *layer=document.snapshot().find(id);
    if(!layer||layerLocked(document.snapshot(),*layer))throw std::runtime_error("Choose an unlocked layer");
    const auto original=layer->properties;auto working=original;auto styles=working.value(s("styles")).toObject();
    const auto definitions=schema().value(s("effects")).toObject();QStringList names{s("blending"),s("bevel"),s("stroke"),s("innerShadow"),s("innerGlow"),s("satin"),s("colorOverlay"),s("gradientOverlay"),s("patternOverlay"),s("outerGlow"),s("dropShadow")};
    const auto extent=layerSize(*layer);bool gradientEdited=false;std::exception_ptr failure;
    QDialog dialog(parent);dialog.setObjectName(s("styles-dialog"));dialog.setWindowTitle(QStringLiteral("图层样式"));dialog.resize(880,650);
    auto *layout=new QVBoxLayout(&dialog);auto *presetRow=new QHBoxLayout;layout->addLayout(presetRow);
    auto *presets=new QComboBox;presets->setObjectName(s("style-presets"));presetRow->addWidget(presets,1);
    auto *presetName=new QLineEdit;presetName->setObjectName(s("style-preset-name"));presetName->setMaxLength(80);presetName->setPlaceholderText(QStringLiteral("样式名称"));presetRow->addWidget(presetName);
    auto *savePreset=new QPushButton(QStringLiteral("保存样式"));savePreset->setObjectName(s("style-save-preset"));presetRow->addWidget(savePreset);
    auto *row=new QHBoxLayout;layout->addLayout(row,1);auto *sidebar=new QVBoxLayout;row->addLayout(sidebar);
    auto *list=new QListWidget;list->setObjectName(s("styles-list"));list->setMaximumWidth(190);sidebar->addWidget(list,1);
    auto *sample=new RoundedPreviewLabel;sample->setObjectName(s("styles-sample"));sample->setFixedSize(192,192);sidebar->addWidget(sample);
    auto *scroll=new QScrollArea;scroll->setWidgetResizable(true);row->addWidget(scroll,1);auto *panel=new QWidget;auto *form=new QFormLayout(panel);scroll->setWidget(panel);
    auto *error=new QLabel;error->setObjectName(s("styles-error"));error->setWordWrap(true);layout->addWidget(error);
    auto *footer=new QHBoxLayout;layout->addLayout(footer);
    auto *master=new QCheckBox(QStringLiteral("启用图层样式"));master->setObjectName(s("styles-master"));master->setChecked(working.value(s("stylesEnabled")).toBool(true));footer->addWidget(master);
    auto *previewCheck=new QCheckBox(QStringLiteral("在画布上预览"));previewCheck->setObjectName(s("styles-preview"));previewCheck->setChecked(true);footer->addWidget(previewCheck);
    auto *reset=new QPushButton(QStringLiteral("重置"));reset->setObjectName(s("styles-reset"));footer->addWidget(reset);footer->addStretch();
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));footer->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    layout->removeItem(presetRow);layout->removeItem(footer);row->removeWidget(scroll);auto *center=new QVBoxLayout;row->insertLayout(1,center,1);center->addWidget(scroll,1);center->addLayout(presetRow);auto *actions=new QVBoxLayout;row->addLayout(actions);sidebar->removeWidget(sample);footer->removeWidget(buttons);buttons->setOrientation(Qt::Vertical);actions->addWidget(buttons);footer->removeWidget(reset);reset->setText(QStringLiteral("复位"));actions->addWidget(reset);footer->removeWidget(previewCheck);previewCheck->setText(QStringLiteral("预览"));actions->addWidget(previewCheck);actions->addWidget(sample);actions->addStretch();footer->removeWidget(master);sidebar->addWidget(master);delete footer;list->setMinimumWidth(170);auto *identity=new QLabel(QStringLiteral("名称：%1").arg(original.value(s("name")).toString()),&dialog);layout->insertWidget(0,identity);dialog.resize(850,570);
    QJsonArray stored;const auto bytes=settings.value(s("layerStylePresets")).toByteArray();if(bytes.size()<=2*1024*1024)stored=QJsonDocument::fromJson(bytes).array();QJsonArray saved;
    const auto validate=[&](const QJsonObject &properties){auto trial=document.snapshot();trial.find(id)->properties=properties;validateMetadata(ProjectStore::metadata(trial));};
    for(const auto &value:stored){const auto preset=value.toObject();const auto name=preset.value(s("name")).toString();if(name.trimmed().isEmpty()||name.size()>80||!preset.value(s("styles")).isObject())continue;try{auto properties=original;properties[s("styles")]=preset.value(s("styles"));properties[s("fillOpacity")]=preset.value(s("fillOpacity")).toDouble(1);validate(properties);saved.append(preset);if(saved.size()==20)break;}catch(const std::exception &){} }
    const auto refreshPresets=[&]{const QSignalBlocker guard(presets);presets->clear();presets->addItem(QStringLiteral("选择已保存样式…"));for(const auto &entry:saved)presets->addItem(entry.toObject().value(s("name")).toString());};refreshPresets();
    quint64 sampleJob=0;auto generation=std::make_shared<quint64>(0);
    const auto endSample=qScopeGuard([&]{++*generation;if(sampleJob)scheduler.cancel(sampleJob);});
    const auto samplePreview=[&]{
        sample->setProperty("samplePending",true);const auto serial=++*generation;if(sampleJob)scheduler.cancel(sampleJob);const auto properties=working;auto image=std::make_shared<QImage>();QPointer<QLabel> label(sample),message(error);
        const qint64 side=64+2*qint64(std::ceil(effectPadding(properties)/3.));const qint64 reservation=16LL*1024*1024+side*side*80;
        try{sampleJob=scheduler.submit(document.id(),QStringLiteral("图层样式示例"),reservation,[properties,image](const Scheduler::Cancellation &cancel)->QVariant{
            if(cancel->load())return false;QImage source(64,64,QImage::Format_ARGB32_Premultiplied);source.fill(Qt::transparent);{QPainter painter(&source);painter.fillRect(18,18,28,28,QColor(s("#bfbfbf")));}const auto effected=applyEffects(source,properties,1./3);
            QImage result(64,64,QImage::Format_ARGB32_Premultiplied);for(int y=0;y<64;y+=4)for(int x=0;x<64;x+=4){QPainter painter(&result);painter.fillRect(x,y,4,4,QColor((x/4+y/4)%2?150:190,(x/4+y/4)%2?150:190,(x/4+y/4)%2?150:190));}{QPainter painter(&result);painter.setOpacity(properties.value(s("opacity")).toDouble(1));painter.drawImage(0,0,effected);}*image=std::move(result);return true;
        },[generation,serial,label,message,image](const Scheduler::Result &result){if(!label||*generation!=serial)return;label->setProperty("samplePending",false);if(result.cancelled)return;if(!result.error.isEmpty()){if(message)message->setText(result.error);return;}label->setPixmap(QPixmap::fromImage(*image).scaled(192,192,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));});}catch(const std::exception &exception){sample->setProperty("samplePending",false);error->setText(QString::fromUtf8(exception.what()));}
    };
    document.begin(QStringLiteral("图层样式"));
    const auto preview=[&]{try{validate(working);document.preview([&](Snapshot &state){state.find(id)->properties=previewCheck->isChecked()?working:original;});notify();samplePreview();}catch(...){failure=std::current_exception();document.cancel();dialog.reject();}};
    std::function<void(int)> select;std::function<void()> syncList;
    const auto enableStyles=[&]{working[s("stylesEnabled")]=true;working[s("stylesModified")]=true;const QSignalBlocker guard(master);master->setChecked(true);};
    syncList=[&]{const QSignalBlocker guard(list);for(int i=1;i<names.size();++i)list->item(i)->setCheckState(styles.value(names[i]).toObject().value(s("enabled")).toBool()?Qt::Checked:Qt::Unchecked);};
    const auto blendLabels=QStringList{QStringLiteral("正常"),QStringLiteral("正片叠底"),QStringLiteral("滤色"),QStringLiteral("叠加"),QStringLiteral("柔光"),QStringLiteral("强光"),QStringLiteral("变暗"),QStringLiteral("变亮"),QStringLiteral("差值")};
    const auto blendValues=QStringList{s("source-over"),s("multiply"),s("screen"),s("overlay"),s("soft-light"),s("hard-light"),s("darken"),s("lighten"),s("difference")};
    select=[&](int index){
        while(form->rowCount())form->removeRow(0);if(index<0||index>=names.size())return;const auto kind=names[index];
        auto effect=kind==s("blending")?working:definitions.value(kind).toObject().value(s("defaults")).toObject();if(kind!=s("blending")){const auto given=styles.value(kind).toObject();for(auto it=given.begin();it!=given.end();++it)effect[it.key()]=it.value();}
        const auto update=[&,kind](const QString &key,const QJsonValue &value){if(kind==s("blending"))working[key]=value;else{auto effect=definitions.value(kind).toObject().value(s("defaults")).toObject();const auto given=styles.value(kind).toObject();for(auto it=given.begin();it!=given.end();++it)effect[it.key()]=it.value();effect[key]=value;styles[kind]=effect;working[s("styles")]=styles;enableStyles();syncList();}preview();};
        const auto numeric=[&](const QString &label,const char *key,double low,double high,double multiplier=1,double fallback=0){auto *field=new EditorNumber;field->setObjectName(s("effect-")+s(key));field->setRange(low,high);field->setDecimals(2);field->setValue(effect.value(s(key)).toDouble(fallback)*multiplier);form->addRow(label,field);QObject::connect(field,&QDoubleSpinBox::valueChanged,&dialog,[update,key=s(key),multiplier](double value){update(key,value/multiplier);});};
        const auto choice=[&](const QString &label,const char *key,const QStringList &labels,const QStringList &values){auto *field=new QComboBox;field->setObjectName(s("effect-")+s(key));for(int i=0;i<labels.size();++i)field->addItem(labels[i],values[i]);const int selected=field->findData(effect.value(s(key)).toString(s("source-over")));if(selected>=0)field->setCurrentIndex(selected);form->addRow(label,field);QObject::connect(field,&QComboBox::currentIndexChanged,&dialog,[update,field,key=s(key)]{update(key,field->currentData().toString());});};
        if(kind==s("blending")){choice(QStringLiteral("混合模式"),"blend",blendLabels,blendValues);numeric(QStringLiteral("图层不透明度 %"),"opacity",0,100,100,1);numeric(QStringLiteral("填充不透明度 %"),"fillOpacity",0,100,100,1);auto *note=new QLabel(QStringLiteral("填充控制图层内容，图层样式保持独立。"));note->setWordWrap(true);form->addRow(note);return;}
        auto *enabled=new QCheckBox;enabled->setObjectName(s("effect-enabled"));enabled->setChecked(effect.value(s("enabled")).toBool());form->addRow(QStringLiteral("启用"),enabled);QObject::connect(enabled,&QCheckBox::toggled,&dialog,[update](bool checked){update(s("enabled"),checked);});
        numeric(QStringLiteral("不透明度 %"),"opacity",0,100,100);choice(QStringLiteral("混合模式"),"blend",blendLabels,blendValues);
        const auto picker=[&](const QString &label,const char *key){auto *button=new QPushButton(effect.value(s(key)).toString());button->setObjectName(s("effect-")+s(key));form->addRow(label,button);QObject::connect(button,&QPushButton::clicked,&dialog,[button,update,key=s(key)]{const auto color=chooseNativeColor(QColor(button->text()),button,QStringLiteral("选择颜色"),{},[button,update,key](QColor color){button->setText(color.name());update(key,color.name());});if(color.isValid()){button->setText(color.name());update(key,color.name());}});};
        if(kind!=s("gradientOverlay"))picker(QStringLiteral("颜色"),"color");
        if(kind!=s("colorOverlay")&&kind!=s("gradientOverlay"))numeric(QStringLiteral("大小"),"size",0,250);
        if(QStringList{s("dropShadow"),s("innerShadow"),s("satin"),s("bevel"),s("gradientOverlay")}.contains(kind))numeric(QStringLiteral("角度 °"),"angle",-360,360);
        if(QStringList{s("dropShadow"),s("innerShadow"),s("satin")}.contains(kind))numeric(QStringLiteral("距离"),"distance",0,1000);
        if(kind==s("dropShadow")||kind==s("outerGlow"))numeric(QStringLiteral("扩展 %"),"spread",0,100);
        if(kind==s("stroke"))choice(QStringLiteral("位置"),"position",{QStringLiteral("外部"),QStringLiteral("居中"),QStringLiteral("内部")},{s("outside"),s("center"),s("inside")});
        if(kind==s("innerGlow"))choice(QStringLiteral("来源"),"source",{QStringLiteral("边缘"),QStringLiteral("中心")},{s("edge"),s("center")});
        if(kind==s("patternOverlay")||kind==s("bevel"))picker(QStringLiteral("第二颜色"),"color2");
        if(kind==s("patternOverlay"))choice(QStringLiteral("图案"),"pattern",{QStringLiteral("棋盘"),QStringLiteral("条纹"),QStringLiteral("圆点")},{s("checker"),s("stripes"),s("dots")});
        if(kind==s("gradientOverlay")){
            auto *button=new QPushButton(QStringLiteral("编辑渐变色标…"));button->setObjectName(s("effect-gradient-editor"));form->addRow(button);
            QObject::connect(button,&QPushButton::clicked,&dialog,[&,kind]{
                const auto previousStyles=styles,previousWorking=working;auto effect=definitions.value(kind).toObject().value(s("defaults")).toObject();const auto given=styles.value(kind).toObject();for(auto it=given.begin();it!=given.end();++it)effect[it.key()]=it.value();auto gradient=effect.value(s("gradient")).toObject();
                if(gradient.isEmpty())gradient={{s("type"),effect.value(s("gradientType")).toString(s("linear"))},{s("stops"),QJsonArray{QJsonObject{{s("position"),0},{s("color"),effect.value(s("color")).toString(s("#000000"))},{s("opacity"),1}},QJsonObject{{s("position"),1},{s("color"),effect.value(s("color2")).toString(s("#ffffff"))},{s("opacity"),1}}}}};
                gradient[s("reverse")]=gradient.value(s("reverse")).toBool()!=effect.value(s("reverse")).toBool();
                const auto radians=effect.value(s("angle")).toDouble()*std::numbers::pi/180;if(!gradient.contains(s("start")))gradient[s("start")]=QJsonObject{{s("x"),.5},{s("y"),.5}};if(!gradient.contains(s("end")))gradient[s("end")]=QJsonObject{{s("x"),.5+std::cos(radians)*.5},{s("y"),.5+std::sin(radians)*.5}};
                const auto apply=[&](const QJsonObject &fill){auto effect=definitions.value(kind).toObject().value(s("defaults")).toObject();const auto given=styles.value(kind).toObject();for(auto it=given.begin();it!=given.end();++it)effect[it.key()]=it.value();auto gradient=fill.value(s("gradient")).toObject();gradient.remove(s("start"));gradient.remove(s("end"));const auto stops=gradient.value(s("stops")).toArray();effect[s("gradient")]=gradient;effect[s("gradientType")]=gradient.value(s("type"));effect[s("color")]=stops.first().toObject().value(s("color"));effect[s("color2")]=stops.last().toObject().value(s("color"));effect[s("reverse")]=false;styles[kind]=effect;working[s("styles")]=styles;enableStyles();preview();};
                QJsonObject fill{{s("kind"),s("gradient")},{s("gradient"),gradient},{s("opacity"),1}};const auto result=editFill(&dialog,fill,extent,true,apply,foreground,true);
                if(result){apply(*result);gradientEdited=true;}else{styles=previousStyles;working=previousWorking;{const QSignalBlocker guard(master);master->setChecked(working.value(s("stylesEnabled")).toBool(true));}syncList();preview();}select(list->currentRow());
            });
        }
        if(kind==s("satin")){auto *field=new QCheckBox;field->setObjectName(s("effect-invert"));field->setChecked(effect.value(s("invert")).toBool());form->addRow(QStringLiteral("反相"),field);QObject::connect(field,&QCheckBox::toggled,&dialog,[update](bool value){update(s("invert"),value);});}
        if(kind==s("bevel")){numeric(QStringLiteral("深度 %"),"depth",0,1000);numeric(QStringLiteral("高度角 °"),"altitude",0,90);numeric(QStringLiteral("阴影不透明度 %"),"shadowOpacity",0,100,100);choice(QStringLiteral("方向"),"direction",{QStringLiteral("上"),QStringLiteral("下")},{s("up"),s("down")});choice(QStringLiteral("轮廓"),"contour",{QStringLiteral("线性"),QStringLiteral("锥形"),QStringLiteral("环形")},{s("linear"),s("cone"),s("ring")});auto *texture=new QCheckBox;texture->setObjectName(s("effect-texture"));texture->setChecked(effect.value(s("texture")).toBool());form->addRow(QStringLiteral("纹理"),texture);QObject::connect(texture,&QCheckBox::toggled,&dialog,[update](bool value){update(s("texture"),value);});numeric(QStringLiteral("纹理深度 %"),"textureDepth",0,100);}
    };
    for(int i=0;i<names.size();++i){auto *item=new QListWidgetItem(i?definitions.value(names[i]).toObject().value(s("name")).toString():QStringLiteral("混合选项"),list);item->setData(Qt::UserRole,names[i]);if(i)item->setFlags(item->flags()|Qt::ItemIsUserCheckable);}syncList();
    QObject::connect(list,&QListWidget::currentRowChanged,&dialog,[&](int index){select(index);});list->setCurrentRow(0);
    QObject::connect(list,&QListWidget::itemChanged,&dialog,[&](QListWidgetItem *item){const auto kind=item->data(Qt::UserRole).toString();if(kind==s("blending"))return;auto effect=definitions.value(kind).toObject().value(s("defaults")).toObject();const auto given=styles.value(kind).toObject();for(auto it=given.begin();it!=given.end();++it)effect[it.key()]=it.value();effect[s("enabled")]=item->checkState()==Qt::Checked;styles[kind]=effect;working[s("styles")]=styles;enableStyles();preview();if(names.value(list->currentRow())==kind)select(list->currentRow());});
    QObject::connect(master,&QCheckBox::toggled,&dialog,[&](bool value){working[s("stylesEnabled")]=value;preview();});QObject::connect(previewCheck,&QCheckBox::toggled,&dialog,[&]{preview();});
    QObject::connect(reset,&QPushButton::clicked,&dialog,[&]{styles={};working[s("styles")]=styles;working[s("opacity")]=1;working[s("fillOpacity")]=1;working[s("blend")]=s("source-over");enableStyles();syncList();list->setCurrentRow(0);select(0);preview();});
    QObject::connect(savePreset,&QPushButton::clicked,&dialog,[&]{const auto name=presetName->text().trimmed();if(name.isEmpty()){presetName->setFocus();return;}QJsonArray next{QJsonObject{{s("name"),name},{s("styles"),styles},{s("fillOpacity"),working.value(s("fillOpacity")).toDouble(1)}}};for(const auto &entry:saved)if(entry.toObject().value(s("name")).toString()!=name&&next.size()<20)next.append(entry);settings.setValue(s("layerStylePresets"),QJsonDocument(next).toJson(QJsonDocument::Compact));settings.sync();if(settings.status()!=QSettings::NoError){error->setText(QStringLiteral("样式预设无法写入当前配置目录。"));return;}saved=next;refreshPresets();error->setText(QStringLiteral("样式已保存在本机，可应用到其他图层。"));});
    QObject::connect(presets,&QComboBox::currentIndexChanged,&dialog,[&](int index){if(index<1||index>saved.size())return;const auto preset=saved[index-1].toObject();styles=preset.value(s("styles")).toObject();working[s("styles")]=styles;working[s("fillOpacity")]=preset.value(s("fillOpacity")).toDouble(1);enableStyles();syncList();list->setCurrentRow(0);select(0);preview();});
    samplePreview();
    try{
        const auto result=(prepareLegacyDialog(dialog),dialog.exec());if(failure)std::rethrow_exception(failure);
        if(result==QDialog::Accepted){const auto comparable=[](const QJsonObject &p){return QJsonObject{{s("styles"),p.value(s("styles")).toObject()},{s("stylesEnabled"),p.value(s("stylesEnabled")).toBool(true)},{s("blend"),p.value(s("blend")).toString(s("source-over"))},{s("opacity"),p.value(s("opacity")).toDouble(1)},{s("fillOpacity"),p.value(s("fillOpacity")).toDouble(1)}};};if(comparable(working)==comparable(original))working=original;validate(working);document.preview([&](Snapshot &state){state.find(id)->properties=working;});const bool changed=document.commit();if(changed&&gradientEdited){const auto effect=styles.value(s("gradientOverlay")).toObject();auto gradient=effect.value(s("gradient")).toObject();gradient.remove(s("start"));gradient.remove(s("end"));settings.setValue(s("gradient/defaults"),QJsonDocument(gradient).toJson(QJsonDocument::Compact));settings.setValue(s("gradient/opacity"),effect.value(s("opacity")).toDouble(1));}}
        else document.cancel();notify();
    }catch(...){document.cancel();notify();throw;}
}
}
