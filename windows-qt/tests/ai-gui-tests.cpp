#include "ui/main-window.h"
#include "ui/beauty-dialog.h"
#include "platform/ai-process.h"
#include <QDir>
#include "persistence/project-store.h"
#include <QAction>
#include <QDialog>
#include <QPushButton>
#include <QCheckBox>
#include <QLabel>
#include <QTimer>
#include <QFile>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QColorSpace>
#include <QJsonArray>
#include <QComboBox>
#include <QSpinBox>
#include <QDialogButtonBox>
#include <QPainter>
#include <QtTest>
using namespace compositor;
class AiGuiTests:public QObject {
    Q_OBJECT
    QTemporaryDir statusCache_;
    QString aiRoot_,beautyUnavailable_,subjectUnavailable_;
    QByteArray previousRoot_=qgetenv("COMPOSITOR_AI_ROOT");
    bool hadRoot_=qEnvironmentVariableIsSet("COMPOSITOR_AI_ROOT");
    AiConfiguration statusConfiguration()const{return {aiRoot_,QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("ai")),statusCache_.path()};}
    static QByteArray hashFile(const QString &path){QFile file(path);if(!file.open(QIODevice::ReadOnly))return {};QCryptographicHash hash(QCryptographicHash::Sha256);if(!hash.addData(&file))return {};return hash.result().toHex();}
