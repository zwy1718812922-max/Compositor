#include "domain/document.h"
#include "domain/pixel-commands.h"
#include "domain/quick-adjust.h"
#include "raster/brush-stroke.h"
#include "raster/paint-result.h"
#include <QPainter>
#include <QJsonArray>
#include <QtTest>

using namespace compositor;
static QString s(const char *v){return QString::fromLatin1(v);}
class SoftSelectionTests : public QObject {
    Q_OBJECT
    static Selection selection(QSize size,int alpha,std::shared_ptr<PagePool> pool,QPoint origin={}){QImage image(size,QImage::Format_RGBA8888);image.fill(QColor(255,255,255,alpha));return Selection::fromAlpha(TiledImage::fromImage(image,pool),origin);}
private slots:
    void fillClearAndMaskKeepFractionalCoverage(){
        auto pool=std::make_shared<PagePool>();
        for(int alpha:{1,63,127,128,191,255}){
            auto state=blankDocument({520,3},pool);const auto selected=selection({520,3},alpha,pool);state.layers[0].pixels=TiledImage(520,3,pool);
            const auto filled=pixelCommand(state,s("fillSelection"),selected,Qt::red,1,false,pool);
            for(int x:{0,511,512,519})QCOMPARE(filled.layers[0].pixels.pixel(x,1).alpha(),alpha);
            QImage opaque(520,3,QImage::Format_RGBA8888);opaque.fill(Qt::blue);state.layers[0].pixels=TiledImage::fromImage(opaque,pool);
            const auto cleared=pixelCommand(state,s("clearSelection"),selected,Qt::red,1,false,pool);
            for(int x:{0,511,512,519})QCOMPARE(cleared.layers[0].pixels.pixel(x,1).alpha(),255-alpha);
            state=pixelCommand(state,s("addMask"),{},Qt::white,1,false,pool);
            const auto masked=pixelCommand(state,s("fillSelection"),selected,Qt::black,1,true,pool);
            for(int x:{0,511,512,519})QCOMPARE(masked.layers[0].mask.pixel(x,1).red(),255-alpha);
            QCOMPARE(state.layers[0].pixels.region(opaque.rect()),opaque);
        }
    }
    void transformedCoverageMatchesWholeMaskAndPreservesHiddenPixels(){
        auto pool=std::make_shared<PagePool>();QImage mask(530,520,QImage::Format_RGBA8888);
        for(int y=0;y<mask.height();++y)for(int x=0;x<mask.width();++x)mask.setPixelColor(x,y,QColor(255,255,255,20+x%97+y%103));
        const QPoint origin(-17,9);const auto selected=Selection::fromAlpha(TiledImage::fromImage(mask,pool),origin);
        for(bool rotated:{false,true}){
            QTransform transform;transform.translate(-11.25,13.5);if(rotated){transform.rotate(17);transform.scale(.83,1.2);}
            const QRect part(0,0,520,512);const auto actual=selected.localRegion(part,transform);int checked=0;
            // Linear alpha ramps have an analytic value between pixel centers.
            // Avoid only the intentional discontinuities in the repeated ramps.
            for(int y=0;y<part.height();++y)for(int x=0;x<part.width();++x){const auto point=transform.map(QPointF(x+.5,y+.5))-QPointF(origin)-QPointF(.5,.5);const int sx=int(std::floor(point.x())),sy=int(std::floor(point.y()));if(sx<0||sy<0||sx+1>=mask.width()||sy+1>=mask.height()||sx%97==96||sy%103==102)continue;const double expected=20+sx%97+sy%103+(point.x()-sx)+(point.y()-sy);QCOMPARE(actual.pixelColor(x,y).alpha(),qRound(expected));++checked;}
            QVERIFY(checked>100000);
            for(int y=0;y<part.height();y+=128)for(int x=0;x<part.width();x+=128){const auto tile=QRect(x,y,128,128).intersected(part);QCOMPARE(selected.localRegion(tile,transform),actual.copy(tile));}
        }
        QImage constant(2,2,QImage::Format_RGBA8888);constant.fill(QColor(255,255,255,128));const auto edge=Selection::fromAlpha(TiledImage::fromImage(constant,pool));const auto shifted=edge.localRegion({0,0,3,3},QTransform::fromTranslate(-.5,-.5));QCOMPARE(shifted.pixelColor(0,0).alpha(),32);QCOMPARE(shifted.pixelColor(1,0).alpha(),64);QCOMPARE(shifted.pixelColor(1,1).alpha(),128);QCOMPARE(shifted.pixelColor(2,2).alpha(),32);
        QImage large(2051,2053,QImage::Format_RGBA8888);large.fill(QColor(255,255,255,111));const auto largeSelection=Selection::fromAlpha(TiledImage::fromImage(large,pool));QTransform largeTransform;largeTransform.translate(101.25,61.5);largeTransform.scale(3.5,3.5);const auto downsampled=largeSelection.localRegion({0,0,512,512},largeTransform);for(int y=0;y<512;++y)for(int x=0;x<512;++x)QCOMPARE(downsampled.pixelColor(x,y).alpha(),111);
        QImage hidden(4,4,QImage::Format_RGBA8888);hidden.fill(QColor(21,33,45,0));QImage painted(4,4,QImage::Format_RGBA8888);painted.fill(Qt::red);
        const auto outside=selectedPaintResult(hidden,painted,selected,QRect(2000,2000,4,4),{});QCOMPARE(outside,hidden);
    }
    void brushesAndAdjustmentRespectSoftSelection(){
        auto pool=std::make_shared<PagePool>();const auto selected=selection({32,32},64,pool);
        for(bool artistic:{false,true})for(bool erase:{false,true}){
            QImage image(32,32,QImage::Format_RGBA8888);image.fill(erase?Qt::blue:Qt::transparent);auto pixels=TiledImage::fromImage(image,pool);
            BrushSettings settings;settings.diameter=32;settings.hardness=1;settings.color=Qt::red;settings.selection=selected;settings.erase=erase;
            if(artistic){BrushProfile profile;profile.spacing=.1;profile.smoothing=0;profile.flow=1;settings.profile=profile;}
            BrushStroke stroke(pixels,settings);for(int i=0;i<8;++i)stroke.append(pixels,{16,16});stroke.finish(pixels,{16,16});
            const auto alpha=pixels.pixel(16,16).alpha();if(erase){QVERIFY(alpha>=191);QVERIFY(alpha<255);}else{QVERIFY(alpha>0);QVERIFY(alpha<=64);}
        }
        auto state=blankDocument({32,32},pool);QImage blue(32,32,QImage::Format_RGBA8888);blue.fill(Qt::blue);state.layers[0].pixels=TiledImage::fromImage(blue,pool);
        const auto adjusted=quickAdjustedSnapshot(state,selected,{{s("invert"),100}});const auto color=adjusted.layers[0].pixels.pixel(16,16);QCOMPARE(color.red(),64);QCOMPARE(color.green(),64);QCOMPARE(color.blue(),191);
    }
    void maskShapesAndGradientsBlendWithCoverage(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({32,32},pool);state=pixelCommand(state,s("addMask"),{},Qt::white,1,false,pool);const auto selected=selection({32,32},64,pool);
        const auto shaped=shapeMask(state,s("rect"),{0,0},{32,32},selected,Qt::black,1,pool);QCOMPARE(shaped.layers[0].mask.pixel(16,16).red(),191);
        QJsonObject gradient;
        gradient[s("type")]=s("linear");gradient[s("start")]=QJsonObject{{s("x"),0},{s("y"),0}};gradient[s("end")]=QJsonObject{{s("x"),32},{s("y"),0}};
        gradient[s("stops")]=QJsonArray{QJsonObject{{s("position"),0},{s("color"),s("#000000")},{s("opacity"),1}},QJsonObject{{s("position"),1},{s("color"),s("#000000")},{s("opacity"),1}}};
        const auto filled=gradientMask(state,gradient,selected,1,pool);QCOMPARE(filled.layers[0].mask.pixel(16,16).red(),191);
    }
};
QTEST_GUILESS_MAIN(SoftSelectionTests)
#include "soft-selection-tests.moc"
