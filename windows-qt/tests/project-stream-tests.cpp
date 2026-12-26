#include "interop/png-reader.h"
#include "interop/png-stream.h"
#include "persistence/project-store.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QImageReader>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QtEndian>
#include <QtTest>

using namespace compositor;
namespace {
QByteArray integer(quint32 n){QByteArray bytes(4,0);qToBigEndian(n,bytes.data());return bytes;}
void chunk(QByteArray &png,const char *kind,const QByteArray &bytes){const QByteArray type(kind,4);png+=integer(bytes.size())+type+bytes+integer(crc32Bytes(bytes,crc32Bytes(type)));}
int paeth(int a,int b,int c){const int p=a+b-c,aa=std::abs(p-a),bb=std::abs(p-b),cc=std::abs(p-c);return aa<=bb&&aa<=cc?a:bb<=cc?b:c;}
QByteArray fixture(QSize size,int color,int depth,bool interlaced){
    QByteArray png=QByteArray::fromHex("89504e470d0a1a0a"),header=integer(size.width())+integer(size.height());header.append(char(depth));header.append(char(color));header.append(char(0));header.append(char(0));header.append(char(interlaced));chunk(png,"IHDR",header);
    const int channels=color==0||color==3?1:color==2?3:color==4?2:4;
    if(color==3){QByteArray palette,alpha;for(int i=0;i<(1<<depth);++i){palette.append(char(i*19));palette.append(char(i*7));palette.append(char(255-i));alpha.append(char(i*71));}chunk(png,"PLTE",palette);chunk(png,"tRNS",alpha);}
    const int starts[7][4]={{0,0,8,8},{4,0,8,8},{0,4,4,8},{2,0,4,4},{0,2,2,4},{1,0,2,2},{0,1,1,2}};
    QByteArray filtered;
    for(int pass=0;pass<(interlaced?7:1);++pass){const int x0=interlaced?starts[pass][0]:0,y0=interlaced?starts[pass][1]:0,dx=interlaced?starts[pass][2]:1,dy=interlaced?starts[pass][3]:1;if(x0>=size.width()||y0>=size.height())continue;QByteArray previous;
        for(int y=y0;y<size.height();y+=dy){const int columns=(size.width()-1-x0)/dx+1;QByteArray raw((columns*channels*depth+7)/8,0);int bit=0;
            for(int x=x0;x<size.width();x+=dx)for(int c=0;c<channels;++c){const unsigned value=unsigned(x*131+y*739+c*3187)&((1u<<depth)-1);if(depth<8){raw[bit/8]=char(uchar(raw[bit/8])|(value<<(8-depth-bit%8)));bit+=depth;}else if(depth==8){raw[bit/8]=char(value);bit+=8;}else{raw[bit/8]=char(value>>8);raw[bit/8+1]=char(value);bit+=16;}}
            const int filter=(y+pass)%5,bpp=std::max(1,channels*depth/8);filtered.append(char(filter));for(int i=0;i<raw.size();++i){const int a=i>=bpp?uchar(raw[i-bpp]):0,b=i<previous.size()?uchar(previous[i]):0,c=i>=bpp&&i-bpp<previous.size()?uchar(previous[i-bpp]):0;const int predictor=filter==1?a:filter==2?b:filter==3?(a+b)/2:filter==4?paeth(a,b,c):0;filtered.append(char(uchar(raw[i])-predictor));}previous=raw;
        }
    }
    const auto compressed=qCompress(filtered,1).mid(4);for(int at=0;at<compressed.size();at+=13)chunk(png,"IDAT",compressed.mid(at,13));chunk(png,"IEND",{});return png;
}
}
class ProjectStreamTests:public QObject {
    Q_OBJECT
private slots:
    void supportedPngFormatsMatchQt_data(){
        QTest::addColumn<int>("color");QTest::addColumn<int>("depth");QTest::addColumn<bool>("interlaced");
        for(int color:{0,2,3,4,6})for(int depth:{1,2,4,8,16})if((color==0)||(color==3&&depth<=8)||(color!=3&&depth>=8))for(bool interlaced:{false,true})QTest::newRow(qPrintable(QStringLiteral("%1-%2-%3").arg(color).arg(depth).arg(interlaced)))<<color<<depth<<interlaced;
    }
    void supportedPngFormatsMatchQt(){
        QFETCH(int,color);QFETCH(int,depth);QFETCH(bool,interlaced);auto data=fixture({19,23},color,depth,interlaced);QBuffer input(&data);QVERIFY(input.open(QIODevice::ReadOnly));QImageReader reference(&input,"png");const auto expected=reference.read().convertToFormat(QImage::Format_RGBA8888);QVERIFY(!expected.isNull());PngReadStats stats;const auto result=readPng(input,0,data.size(),expected.size(),std::make_shared<PagePool>(),{},&stats);QCOMPARE(result.region(expected.rect()),expected);QCOMPARE(stats.passes,interlaced?7:1);
    }
    void bandsCrcAndCancellation(){
        auto pool=std::make_shared<PagePool>(2LL*1024*1024,128LL*1024*1024);auto data=fixture({513,519},6,8,false);QBuffer input(&data);QVERIFY(input.open(QIODevice::ReadOnly));const auto expected=QImage::fromData(data,"png").convertToFormat(QImage::Format_RGBA8888);const auto result=readPng(input,0,data.size(),expected.size(),pool);QCOMPARE(result.region(expected.rect()),expected);
        const auto baseline=pool->stats();int calls=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,readPng(input,0,data.size(),expected.size(),pool,[&]{return ++calls>100;}));QCOMPARE(pool->stats().pages,baseline.pages);QCOMPARE(result.region(expected.rect()),expected);
        auto broken=data;broken[broken.size()-5]=char(uchar(broken[broken.size()-5])^1);QBuffer corrupt(&broken);QVERIFY(corrupt.open(QIODevice::ReadOnly));QVERIFY_THROWS_EXCEPTION(std::runtime_error,readPng(corrupt,0,broken.size(),expected.size(),pool));QCOMPARE(pool->stats().pages,baseline.pages);
        QBuffer truncated(&data);QVERIFY(truncated.open(QIODevice::ReadOnly));QVERIFY_THROWS_EXCEPTION(std::runtime_error,readPng(truncated,0,data.size()-4,expected.size(),pool));
    }
    void interlacedRowsCrossBandBoundaries(){
        auto data=fixture({513,519},6,8,true);QBuffer input(&data);QVERIFY(input.open(QIODevice::ReadOnly));const auto expected=QImage::fromData(data,"png").convertToFormat(QImage::Format_RGBA8888);PngReadStats stats;const auto actual=readPng(input,0,data.size(),expected.size(),std::make_shared<PagePool>(2LL*1024*1024,128LL*1024*1024),{},&stats);QCOMPARE(actual.region(expected.rect()),expected);QCOMPARE(stats.passes,7);QVERIFY(stats.maxBandBytes<=qint64(513)*512*4);
    }
    void maximumWidthUsesBoundedBands(){
        QTemporaryFile file;QVERIFY(file.open());const QSize size(16384,513);QImage row(size.width(),1,QImage::Format_RGBA8888);row.fill(QColor(37,91,173,127));QCryptographicHash expected(QCryptographicHash::Sha256);for(int y=0;y<size.height();++y)expected.addData(QByteArrayView(reinterpret_cast<const char *>(row.constBits()),row.sizeInBytes()));writePng(file,size,[&](int){return row;});
        PngReadStats stats;const auto pixels=readPng(file,0,file.size(),size,std::make_shared<PagePool>(2LL*1024*1024,128LL*1024*1024),{},&stats);QCOMPARE(pixels.pixelHash(),expected.result());QVERIFY(stats.maxBandBytes<=32LL*1024*1024);QVERIFY(stats.maxReadBytes<=1024*1024);QCOMPARE(stats.rows,qint64(size.height()));
    }
    void parallelLoadPreservesIntegrity(){
        QTemporaryDir dir;auto path=dir.filePath(QStringLiteral("large.ccompx"));
        auto pool=std::make_shared<PagePool>();
        auto state=blankDocument({128,128},pool);
        state.layers.front().pixels.setPixel(32,21,Qt::green);
        Layer other{baseLayer(QStringLiteral("raster"),QStringLiteral("B")),TiledImage(128,128,pool),{}};
        other.pixels.setPixel(61,13,Qt::red);state.layers.push_back(other);
        setLayerAttachment(state.layers.back(),QStringLiteral("payload"),QByteArray(32*1024*1024,'x'));
        ProjectStore::save(path,state);
        auto loaded=ProjectStore::load(path,pool);
        QCOMPARE(loaded.layers.front().pixels.pixel(32,21),QColor(Qt::green));
        QCOMPARE(loaded.layers.back().pixels.pixel(61,13),QColor(Qt::red));
        QFile file(path);QVERIFY(file.open(QIODevice::ReadWrite));QVERIFY(file.seek(8));QCOMPARE(file.write("x"),1);file.close();
        QVERIFY_THROWS_EXCEPTION(std::exception,ProjectStore::load(path,pool));
    }
    void projectSharesAssetsAndStreamsAttachments(){
        QTemporaryDir directory;auto pool=std::make_shared<PagePool>();auto state=blankDocument({513,519},pool);QImage image(513,519,QImage::Format_RGBA8888);image.fill(QColor(23,91,173,127));state.layers[0].pixels=TiledImage::fromImage(image,pool);state.layers[0].mask=state.layers[0].pixels;state.layers[0].properties[QStringLiteral("mask")]=QJsonObject{{QStringLiteral("x"),0},{QStringLiteral("y"),0},{QStringLiteral("scale"),1},{QStringLiteral("rotation"),0},{QStringLiteral("enabled"),true},{QStringLiteral("linked"),true},{QStringLiteral("density"),1},{QStringLiteral("feather"),0},{QStringLiteral("defaultColor"),255}};
        const QByteArray attachment(5*1024*1024,'q');setLayerAttachment(state.layers[0],QStringLiteral("fixture"),attachment);auto copy=state.layers[0];copy.properties[QStringLiteral("id")]=QUuid::createUuid().toString(QUuid::WithoutBraces);state.layers.push_back(copy);
        const auto path=directory.filePath(QStringLiteral("shared.ccompx"));ProjectStore::save(path,state);auto opened=ProjectStore::load(path,pool);QCOMPARE(opened.layers[0].pixels.pixelHash(),state.layers[0].pixels.pixelHash());QVERIFY(opened.layers[0].pixels.sameContent(opened.layers[1].pixels));QVERIFY(opened.layers[0].pixels.sameContent(opened.layers[0].mask));QCOMPARE(opened.layers[0].attachments.value(QStringLiteral("fixture")),attachment);QVERIFY(!opened.layers[0].attachmentStorage.isEmpty());QCOMPARE(opened.layers[0].attachmentStorage,opened.layers[1].attachmentStorage);
        opened.layers[0].pixels.setPixel(512,518,Qt::red);QCOMPARE(opened.layers[1].pixels.pixel(512,518),image.pixelColor(512,518));QVERIFY(ProjectStore::loadReservation(path)<128LL*1024*1024);
        const auto baseline=pool->stats();int calls=0;QVERIFY_THROWS_EXCEPTION(std::runtime_error,ProjectStore::load(path,pool,[&]{return ++calls>25;}));QCOMPARE(pool->stats().pages,baseline.pages);
    }
};
QTEST_GUILESS_MAIN(ProjectStreamTests)
#include "project-stream-tests.moc"
