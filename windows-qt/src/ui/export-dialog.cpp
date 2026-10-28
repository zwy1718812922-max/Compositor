#include "editor-number.h"
#include "main-window.h"
#include "dialog-layout.h"
#include "domain/artboards.h"
#include "persistence/project-store.h"
#include "interop/psd-store.h"
#include "render/compositor.h"
#include "interop/image-export.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSlider>
#include <QSpinBox>
#include <QStatusBar>
#include <QRadioButton>
#include <QButtonGroup>
#include <QGroupBox>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
void MainWindow::exportDialog(){
    if(!canvas())return;canvas()->finishText(true);const auto source=canvas()->document()->snapshot();const auto owner=canvas()->document()->id();QDialog dialog(this);dialog.setObjectName(s("export-dialog"));dialog.setWindowTitle(QStringLiteral("导出图片"));auto *layout=new QVBoxLayout(&dialog);layout->setContentsMargins(18,14,18,14);layout->setSpacing(12);layout->addWidget(new QLabel(QStringLiteral("按画布原始尺寸导出可见图层。"),&dialog));
    auto *scope=new QComboBox(&dialog),*board=new QComboBox(&dialog),*format=new QComboBox(&dialog);scope->setObjectName(s("export-scope"));board->setObjectName(s("export-artboard"));format->setObjectName(s("export-format"));scope->addItem(QStringLiteral("整个文档"),s("document"));scope->addItem(QStringLiteral("当前画板"),s("current"));scope->addItem(QStringLiteral("全部画板"),s("all"));for(const auto &layer:source.layers)if(isArtboard(layer))board->addItem(layer.properties.value(s("name")).toString(),layer.id());format->addItem(s("PNG"),s("png"));format->addItem(s("JPEG"),s("jpeg"));format->addItem(s("PSD"),s("psd"));scope->hide();format->hide();
    const auto options=[&](QComboBox *model,const QString &caption,const QStringList &descriptions){auto *section=new QGroupBox(caption,&dialog);section->setStyleSheet(s("QGroupBox{border:0;border-top:1px solid #707070;border-radius:0;margin-top:14px;padding-top:12px;}"));auto *column=new QVBoxLayout(section);column->setSpacing(6);auto *group=new QButtonGroup(section);for(int i=0;i<model->count();++i){auto *radio=new QRadioButton(model->itemText(i),section);radio->setObjectName(model->objectName()+s("-")+QString::number(i));radio->setChecked(i==model->currentIndex());group->addButton(radio,i);column->addWidget(radio);auto *detail=new QLabel(descriptions.value(i),section);detail->setWordWrap(true);detail->setContentsMargins(22,0,0,3);detail->setStyleSheet(s("color:#bdbdbd;background:transparent;"));column->addWidget(detail);if(model==scope&&i>0&&!board->count()){radio->setEnabled(false);detail->setEnabled(false);}}connect(group,&QButtonGroup::idClicked,model,&QComboBox::setCurrentIndex);connect(model,&QComboBox::currentIndexChanged,section,[group](int index){if(auto *button=group->button(index))button->setChecked(true);});layout->addWidget(section);};
    options(scope,QStringLiteral("导出范围"),{QStringLiteral("导出文档中的所有可见图层。"),QStringLiteral("仅导出指定画板的内容。"),QStringLiteral("将每个画板导出为单独的文件。")});layout->addWidget(board);board->hide();connect(scope,&QComboBox::currentIndexChanged,&dialog,[=]{board->setVisible(scope->currentData()==s("current")&&board->count());});
    options(format,QStringLiteral("文件格式"),{QStringLiteral("无损质量，支持透明背景。"),QStringLiteral("文件较小，使用白色背景。"),QStringLiteral("保留图层、文字、组、蒙版及常用效果。")});
    auto *qualityRow=new QHBoxLayout;qualityRow->addWidget(new QLabel(QStringLiteral("品质:"),&dialog));auto *quality=new QSlider(Qt::Horizontal,&dialog);quality->setObjectName(s("export-quality"));quality->setRange(10,100);quality->setValue(std::clamp(settings_->value(s("jpegQuality"),92).toInt(),10,100));qualityRow->addWidget(quality,1);auto *qualityValue=new EditorInteger(&dialog);qualityValue->setObjectName(s("export-quality-value"));qualityValue->setRange(10,100);qualityValue->setValue(quality->value());qualityValue->setFixedWidth(64);qualityRow->addWidget(qualityValue);layout->addLayout(qualityRow);connect(quality,&QSlider::valueChanged,qualityValue,&QSpinBox::setValue);connect(qualityValue,&QSpinBox::valueChanged,quality,&QSlider::setValue);auto *note=new QLabel(QStringLiteral("部分形状、曲线路径和扩展段落在 PSD 中按像素图层保存；.ccompx 项目保持可编辑。"),&dialog);note->setWordWrap(true);layout->addWidget(note);const auto syncQuality=[=]{const bool jpeg=format->currentData()==s("jpeg");quality->setEnabled(jpeg);qualityValue->setEnabled(jpeg);note->setVisible(format->currentData()==s("psd"));};connect(format,&QComboBox::currentIndexChanged,&dialog,syncQuality);syncQuality();layout->addStretch();auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("选择保存位置…"));layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);prepareLegacyDialog(dialog);dialog.resize(510,580);if(dialog.exec()!=QDialog::Accepted)return;
    const auto kind=format->currentData().toString();const bool all=scope->currentData()==s("all")&&board->count();std::vector<std::pair<QString,Snapshot>> outputs;if(all){for(int i=0;i<board->count();++i)outputs.push_back({board->itemText(i),artboardProject(source,board->itemData(i).toString())});}else outputs.push_back({QStringLiteral("未命名"),scope->currentData()==s("current")&&board->count()?artboardProject(source,board->currentData().toString()):source});
    QStringList warnings;if(kind==s("psd"))for(const auto &output:outputs)warnings.append(PsdStore::exportWarnings(output.second));warnings.removeDuplicates();if(!warnings.isEmpty()&&QMessageBox::question(this,QStringLiteral("PSD 导出说明"),warnings.join(QLatin1Char('\n'))+QStringLiteral("\n\n继续导出？"),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
    const auto suffix=kind==s("jpeg")?s("jpg"):kind;QString path=all?QFileDialog::getExistingDirectory(this,QStringLiteral("选择画板导出目录")):QFileDialog::getSaveFileName(this,QStringLiteral("选择保存位置"),QStringLiteral("未命名.")+suffix,kind.toUpper()+s(" (*.")+suffix+s(")"));if(path.isEmpty())return;const int jpegQuality=quality->value();if(kind==s("jpeg"))settings_->setValue(s("jpegQuality"),jpegQuality);
    for(size_t i=0;i<outputs.size();++i){auto snapshot=outputs[i].second;auto name=outputs[i].first;for(auto &ch:name)if(s("<>:\"/\\|?*").contains(ch))ch=QLatin1Char('_');const auto target=all?QDir(path).filePath(QString::number(i+1)+s("-")+name+s(".")+suffix):path;if(all&&QFileInfo::exists(target)&&QMessageBox::question(this,QStringLiteral("替换文件"),QStringLiteral("文件已存在，是否替换？\n")+target,QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)continue;const auto ticket=ProjectStore::beginWrite(target);jobs_.submit(owner,QStringLiteral("导出图片"),kind==s("psd")?128LL*1024*1024:renderReservation(snapshot,hasLayerEffects(snapshot)?QSize(512,512):QSize(snapshot.size().width(),64)),[snapshot,target,ticket,kind,jpegQuality](const Scheduler::Cancellation &cancel)->QVariant{if(kind==s("psd"))PsdStore::save(target,snapshot,[cancel]{return cancel->load();},ticket);else{QSaveFile output(target);if(!output.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot open image output");writeRenderedImage(output,snapshot,kind,jpegQuality,true,[cancel]{return cancel->load();});if(cancel->load()||!ticket.current())throw std::runtime_error("Export cancelled or superseded");if(!ticket.commit(output))throw std::runtime_error("Atomic image replacement failed");}return target;},[this](const Scheduler::Result &result){statusBar()->showMessage(result.cancelled?QStringLiteral("已取消导出"):result.error.isEmpty()?QStringLiteral("导出完成：")+result.value.toString():result.error,15000);});}
}
}
