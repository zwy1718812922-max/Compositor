#include "editor-number.h"
#include "main-window.h"
#include "dialog-layout.h"
#include "domain/artboards.h"
#include "persistence/project-store.h"
#include "interop/psd-store.h"
#include "render/compositor.h"
#include "interop/image-export.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QInputDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QScopeGuard>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStatusBar>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static QString formatExportBytes(qint64 bytes){
    if(bytes<=0)return QStringLiteral("—");
    if(bytes<1024)return QStringLiteral("%1 B").arg(bytes);
    if(bytes<1024LL*1024)return QStringLiteral("%1 KB").arg(QString::number(bytes/1024.,'f',1));
    return QStringLiteral("%1 MB").arg(QString::number(bytes/(1024.*1024.),'f',2));
}
static QSize computeScaledSize(QSize base,const QString &mode,double scaleFactor,int customW,int customH,int maxEdge,int maxDim){
    if(!base.isValid())return {1,1};
    QSize out=base;
    if(mode==s("scale")){
        scaleFactor=std::min(scaleFactor,double(maxDim)/std::max(base.width(),base.height()));
        out=QSize(std::clamp(qRound(base.width()*scaleFactor),1,maxDim),std::clamp(qRound(base.height()*scaleFactor),1,maxDim));
    }else if(mode==s("custom")){
        out=QSize(std::clamp(customW,1,maxDim),std::clamp(customH,1,maxDim));
    }else if(mode==s("maxEdge")){
        const int longest=std::max(base.width(),base.height());
        if(longest>maxEdge&&maxEdge>=1){
            const double ratio=double(maxEdge)/longest;
            out=QSize(std::clamp(qRound(base.width()*ratio),1,maxDim),std::clamp(qRound(base.height()*ratio),1,maxDim));
        }
    }
    return QSize(std::clamp(out.width(),1,maxDim),std::clamp(out.height(),1,maxDim));
}
void MainWindow::exportDialog(){
    if(!canvas())return;
    canvas()->finishText(true);
    const auto source=canvas()->document()->snapshot();
    const auto owner=canvas()->document()->id();
    const bool hasSelected=!source.selectedLayers.isEmpty()||!source.activeId().isEmpty();
    const bool webpAvailable=supportsWebpExport();

    QDialog dialog(this);dialog.setObjectName(s("export-dialog"));dialog.setWindowTitle(QStringLiteral("导出图片"));
    auto *outer=new QVBoxLayout(&dialog);outer->setContentsMargins(16,12,16,12);outer->setSpacing(10);
    auto *scroll=new QScrollArea(&dialog);scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
    auto *body=new QWidget(scroll);auto *layout=new QVBoxLayout(body);layout->setContentsMargins(2,2,8,2);layout->setSpacing(10);
    scroll->setWidget(body);outer->addWidget(scroll,1);

    auto *scope=new QComboBox(body),*board=new QComboBox(body),*format=new QComboBox(body);
    scope->setObjectName(s("export-scope"));board->setObjectName(s("export-artboard"));format->setObjectName(s("export-format"));
    scope->addItem(QStringLiteral("整个文档"),s("document"));
    scope->addItem(QStringLiteral("当前画板"),s("current"));
    scope->addItem(QStringLiteral("全部画板"),s("all"));
    scope->addItem(QStringLiteral("仅选中图层（透明切图）"),s("selected"));
    for(const auto &layer:source.layers)if(isArtboard(layer))board->addItem(layer.properties.value(s("name")).toString(),layer.id());
    format->addItem(s("PNG"),s("png"));
    format->addItem(s("JPEG"),s("jpeg"));
    if(webpAvailable)format->addItem(s("WebP"),s("webp"));
    format->addItem(s("PSD"),s("psd"));
    scope->hide();format->hide();

    const auto options=[&](QComboBox *model,const QString &caption,const QStringList &descriptions){
        auto *section=new QGroupBox(caption,body);
        section->setStyleSheet(s("QGroupBox{border:0;border-top:1px solid #707070;border-radius:0;margin-top:10px;padding-top:10px;}"));
        auto *column=new QVBoxLayout(section);column->setSpacing(4);
        auto *group=new QButtonGroup(section);
        for(int i=0;i<model->count();++i){
            auto *radio=new QRadioButton(model->itemText(i),section);
            radio->setObjectName(model->objectName()+s("-")+QString::number(i));
            radio->setChecked(i==model->currentIndex());
            group->addButton(radio,i);column->addWidget(radio);
            auto *detail=new QLabel(descriptions.value(i),section);
            detail->setWordWrap(true);detail->setContentsMargins(22,0,0,2);
            detail->setStyleSheet(s("color:#bdbdbd;background:transparent;"));
            column->addWidget(detail);
            if(model==scope){
                const auto id=model->itemData(i).toString();
                if((id==s("current")||id==s("all"))&&!board->count()){radio->setEnabled(false);detail->setEnabled(false);}
                if(id==s("selected")&&!hasSelected){radio->setEnabled(false);detail->setEnabled(false);}
            }
        }
        connect(group,&QButtonGroup::idClicked,model,&QComboBox::setCurrentIndex);
        connect(model,&QComboBox::currentIndexChanged,section,[group](int index){if(auto *button=group->button(index))button->setChecked(true);});
        layout->addWidget(section);
    };
    options(scope,QStringLiteral("导出范围"),{
        QStringLiteral("导出文档中的所有可见图层。"),
        QStringLiteral("仅导出指定画板的内容。"),
        QStringLiteral("将每个画板导出为单独的文件。"),
        QStringLiteral("仅导出当前选中图层及子级，默认保留透明背景。")});
    layout->addWidget(board);board->hide();
    auto *trimTransparent=new QCheckBox(QStringLiteral("自动裁去四周空白透明边距"),body);
    trimTransparent->setObjectName(s("export-trim-transparent"));
    trimTransparent->setChecked(settings_->value(s("export/trimTransparent"),true).toBool());
    trimTransparent->hide();
    layout->addWidget(trimTransparent);

    QStringList formatDescs{
        QStringLiteral("无损质量，支持透明背景。"),
        QStringLiteral("文件较小，使用白色背景。")};
    if(webpAvailable)formatDescs.append(QStringLiteral("高压缩率现代格式，支持透明背景与无损模式。"));
    formatDescs.append(QStringLiteral("保留图层、文字、组、蒙版及常用效果。"));
    options(format,QStringLiteral("文件格式"),formatDescs);

    auto *qualityRow=new QHBoxLayout;
    qualityRow->addWidget(new QLabel(QStringLiteral("品质:"),body));
    auto *quality=new QSlider(Qt::Horizontal,body);quality->setObjectName(s("export-quality"));quality->setRange(10,100);
    quality->setValue(std::clamp(settings_->value(s("jpegQuality"),92).toInt(),10,100));
    qualityRow->addWidget(quality,1);
    auto *qualityValue=new EditorInteger(body);qualityValue->setObjectName(s("export-quality-value"));qualityValue->setRange(10,100);qualityValue->setValue(quality->value());qualityValue->setFixedWidth(64);
    qualityRow->addWidget(qualityValue);
    layout->addLayout(qualityRow);
    connect(quality,&QSlider::valueChanged,qualityValue,&QSpinBox::setValue);
    connect(qualityValue,&QSpinBox::valueChanged,quality,&QSlider::setValue);

    auto *webpLossless=new QCheckBox(QStringLiteral("无损 WebP（保持逐像素无损，体积较大）"),body);
    webpLossless->setObjectName(s("export-webp-lossless"));
    webpLossless->setChecked(settings_->value(s("export/webpLossless"),false).toBool());
    webpLossless->hide();
    layout->addWidget(webpLossless);

    auto *sizeBox=new QGroupBox(QStringLiteral("输出尺寸"),body);
    sizeBox->setObjectName(s("export-size-group"));
    sizeBox->setStyleSheet(s("QGroupBox{border:0;border-top:1px solid #707070;border-radius:0;margin-top:10px;padding-top:10px;}"));
    auto *sizeLayout=new QVBoxLayout(sizeBox);sizeLayout->setSpacing(6);
    auto *modeRow=new QHBoxLayout;
    modeRow->addWidget(new QLabel(QStringLiteral("缩放方式:"),sizeBox));
    auto *sizeMode=new QComboBox(sizeBox);sizeMode->setObjectName(s("export-size-mode"));
    sizeMode->addItem(QStringLiteral("按倍率缩放"),s("scale"));
    sizeMode->addItem(QStringLiteral("自定义宽高"),s("custom"));
    sizeMode->addItem(QStringLiteral("限制长边像素"),s("maxEdge"));
    modeRow->addWidget(sizeMode,1);
    sizeLayout->addLayout(modeRow);

    auto *scaleRowWidget=new QWidget(sizeBox);auto *scaleRow=new QHBoxLayout(scaleRowWidget);scaleRow->setContentsMargins(0,0,0,0);
    scaleRow->addWidget(new QLabel(QStringLiteral("倍率:"),scaleRowWidget));
    auto *scaleCombo=new QComboBox(scaleRowWidget);scaleCombo->setObjectName(s("export-scale"));
    scaleCombo->addItem(s("0.25×"),0.25);scaleCombo->addItem(s("0.5×"),0.5);scaleCombo->addItem(s("1× (原始尺寸)"),1.0);scaleCombo->addItem(s("2×"),2.0);
    scaleCombo->setCurrentIndex(2);
    scaleRow->addWidget(scaleCombo,1);
    sizeLayout->addWidget(scaleRowWidget);

    auto *customRowWidget=new QWidget(sizeBox);auto *customRow=new QHBoxLayout(customRowWidget);customRow->setContentsMargins(0,0,0,0);
    auto *widthSpin=new EditorInteger(customRowWidget);widthSpin->setObjectName(s("export-width"));widthSpin->setRange(1,16384);widthSpin->setValue(source.size().width());widthSpin->setSuffix(s(" px"));
    auto *heightSpin=new EditorInteger(customRowWidget);heightSpin->setObjectName(s("export-height"));heightSpin->setRange(1,16384);heightSpin->setValue(source.size().height());heightSpin->setSuffix(s(" px"));
    auto *lockAspect=new QCheckBox(QStringLiteral("锁定纵横比"),customRowWidget);lockAspect->setObjectName(s("export-lock-aspect"));lockAspect->setChecked(true);
    customRow->addWidget(new QLabel(QStringLiteral("宽:"),customRowWidget));customRow->addWidget(widthSpin);
    customRow->addWidget(new QLabel(QStringLiteral("高:"),customRowWidget));customRow->addWidget(heightSpin);
    customRow->addWidget(lockAspect);
    sizeLayout->addWidget(customRowWidget);

    auto *maxEdgeRowWidget=new QWidget(sizeBox);auto *maxEdgeRow=new QHBoxLayout(maxEdgeRowWidget);maxEdgeRow->setContentsMargins(0,0,0,0);
    maxEdgeRow->addWidget(new QLabel(QStringLiteral("长边不超过:"),maxEdgeRowWidget));
    auto *maxEdgeSpin=new EditorInteger(maxEdgeRowWidget);maxEdgeSpin->setObjectName(s("export-max-edge"));maxEdgeSpin->setRange(16,16384);maxEdgeSpin->setValue(std::clamp(settings_->value(s("export/maxEdge"),1920).toInt(),16,16384));maxEdgeSpin->setSuffix(s(" px"));
    maxEdgeRow->addWidget(maxEdgeSpin,1);
    sizeLayout->addWidget(maxEdgeRowWidget);
    layout->addWidget(sizeBox);

    auto *note=new QLabel(QStringLiteral("部分形状、曲线路径和扩展段落在 PSD 中按像素图层保存；.ccompx 项目保持可编辑。"),body);
    note->setWordWrap(true);layout->addWidget(note);
    layout->addStretch();

    auto *estimate=new QLabel(&dialog);estimate->setObjectName(s("export-estimate"));
    estimate->setStyleSheet(s("background:#2c2f35;border:1px solid #484c57;border-radius:4px;padding:7px 10px;color:#dfe3ec;"));
    outer->addWidget(estimate);

    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("选择保存位置…"));
    outer->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);

    // Cache a lightweight <=256px sample per scope so size estimation stays instant (<3 ms).
    QHash<QString,QPair<QSize,QImage>> sampleCache;
    auto currentSample=[&]() -> QPair<QSize,QImage> {
        const QString sc=scope->currentData().toString();
        const QString key=sc+s("|")+board->currentData().toString()+s("|")+(trimTransparent->isChecked()?s("1"):s("0"));
        if(sampleCache.contains(key))return sampleCache.value(key);
        Snapshot previewSnap=source;
        if((sc==s("current")||sc==s("all"))&&board->count())previewSnap=artboardProject(source,board->currentData().toString());
        else if(sc==s("selected")&&hasSelected){
            try{previewSnap=selectedLayersExportSnapshot(source,source.selectedLayers,trimTransparent->isChecked());}
            catch(const std::exception &){return {QSize(),QImage()};}
        }
        const QSize base=previewSnap.size();
        const double previewScale=std::min(1.,256./std::max(1,std::max(base.width(),base.height())));
        QImage img;
        try{img=compositor::render(previewSnap,QRect({},base),previewScale,true,false,true);}
        catch(const std::exception &){}
        sampleCache.insert(key,{base,img});
        return {base,img};
    };

    QSize lastBaseSize=source.size();
    const auto updateCustomBounds=[&](QSize base){
        if(!base.isValid()||base==lastBaseSize)return;
        lastBaseSize=base;
        QSignalBlocker bw(widthSpin),bh(heightSpin);
        widthSpin->setValue(base.width());heightSpin->setValue(base.height());
    };
    connect(widthSpin,&QSpinBox::valueChanged,&dialog,[&](int w){
        if(!lockAspect->isChecked()||!lastBaseSize.isValid()||lastBaseSize.width()<=0)return;
        QSignalBlocker bh(heightSpin);
        heightSpin->setValue(std::clamp(qRound(double(w)*lastBaseSize.height()/lastBaseSize.width()),1,16384));
    });
    connect(heightSpin,&QSpinBox::valueChanged,&dialog,[&](int h){
        if(!lockAspect->isChecked()||!lastBaseSize.isValid()||lastBaseSize.height()<=0)return;
        QSignalBlocker bw(widthSpin);
        widthSpin->setValue(std::clamp(qRound(double(h)*lastBaseSize.width()/lastBaseSize.height()),1,16384));
    });

    const auto syncUi=[&]{
        const QString sc=scope->currentData().toString();
        const QString fmt=format->currentData().toString();
        const bool isPsd=fmt==s("psd"),isJpeg=fmt==s("jpeg"),isWebp=fmt==s("webp");
        board->setVisible(sc==s("current")&&board->count());
        trimTransparent->setVisible(sc==s("selected"));
        webpLossless->setVisible(isWebp);
        const bool qualityOn=isJpeg||(isWebp&&!webpLossless->isChecked());
        quality->setEnabled(qualityOn);qualityValue->setEnabled(qualityOn);
        note->setVisible(isPsd);
        sizeBox->setEnabled(!isPsd);
        const QString mode=sizeMode->currentData().toString();
        scaleRowWidget->setVisible(mode==s("scale"));
        customRowWidget->setVisible(mode==s("custom"));
        maxEdgeRowWidget->setVisible(mode==s("maxEdge"));
        const auto [base,sample]=currentSample();
        updateCustomBounds(base);
        if(!base.isValid()){
            estimate->setText(QStringLiteral("当前选中图层没有可见内容，无法导出。"));
            buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
            return;
        }
        buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
        const int maxDim=isWebp?16383:16384;
        const QSize outSize=isPsd?base:computeScaledSize(base,mode,scaleCombo->currentData().toDouble(),widthSpin->value(),heightSpin->value(),maxEdgeSpin->value(),maxDim);
        if(isPsd){
            estimate->setText(QStringLiteral("输出尺寸：%1 × %2 px · PSD 按原始图层分辨率导出").arg(outSize.width()).arg(outSize.height()));
        }else{
            ImageExportOptions opts{fmt,quality->value(),webpLossless->isChecked(),outSize,true};
            const qint64 bytes=estimateExportBytes(sample,outSize,opts);
            const QString multi=sc==s("all")&&board->count()>1?QStringLiteral("（单画板参考，共 %1 个画板）").arg(board->count()):QString();
            estimate->setText(QStringLiteral("输出尺寸：%1 × %2 px · 预估体积：约 %3%4").arg(outSize.width()).arg(outSize.height()).arg(formatExportBytes(bytes)).arg(multi));
        }
    };
    connect(scope,&QComboBox::currentIndexChanged,&dialog,syncUi);
    connect(board,&QComboBox::currentIndexChanged,&dialog,syncUi);
    connect(trimTransparent,&QCheckBox::toggled,&dialog,syncUi);
    connect(format,&QComboBox::currentIndexChanged,&dialog,syncUi);
    connect(quality,&QSlider::valueChanged,&dialog,syncUi);
    connect(webpLossless,&QCheckBox::toggled,&dialog,syncUi);
    connect(sizeMode,&QComboBox::currentIndexChanged,&dialog,syncUi);
    connect(scaleCombo,&QComboBox::currentIndexChanged,&dialog,syncUi);
    connect(widthSpin,&QSpinBox::valueChanged,&dialog,syncUi);
    connect(heightSpin,&QSpinBox::valueChanged,&dialog,syncUi);
    connect(maxEdgeSpin,&QSpinBox::valueChanged,&dialog,syncUi);
    syncUi();

    auto *presets=new QComboBox(body);presets->setObjectName(s("export-presets"));
    auto *savePreset=new QPushButton(QStringLiteral("保存预设"),body);
    auto *deletePreset=new QPushButton(QStringLiteral("删除预设"),body);
    auto *presetsRow=new QHBoxLayout;presetsRow->addWidget(presets,1);presetsRow->addWidget(savePreset);presetsRow->addWidget(deletePreset);
    layout->insertLayout(0,presetsRow);
    auto profiles=settings_->value(s("export/presets")).toMap();
    presets->addItem(QStringLiteral("自定义"));presets->addItems(profiles.keys());
    connect(savePreset,&QPushButton::clicked,&dialog,[&]{
        auto name=QInputDialog::getText(&dialog,QStringLiteral("保存预设"),QStringLiteral("名称")).trimmed();
        if(name.isEmpty()||name==presets->itemText(0))return;
        QVariantMap spec{{s("format"),format->currentData()},{s("scope"),scope->currentData()},{s("quality"),quality->value()},
            {s("sizeMode"),sizeMode->currentData()},{s("scale"),scaleCombo->currentData()},{s("width"),widthSpin->value()},
            {s("height"),heightSpin->value()},{s("edge"),maxEdgeSpin->value()},{s("lock"),lockAspect->isChecked()},
            {s("trim"),trimTransparent->isChecked()},{s("lossless"),webpLossless->isChecked()}};
        if(!profiles.contains(name))presets->addItem(name);
        profiles[name]=spec;presets->setCurrentText(name);settings_->setValue(s("export/presets"),profiles);
    });
    connect(deletePreset,&QPushButton::clicked,&dialog,[&]{
        if(presets->currentIndex()<1)return;
        profiles.remove(presets->currentText());presets->removeItem(presets->currentIndex());presets->setCurrentIndex(0);
        settings_->setValue(s("export/presets"),profiles);
    });
    connect(presets,&QComboBox::activated,&dialog,[&](int index){
        if(!index)return;
        auto spec=profiles.value(presets->currentText()).toMap();
        auto select=[&](QComboBox *box,const char *key){
            int i=box->findData(spec.value(s(key)));if(i>=0)box->setCurrentIndex(i);
        };
        select(format,"format");select(scope,"scope");select(sizeMode,"sizeMode");select(scaleCombo,"scale");
        quality->setValue(spec.value(s("quality")).toInt());webpLossless->setChecked(spec.value(s("lossless")).toBool());
        trimTransparent->setChecked(spec.value(s("trim")).toBool());
        lockAspect->setChecked(false);widthSpin->setValue(spec.value(s("width")).toInt());heightSpin->setValue(spec.value(s("height")).toInt());
        maxEdgeSpin->setValue(spec.value(s("edge")).toInt());lockAspect->setChecked(spec.value(s("lock")).toBool());syncUi();
    });
    prepareLegacyDialog(dialog);dialog.resize(540,680);
    if(dialog.exec()!=QDialog::Accepted)return;

    const auto kind=format->currentData().toString();
    const auto sc=scope->currentData().toString();
    const bool all=sc==s("all")&&board->count();
    const bool trim=trimTransparent->isChecked();
    std::vector<std::pair<QString,Snapshot>> outputs;
    if(all){
        for(int i=0;i<board->count();++i)outputs.push_back({board->itemText(i),artboardProject(source,board->itemData(i).toString())});
    }else if(sc==s("selected")){
        const auto *activeLayer=source.find(source.activeId());
        const QString baseName=activeLayer?activeLayer->properties.value(s("name")).toString():QStringLiteral("选中图层");
        outputs.push_back({baseName,selectedLayersExportSnapshot(source,source.selectedLayers,trim)});
    }else{
        outputs.push_back({QStringLiteral("未命名"),sc==s("current")&&board->count()?artboardProject(source,board->currentData().toString()):source});
    }
    if(kind==s("psd")){
        std::vector<PsdExportIssue> issues;
        QSet<QString> seen;
        for(const auto &output:outputs)for(const auto &issue:PsdStore::exportIssues(output.second)){
            const QString key=issue.layerId+s("|")+issue.category+s("|")+issue.reason;
            if(!seen.contains(key)){seen.insert(key);issues.push_back(issue);}
        }
        if(!confirmPsdExportIssues(source,issues,owner))return;
    }
    const auto suffix=kind==s("jpeg")?s("jpg"):kind;
    QString defaultName=outputs.front().first;
    for(auto &ch:defaultName)if(s("<>:\"/\\|?*").contains(ch))ch=QLatin1Char('_');
    if(defaultName.isEmpty())defaultName=QStringLiteral("未命名");
    const QString path=all?QFileDialog::getExistingDirectory(this,QStringLiteral("选择画板导出目录")):QFileDialog::getSaveFileName(this,QStringLiteral("选择保存位置"),defaultName+s(".")+suffix,kind.toUpper()+s(" (*.")+suffix+s(")"));
    if(path.isEmpty())return;

    const int chosenQuality=quality->value();
    const bool chosenLossless=webpLossless->isChecked();
    const QString chosenMode=sizeMode->currentData().toString();
    const double chosenScale=scaleCombo->currentData().toDouble();
    const int chosenW=widthSpin->value(),chosenH=heightSpin->value(),chosenMaxEdge=maxEdgeSpin->value();
    if(kind==s("jpeg"))settings_->setValue(s("jpegQuality"),chosenQuality);
    if(kind==s("webp"))settings_->setValue(s("export/webpLossless"),chosenLossless);
    settings_->setValue(s("export/trimTransparent"),trim);
    settings_->setValue(s("export/maxEdge"),chosenMaxEdge);

    for(size_t i=0;i<outputs.size();++i){
        auto snapshot=outputs[i].second;auto name=outputs[i].first;
        for(auto &ch:name)if(s("<>:\"/\\|?*").contains(ch))ch=QLatin1Char('_');
        const auto target=all?QDir(path).filePath(QString::number(i+1)+s("-")+name+s(".")+suffix):path;
        if(all&&QFileInfo::exists(target)&&QMessageBox::question(this,QStringLiteral("替换文件"),QStringLiteral("文件已存在，是否替换？\n")+target,QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)continue;
        const int maxDim=kind==s("webp")?16383:16384;
        const QSize outSize=kind==s("psd")?snapshot.size():computeScaledSize(snapshot.size(),chosenMode,chosenScale,chosenW,chosenH,chosenMaxEdge,maxDim);
        const ImageExportOptions exportOpts{kind,chosenQuality,chosenLossless,outSize,true};
        const auto ticket=ProjectStore::beginWrite(target);
        const qint64 reservation=kind==s("psd")?128LL*1024*1024:renderReservation(snapshot,(hasLayerEffects(snapshot)||outSize!=snapshot.size()||kind==s("webp"))?QSize(512,512):QSize(snapshot.size().width(),64));
        jobs_.submit(owner,QStringLiteral("导出图片"),reservation,[snapshot,target,ticket,kind,exportOpts](const Scheduler::Cancellation &cancel)->QVariant{
            if(kind==s("psd"))PsdStore::save(target,snapshot,[cancel]{return cancel->load();},ticket,true);
            else{
                QSaveFile output(target);
                if(!output.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot open image output");
                writeRenderedImage(output,snapshot,exportOpts,[cancel]{return cancel->load();});
                if(cancel->load()||!ticket.current())throw std::runtime_error("Export cancelled or superseded");
                if(!ticket.commit(output))throw std::runtime_error("Atomic image replacement failed");
            }
            return target;
        },[this](const Scheduler::Result &result){
            statusBar()->showMessage(result.cancelled?QStringLiteral("已取消导出"):result.error.isEmpty()?QStringLiteral("导出完成：")+result.value.toString():result.error,15000);
        });
    }
}

void MainWindow::batchExportDialog(){
    if(!canvas())return;
    canvas()->finishText(true);
    const auto source=canvas()->document()->snapshot();
    const auto owner=canvas()->document()->id();
    const bool webpAvailable=supportsWebpExport();

    std::vector<BatchExportItem> artboardItems,layerItems;
    for(const auto &layer:source.layers){
        const QString name=layer.properties.value(s("name")).toString();
        if(isArtboard(layer)){
            artboardItems.push_back({layer.id(),name,true});
        }else if(layer.properties.value(s("parentId")).toString().isEmpty()&&layer.properties.value(s("visible")).toBool(true)){
            layerItems.push_back({layer.id(),name,false});
        }
    }
    if(artboardItems.empty()&&layerItems.empty()){
        statusBar()->showMessage(QStringLiteral("当前文档没有可批量导出的可见画板或图层。"),8000);
        return;
    }

    QDialog dialog(this);
    dialog.setObjectName(s("batch-export-dialog"));
    dialog.setWindowTitle(QStringLiteral("批量导出"));
    dialog.resize(520,560);
    auto *root=new QVBoxLayout(&dialog);
    root->setContentsMargins(14,12,14,12);
    root->setSpacing(10);

    auto *topRow=new QHBoxLayout;
    auto *sourceCombo=new QComboBox(&dialog);
    sourceCombo->setObjectName(s("batch-export-source"));
    if(!artboardItems.empty())sourceCombo->addItem(QStringLiteral("画板（%1 个）").arg(artboardItems.size()),s("artboards"));
    if(!layerItems.empty())sourceCombo->addItem(QStringLiteral("顶层图层 / 图层组（%1 个）").arg(layerItems.size()),s("layers"));
    auto *selectAllBtn=new QPushButton(QStringLiteral("全选"),&dialog);
    auto *selectNoneBtn=new QPushButton(QStringLiteral("全不选"),&dialog);
    topRow->addWidget(new QLabel(QStringLiteral("导出对象"),&dialog));
    topRow->addWidget(sourceCombo,1);
    topRow->addWidget(selectAllBtn);
    topRow->addWidget(selectNoneBtn);
    root->addLayout(topRow);

    auto *itemList=new QListWidget(&dialog);
    itemList->setObjectName(s("batch-export-items"));
    itemList->setSelectionMode(QAbstractItemView::NoSelection);
    itemList->setMinimumHeight(140);
    root->addWidget(itemList,1);

    auto *form=new QFormLayout;
    form->setSpacing(8);

    auto *formatCombo=new QComboBox(&dialog);
    formatCombo->setObjectName(s("batch-export-format"));
    formatCombo->addItem(s("PNG"),s("png"));
    formatCombo->addItem(s("JPEG"),s("jpeg"));
    if(webpAvailable)formatCombo->addItem(s("WebP"),s("webp"));
    const QString savedFmt=settings_->value(s("batchExport/format"),s("png")).toString();
    if(const int idx=formatCombo->findData(savedFmt);idx>=0)formatCombo->setCurrentIndex(idx);
    form->addRow(QStringLiteral("格式"),formatCombo);

    auto *qualRow=new QHBoxLayout;
    auto *qualSlider=new QSlider(Qt::Horizontal,&dialog);
    qualSlider->setRange(10,100);
    qualSlider->setValue(std::clamp(settings_->value(s("batchExport/quality"),92).toInt(),10,100));
    auto *qualSpin=new QSpinBox(&dialog);
    qualSpin->setObjectName(s("batch-export-quality"));
    qualSpin->setRange(10,100);
    qualSpin->setSuffix(s("%"));
    qualSpin->setValue(qualSlider->value());
    auto *webpLossless=new QCheckBox(QStringLiteral("无损 WebP"),&dialog);
    webpLossless->setObjectName(s("batch-export-webp-lossless"));
    webpLossless->setChecked(settings_->value(s("batchExport/webpLossless"),false).toBool());
    qualRow->addWidget(qualSlider,1);
    qualRow->addWidget(qualSpin);
    qualRow->addWidget(webpLossless);
    form->addRow(QStringLiteral("画质"),qualRow);

    auto *trimCheck=new QCheckBox(QStringLiteral("图层切图自动裁去透明空白边距"),&dialog);
    trimCheck->setObjectName(s("batch-export-trim"));
    trimCheck->setChecked(settings_->value(s("batchExport/trimTransparent"),true).toBool());
    form->addRow(QStringLiteral("透明切图"),trimCheck);

    auto *scalesRow=new QHBoxLayout;
    auto *s05=new QCheckBox(QStringLiteral("0.5×"),&dialog);s05->setObjectName(s("batch-export-scale-05"));
    auto *s1=new QCheckBox(QStringLiteral("1×"),&dialog);s1->setObjectName(s("batch-export-scale-1"));s1->setChecked(true);
    auto *s2=new QCheckBox(QStringLiteral("2×"),&dialog);s2->setObjectName(s("batch-export-scale-2"));
    auto *s3=new QCheckBox(QStringLiteral("3×"),&dialog);s3->setObjectName(s("batch-export-scale-3"));
    scalesRow->addWidget(s05);scalesRow->addWidget(s1);scalesRow->addWidget(s2);scalesRow->addWidget(s3);scalesRow->addStretch();
    form->addRow(QStringLiteral("多倍率输出"),scalesRow);

    auto *nameRow=new QHBoxLayout;
    auto *prefixEdit=new QLineEdit(settings_->value(s("batchExport/prefix")).toString(),&dialog);
    prefixEdit->setObjectName(s("batch-export-prefix"));
    prefixEdit->setPlaceholderText(QStringLiteral("前缀（可选）"));
    auto *suffixEdit=new QLineEdit(settings_->value(s("batchExport/suffix")).toString(),&dialog);
    suffixEdit->setObjectName(s("batch-export-suffix"));
    suffixEdit->setPlaceholderText(QStringLiteral("后缀（可选）"));
    nameRow->addWidget(prefixEdit,1);
    nameRow->addWidget(suffixEdit,1);
    form->addRow(QStringLiteral("文件命名"),nameRow);

    auto *dirRow=new QHBoxLayout;
    auto *dirEdit=new QLineEdit(settings_->value(s("batchExport/outputDir")).toString(),&dialog);
    dirEdit->setObjectName(s("batch-export-dir"));
    dirEdit->setPlaceholderText(QStringLiteral("选择导出目标文件夹…"));
    auto *browseBtn=new QPushButton(QStringLiteral("浏览…"),&dialog);
    dirRow->addWidget(dirEdit,1);
    dirRow->addWidget(browseBtn);
    form->addRow(QStringLiteral("输出目录"),dirRow);

    root->addLayout(form);

    auto *summary=new QLabel(&dialog);
    summary->setObjectName(s("batch-export-summary"));
    summary->setWordWrap(true);
    root->addWidget(summary);

    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto *okBtn=buttons->button(QDialogButtonBox::Ok);
    okBtn->setText(QStringLiteral("开始批量导出"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    root->addWidget(buttons);

    auto collectScales=[&]{
        std::vector<double> sc;
        if(s05->isChecked())sc.push_back(0.5);
        if(s1->isChecked())sc.push_back(1.);
        if(s2->isChecked())sc.push_back(2.);
        if(s3->isChecked())sc.push_back(3.);
        return sc;
    };
    auto collectItems=[&]{
        std::vector<BatchExportItem> chosen;
        const bool boards=sourceCombo->currentData().toString()==s("artboards");
        for(int i=0;i<itemList->count();++i){
            auto *it=itemList->item(i);
            if(it->checkState()==Qt::Checked)chosen.push_back({it->data(Qt::UserRole).toString(),it->text(),boards});
        }
        return chosen;
    };
    auto updateState=[&]{
        const QString fmt=formatCombo->currentData().toString();
        const bool lossy=fmt==s("jpeg")||(fmt==s("webp")&&!webpLossless->isChecked());
        qualSlider->setEnabled(lossy);qualSpin->setEnabled(lossy);
        webpLossless->setVisible(fmt==s("webp"));
        const bool layerMode=sourceCombo->currentData().toString()==s("layers");
        trimCheck->setEnabled(layerMode);
        const int itemCount=int(collectItems().size());
        const int scaleCount=int(collectScales().size());
        const int totalFiles=itemCount*scaleCount;
        const bool hasDir=!dirEdit->text().trimmed().isEmpty();
        summary->setText(totalFiles>0
            ?QStringLiteral("已选 %1 项 × %2 档倍率 = 共导出 %3 个 %4 文件。").arg(itemCount).arg(scaleCount).arg(totalFiles).arg(fmt.toUpper())
            :QStringLiteral("请至少勾选 1 个导出项和 1 个倍率。"));
        okBtn->setEnabled(totalFiles>0&&hasDir);
    };
    auto populateItems=[&]{
        const QSignalBlocker b(itemList);
        itemList->clear();
        const bool boards=sourceCombo->currentData().toString()==s("artboards");
        const auto &list=boards?artboardItems:layerItems;
        for(const auto &entry:list){
            auto *it=new QListWidgetItem(entry.name,itemList);
            it->setData(Qt::UserRole,entry.id);
            it->setFlags(it->flags()|Qt::ItemIsUserCheckable);
            it->setCheckState(Qt::Checked);
        }
        updateState();
    };

    QObject::connect(sourceCombo,&QComboBox::currentIndexChanged,&dialog,populateItems);
    QObject::connect(itemList,&QListWidget::itemChanged,&dialog,[&](QListWidgetItem *){updateState();});
    QObject::connect(selectAllBtn,&QPushButton::clicked,&dialog,[&]{const QSignalBlocker b(itemList);for(int i=0;i<itemList->count();++i)itemList->item(i)->setCheckState(Qt::Checked);updateState();});
    QObject::connect(selectNoneBtn,&QPushButton::clicked,&dialog,[&]{const QSignalBlocker b(itemList);for(int i=0;i<itemList->count();++i)itemList->item(i)->setCheckState(Qt::Unchecked);updateState();});
    QObject::connect(formatCombo,&QComboBox::currentIndexChanged,&dialog,updateState);
    QObject::connect(qualSlider,&QSlider::valueChanged,qualSpin,&QSpinBox::setValue);
    QObject::connect(qualSpin,qOverload<int>(&QSpinBox::valueChanged),qualSlider,&QSlider::setValue);
    QObject::connect(webpLossless,&QCheckBox::toggled,&dialog,updateState);
    for(auto *cb:{s05,s1,s2,s3})QObject::connect(cb,&QCheckBox::toggled,&dialog,updateState);
    QObject::connect(dirEdit,&QLineEdit::textChanged,&dialog,updateState);
    QObject::connect(browseBtn,&QPushButton::clicked,&dialog,[&]{
        const QString picked=QFileDialog::getExistingDirectory(&dialog,QStringLiteral("选择批量导出目录"),dirEdit->text());
        if(!picked.isEmpty())dirEdit->setText(picked);
    });

    populateItems();
    prepareLegacyDialog(dialog);
    if(dialog.exec()!=QDialog::Accepted)return;

    BatchExportPlan plan;
    plan.outputDir=dirEdit->text().trimmed();
    plan.prefix=prefixEdit->text();
    plan.suffix=suffixEdit->text();
    plan.format=formatCombo->currentData().toString();
    plan.quality=qualSpin->value();
    plan.webpLossless=webpLossless->isChecked();
    plan.trimTransparent=trimCheck->isChecked();
    plan.scales=collectScales();
    plan.items=collectItems();
    if(plan.items.empty()||plan.scales.empty()||plan.outputDir.isEmpty())return;

    settings_->setValue(s("batchExport/format"),plan.format);
    settings_->setValue(s("batchExport/quality"),plan.quality);
    settings_->setValue(s("batchExport/webpLossless"),plan.webpLossless);
    settings_->setValue(s("batchExport/trimTransparent"),plan.trimTransparent);
    settings_->setValue(s("batchExport/prefix"),plan.prefix);
    settings_->setValue(s("batchExport/suffix"),plan.suffix);
    settings_->setValue(s("batchExport/outputDir"),plan.outputDir);

    const int totalFiles=int(plan.items.size()*plan.scales.size());
    auto progressState=std::make_shared<std::atomic_int>(0);
    auto jobId=std::make_shared<quint64>(0);
    QPointer<QDialog> progress=new QDialog(this);
    progress->setObjectName(s("batch-export-progress"));
    progress->setWindowTitle(QStringLiteral("批量导出进度"));
    progress->setWindowModality(Qt::WindowModal);
    progress->setAttribute(Qt::WA_DeleteOnClose);
    progress->setFixedWidth(360);
    auto *pLayout=new QVBoxLayout(progress);
    pLayout->setContentsMargins(16,16,16,16);
    auto *pLabel=new QLabel(QStringLiteral("正在批量导出（0 / %1）…").arg(totalFiles),progress);
    auto *pBar=new QProgressBar(progress);
    pBar->setRange(0,totalFiles);pBar->setValue(0);
    auto *pButtons=new QDialogButtonBox(QDialogButtonBox::Cancel,progress);
    pButtons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    pLayout->addWidget(pLabel);pLayout->addWidget(pBar);pLayout->addWidget(pButtons);
    connect(pButtons,&QDialogButtonBox::rejected,progress,&QDialog::reject);
    connect(progress,&QDialog::rejected,this,[this,jobId]{if(*jobId)jobs_.cancel(*jobId);});
    auto *poll=new QTimer(progress);
    connect(poll,&QTimer::timeout,progress,[pBar,pLabel,progressState,totalFiles]{
        const int done=progressState->load();
        pBar->setValue(done);
        pLabel->setText(QStringLiteral("正在批量导出（%1 / %2）…").arg(done).arg(totalFiles));
    });
    poll->start(50);
    progress->show();

    const auto closeOnFailure=qScopeGuard([progress,jobId]{if(!*jobId&&progress)progress->reject();});
    auto resultPtr=std::make_shared<BatchExportResult>();
    const qint64 reservation=std::max<qint64>(32LL*1024*1024,renderReservation(source,QSize(512,512)));
    *jobId=jobs_.submit(owner,QStringLiteral("批量导出"),reservation,[source,plan,progressState,resultPtr](const Scheduler::Cancellation &cancel)->QVariant{
        *resultPtr=executeBatchExport(source,plan,[progressState](int done,int,const QString &){progressState->store(done);},[cancel]{return cancel->load();});
        return resultPtr->exportedFiles;
    },[this,progress,plan,resultPtr](const Scheduler::Result &res){
        if(progress)progress->accept();
        if(res.cancelled)statusBar()->showMessage(QStringLiteral("已取消批量导出。"),10000);
        else if(!res.error.isEmpty())statusBar()->showMessage(QStringLiteral("批量导出失败：")+res.error,15000);
        else statusBar()->showMessage(QStringLiteral("批量导出完成：共输出 %1 个文件至 %2").arg(resultPtr->exportedFiles).arg(plan.outputDir),15000);
    });
}
}
