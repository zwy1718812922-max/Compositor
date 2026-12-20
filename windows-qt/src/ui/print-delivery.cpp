#include "production.h"
#include "main-window.h"
#include "render/compositor.h"
#include "render/text-layout.h"
#include "render/cancellation.h"
#include <QPdfWriter>
#include <QPdfOutputIntent>
#include <QSaveFile>
#include <QFileDialog>
#include <QColorSpace>
#include <QFontDatabase>
#include <QMessageBox>
#include <QJsonArray>
#include <QStatusBar>
#include <QPainter>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
QStringList printWarnings(const Snapshot &snapshot){
    QStringList result;
    const auto fonts=QFontDatabase::families();
    const auto dpi=snapshot.properties.value(s("resolution")).toDouble(72);
    if(dpi<300)result<<QStringLiteral("画布分辨率低于 300 dpi。");
    for(const auto &layer:snapshot.layers){
        const auto &p=layer.properties;
        if(!p.value(s("visible")).toBool(true))continue;
        const auto name=p.value(s("name")).toString();
        const auto file=p.value(s("smartObject")).toObject().value(s("linkedFile")).toString();
        if(!file.isEmpty())result<<name+QStringLiteral(" 使用内嵌副本，印前请确认链接已更新。");
        if(layer.type()==s("text")){
            auto runs=p.value(s("textRuns")).toArray();runs.append(p);
            for(auto entry:runs){
                const auto font=entry.toObject().value(s("font")).toString();
                if(!font.isEmpty()&&!fonts.contains(font))result<<name+QStringLiteral(" 缺少字体 ")+font;
            }
        }
        const auto scale=p.value(s("scale")).toDouble(1);
        if(layer.type()==s("raster")&&dpi/std::max(scale,p.value(s("scaleY")).toDouble(scale))<200)
            result<<name+QStringLiteral(" 有效分辨率低于 200 dpi。");
    }
    result.removeDuplicates();return result;
}
void writePrintPdf(const Snapshot &snapshot,const QByteArray &icc,const QString &path,const std::function<bool()> &cancelled){
    auto profile=ColorProfile::create(icc);
    const auto space=QColorSpace::fromIccProfile(icc);
    if(space.colorModel()!=QColorSpace::ColorModel::Cmyk||icc.mid(12,4)!="prtr")
        throw std::runtime_error("Select a CMYK printer ICC profile");
    const double dpi=snapshot.properties.value(s("resolution")).toDouble(72);
    const auto size=snapshot.size();
    const auto points=QSizeF(size)*(72./dpi);
    if(size.isEmpty()||points.width()>14400||points.height()>14400||points.width()<1||points.height()<1)
        throw std::runtime_error("Page dimensions outside PDF limits");
    QSaveFile output(path);
    if(!output.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot write PDF");
    {
        QPdfWriter pdf(&output);
        pdf.setPdfVersion(QPagedPaintDevice::PdfVersion_X4);
        pdf.setTitle(QStringLiteral("Prism Photo Studio"));pdf.setCreator(QStringLiteral("Prism Photo Studio"));
        pdf.setColorModel(QPdfWriter::ColorModel::CMYK);
        QPdfOutputIntent intent;intent.setOutputProfile(space);
        intent.setOutputConditionIdentifier(profile->name().isEmpty()?s("Custom CMYK"):profile->name());
        intent.setOutputCondition(intent.outputConditionIdentifier());pdf.setOutputIntent(intent);
        pdf.setResolution(std::clamp(qRound(dpi),72,9600));
        QPageLayout layout(QPageSize(points,QPageSize::Point,QString(),QPageSize::ExactMatch),QPageLayout::Portrait,QMarginsF(),QPageLayout::Point);
        layout.setMode(QPageLayout::FullPageMode);
        if(!pdf.setPageLayout(layout))throw std::runtime_error("Invalid PDF trim size");
        QPainter painter(&pdf);
        if(!painter.isActive())throw std::runtime_error("Cannot start PDF/X-4");
        painter.setRenderHint(QPainter::LosslessImageRendering);
        RenderCancellationScope scope(cancelled);
        TiledImage composed;
        if(hasLayerEffects(snapshot))composed=renderTiled(snapshot,QRect({},size),std::make_shared<PagePool>(),false,cancelled,true);
        for(int y=0;y<size.height();y+=256){
            if(cancelled&&cancelled())throw std::runtime_error("Cancelled");
            const int rows=std::min(256,size.height()-y);
            const QRect region(0,y,size.width(),rows);
            auto image=(composed.isNull()?render(snapshot,region,1,false,true):composed.region(region)).convertToFormat(QImage::Format_RGB888);
            if(image.isNull())throw std::runtime_error("PDF strip render failed");
            QByteArray rgb(size.width()*rows*3,Qt::Uninitialized);
            for(int row=0;row<rows;++row)memcpy(rgb.data()+row*size.width()*3,image.constScanLine(row),size.width()*3);
            auto data=profile->toCmyk(rgb);
            QImage strip(reinterpret_cast<uchar*>(data.data()),size.width(),rows,QImage::Format_CMYK8888);
            const double sy=double(pdf.height())/size.height();
            painter.drawImage(QRectF(0,y*sy,pdf.width(),rows*sy),strip);
        }
        if(!painter.end())throw std::runtime_error("Failed to finalize PDF");
    }
    if((cancelled&&cancelled())||!output.commit())throw std::runtime_error("PDF not committed");
}
void MainWindow::printDelivery(){
    const auto snapshot=canvas()->document()->snapshot();
    const auto file=QFileDialog::getOpenFileName(this,QStringLiteral("选择印厂 CMYK ICC"),settings_->value(s("print/icc")).toString(),s("ICC (*.icc *.icm)"));
    if(file.isEmpty())return;
    QFile input(file);
    if(!input.open(QIODevice::ReadOnly)||input.size()>4194304)throw std::runtime_error("Cannot read ICC");
    const auto icc=input.readAll();const auto profile=ColorProfile::create(icc);
    settings_->setValue(s("print/icc"),file);
    const double dpi=snapshot.properties.value(s("resolution")).toDouble(72);
    const auto mm=QSizeF(snapshot.size())*(25.4/dpi);
    const auto warnings=printWarnings(snapshot);
    QMessageBox box(QMessageBox::Information,QStringLiteral("PDF/X-4 交付预检"),QString(),QMessageBox::Ok|QMessageBox::Cancel,this);
    box.setTextFormat(Qt::PlainText);
    box.setText(QStringLiteral("%1 × %2 mm   %3 dpi\n印厂配置  %4\n按画布合成单页，白底，文字栅格化，无额外出血。\n%5")
        .arg(mm.width(),0,'f',2).arg(mm.height(),0,'f',2).arg(dpi).arg(profile->name(),warnings.isEmpty()?QStringLiteral("未发现分辨率或字体问题。"):warnings.join(QLatin1Char('\n'))));
    if(box.exec()!=QMessageBox::Ok)return;
    auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出印刷文件"),s("Print.pdf"),s("PDF/X-4 (*.pdf)"));
    if(path.isEmpty())return;
    if(!path.endsWith(s(".pdf"),Qt::CaseInsensitive))throw std::runtime_error("Choose a .pdf filename");
    jobs_.submit(s("workspace"),QStringLiteral("印刷导出"),512LL<<20,[snapshot,path,icc](const Scheduler::Cancellation &c)->QVariant{
        writePrintPdf(snapshot,icc,path,[c]{return c->load();});return true;
    },[this,path](const Scheduler::Result &r){if(!r.cancelled)statusBar()->showMessage(r.error.isEmpty()?QStringLiteral("已导出 PDF/X-4  ")+path:r.error,15000);});
}
}
