#include "domain/document.h"
#include "domain/layer-commands.h"
#include "interop/psd-store.h"
#include "interop/smart-object.h"
#include "persistence/project-store.h"
#include "render/compositor.h"
#include "render/text-layout.h"
#include <QBuffer>
#include <QJsonArray>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

using namespace compositor;
namespace {
QString s(const char *value){return QString::fromLatin1(value);}
Layer *named(Snapshot &state,const QString &name){for(auto &layer:state.layers)if(layer.properties.value(s("name"))==name)return &layer;return nullptr;}
QImage pattern(QSize size){QImage image(size,QImage::Format_RGBA8888);for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x)image.setPixelColor(x,y,QColor((x*11)%256,(y*17)%256,(x+y)*3%256,97+(x+y)%159));return image;}
Snapshot scene(std::shared_ptr<PagePool> pool){
    auto state=blankDocument({240,180},pool);state.layers.clear();Layer group{baseLayer(s("group"),s("Group")),{},{}};group.properties[s("blend")]=s("pass-through");group.properties[s("collapsed")]=false;
    Layer raster{baseLayer(s("raster"),s("Masked raster")),TiledImage::fromImage(pattern({80,60}),pool),{}};raster.properties[s("x")]=17;raster.properties[s("y")]=21;raster.properties[s("parentId")]=group.id();
    QImage mask(80,60,QImage::Format_RGBA8888);for(int y=0;y<60;++y)for(int x=0;x<80;++x)mask.setPixelColor(x,y,QColor(x*255/79,x*255/79,x*255/79));raster.mask=TiledImage::fromImage(mask,pool);raster.properties[s("mask")]=QJsonObject{{s("x"),17},{s("y"),21},{s("scale"),1},{s("rotation"),0},{s("enabled"),true},{s("linked"),true},{s("density"),64./255},{s("feather"),2.5},{s("defaultColor"),0}};
    raster.properties[s("styles")]=QJsonObject{{s("dropShadow"),QJsonObject{{s("enabled"),true},{s("color"),s("#123456")},{s("opacity"),.5},{s("size"),3},{s("distance"),7},{s("angle"),0},{s("blend"),s("multiply")}}}};
    Layer text{baseLayer(s("text"),s("Editable text")),{},{}};text.properties[s("parentId")]=group.id();text.properties[s("x")]=101;text.properties[s("y")]=18;text.properties[s("text")]=s("Editable\nparagraph");text.properties[s("font")]=s("Arial");text.properties[s("bold")]=false;text.properties[s("fontSize")]=16.5;text.properties[s("color")]=s("#385a7c");text.properties[s("textMode")]=s("paragraph");text.properties[s("boxWidth")]=120;text.properties[s("boxHeight")]=65;text.properties[s("lineHeight")]=1.25;text.properties[s("letterSpacing")]=.75;text.properties[s("align")]=s("left");
    Layer smart{baseLayer(s("raster"),s("Smart one")),TiledImage::fromImage(pattern({16,16}),pool),{}};smart.properties[s("x")]=30;smart.properties[s("y")]=120;const auto sourceId=QUuid::createUuid().toString(QUuid::WithoutBraces);QJsonObject object;object[s("id")]=sourceId;object[s("name")]=s("embedded.png");object[s("version")]=4;object[s("quad")]=QJsonArray{0,0,16,0,16,16,0,16};QJsonObject descriptor;descriptor[s("_classID")]=s("null");descriptor[s("Idnt")]=sourceId;descriptor[s("Sz  ")]=QJsonObject{{s("_classID"),s("Pnt ")},{s("Wdth"),16},{s("Hght"),16}};object[s("descriptor")]=descriptor;smart.properties[s("smartObject")]=object;QByteArray bytes;QBuffer png(&bytes);png.open(QIODevice::WriteOnly);pattern({16,16}).save(&png,"PNG");setLayerAttachment(smart,s("smartSource"),bytes);auto second=smart;second.properties[s("id")]=QUuid::createUuid().toString(QUuid::WithoutBraces);second.properties[s("name")]=s("Smart two");second.properties[s("x")]=70;
    state.layers={raster,text,group,smart,second};state.properties[s("activeId")]=text.id();canonicalizeLayers(state);return state;
}
void comparePixels(const QImage &a,const QImage &b){QCOMPARE(a.size(),b.size());const auto aa=a.convertToFormat(QImage::Format_ARGB32_Premultiplied),bb=b.convertToFormat(QImage::Format_ARGB32_Premultiplied);int maximum=0;for(int y=0;y<a.height();++y)for(int x=0;x<a.width()*4;++x)maximum=std::max(maximum,std::abs(int(aa.constScanLine(y)[x])-int(bb.constScanLine(y)[x])));QVERIFY2(maximum<=2,qPrintable(QStringLiteral("Maximum premultiplied channel difference: %1").arg(maximum)));}
}
class PsdRoundtripTests:public QObject {
    Q_OBJECT
private slots:
    void editExportReopenKeepsSupportedContent_data(){QTest::addColumn<bool>("isolatedGroup");QTest::addColumn<bool>("maskEnabled");QTest::newRow("pass-through-mask")<<false<<true;QTest::newRow("isolated-group")<<true<<true;QTest::newRow("disabled-mask")<<false<<false;}
    void editExportReopenKeepsSupportedContent(){
        QFETCH(bool,isolatedGroup);QFETCH(bool,maskEnabled);
        try{
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();auto original=scene(pool);auto *sourceGroup=named(original,s("Group"));sourceGroup->properties[s("blend")]=isolatedGroup?s("multiply"):s("pass-through");sourceGroup->properties[s("opacity")]=isolatedGroup?191./255:1.;auto sourceMask=named(original,s("Masked raster"))->properties.value(s("mask")).toObject();sourceMask[s("enabled")]=maskEnabled;named(original,s("Masked raster"))->properties[s("mask")]=sourceMask;const auto first=directory.filePath(s("first.psd"));PsdStore::save(first,original);auto imported=PsdStore::load(first,pool).snapshot;QCOMPARE(imported.layers.size(),original.layers.size());
        auto *text=named(imported,s("Editable text")),*raster=named(imported,s("Masked raster")),*group=named(imported,s("Group")),*smart=named(imported,s("Smart one"));QVERIFY(text&&raster&&group&&smart);QCOMPARE(text->type(),s("text"));QCOMPARE(text->properties.value(s("text")).toString(),s("Editable\nparagraph"));QCOMPARE(text->properties.value(s("fontSize")).toDouble(),16.5);QCOMPARE(text->properties.value(s("parentId")).toString(),group->id());QCOMPARE(raster->properties.value(s("parentId")).toString(),group->id());
        QCOMPARE(group->properties.value(s("blend")),sourceGroup->properties.value(s("blend")));QCOMPARE(group->properties.value(s("opacity")),sourceGroup->properties.value(s("opacity")));const auto mask=raster->properties.value(s("mask")).toObject();QCOMPARE(mask.value(s("enabled")).toBool(),maskEnabled);QCOMPARE(mask.value(s("density")).toDouble(),64./255);QCOMPARE(mask.value(s("feather")).toDouble(),2.5);QVERIFY(raster->properties.value(s("styles")).toObject().value(s("dropShadow")).toObject().value(s("enabled")).toBool());
        QCOMPARE(openSmartObject(*smart,pool).layers[0].pixels.pixelHash(),TiledImage::fromImage(pattern({16,16}),pool).pixelHash());comparePixels(render(imported,{0,0,240,180},1,false),render(original,{0,0,240,180},1,false));
        Document document(imported);const auto textId=text->id(),rasterId=raster->id(),smartId=smart->id();const auto initial=render(document.snapshot(),{0,0,240,180},1,false);
        document.edit(s("Text and mask"),[&](Snapshot &next){auto *edited=next.find(textId);clearTextCache(*edited);edited->properties[s("text")]=s("Changed\ntext remains editable");edited->properties[s("fontSize")]=18.25;auto m=next.find(rasterId)->properties.value(s("mask")).toObject();m[s("density")]=191./255;m[s("feather")]=1.25;next.find(rasterId)->properties[s("mask")]=m;});QVERIFY(document.undo());QCOMPARE(render(document.snapshot(),{0,0,240,180},1,false),initial);QVERIFY(document.redo());
        auto content=openSmartObject(*document.snapshot().find(smartId),pool);content.layers[0].pixels.setPixel(4,5,Qt::yellow);document.edit(s("Replace embedded content"),[&](Snapshot &next){replaceSmartObject(next,smartId,content,pool);});
        const auto second=directory.filePath(s("second.psd"));PsdStore::save(second,document.snapshot());auto returned=PsdStore::load(second,pool).snapshot;auto *returnedText=named(returned,s("Editable text"));QVERIFY(returnedText);QCOMPARE(returnedText->type(),s("text"));QCOMPARE(returnedText->properties.value(s("text")).toString(),s("Changed\ntext remains editable"));QCOMPARE(returnedText->properties.value(s("fontSize")).toDouble(),18.25);
        const auto returnedMask=named(returned,s("Masked raster"))->properties.value(s("mask")).toObject();QCOMPARE(returnedMask.value(s("density")).toDouble(),191./255);QCOMPARE(returnedMask.value(s("feather")).toDouble(),1.25);
        for(const auto &name:{s("Smart one"),s("Smart two")}){auto *instance=named(returned,name);QVERIFY(instance&&instance->properties.contains(s("smartObject")));QCOMPARE(openSmartObject(*instance,pool).layers[0].pixels.pixelHash(),content.layers[0].pixels.pixelHash());}
        comparePixels(render(returned,{0,0,240,180},1,false),render(document.snapshot(),{0,0,240,180},1,false));
        const auto native=directory.filePath(s("editable.ccompx"));ProjectStore::save(native,returned);const auto reopened=ProjectStore::load(native,pool);QCOMPARE(ProjectStore::metadata(reopened),ProjectStore::metadata(returned));QCOMPARE(render(reopened,{0,0,240,180},1,false),render(returned,{0,0,240,180},1,false));
        }catch(const std::exception &error){QFAIL(error.what());}
    }
};
QTEST_MAIN(PsdRoundtripTests)
#include "psd-roundtrip-tests.moc"