private slots:
    void initTestCase(){
        QVERIFY(statusCache_.isValid());aiRoot_=qEnvironmentVariable("COMPOSITOR_AI_ROOT");if(aiRoot_.isEmpty())aiRoot_=QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath(QStringLiteral("CompositorZH/AI"));
        qputenv("COMPOSITOR_AI_ROOT",aiRoot_.toUtf8());
        beautyUnavailable_=subjectUnavailable_=QStringLiteral("Optional local AI fixture is not installed; no components are installed by this suite");
        if(!QFileInfo::exists(QDir(aiRoot_).filePath(QStringLiteral("runtime/python.exe"))))return;
        const auto configuration=statusConfiguration();QVERIFY(QFileInfo::exists(QDir(configuration.scripts).filePath(QStringLiteral("segment.py"))));QVERIFY(QFileInfo::exists(QDir(configuration.scripts).filePath(QStringLiteral("beauty.py"))));
        try{
            if(!runAi(configuration,{{QStringLiteral("task"),QStringLiteral("status")}}).value(QStringLiteral("installed")).toBool())return;
            if(hashFile(QDir(aiRoot_).filePath(QStringLiteral("models/u2netp.onnx")))==QByteArrayLiteral("309c8469258dda742793dce0ebea8e6dd393174f89934733ecc8b14c76f4ddd8"))subjectUnavailable_.clear();
            else subjectUnavailable_=QStringLiteral("Optional U2-Net fixture is missing or has a different checksum; downloads are disabled in this suite");
            if(runAi(configuration,{{QStringLiteral("task"),QStringLiteral("beautyStatus")}}).value(QStringLiteral("ready")).toBool())beautyUnavailable_.clear();
            else beautyUnavailable_=QStringLiteral("Optional beauty model fixture is not ready; no model installation is attempted");
        }catch(const std::exception &error){beautyUnavailable_=QStringLiteral("Optional AI fixture is unavailable: ")+QString::fromUtf8(error.what());if(!subjectUnavailable_.isEmpty())subjectUnavailable_=beautyUnavailable_;}
    }
    void cleanupTestCase(){if(hadRoot_)qputenv("COMPOSITOR_AI_ROOT",previousRoot_);else qunsetenv("COMPOSITOR_AI_ROOT");}
    void existingAiStatusDoesNotModifyComponents(){
        if(!beautyUnavailable_.isEmpty())QSKIP(qPrintable(beautyUnavailable_));
        const auto runtime=QDir(aiRoot_).filePath(QStringLiteral("runtime/python.exe")),receipt=QDir(aiRoot_).filePath(QStringLiteral("models/beauty-v1/ready.json"));const auto runtimeHash=hashFile(runtime),receiptHash=hashFile(receipt);QVERIFY(!runtimeHash.isEmpty());QVERIFY(!receiptHash.isEmpty());const auto runtimeTime=QFileInfo(runtime).lastModified(),receiptTime=QFileInfo(receipt).lastModified();
        // Installation UI is intentionally excluded: a stale readiness marker
        // must never turn an ordinary regression run into a component install.
        QVERIFY(runAi(statusConfiguration(),{{QStringLiteral("task"),QStringLiteral("status")}}).value(QStringLiteral("installed")).toBool());QVERIFY(runAi(statusConfiguration(),{{QStringLiteral("task"),QStringLiteral("beautyStatus")}}).value(QStringLiteral("ready")).toBool());
        QCOMPARE(hashFile(runtime),runtimeHash);QCOMPARE(hashFile(receipt),receiptHash);QCOMPARE(QFileInfo(runtime).lastModified(),runtimeTime);QCOMPARE(QFileInfo(receipt).lastModified(),receiptTime);
    }
    void localBeautyRegionsCancelAndSave(){
        const auto s=[](const char *value){return QString::fromLatin1(value);};
        auto pool=std::make_shared<PagePool>();QImage image(200,200,QImage::Format_RGBA8888);image.fill(QColor(145,100,80));
        const auto pixels=TiledImage::fromImage(image,pool);const auto identity=pixels.contentIdentity();
        QJsonObject settings{{s("smooth"),30},{s("blemish"),40},{s("even"),35},{s("brighten"),10},{s("redness"),15}};
        QJsonObject face{{s("id"),s("local-face")},{s("name"),s("Local face")},{s("enabled"),true},{s("scope"),s("local")},{s("settings"),settings},{s("regions"),QJsonArray()},{s("rect"),QJsonObject{{s("x"),0},{s("y"),0},{s("width"),200},{s("height"),200}}}};
        auto values=settings;values[s("faces")]=QJsonArray{face};QWidget parent;parent.show();Scheduler scheduler;QTemporaryDir profile;
        bool interacted=false;QTimer timer;timer.setSingleShot(true);
        connect(&timer,&QTimer::timeout,&parent,[&]{
            auto *dialog=parent.findChild<QDialog *>(s("beauty-dialog"));QVERIFY(dialog);
            auto *preview=dialog->findChild<QWidget *>(s("beauty-preview"));QVERIFY(preview);
            const auto center=preview->rect().center();const auto start=center-QPoint(40,40),end=center+QPoint(40,40);
            const auto drag=[&]{QTest::mousePress(preview,Qt::LeftButton,Qt::NoModifier,start);QTest::mouseMove(preview,end);};
            drag();QTest::keyClick(preview,Qt::Key_Escape);QTest::mouseRelease(preview,Qt::LeftButton,Qt::NoModifier,end);QVERIFY(dialog->isVisible());
            drag();QEvent deactivate(QEvent::WindowDeactivate);QApplication::sendEvent(dialog,&deactivate);QTest::mouseRelease(preview,Qt::LeftButton,Qt::NoModifier,end);
            drag();QFocusEvent focusOut(QEvent::FocusOut);QApplication::sendEvent(preview,&focusOut);QTest::mouseRelease(preview,Qt::LeftButton,Qt::NoModifier,end);
            drag();QEvent ungrab(QEvent::UngrabMouse);QApplication::sendEvent(preview,&ungrab);QTest::mouseRelease(preview,Qt::LeftButton,Qt::NoModifier,end);
            drag();QTest::mouseRelease(preview,Qt::LeftButton,Qt::NoModifier,end);
            dialog->findChild<QCheckBox *>(s("beauty-face-enabled"))->setChecked(false);
            interacted=true;dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        QTimer watchdog;watchdog.setSingleShot(true);connect(&watchdog,&QTimer::timeout,&parent,[&]{if(auto *dialog=parent.findChild<QDialog *>(s("beauty-dialog")))dialog->reject();});
        timer.start(800);watchdog.start(10000);const auto result=editBeautyValues(&parent,pixels,values,scheduler,{});watchdog.stop();
        QVERIFY(interacted);QVERIFY(result);const auto edited=result->value(s("faces")).toArray()[0].toObject();
        QCOMPARE(edited.value(s("regions")).toArray().size(),1);QVERIFY(!edited.value(s("enabled")).toBool());QCOMPARE(edited.value(s("scope")).toString(),s("local"));
        const auto region=edited.value(s("regions")).toArray()[0].toObject();QVERIFY(region.value(s("width")).toDouble()>0);QVERIFY(region.value(s("height")).toDouble()>0);
        QCOMPARE(pixels.contentIdentity(),identity);
        auto document=blankDocument(image.size(),pool);document.layers[0].pixels=pixels;document.layers[0].properties[s("filters")]=QJsonArray{QJsonObject{{s("id"),s("local-beauty")},{s("kind"),s("beauty")},{s("enabled"),true},{s("strength"),.5},{s("values"),*result}}};
        const auto path=profile.filePath(s("local-beauty.ccompx"));ProjectStore::save(path,document);const auto reopened=ProjectStore::load(path,std::make_shared<PagePool>());
        QCOMPARE(reopened.layers[0].properties.value(s("filters")),document.layers[0].properties.value(s("filters")));
        QTRY_COMPARE_WITH_TIMEOUT(scheduler.pending(),0,5000);
    }
    void realBeautyTwoFacesReopenAndNestedCancel(){
        if(!beautyUnavailable_.isEmpty())QSKIP(qPrintable(beautyUnavailable_));
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/beauty-input-oracle.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto fixture=QJsonDocument::fromJson(file.readAll()).object();const auto portrait=QImage::fromData(QByteArray::fromBase64(fixture.value(QStringLiteral("png")).toString().mid(22).toLatin1()),"PNG");QImage image(portrait.width()*2+14,portrait.height(),QImage::Format_RGBA8888);image.fill(Qt::transparent);{QPainter painter(&image);painter.drawImage(0,0,portrait);painter.drawImage(portrait.width()+14,0,portrait);}auto pool=std::make_shared<PagePool>();auto source=blankDocument(image.size(),pool);source.layers[0].pixels=TiledImage::fromImage(image,pool);const auto id=source.activeId();const auto identity=source.layers[0].pixels.contentIdentity();QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.show();window.addDocument(source,false);auto document=window.canvas()->document();int phase=0;QTimer poll;poll.setInterval(25);connect(&poll,&QTimer::timeout,&window,[&]{auto *beauty=window.findChild<QDialog *>(QStringLiteral("beauty-dialog"));auto *stack=window.findChild<QDialog *>(QStringLiteral("filter-dialog"));if(!beauty&&stack&&phase==0){phase=1;auto *button=stack->findChild<QPushButton *>(QStringLiteral("edit-beauty"));QVERIFY(button);QTimer::singleShot(0,button,&QPushButton::click);}else if(beauty){const auto message=beauty->findChild<QLabel *>(QStringLiteral("beauty-status"))->text();auto *process=beauty->findChild<QPushButton *>(QStringLiteral("beauty-process"));if(phase==1){phase=2;beauty->findChild<QPushButton *>(QStringLiteral("beauty-detect"))->click();}else if(phase==2&&beauty->findChild<QComboBox *>(QStringLiteral("beauty-face"))->count()==2&&process->isEnabled()){phase=3;process->click();}else if(phase==3&&process->isEnabled()&&message.contains(QStringLiteral("此人脸已计算"))){beauty->findChild<QSpinBox *>(QStringLiteral("beauty-smooth"))->setValue(65);beauty->findChild<QSpinBox *>(QStringLiteral("beauty-brighten"))->setValue(20);beauty->findChild<QComboBox *>(QStringLiteral("beauty-face"))->setCurrentIndex(1);phase=4;process->click();}else if(phase==4&&process->isEnabled()&&message.contains(QStringLiteral("此人脸已计算"))){beauty->findChild<QSpinBox *>(QStringLiteral("beauty-smooth"))->setValue(15);beauty->findChild<QSpinBox *>(QStringLiteral("beauty-blemish"))->setValue(60);phase=5;QTimer::singleShot(250,beauty,[beauty]{const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(!evidence.isEmpty())beauty->grab().save(evidence+QStringLiteral("/native-beauty-dialog.png"));beauty->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();});}}else if(stack&&phase==5&&stack->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled()){phase=6;stack->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();}});QTimer watchdog;watchdog.setSingleShot(true);connect(&watchdog,&QTimer::timeout,&window,[&]{if(auto *dialog=window.findChild<QDialog *>(QStringLiteral("beauty-dialog")))dialog->reject();QTimer::singleShot(0,&window,[&]{if(auto *dialog=window.findChild<QDialog *>(QStringLiteral("filter-dialog")))dialog->reject();});});poll.start();watchdog.start(120000);window.findChild<QAction *>(QStringLiteral("filter:beauty"))->trigger();poll.stop();watchdog.stop();QCOMPARE(phase,6);QCOMPARE(document->snapshot().find(id)->pixels.contentIdentity(),identity);const auto stack=document->snapshot().find(id)->properties.value(QStringLiteral("filters")).toArray();QCOMPARE(stack.size(),1);const auto faces=stack[0].toObject().value(QStringLiteral("values")).toObject().value(QStringLiteral("faces")).toArray();QCOMPARE(faces.size(),2);QCOMPARE(faces[0].toObject().value(QStringLiteral("settings")).toObject().value(QStringLiteral("smooth")).toInt(),65);QCOMPARE(faces[1].toObject().value(QStringLiteral("settings")).toObject().value(QStringLiteral("smooth")).toInt(),15);QVERIFY(!faces[0].toObject().value(QStringLiteral("blend")).toString().isEmpty());QVERIFY(!faces[1].toObject().value(QStringLiteral("repair")).toString().isEmpty());const auto path=profile.filePath(QStringLiteral("beauty.ccompx"));ProjectStore::save(path,document->snapshot());const auto reopened=ProjectStore::load(path,std::make_shared<PagePool>());QCOMPARE(reopened.find(id)->properties.value(QStringLiteral("filters")),QJsonValue(stack));window.addDocument(reopened,false,path);document=window.canvas()->document();int cancelPhase=0;QTimer cancelPoll;cancelPoll.setInterval(20);connect(&cancelPoll,&QTimer::timeout,&window,[&]{auto *beauty=window.findChild<QDialog *>(QStringLiteral("beauty-dialog"));auto *parent=window.findChild<QDialog *>(QStringLiteral("filter-dialog"));if(!beauty&&parent&&cancelPhase==0){cancelPhase=1;auto *button=parent->findChild<QPushButton *>(QStringLiteral("edit-beauty"));QTimer::singleShot(0,button,&QPushButton::click);}else if(beauty&&cancelPhase==1){cancelPhase=2;beauty->findChild<QSpinBox *>(QStringLiteral("beauty-smooth"))->setValue(30);beauty->reject();}else if(!beauty&&parent&&cancelPhase==2){cancelPhase=3;parent->reject();}});cancelPoll.start();watchdog.start(10000);window.findChild<QAction *>(QStringLiteral("filterStack"))->trigger();cancelPoll.stop();watchdog.stop();QCOMPARE(cancelPhase,3);QCOMPARE(document->snapshot().find(id)->properties.value(QStringLiteral("filters")),QJsonValue(stack));QVERIFY(!document->dirty());
    }
    void realSubjectMaskSelectionUndoAndCancel(){
        if(!subjectUnavailable_.isEmpty())QSKIP(qPrintable(subjectUnavailable_));
        QFile file(QStringLiteral(COMPOSITOR_FIXTURES "/beauty-input-oracle.json"));QVERIFY(file.open(QIODevice::ReadOnly));const auto fixture=QJsonDocument::fromJson(file.readAll()).object();const auto image=QImage::fromData(QByteArray::fromBase64(fixture.value(QStringLiteral("png")).toString().mid(22).toLatin1()),"PNG");QVERIFY(!image.isNull());auto pool=std::make_shared<PagePool>();auto source=blankDocument(image.size(),pool);source.layers[0].pixels=TiledImage::fromImage(image,pool);const auto id=source.activeId();const auto identity=source.layers[0].pixels.contentIdentity();QTemporaryDir profile;MainWindow window(nullptr,profile.path());window.show();window.addDocument(source,false);auto *view=window.canvas();auto document=view->document();
        for(int mode=0;mode<4;++mode){bool ran=false,applied=false,cancelled=false;QTimer poll;poll.setInterval(20);connect(&poll,&QTimer::timeout,&window,[&]{auto *dialog=window.findChild<QDialog *>(QStringLiteral("subject-dialog"));if(!dialog)return;auto *run=dialog->findChild<QPushButton *>(QStringLiteral("subject-run"));auto *apply=dialog->findChild<QPushButton *>(QStringLiteral("subject-apply"));const auto stage=dialog->findChild<QLabel *>(QStringLiteral("subject-stage"))->text();if(mode==3&&!ran)ran=true;if(!ran&&run->isEnabled()&&stage.contains(QStringLiteral("本地 AI 就绪"))){dialog->findChild<QCheckBox *>(QStringLiteral("subject-npu"))->setChecked(false);ran=true;run->click();if(mode==2){cancelled=true;dialog->reject();}}else if(ran&&apply->isEnabled()){applied=true;const auto evidence=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(mode==0){auto *preview=dialog->findChild<QLabel *>(QStringLiteral("subject-preview"));auto *toggle=dialog->findChild<QCheckBox *>(QStringLiteral("subject-preview-enabled"));QVERIFY(toggle);const auto masked=preview->pixmap().toImage();toggle->setChecked(false);const auto original=preview->pixmap().toImage();QVERIFY(original!=masked);toggle->setChecked(true);QCOMPARE(preview->pixmap().toImage(),masked);if(!evidence.isEmpty())QVERIFY(dialog->grab().save(evidence+QStringLiteral("/native-subject-dialog.png")));}apply->click();}});QTimer watchdog;watchdog.setSingleShot(true);connect(&watchdog,&QTimer::timeout,&window,[&]{if(auto *dialog=window.findChild<QDialog *>(QStringLiteral("subject-dialog")))dialog->reject();});poll.start();watchdog.start(90000);if(mode==3){view->actualSize();view->changeTool(QStringLiteral("objectSelect"));const auto screen=[&](QPointF point){return ((point-view->documentPoint(QPointF()))*view->zoom()).toPoint();};const auto a=screen({5,5}),b=screen({image.width()-5.,image.height()-5.});QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,a);QTest::mouseMove(view,b);QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,b);}else window.findChild<QAction *>(mode==1?QStringLiteral("selectSubject"):QStringLiteral("removeBackground"))->trigger();poll.stop();watchdog.stop();QVERIFY(ran);QCOMPARE(applied,mode!=2);QCOMPARE(cancelled,mode==2);QCOMPARE(document->snapshot().find(id)->pixels.contentIdentity(),identity);
            if(mode==0){const auto *layer=document->snapshot().find(id);QCOMPARE(layer->mask.size(),image.size());QVERIFY(view->maskTarget);const auto path=profile.filePath(QStringLiteral("subject.ccompx"));ProjectStore::save(path,document->snapshot());const auto reopened=ProjectStore::load(path,std::make_shared<PagePool>());QCOMPARE(reopened.find(id)->mask.region(QRect({},image.size())),layer->mask.region(QRect({},image.size())));QVERIFY(document->undo());QVERIFY(document->snapshot().find(id)->mask.isNull());view->maskTarget=false;window.refresh();}else if(mode==1||mode==3){QVERIFY(!view->selection.isEmpty());QVERIFY(document->snapshot().find(id)->mask.isNull());view->setSelection({});}else{QTest::qWait(200);QVERIFY(document->snapshot().find(id)->mask.isNull());QVERIFY(!document->inTransaction());}
        }
    }
};
QTEST_MAIN(AiGuiTests)
#include "ai-gui-tests.moc"
