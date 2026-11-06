#include "ui/main-window.h"
#include "ui/fill-dialog.h"
#include "domain/layer-commands.h"
#include "domain/affine.h"
#include "render/text-layout.h"
#include <QPainter>
#include <QComboBox>
#include <QAction>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFontDatabase>
#include <QJsonArray>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>
using namespace compositor;
static QString s(const char *value){return QString::fromLatin1(value);}
static QPoint screen(CanvasView &view,QPointF point){return ((point-view.documentPoint({}))*view.zoom()).toPoint();}
static Snapshot textFixture(){
    auto snapshot=blankDocument({600,400},std::make_shared<PagePool>());Layer text{baseLayer(s("text"),s("Text")),{},{}};
    for(const auto &[key,value]:QJsonObject{{s("text"),s("Hello world")},{s("font"),s("Arial")},{s("fontSize"),24},{s("bold"),false},{s("color"),s("#234567")},{s("textMode"),s("paragraph")},{s("boxWidth"),240},{s("boxHeight"),140},{s("x"),150},{s("y"),100},{s("rotation"),20},{s("scale"),1.2},{s("scaleY"),.8}}.asKeyValueRange())text.properties[key.toString()]=value;
    snapshot.layers.push_back(text);return snapshot;
}
class TextColorInteractionTests:public QObject {
    Q_OBJECT
private slots:
    void initTestCase(){QFontDatabase::addApplicationFont(QDir(qEnvironmentVariable("WINDIR")).filePath(s("Fonts/arial.ttf")));}
    void textEditorDrawsOneCaret(){
        auto source=textFixture();auto &properties=source.layers.back().properties;
        properties[s("text")]=QStringLiteral("物、建筑\n节奏、红色\n。");properties[s("fontSize")]=32;properties[s("lineHeight")]=1.6;properties[s("color")]=s("#000000");
        properties[s("rotation")]=0;properties[s("scale")]=1;properties[s("scaleY")]=1;
        auto document=std::make_shared<Document>(source);CanvasView view(document);view.resize(850,600);view.show();view.actualSize();view.showTransform=false;
        QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,screen(view,layerTransform(properties).map(QPointF(30,30))));
        auto *editor=view.textEditor();QVERIFY(editor);QTRY_VERIFY(editor->hasFocus());
        for(int position:{1,7,12}){
            auto cursor=editor->textCursor();cursor.setPosition(position);editor->setTextCursor(cursor);
            const double scale=textFontScale(properties);auto caret=textCursorGeometry(properties).at(position);caret=QRectF(caret.topLeft()/scale,caret.size()/scale);caret.setWidth(1);const auto expected=caret.adjusted(-2,-2,2,2);
            QImage image(editor->viewport()->size(),QImage::Format_ARGB32_Premultiplied);image.fill(Qt::white);QPainter painter(&image);editor->viewport()->render(&painter,QPoint(),QRegion(),QWidget::DrawChildren);painter.end();
            int inside=0,outside=0;for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){if(qGray(image.pixel(x,y))<180){if(expected.contains(QPointF(x,y)))++inside;else ++outside;}}
            const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())image.save(QDir(evidence).filePath(s("caret-")+QString::number(position)+s(".png")));
            QVERIFY(inside>5);QCOMPARE(outside,0);
        }
        view.finishText(false);
    }
    void textFrameMoveDoubleClickAndCommit(){
        auto original=textFixture();const auto text=original.layers.back();const auto id=text.id();auto document=std::make_shared<Document>(original);CanvasView view(document);view.resize(850,600);view.show();view.actualSize();view.autoSelect=true;view.showTransform=false;view.snappingEnabled=false;QString movementError;view.error=[&](const QString &message){movementError=message;};
        const auto blank=screen(view,layerTransform(text.properties).map(QPointF(190,100)));
        QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,blank);QCOMPARE(document->snapshot().activeId(),id);QVERIFY(!document->canUndo());
        QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,blank);QTest::mouseMove(&view,blank+QPoint(24,16));QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,blank+QPoint(24,16));
        QVERIFY2(movementError.isEmpty(),qPrintable(movementError));QCOMPARE(document->snapshot().find(id)->properties.value(s("x")).toDouble(),174.);QVERIFY(document->undo());QVERIFY(!document->canUndo());
        QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,blank);QTest::mouseMove(&view,blank+QPoint(1,1));QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,blank+QPoint(1,1));QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,blank);
        auto *editor=view.textEditor();QVERIFY(editor);QCOMPARE(view.tool,s("text"));QVERIFY(!editor->textCursor().hasSelection());QCOMPARE(document->snapshot().find(id)->properties.value(s("x")),text.properties.value(s("x")));
        const auto foreground=view.color,background=view.backgroundColor;QTest::keyClicks(editor,s("xd"));QCOMPARE(view.color,foreground);QCOMPARE(view.backgroundColor,background);QTest::keyClick(editor,Qt::Key_Escape);
        QVERIFY(!view.textEditor());QVERIFY(document->snapshot().find(id)->properties.value(s("text")).toString().endsWith(s("xd")));QCOMPARE(document->snapshot().layers.size(),size_t(2));QVERIFY(document->undo());QCOMPARE(document->snapshot().find(id)->properties,text.properties);
        view.changeTool(s("move"));QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,blank);QVERIFY(view.textEditor());view.textEditor()->setPlainText(s("cancel me"));view.findChild<QPushButton *>(s("text-cancel"))->click();QCOMPARE(document->snapshot().find(id)->properties,text.properties);
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);view.changeTool(s("move"));QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,blank);QVERIFY(view.textEditor());view.textEditor()->setPlainText(s("commit on tool switch"));view.changeTool(s("brush"));QVERIFY(!view.textEditor());QCOMPARE(document->snapshot().find(id)->properties.value(s("text")).toString(),s("commit on tool switch"));QVERIFY(document->undo());QVERIFY(!document->canUndo());
    }
    void overlappingAndLockedText(){
        auto source=textFixture();const auto textId=source.layers.back().id();const auto point=layerTransform(source.layers.back().properties).map(QPointF(180,90));QImage pixels(40,40,QImage::Format_ARGB32_Premultiplied);pixels.fill(Qt::red);Layer cover{baseLayer(s("raster"),s("Cover")),TiledImage::fromImage(pixels,std::make_shared<PagePool>()),{}};cover.properties[s("x")]=point.x()-20;cover.properties[s("y")]=point.y()-20;source.layers.push_back(cover);
        auto document=std::make_shared<Document>(source);CanvasView view(document);view.resize(850,600);view.show();view.actualSize();view.autoSelect=true;view.showTransform=false;const auto position=screen(view,point);
        QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,position);QCOMPARE(document->snapshot().activeId(),cover.id());QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,position);QVERIFY(!view.textEditor());
        document->edit(s("Lock text"),[&](Snapshot &state){state.find(cover.id())->properties[s("visible")]=false;state.find(textId)->properties[s("locked")]=true;});QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,position);QVERIFY(!view.textEditor());QVERIFY(!document->inTransaction());
        document->edit(s("Unlock text"),[&](Snapshot &state){state.find(textId)->properties[s("locked")]=false;});view.autoSelect=false;document->selectLayer(source.layers.front().id());QTest::mouseClick(&view,Qt::LeftButton,Qt::NoModifier,position);QCOMPARE(document->snapshot().activeId(),source.layers.front().id());QTest::mouseDClick(&view,Qt::LeftButton,Qt::NoModifier,position);QVERIFY(view.textEditor());QCOMPARE(document->snapshot().activeId(),textId);view.finishText(false);
    }
    void swatchHitTestingCancelAndShortcuts(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.show();window.addDocument(blankDocument({300,200},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->setToolColors(QColor(s("#123456")),QColor(s("#abcdef")));auto *swatches=window.findChild<QWidget *>(s("tool-color-squares"));QVERIFY(swatches);
        const auto pick=[&](QPoint point,const QString &title,QColor color,bool accept){bool opened=false;QString actual;QTimer::singleShot(0,&window,[&]{if(auto *dialog=qobject_cast<QColorDialog *>(QApplication::activeModalWidget())){opened=true;actual=dialog->windowTitle();dialog->setCurrentColor(color);if(accept)dialog->accept();else dialog->reject();}});QTest::mouseClick(swatches,Qt::LeftButton,Qt::NoModifier,point);QCoreApplication::processEvents();QVERIFY(opened);QCOMPARE(actual,title);};
        pick({26,26},QStringLiteral("前景色"),Qt::red,true);QCOMPARE(view->color,QColor(Qt::red));QCOMPARE(view->backgroundColor,QColor(s("#abcdef")));
        pick({36,38},QStringLiteral("背景色"),Qt::green,true);QCOMPARE(view->color,QColor(Qt::red));QCOMPARE(view->backgroundColor,QColor(Qt::green));
        pick({26,26},QStringLiteral("前景色"),Qt::blue,false);QCOMPARE(view->color,QColor(Qt::red));QCOMPARE(view->backgroundColor,QColor(Qt::green));
        bool unexpected=false;QTimer::singleShot(0,&window,[&]{if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())){unexpected=true;dialog->reject();}});QTest::mouseClick(swatches,Qt::LeftButton,Qt::NoModifier,{42,46});QCoreApplication::processEvents();QVERIFY(!unexpected);
        window.findChild<QToolButton *>(s("tool-colors-swap"))->click();QCOMPARE(view->color,QColor(Qt::green));QCOMPARE(view->backgroundColor,QColor(Qt::red));window.findChild<QToolButton *>(s("tool-colors-default"))->click();QCOMPARE(view->color,QColor(Qt::black));QCOMPARE(view->backgroundColor,QColor(Qt::white));
        auto *field=window.findChild<QLineEdit *>(s("workspace-zoom"));QVERIFY(field);field->setFocus();QTest::keyClicks(field,s("xd"));QCOMPARE(view->color,QColor(Qt::black));QCOMPARE(view->backgroundColor,QColor(Qt::white));
        window.addDocument(blankDocument({200,150},std::make_shared<PagePool>()),false);window.canvas()->setToolColors(Qt::cyan,Qt::yellow);QCOMPARE(view->color,QColor(Qt::cyan));QCOMPARE(view->backgroundColor,QColor(Qt::yellow));
        const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())QVERIFY(swatches->grab().save(QDir(evidence).filePath(s("tool-colors.png"))));
    }
    void foregroundTextAndGradientSources(){
        QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.show();window.addDocument(blankDocument({300,200},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->setToolColors(Qt::red,Qt::green);window.rememberChosenColor(Qt::blue,s("text"));view->changeTool(s("text"));QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,screen(*view,{30,30}));QVERIFY(view->textEditor());QCOMPARE(view->document()->snapshot().layers.back().properties.value(s("color")).toString(),QColor(Qt::red).name());view->textEditor()->setPlainText(s("Text"));view->finishText(true);const auto id=view->document()->snapshot().activeId();view->setToolColors(Qt::yellow,Qt::cyan);QCOMPARE(view->document()->snapshot().find(id)->properties.value(s("color")).toString(),QColor(Qt::red).name());
        auto gradient=view->currentGradient();gradient[s("start")]=QJsonObject{{s("x"),0},{s("y"),0}};gradient[s("end")]=QJsonObject{{s("x"),200},{s("y"),0}};view->applyGradientSettings(gradient,.7);const auto fixed=view->gradientDefaults;view->setToolColors(Qt::blue,Qt::red);QCOMPARE(view->currentGradient(),fixed);
        QString source=s("custom");QTimer::singleShot(0,&window,[]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());QVERIFY(dialog);dialog->findChild<QToolButton *>(s("gradient-preset-1"))->click();dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();});
        const auto result=editFill(&window,{{s("kind"),s("gradient")},{s("gradient"),gradient}},QSizeF(300,200),false,{},Qt::yellow,true,&source);QVERIFY(result);QCOMPARE(result->value(s("gradient")).toObject().value(s("stops")).toArray().first().toObject().value(s("color")).toString(),QColor(Qt::blue).name());QCOMPARE(source,s("foreground-background"));QCOMPARE(result->value(s("gradient")).toObject().value(s("stops")).toArray().last().toObject().value(s("color")).toString(),QColor(Qt::red).name());
        view->applyGradientSettings(result->value(s("gradient")).toObject(),1);view->gradientColorSource=source;view->setToolColors(Qt::magenta,Qt::cyan);auto stops=view->currentGradient().value(s("stops")).toArray();QCOMPARE(stops.first().toObject().value(s("color")).toString(),QColor(Qt::magenta).name());QCOMPARE(stops.last().toObject().value(s("color")).toString(),QColor(Qt::cyan).name());
        window.findChild<QAction *>(s("addMask"))->trigger();QTRY_VERIFY(view->maskTarget);stops=view->currentGradient().value(s("stops")).toArray();QCOMPARE(stops.first().toObject().value(s("color")).toString(),s("#000000"));view->setToolColors(Qt::white,Qt::black);view->setMaskTarget(false);QCOMPARE(view->color,QColor(Qt::magenta));QCOMPARE(view->backgroundColor,QColor(Qt::cyan));
    }
    void gradientToolbarAndPersistence(){
        QTemporaryDir profile;
        {
            MainWindow window(nullptr,profile.path());window.show();window.addDocument(blankDocument({160,120},std::make_shared<PagePool>()),false);auto *view=window.canvas();view->setToolColors(Qt::red,Qt::blue);view->changeTool(s("gradient"));
            auto *preset=window.findChild<QComboBox *>(s("tool-gradient-preset"));QVERIFY(preset);QVERIFY(QMetaObject::invokeMethod(preset,"activated",Q_ARG(int,1)));QCOMPARE(view->gradientColorSource,s("foreground-background"));
            view->setToolColors(Qt::yellow,Qt::cyan);auto stops=view->currentGradient().value(s("stops")).toArray();QCOMPARE(stops.last().toObject().value(s("color")).toString(),QColor(Qt::cyan).name());
            auto *type=window.findChild<QComboBox *>(s("tool-gradient-type"));QVERIFY(type);type->setCurrentIndex(1);QVERIFY(QMetaObject::invokeMethod(type,"activated",Q_ARG(int,1)));QCOMPARE(view->gradientColorSource,s("foreground-background"));
            QVERIFY(QMetaObject::invokeMethod(preset,"activated",Q_ARG(int,2)));view->setToolColors(Qt::green,Qt::red);stops=view->currentGradient().value(s("stops")).toArray();QCOMPARE(stops.last().toObject().value(s("color")).toString(),QColor(Qt::green).name());QCOMPARE(stops.last().toObject().value(s("opacity")).toInt(),0);
            QVERIFY(window.close());
        }
        MainWindow restored(nullptr,profile.path());restored.addDocument(blankDocument({160,120},std::make_shared<PagePool>()),false);auto *view=restored.canvas();QCOMPARE(view->gradientColorSource,s("foreground-transparent"));QCOMPARE(view->color,QColor(Qt::green));view->setToolColors(Qt::magenta,Qt::blue);const auto stops=view->currentGradient().value(s("stops")).toArray();QCOMPARE(stops.first().toObject().value(s("color")).toString(),QColor(Qt::magenta).name());QCOMPARE(stops.last().toObject().value(s("opacity")).toInt(),0);
    }
};
QTEST_MAIN(TextColorInteractionTests)
#include "text-color-interaction-tests.moc"
