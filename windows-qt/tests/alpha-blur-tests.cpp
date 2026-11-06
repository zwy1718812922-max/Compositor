#include "render/canvas-blur.h"
#include "render/cancellation.h"
#include <QtTest>
#include <limits>

using namespace compositor;
namespace {
QByteArray logicalBytes(const QImage &image){QByteArray bytes;for(int y=0;y<image.height();++y)bytes.append(reinterpret_cast<const char *>(image.constScanLine(y)),image.width());return bytes;}
QImage fixture(QSize size,int pattern){
    QImage image(size,QImage::Format_Alpha8);image.fill(0);quint32 seed=0x51a97;
    for(int y=0;y<size.height();++y){auto *row=image.scanLine(y);for(int x=0;x<size.width();++x){
        seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
        if(pattern==1)row[x]=255;
        else if(pattern==2)row[x]=(x==0||y==0||x==size.width()-1||y==size.height()-1)?uchar((x+y)%2?1:128):0;
        else if(pattern==3)row[x]=uchar(seed);
        else if(pattern==4)row[x]=uchar((x+y)%2?127:128);
    }}return image;
}
QImage repeatedAlpha(const QImage &image){QImage rgba(image.size(),QImage::Format_RGBA8888_Premultiplied);for(int y=0;y<image.height();++y){const auto *source=image.constScanLine(y);auto *target=rgba.scanLine(y);for(int x=0;x<image.width();++x)for(int c=0;c<4;++c)target[x*4+c]=source[x];}return rgba;}
}
class AlphaBlurTests:public QObject {
    Q_OBJECT
private slots:
    void alphaMatchesFourChannelReference_data(){
        QTest::addColumn<QSize>("size");QTest::addColumn<double>("sigma");
        for(QSize size:{QSize(1,1),QSize(7,5),QSize(37,29)})for(double sigma:{0.,.03,.04,.5,.8,1.5,2.,6.,8.5})QTest::newRow(qPrintable(QStringLiteral("%1x%2-sigma%3").arg(size.width()).arg(size.height()).arg(sigma)))<<size<<sigma;
        QTest::newRow("cross-page-sigma6")<<QSize(513,519)<<6.;
    }
    void alphaMatchesFourChannelReference(){
        QFETCH(QSize,size);QFETCH(double,sigma);
        for(int pattern=0;pattern<5;++pattern){const auto source=fixture(size,pattern);const auto before=logicalBytes(source);const auto expected=canvasBlur(repeatedAlpha(source),sigma),actual=canvasBlurAlpha(source,sigma);QCOMPARE(actual.format(),QImage::Format_Alpha8);QCOMPARE(actual.size(),expected.size());
            for(int y=0;y<size.height();++y){const auto *a=actual.constScanLine(y),*b=expected.constScanLine(y);for(int x=0;x<size.width();++x)QCOMPARE(a[x],b[x*4+3]);}QCOMPARE(logicalBytes(source),before);
        }
    }
    void cancellationPreservesInputAndRestoresScope(){
        const auto source=fixture({513,519},3);const auto before=logicalBytes(source);
        for(int limit:{1,7,40,2100}){int calls=0;{const RenderCancellationScope scope([&]{return ++calls>=limit;});QVERIFY_THROWS_EXCEPTION(std::runtime_error,canvasBlurAlpha(source,6));}QCOMPARE(logicalBytes(source),before);}
        const auto expected=canvasBlur(repeatedAlpha(source),.8),actual=canvasBlurAlpha(source,.8);for(int y=0;y<source.height();++y)for(int x=0;x<source.width();++x)QCOMPARE(actual.constScanLine(y)[x],expected.constScanLine(y)[x*4+3]);
    }
    void rejectsInvalidInput(){
        const auto source=fixture({7,5},3);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,canvasBlurAlpha(QImage(),1));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,canvasBlurAlpha(repeatedAlpha(source),0));
        for(double sigma:{-1.,20001.,std::numeric_limits<double>::quiet_NaN()})QVERIFY_THROWS_EXCEPTION(std::runtime_error,canvasBlurAlpha(source,sigma));
    }
};
QTEST_GUILESS_MAIN(AlphaBlurTests)
#include "alpha-blur-tests.moc"
