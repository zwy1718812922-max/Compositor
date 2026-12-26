#include "studio-language.h"
#include "production.h"
#include "render/studio-path.h"
#include "domain/artboards.h"
#include <QInputDialog>
#include "main-window.h"
#include "render/compositor.h"
#include "render/text-layout.h"
#include "render/cancellation.h"
#include <QPdfWriter>
#include <QPdfOutputIntent>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QFileDialog>
#include <QColorSpace>
#include <QFontDatabase>
#include <QMessageBox>
#include <QJsonArray>
#include <QStatusBar>
#include <QPainter>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
QStringList printWarnings(const Snapshot &snapshot,double bleedMm,bool english){
    QStringList result;
    const auto fonts=QFontDatabase::families();
    const auto dpi=snapshot.properties.value(s("resolution")).toDouble(72);
    if(dpi<300)result<<(english?QStringLiteral("Canvas resolution is below 300 dpi."):QStringLiteral("画布分辨率低于 300 dpi。"));
    for(const auto &layer:snapshot.layers){
        const auto &p=layer.properties;
        bool visible=true;
        for(const Layer *item=&layer;item;item=snapshot.find(item->properties.value(s("parentId")).toString())){
            if(!item->properties.value(s("visible")).toBool(true)){visible=false;break;}
        }
        if(!visible)continue;
        const auto name=p.value(s("name")).toString();
        const auto file=p.value(s("smartObject")).toObject().value(s("linkedFile")).toString();
        if(!file.isEmpty()){
            const bool local=QFileInfo(file).isAbsolute()&&!file.startsWith(s("//"))&&!file.startsWith(s("\\\\"));
            if(local&&!QFileInfo::exists(file))result<<name+(english?QStringLiteral(" has a missing link."):QStringLiteral(" 链接丢失。"));
            else result<<name+(english?QStringLiteral(" uses an embedded copy. Check its link before printing."):QStringLiteral(" 使用内嵌副本，印前请确认链接已更新。"));
        }
        if(layer.type()==s("text")){
            const double inset=dpi*3/25.4+qRound(dpi*bleedMm/25.4);
            QRectF page({},snapshot.size());
            const Layer *ancestor=&layer;
            while(ancestor){
                if(isArtboard(*ancestor)){
                    auto b=ancestor->properties.value(s("artboard")).toObject();
                    page={ancestor->properties.value(s("x")).toDouble(),ancestor->properties.value(s("y")).toDouble(),
                        b.value(s("width")).toDouble(),b.value(s("height")).toDouble()};break;
                }
                ancestor=snapshot.find(ancestor->properties.value(s("parentId")).toString());
            }
            if(!page.adjusted(inset,inset,-inset,-inset).contains(layerTransform(p).mapRect(QRectF({},layerSize(layer)))))
                result<<name+(english?QStringLiteral(" is outside the 3 mm trim safety margin."):QStringLiteral(" 文字距成品裁切线不足 3 mm，请复核安全区。"));
            if(typeOverflow(p))result<<name+(english?QStringLiteral(" contains overflowing text."):QStringLiteral(" 文字溢出。"));
            auto runs=p.value(s("textRuns")).toArray();runs.append(p);
            for(auto entry:runs){
                const auto font=entry.toObject().value(s("font")).toString();
                if(!font.isEmpty()&&!fonts.contains(font))result<<name+(english?QStringLiteral(" is missing font "):QStringLiteral(" 缺少字体 "))+font;
            }
        }
        const auto scale=p.value(s("scale")).toDouble(1);
        if(layer.type()==s("raster")&&dpi/std::max(scale,p.value(s("scaleY")).toDouble(scale))<200)
            result<<name+(english?QStringLiteral(" is below 200 effective dpi."):QStringLiteral(" 有效分辨率低于 200 dpi。"));
    }
    result.removeDuplicates();return result;
}
// Qt 6.11 always emits TrimBox == MediaBox. Read only direct page
// dictionaries identified by the writer's classic xref table. Rebuild offsets
// while streaming the unchanged objects, including all compressed image data.
static void finalizePrintPdf(QTemporaryFile &file,QSaveFile &out,int expected,double inset,const std::function<bool()> &stop){
    const auto check=[](bool ok){if(!ok)throw std::runtime_error("Cannot set PDF page boxes");};
    const auto emitBytes=[&](const QByteArray &bytes){check(out.write(bytes)==bytes.size());};
    check(file.flush()&&file.seek(std::max<qint64>(0,file.size()-128)));
    auto tail=file.readAll();auto marker=tail.lastIndexOf("startxref\n");check(marker>=0);
    bool ok=false;auto table=tail.mid(marker+10).split('\n').first().trimmed().toLongLong(&ok);
    check(ok&&table>0&&file.seek(table)&&file.readLine()=="xref\n");
    auto group=file.readLine().simplified().split(' ');check(group.size()==2&&group[0]=="0");
    auto count=group[1].toInt(&ok);check(ok&&count>1&&count<=1000000);
    QMap<qint64,int> objects;
    QList<qint64> offsets(count,-1);
    for(int i=0;i<count;++i){
        const auto line=file.readLine(64);
        if(!i){check(line.contains(" f"));continue;}
        auto pos=line.left(10).toLongLong(&ok);
        check(ok&&pos>0&&pos<table&&line.contains(" 00000 n")&&!objects.contains(pos));
        objects[pos]=i;
    }
    auto trailer=file.read(65536);marker=trailer.lastIndexOf("startxref\n");
    check(trailer.startsWith("trailer\n")&&marker>0);trailer.truncate(marker);
    check(file.seek(0));emitBytes(file.read(objects.firstKey()));
    int pages=0,resources=0;
    for(auto it=objects.cbegin();it!=objects.cend();++it){
        const auto next=std::next(it);
        const auto end=next==objects.cend()?table:next.key();
        check(file.pos()==it.key());offsets[it.value()]=out.pos();
        auto prefix=file.read(std::min<qint64>(4096,end-it.key()));
        check(prefix.startsWith(QByteArray::number(it.value())+" 0 obj\n"));
        const auto header=QByteArray::number(it.value())+" 0 obj\n";
        // Qt emits an RGB default even for the CMYK-only raster writer. Only
        // rewrite the known resource dictionaries, never search binary streams.
        if(prefix.startsWith(header+"<<\n/ColorSpace <<\n")){
            check(prefix.contains("\n/CSp /DeviceRGB\n")&&prefix.contains("\n/CSpcmyk /DeviceCMYK\n"));
            prefix.replace("\n/CSp /DeviceRGB\n","\n/CSp /DeviceCMYK\n");++resources;
        }else if(prefix.startsWith(header+"[/Pattern /DeviceRGB]\n")){
            prefix.replace("[/Pattern /DeviceRGB]","[/Pattern /DeviceCMYK]");
        }else if(prefix.startsWith(header+"<<\n/Type /XObject\n/Subtype /Image\n")){
            check(prefix.left(prefix.indexOf("\nstream\n")).contains("/ColorSpace /DeviceCMYK"));
        }else if(prefix.startsWith(header+"<<\n/Type /Page\n")){
            const int media=int(prefix.indexOf("/MediaBox [")),trim=int(prefix.indexOf("/TrimBox ["));
            check(media>0&&trim>media&&prefix.contains("/UserUnit 1.000000"));
            auto rect=prefix.mid(media+10).split(']').first()+"]";
            auto dim=rect.sliced(1,rect.size()-2).simplified().split(' ');
            check(dim.size()==4&&dim[0]=="0"&&dim[1]=="0"&&prefix.mid(trim).startsWith("/TrimBox "+rect));
            const double width=dim[2].toDouble(),height=dim[3].toDouble();
            check(2*inset<std::min(width,height));
            auto fmt=[](double x){return QByteArray::number(x,'f',6);};
            auto box="/BleedBox "+rect+"\n/TrimBox ["+fmt(inset)+" "+fmt(inset)+" "+fmt(width-inset)+" "+fmt(height-inset)+"]";
            prefix.replace(trim,9+rect.size(),box);++pages;
        }
        emitBytes(prefix);
        while(file.pos()<end){
            if(stop&&stop())throw std::runtime_error("Cancelled");
            const auto chunk=file.read(std::min<qint64>(1024*1024,end-file.pos()));check(!chunk.isEmpty());emitBytes(chunk);
        }
    }
    check(pages==expected&&resources==expected);
    const auto start=out.pos();
    emitBytes("xref\n0 "+QByteArray::number(count)+"\n0000000000 65535 f \n");
    for(int i=1;i<count;++i){
        check(offsets[i]>0&&offsets[i]<10000000000LL);
        emitBytes(QByteArray::number(offsets[i]).rightJustified(10,'0')+" 00000 n \n");
    }
    emitBytes(trailer+"startxref\n"+QByteArray::number(start)+"\n%%EOF\n");
}
void writePrintPages(const Snapshot &project,const QByteArray &icc,const QString &path,const std::function<bool()> &cancelled,bool boards,int trim){
    QStringList ids;
    if(boards)for(auto &layer:project.layers)if(isArtboard(layer))ids<<layer.id();
    if(ids.isEmpty())ids<<QString{};
    if(icc.size()<128||icc.size()>4194304||icc.mid(16,4)!="CMYK")throw std::runtime_error("Invalid printer profile");
    auto profile=ColorProfile::create(icc);
    const auto space=QColorSpace::fromIccProfile(icc);
    if(space.colorModel()!=QColorSpace::ColorModel::Cmyk||icc.mid(12,4)!="prtr")
        throw std::runtime_error("Select a CMYK printer ICC profile");
    const double dpi=project.properties.value(s("resolution")).toDouble(72);
    QSaveFile output(path);
    if(!output.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot write PDF");
    QTemporaryFile staging;
    if(trim<0||!staging.open())throw std::runtime_error("Cannot stage PDF");
    {
        QPdfWriter pdf(&staging);
        pdf.setPdfVersion(QPagedPaintDevice::PdfVersion_X4);
        pdf.setTitle(QStringLiteral("Prism Photo Studio"));pdf.setCreator(QStringLiteral("Prism Photo Studio"));
        pdf.setColorModel(QPdfWriter::ColorModel::CMYK);
        QPdfOutputIntent intent;intent.setOutputProfile(space);
        const auto identifier=profile->name().trimmed();
        if(identifier.isEmpty())throw std::runtime_error("Choose a named printer output profile");
        intent.setOutputConditionIdentifier(identifier);
        intent.setOutputCondition(intent.outputConditionIdentifier());pdf.setOutputIntent(intent);
        pdf.setResolution(std::clamp(qRound(dpi),72,9600));
        QPainter painter;
        RenderCancellationScope scope(cancelled);
        for(const auto &id:ids){
        if(cancelled&&cancelled())throw std::runtime_error("Cancelled");
        const auto snapshot=id.isEmpty()?project:artboardProject(project,id);
        const auto size=snapshot.size();
        const auto points=QSizeF(size)*(72./dpi);
        if(size.isEmpty()||points.width()>14400||points.height()>14400||points.width()<1||points.height()<1||
           trim*2>=std::min(size.width(),size.height()))throw std::runtime_error("Invalid page dimensions or bleed");
        QPageLayout layout(QPageSize(points,QPageSize::Point,QString(),QPageSize::ExactMatch),QPageLayout::Portrait,QMarginsF(),QPageLayout::Point);
        layout.setMode(QPageLayout::FullPageMode);
        if(!pdf.setPageLayout(layout))throw std::runtime_error("Invalid PDF trim size");
        if(painter.isActive()){
            if(!pdf.newPage())throw std::runtime_error("Cannot add PDF page");
        }else if(!painter.begin(&pdf))throw std::runtime_error("Cannot start PDF/X-4");
        painter.setRenderHint(QPainter::LosslessImageRendering);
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
        if(trim>0){
            painter.save();painter.scale(double(pdf.width())/size.width(),double(pdf.height())/size.height());
            painter.setPen(QPen(Qt::black,std::max(1.,dpi/360)));
            for(int x:{0,size.width()})for(int y:{0,size.height()}){
                int dx=x?-trim:trim,dy=y?-trim:trim;
                painter.drawLine(x,y+dy,x+dx*2/3,y+dy);
                painter.drawLine(x+dx,y,x+dx,y+dy*2/3);
            }
            painter.restore();
        }
        }
        if(!painter.end())throw std::runtime_error("Failed to finalize PDF");
    }
    finalizePrintPdf(staging,output,int(ids.size()),trim*72./dpi,cancelled);
    if((cancelled&&cancelled())||!output.commit())throw std::runtime_error("PDF not committed");
}
void writePrintPdf(const Snapshot &snapshot,const QByteArray &icc,const QString &path,const std::function<bool()> &cancelled){
    writePrintPages(snapshot,icc,path,cancelled,false,0);
}
void MainWindow::printDelivery(){
    const auto snapshot=canvas()->document()->snapshot();
    auto presets=settings_->value(s("print/presets")).toMap();
    QStringList choices=presets.keys();choices.prepend(QStringLiteral("＋ 自定义导出"));
    QString preset;
    if(!presets.isEmpty()){
        preset=QInputDialog::getItem(this,QStringLiteral("印刷预设"),QStringLiteral("ICC、出血和分页"),choices,0,false);
        if(preset.isEmpty())return;
        if(preset==choices.front())preset.clear();
    }
    auto spec=presets.value(preset).toMap();
    auto file=spec.value(s("icc")).toString();
    if(!QFileInfo(file).isFile())file=QFileDialog::getOpenFileName(this,QStringLiteral("选择印厂 CMYK ICC"),settings_->value(s("print/icc")).toString(),s("ICC (*.icc *.icm)"));
    if(file.isEmpty())return;
    QFile input(file);
    if(!input.open(QIODevice::ReadOnly)||input.size()>4194304)throw std::runtime_error("Cannot read ICC");
    const auto icc=input.readAll();const auto profile=ColorProfile::create(icc);
    if(icc.mid(12,4)!="prtr"||icc.mid(16,4)!="CMYK"||profile->name().trimmed().isEmpty())
        throw std::runtime_error("Choose a named CMYK printer ICC profile");
    settings_->setValue(s("print/icc"),file);
    const double dpi=snapshot.properties.value(s("resolution")).toDouble(72);
    const auto mm=QSizeF(snapshot.size())*(25.4/dpi);
    int count=0;for(auto &l:snapshot.layers)if(isArtboard(l))++count;
    bool boards=count&&(spec.isEmpty()?QMessageBox::question(this,QStringLiteral("导出范围"),QStringLiteral("每个画板单独一页？选择否将合并画布。"))==QMessageBox::Yes:spec.value(s("boards")).toBool());
    bool ok=false;
    auto bleed=spec.isEmpty()?QInputDialog::getDouble(this,QStringLiteral("裁切预设"),QStringLiteral("设计中已含的出血 / mm（画布内绘制裁切线，0 关闭）"),settings_->value(s("print/bleed"),0).toDouble(),0,20,2,&ok):std::clamp(spec.value(s("bleed")).toDouble(),0.,20.);
    if(spec.isEmpty()){
        if(!ok)return;
        auto label=QInputDialog::getText(this,QStringLiteral("保存印刷预设"),QStringLiteral("预设名（留空仅本次使用）"),QLineEdit::Normal,{},&ok).trimmed();
        if(!ok)return;
        if(!label.isEmpty()){
            presets[label]=QVariantMap{{s("icc"),file},{s("boards"),boards},{s("bleed"),bleed}};
            settings_->setValue(s("print/presets"),presets);
        }
    }
    settings_->setValue(s("print/bleed"),bleed);
    int trim=qRound(bleed*dpi/25.4);
    const bool english=property("studioEnglish").toBool();
    auto warnings=printWarnings(snapshot,bleed,english);
    if(boards){
        int pageNumber=0;
        for(const auto &layer:snapshot.layers)if(isArtboard(layer)){
            const auto board=layer.properties.value(s("artboard")).toObject();
            const int width=board.value(s("width")).toInt()-2*trim,height=board.value(s("height")).toInt()-2*trim;
            if(width<=0||height<=0)throw std::runtime_error("Bleed exceeds artboard dimensions");
            warnings<<(english?s("Page %1 trim size %2 x %3 mm"):QStringLiteral("第 %1 页成品尺寸 %2 × %3 mm"))
                .arg(++pageNumber).arg(width*25.4/dpi,0,'f',2).arg(height*25.4/dpi,0,'f',2);
        }
    }
    if(!trim)warnings<<(english?QStringLiteral("No bleed. Check printer requirements."):QStringLiteral("未设置出血，确认印厂是否接受。"));
    if(bleed>0&&bleed<3)warnings<<(english?QStringLiteral("Bleed is less than 3 mm. Check printer requirements."):QStringLiteral("出血小于 3 mm，请确认印厂要求。"));
    warnings.prepend((english?QStringLiteral("Bleed %1 mm · %2"):QStringLiteral("出血 %1 mm · %2")).arg(bleed).arg(file));
    if(boards)warnings<<(english?QStringLiteral("Export %1 artboard pages."):QStringLiteral("按画板输出 %1 页。")).arg(count);
    QMessageBox box(QMessageBox::Information,QStringLiteral("PDF/X-4 交付预检"),QString(),QMessageBox::Ok|QMessageBox::Cancel,this);
    box.setTextFormat(Qt::PlainText);
    box.setText((english?QStringLiteral("%1 × %2 mm   %3 dpi\nPrinter profile  %4\nCMYK on white with rasterized text. Bleed is inside the page.\n%5"):QStringLiteral("%1 × %2 mm   %3 dpi\n印厂配置  %4\n白底合成，文字栅格化。出血区在原页面内，TrimBox 按裁切线内缩。\n%5"))
        .arg(mm.width(),0,'f',2).arg(mm.height(),0,'f',2).arg(dpi).arg(profile->name(),warnings.isEmpty()?(english?QStringLiteral("No resolution or font issues found."):QStringLiteral("未发现分辨率或字体问题。")):warnings.join(QLatin1Char('\n'))));
    if(box.exec()!=QMessageBox::Ok)return;
    auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出印刷文件"),s("Print.pdf"),s("PDF/X-4 (*.pdf)"));
    if(path.isEmpty())return;
    if(!path.endsWith(s(".pdf"),Qt::CaseInsensitive))throw std::runtime_error("Choose a .pdf filename");
    auto task=jobs_.submit(s("workspace"),QStringLiteral("印刷导出"),512LL<<20,[snapshot,path,icc,boards,trim](const Scheduler::Cancellation &c)->QVariant{
        writePrintPages(snapshot,icc,path,[c]{return c->load();},boards,trim);return true;
    },[this,path](const Scheduler::Result &r){if(!r.cancelled)statusBar()->showMessage(r.error.isEmpty()?studioLabel(this,QStringLiteral("已导出 PDF/X-4  "))+path:r.error,15000);});
    jobs_.track(task,s("printPdf"));
}
}
