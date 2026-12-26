#include "platform/cloud-ai.h"
#include "domain/cloud-ai-commands.h"
#include "domain/affine.h"
#include "ui/cloud-ai-panel.h"
#include "ui/ai-service-settings.h"
#include "ui/main-window.h"
#include "ui/editor-theme.h"
#include "ui/panel-workspace.h"
#include <DockWidget.h>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QTabWidget>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QSslSocket>
#include <QtConcurrent>
#include <QtTest>
using namespace compositor;
static QString s(const char *v){return QString::fromLatin1(v);}
static QByteArray png(){QImage image(32,24,QImage::Format_RGBA8888);image.fill(QColor(20,100,240,180));QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);image.save(&buffer,"PNG");return bytes;}
class MockServer : public QTcpServer {
public:
    QList<QByteArray> requests;
    std::function<QByteArray(const QByteArray &)> response;
    MockServer(){connect(this,&QTcpServer::newConnection,this,[this]{while(hasPendingConnections()){auto *socket=nextPendingConnection();auto buffer=std::make_shared<QByteArray>();connect(socket,&QTcpSocket::readyRead,this,[this,socket,buffer]{*buffer+=socket->readAll();const auto split=buffer->indexOf("\r\n\r\n");if(split<0)return;int length=0;for(const auto &line:buffer->left(split).split('\n'))if(line.toLower().startsWith("content-length:"))length=line.mid(15).trimmed().toInt();if(buffer->size()<split+4+length||socket->property("done").toBool())return;socket->setProperty("done",true);requests.append(*buffer);const auto data=response?response(*buffer):QByteArray();if(!data.isEmpty()){socket->write(data);socket->disconnectFromHost();}});connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);}});listen(QHostAddress::LocalHost,0);}
    QString base()const{return s("http://127.0.0.1:")+QString::number(serverPort());}
    static QByteArray ok(const QByteArray &body,int status=200){return QByteArray("HTTP/1.1 ")+QByteArray::number(status)+" Response\r\nContent-Length: "+QByteArray::number(body.size())+"\r\nConnection: close\r\n\r\n"+body;}
};
class CloudAiTests : public QObject {
    Q_OBJECT
    void capture(QWidget &widget,const QString &name){const auto dir=qEnvironmentVariable("COMPOSITOR_TEST_EVIDENCE");if(dir.isEmpty())return;QDir().mkpath(dir);QTest::qWait(80);QVERIFY(widget.grab().save(dir+s("/")+name+s(".png")));}
    std::shared_ptr<CloudAiBackend> backend(std::shared_ptr<std::atomic_bool> release={}){auto result=std::make_shared<CloudAiBackend>();result->credential=[](const QString &){return QByteArray("synthetic-test-key");};result->generate=[release](const CloudAiConfig &,const QByteArray &,const CloudAiRequest &,const std::function<bool()> &cancelled){while(release&&!release->load()){if(cancelled())throw std::runtime_error("Cancelled");QThread::msleep(5);}return png();};return result;}
    void start(CloudAiPanel &panel){panel.findChild<QPlainTextEdit *>(s("cloud-ai-prompt"))->setPlainText(QStringLiteral("合成测试图形"));panel.findChild<QPushButton *>(s("cloud-ai-generate"))->click();}
private slots:
    void generatedLayerUsesCapturedAnchor(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({32,24},pool);Layer middle{baseLayer(s("raster"),s("original")),TiledImage(32,24,pool),{}},top{baseLayer(s("raster"),s("top")),TiledImage(32,24,pool),{}};source.layers.push_back(middle);source.layers.push_back(top);source.properties[s("activeId")]=middle.id();source.selectedLayers={middle.id()};Document doc(source);doc.selectLayer(top.id());auto pixels=decodeCloudAiImage(png(),pool);
        const auto id=insertCloudAiLayer(doc,source,doc.visualRevision(),{},pixels);QCOMPARE(doc.snapshot().layers[1].id(),middle.id());QCOMPARE(doc.snapshot().layers[2].id(),id);QCOMPARE(doc.snapshot().layers[3].id(),top.id());QVERIFY(doc.snapshot().find(middle.id())->properties.value(s("visible")).toBool());QVERIFY(doc.undo());QCOMPARE(doc.snapshot().layers.size(),size_t(3));QVERIFY(doc.redo());QCOMPARE(doc.snapshot().layers[2].id(),id);
        Document edited(source);edited.edit(s("rename"),[&](Snapshot &state){state.find(middle.id())->properties[s("name")]=QString(198,QLatin1Char('a'));});const auto longSource=edited.snapshot();const auto editId=insertCloudAiLayer(edited,longSource,edited.visualRevision(),middle.id(),pixels);QCOMPARE(edited.snapshot().layers[2].id(),editId);QCOMPARE(edited.snapshot().layers[3].id(),top.id());QCOMPARE(edited.snapshot().find(editId)->properties.value(s("name")).toString().size(),200);QVERIFY(!edited.snapshot().find(middle.id())->properties.value(s("visible")).toBool());
        Document changed(source);const auto revision=changed.visualRevision();changed.edit(s("move"),[&](Snapshot &state){state.find(middle.id())->properties[s("x")]=17;});const auto staleId=insertCloudAiLayer(changed,source,revision,middle.id(),pixels);QCOMPARE(changed.snapshot().layers[2].id(),staleId);QVERIFY(!changed.snapshot().find(staleId)->properties.value(s("visible")).toBool());QVERIFY(changed.snapshot().find(middle.id())->properties.value(s("visible")).toBool());
        changed.edit(s("delete"),[&](Snapshot &state){std::erase_if(state.layers,[&](const Layer &layer){return layer.id()==middle.id();});});const auto count=changed.snapshot().layers.size();const auto history=changed.historyLabels().size();QVERIFY_THROWS_EXCEPTION(std::runtime_error,insertCloudAiLayer(changed,source,revision,{},pixels));QCOMPARE(changed.snapshot().layers.size(),count);QCOMPARE(changed.historyLabels().size(),history);
    }
    void generatedLayerKeepsAnchorGroup(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({32,24},pool);Layer group{baseLayer(s("group"),s("group")),{},{}},child{baseLayer(s("raster"),s("original")),TiledImage(32,24,pool),{}},above{baseLayer(s("raster"),s("sibling")),TiledImage(32,24,pool),{}};group.properties[s("blend")]=s("pass-through");group.properties[s("collapsed")]=false;child.properties[s("parentId")]=group.id();above.properties[s("parentId")]=group.id();source.layers.push_back(child);source.layers.push_back(above);source.layers.push_back(group);source.properties[s("activeId")]=child.id();source.selectedLayers={child.id()};Document doc(source);const auto id=insertCloudAiLayer(doc,source,doc.visualRevision(),{},decodeCloudAiImage(png(),pool));QCOMPARE(doc.snapshot().layers[1].id(),child.id());QCOMPARE(doc.snapshot().layers[2].id(),id);QCOMPARE(doc.snapshot().layers[3].id(),above.id());QCOMPARE(doc.snapshot().find(id)->properties.value(s("parentId")).toString(),group.id());QVERIFY(doc.undo());
    }
    void transportAvailable(){QVERIFY(QSslSocket::supportsSsl());}
    void payloadsAndCredentialScope(){
        CloudAiRequest request{QStringLiteral("测试"),{2048,2048},png(),{32,24}};auto ark=defaultCloudAiConfig(s("ark"));auto payload=cloudAiPayload(ark,request);QCOMPARE(payload.path,s("/images/generations"));QCOMPARE(payload.body.value(s("model")).toString(),s("doubao-seedream-5-0-260128"));QVERIFY(payload.body.value(s("image")).toString().startsWith(s("data:image/png;base64,")));QVERIFY(!payload.body.contains(s("n")));
        auto openai=defaultCloudAiConfig(s("openai"));payload=cloudAiPayload(openai,request);QCOMPARE(payload.path,s("/images/edits"));QCOMPARE(payload.body.value(s("images")).toArray().size(),1);QCOMPARE(payload.body.value(s("n")).toInt(),1);
        auto hunyuan=defaultCloudAiConfig(s("hunyuan"));payload=cloudAiPayload(hunyuan,request);QCOMPARE(payload.path,s("/wand/hunyuan-image/v35-generation"));QCOMPARE(payload.body.value(s("resize_max_pixels")).toInt(),768);QVERIFY(!payload.body.contains(s("prompt")));
        hunyuan.model=s("hy-image-v3");QVERIFY_EXCEPTION_THROWN(cloudAiPayload(hunyuan,request),std::runtime_error);request.size={1024,1024};payload=cloudAiPayload(hunyuan,request);QCOMPARE(payload.path,s("/wand/hunyuan-image/v3-generation"));QCOMPARE(payload.body.value(s("images")).toArray().size(),1);
        const auto original=cloudAiCredentialTarget(s("profile-a"),ark);ark.endpoint+=s("/");QCOMPARE(cloudAiCredentialTarget(s("profile-a"),ark),original);ark.endpoint=s("https://another.example/v3");QVERIFY(cloudAiCredentialTarget(s("profile-a"),ark)!=original);QVERIFY(cloudAiCredentialTarget(s("profile-b"),ark)!=cloudAiCredentialTarget(s("profile-a"),ark));ark.endpoint=s("http://127.0.0.1:54321");QVERIFY_EXCEPTION_THROWN(validateCloudAiConfig(ark),std::runtime_error);validateCloudAiConfig(ark,true);ark.endpoint=s("https://127.0.0.1:54321");QVERIFY_EXCEPTION_THROWN(validateCloudAiConfig(ark),std::runtime_error);ark.endpoint=s("https://192.168.1.1/v1");QVERIFY_EXCEPTION_THROWN(validateCloudAiConfig(ark),std::runtime_error);ark.endpoint=s("https://localhost/v1");QVERIFY_EXCEPTION_THROWN(validateCloudAiConfig(ark),std::runtime_error);ark.endpoint=s("https://user:password@example.org");QVERIFY_EXCEPTION_THROWN(validateCloudAiConfig(ark),std::runtime_error);
    }
    void usageFromMockResponse(){
        MockServer server;QVERIFY(server.isListening());
        const auto image=png();
        auto conf=defaultCloudAiConfig(s("openai"));conf.endpoint=server.base();
        const QJsonObject usage{{s("input_tokens"),123},{s("output_tokens"),42},{s("total_tokens"),165}};
        server.response=[&](const QByteArray &){
            QJsonObject body{{s("usage"),usage},{s("data"),QJsonArray{QJsonObject{{s("b64_json"),QString::fromLatin1(image.toBase64())}}}}};
            return MockServer::ok(QJsonDocument(body).toJson());
        };
        for(bool edit:{false,true}){
            QJsonObject got;
            CloudAiRequest request{s("test"),{1024,1024},edit?image:QByteArray(),edit?QSize(32,24):QSize()};
            QCOMPARE(generateCloudAi(conf,QByteArray("test-only"),request,{},true,&got),image);
            QCOMPARE(got,usage);
        }
        QCOMPARE(server.requests.size(),2);
    }
    void realHttpAdapters(){
        MockServer server;QVERIFY(server.isListening());const auto image=png();server.response=[&](const QByteArray &request){if(request.startsWith("GET /image")){return MockServer::ok(image);}if(request.startsWith("GET /models"))return MockServer::ok(QByteArray("{\"data\":[]}"));if(request.startsWith("POST /wand/hunyuan-image/v35-generation"))return MockServer::ok(QJsonDocument(QJsonObject{{s("choices"),QJsonArray{QJsonObject{{s("delta"),QJsonObject{{s("image"),QJsonObject{{s("url"),server.base()+s("/image")}}}}}}}}}).toJson());return MockServer::ok(QJsonDocument(QJsonObject{{s("data"),QJsonArray{QJsonObject{{s("b64_json"),QString::fromLatin1(image.toBase64())}}}}}).toJson());};
        for(const auto &provider:{s("ark"),s("hunyuan"),s("openai")}){auto c=defaultCloudAiConfig(provider);c.endpoint=server.base();for(bool edit:{false,true}){QCOMPARE(generateCloudAi(c,QByteArray("mock-key"),{QStringLiteral("测试"),{2048,2048},edit?image:QByteArray(),edit?QSize(32,24):QSize()},{},true),image);}}
        int downloads=0,posts=0;for(const auto &request:server.requests){if(request.startsWith("GET /image")){++downloads;QVERIFY(!request.contains("Authorization:"));}else{++posts;QVERIFY(request.contains("Authorization: Bearer mock-key"));}}QCOMPARE(posts,6);QCOMPARE(downloads,2);auto c=defaultCloudAiConfig(s("ark"));c.endpoint=server.base();testCloudAiConnection(c,QByteArray("mock-key"),{},true);QVERIFY(server.requests.last().startsWith("GET /models"));
    }
    void errorsCancelAndNoRetry(){
        MockServer server;auto c=defaultCloudAiConfig(s("ark"));c.endpoint=server.base();CloudAiRequest request{QStringLiteral("测试"),{2048,2048},{},{}};server.response=[](const QByteArray &){return MockServer::ok(QByteArray("secret-and-prompt-must-not-leak"),429);};try{generateCloudAi(c,QByteArray("mock-key"),request,{},true);QFAIL("Expected failure");}catch(const std::exception &e){QVERIFY(!QByteArray(e.what()).contains("secret-and-prompt"));}QCOMPARE(server.requests.size(),1);
        server.response=[](const QByteArray &){return QByteArray("HTTP/1.1 302 Found\r\nLocation: https://example.org/steal\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");};QVERIFY_EXCEPTION_THROWN(generateCloudAi(c,QByteArray("mock-key"),request,{},true),std::runtime_error);QCOMPARE(server.requests.size(),2);
        server.response=[](const QByteArray &){return QByteArray();};bool cancel=false;QTimer::singleShot(80,[&]{cancel=true;});QElapsedTimer timer;timer.start();QVERIFY_EXCEPTION_THROWN(generateCloudAi(c,QByteArray("mock-key"),request,[&]{return cancel;},true),std::runtime_error);QVERIFY(timer.elapsed()<1500);QCOMPARE(server.requests.size(),3);
    }
    void httpRunsOnWorker(){
        MockServer server;const auto image=png();server.response=[image](const QByteArray &){return MockServer::ok(QJsonDocument(QJsonObject{{s("data"),QJsonArray{QJsonObject{{s("b64_json"),QString::fromLatin1(image.toBase64())}}}}}).toJson());};auto config=defaultCloudAiConfig(s("ark"));config.endpoint=server.base();auto future=QtConcurrent::run([config]{return generateCloudAi(config,QByteArray("mock-key"),{QStringLiteral("测试"),{2048,2048},{},{}},{},true);});QTRY_VERIFY_WITH_TIMEOUT(future.isFinished(),5000);QCOMPARE(future.result(),image);QCOMPARE(server.requests.size(),1);
    }
    void editRetainsOriginalGeometry(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({420,300},pool);auto &layer=state.layers.front();
        QImage pixels(123,71,QImage::Format_RGBA8888);for(int y=0;y<pixels.height();++y)for(int x=0;x<pixels.width();++x)pixels.setPixelColor(x,y,QColor(x*2,y*3,(x+y)%255));layer.pixels=TiledImage::fromImage(pixels,pool);
        layer.properties[s("x")]=18.25;layer.properties[s("y")]=-9.5;layer.properties[s("scale")]=.37;layer.properties[s("scaleY")]=1.25;layer.properties[s("rotation")]=27;layer.properties[s("skew")]=.1;layer.properties[s("flipX")]=true;
        for(const auto size:{QSize(2048,2048),QSize(2560,1440),QSize(1440,2560)}){
            const auto edit=prepareCloudAiEdit(QStringLiteral("调整颜色"),size,layer);QImage reference=QImage::fromData(edit.request.png);QVERIFY(reference.size()==edit.paddedSize);QCOMPARE(TiledImage::fromImage(reference.copy(edit.contentRect),pool).pixelHash(),layer.pixels.pixelHash());auto result=completeCloudAiEdit(layer,edit,TiledImage::fromImage(reference,pool));QCOMPARE(result.size(),layer.pixels.size());QCOMPARE(result.pixelHash(),layer.pixels.pixelHash());
            Document doc(state);const auto id=insertCloudAiLayer(doc,state,doc.visualRevision(),layer.id(),result);const auto *output=doc.snapshot().find(id);QCOMPARE(layerTransform(output->properties),layerTransform(layer.properties));QCOMPARE(output->pixels.size(),pixels.size());QVERIFY(doc.undo());QCOMPARE(doc.snapshot().layers.size(),size_t(1));QVERIFY(doc.snapshot().layers.front().pixels.sameContent(layer.pixels));
        }
        const auto edit=prepareCloudAiEdit(s("edit"),{1024,1024},layer);QImage wrong(32,24,QImage::Format_RGBA8888);wrong.fill(Qt::red);QVERIFY_THROWS_EXCEPTION(std::runtime_error,completeCloudAiEdit(layer,edit,TiledImage::fromImage(wrong,pool)));
    }
    void localRetouchProtectsUnselectedPixels(){
        auto pool=std::make_shared<PagePool>();Layer source{baseLayer(s("raster"),s("source")),TiledImage(96,72,pool),{}};QImage original(96,72,QImage::Format_RGBA8888);original.fill(QColor(200,40,60,120));source.pixels=TiledImage::fromImage(original,pool);
        QImage mask(20,16,QImage::Format_RGBA8888);mask.fill(Qt::transparent);for(int y=2;y<14;++y)for(int x=2;x<18;++x)if(x!=10)mask.setPixelColor(x,y,QColor(255,255,255,x==2?128:255));const auto selection=Selection::fromAlpha(TiledImage::fromImage(mask,pool),{25,20});
        for(bool rotated:{false,true}){
            if(rotated){source.properties[s("x")]=12.25;source.properties[s("y")]=-3.5;source.properties[s("rotation")]=13;source.properties[s("scale")]=.85;source.properties[s("scaleY")]=1.15;}
            const auto edit=prepareCloudAiEdit(s("retouch"),{1024,1024},source,&selection);QVERIFY(!edit.request.regionGuidePng.isEmpty());QImage generated(edit.paddedSize*2,QImage::Format_RGBA8888);generated.fill(QColor(30,100,220,230));const auto result=completeCloudAiEdit(source,edit,TiledImage::fromImage(generated,pool));QCOMPARE(result.size(),source.pixels.size());int changed=0,feathered=0;
            const auto expectedMask=selection.localRegion(QRect({},source.pixels.size()),layerTransform(source.properties));const auto image=result.region(QRect({},result.size()));
            for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){const int coverage=expectedMask.constScanLine(y)[x*4+3];const auto color=image.pixelColor(x,y);if(!coverage)QCOMPARE(color,original.pixelColor(x,y));else if(coverage==255){QCOMPARE(color,QColor(30,100,220,230));++changed;}else{QVERIFY(color!=original.pixelColor(x,y));QVERIFY(color!=QColor(30,100,220,230));++feathered;}}
            QVERIFY(changed>0);QVERIFY(feathered>0);
        }
        const Selection missing;QVERIFY_THROWS_EXCEPTION(std::runtime_error,prepareCloudAiEdit(s("retouch"),{1024,1024},source,&missing));const Selection outside(10000,10000,20,20);QVERIFY_THROWS_EXCEPTION(std::runtime_error,prepareCloudAiEdit(s("retouch"),{1024,1024},source,&outside));
    }
    void localGuidesReachEachProvider(){
        CloudAiRequest request{s("local retouch"),{1024,1024},png(),{32,24},png()};for(const auto &provider:{s("ark"),s("hunyuan"),s("openai")}){auto config=defaultCloudAiConfig(provider);auto payload=cloudAiPayload(config,request);
            if(provider==s("ark"))QCOMPARE(payload.body.value(s("image")).toArray().size(),2);
            else if(provider==s("openai"))QCOMPARE(payload.body.value(s("images")).toArray().size(),2);
            else{QCOMPARE(payload.body.value(s("messages")).toArray().at(0).toObject().value(s("content")).toArray().size(),3);config.model=s("hy-image-v3");QCOMPARE(cloudAiPayload(config,request).body.value(s("images")).toArray().size(),2);}
        }
    }
    void modelOptionsAreSentAndValidated(){
        auto config=defaultCloudAiConfig(s("openai"));CloudAiRequest request{s("test"),{1024,1024},{},{},{},s("high"),{}};
        for(const auto &model:{s("gpt-image-2"),s("gpt-image-2.5-sunburst"),s("gpt-image-2.5-flare"),s("gpt-image-2.6-sunburst"),s("gpt-image-2.6-flare")}){
            config.model=model;const bool extended=model.contains(s("2.5"))||model.contains(s("2.6"));QCOMPARE(cloudAiQualities(config).contains(s("max")),extended);QCOMPARE(cloudAiSupportsComplexity(config),model.contains(s("2.6")));
            request.quality=extended?s("max"):s("high");request.complexity=cloudAiSupportsComplexity(config)?s("low"):QString();
            for(bool edit:{false,true}){request.png=edit?png():QByteArray();request.inputSize=edit?QSize(32,24):QSize();const auto payload=cloudAiPayload(config,request);QCOMPARE(payload.body.value(s("quality")).toString(),request.quality);QCOMPARE(payload.body.contains(s("complexity")),cloudAiSupportsComplexity(config));QCOMPARE(payload.path,edit?s("/images/edits"):s("/images/generations"));QVERIFY(!payload.body.contains(s("input_fidelity")));}
        }
        config.model=s("gpt-image-2");request.quality=s("max");request.complexity.clear();QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiPayload(config,request));request.quality=s("high");request.complexity=s("low");QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiPayload(config,request));request.complexity.clear();request.size={1025,1024};QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiPayload(config,request));
        config=defaultCloudAiConfig(s("ark"));request.size={2048,2048};const auto payload=cloudAiPayload(config,request);QVERIFY(!payload.body.contains(s("quality")));QVERIFY(!payload.body.contains(s("complexity")));
    }
    void transparentPayloadRequiresSupportedModel(){
        auto config=defaultCloudAiConfig(s("openai"));CloudAiRequest request{s("an isolated flower"),{1024,1024},{},{},{},s("high"),{},s("transparent")};
        for(const auto &model:{s("gpt-image-2"),s("gpt-image-2.5-sunburst"),s("gpt-image-2.5-flare"),s("gpt-image-2.6-sunburst"),s("gpt-image-2.6-flare")}){config.model=model;QVERIFY(cloudAiSupportsBackground(config));for(bool edit:{false,true}){request.png=edit?png():QByteArray();request.inputSize=edit?QSize(32,24):QSize();const auto payload=cloudAiPayload(config,request);QCOMPARE(payload.body.value(s("background")).toString(),s("transparent"));QCOMPARE(payload.body.value(s("output_format")).toString(),s("png"));QVERIFY(!payload.body.contains(s("output_compression")));QVERIFY(payload.body.value(s("prompt")).toString().contains(QStringLiteral("真正透明")));QCOMPARE(payload.path,edit?s("/images/edits"):s("/images/generations"));}}
        request.background=s("opaque");QCOMPARE(cloudAiPayload(config,request).body.value(s("background")).toString(),s("opaque"));request.background=s("white");QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiPayload(config,request));request.background=s("transparent");for(const auto &provider:{s("ark"),s("hunyuan")}){config=defaultCloudAiConfig(provider);QVERIFY(!cloudAiSupportsBackground(config));QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiPayload(config,request));}
    }
    void arkCompatibleSizeAndSafeServiceError(){
        auto config=defaultCloudAiConfig(s("ark"));QCOMPARE(cloudAiOutputSize(config,{1024,1024},1024),QSize(2048,2048));MockServer server;config.endpoint=server.base();const QByteArray key("ark-synthetic-private-credential");const QString prompt=QStringLiteral("私密测试内容请勿记录");server.response=[&](const QByteArray &){return MockServer::ok(QJsonDocument(QJsonObject{{s("error"),QJsonObject{{s("code"),s("InvalidParameter.Size")},{s("message"),s("The size must be at least 2048. ")+prompt+s(" ")+QString::fromLatin1(key)}}}}).toJson(),400);};
        try{generateCloudAi(config,key,{prompt,{2048,2048},{},{}},{},true);QFAIL("Expected service rejection");}catch(const CloudAiServiceError &error){QVERIFY(error.failure.summary.contains(s("400")));QVERIFY(error.failure.summary.contains(s("InvalidParameter.Size")));QVERIFY(error.failure.detail.contains(s("2048")));QVERIFY(!error.failure.detail.contains(prompt));QVERIFY(!error.failure.detail.contains(QString::fromLatin1(key)));QVERIFY(!QByteArray(error.what()).contains("2048"));}QCOMPARE(server.requests.size(),1);
        QTemporaryDir dir;QSettings settings(dir.filePath(s("test.ini")),QSettings::IniFormat);Scheduler jobs;auto pool=std::make_shared<PagePool>();auto doc=std::make_shared<Document>(blankDocument({64,64},pool));CanvasView view(doc);auto service=backend();service->generate=[](const CloudAiConfig &,const QByteArray &,const CloudAiRequest &,const std::function<bool()> &)->QByteArray{throw CloudAiServiceError({QStringLiteral("请求失败（HTTP 400）"),QStringLiteral("模拟服务说明：size 参数被拒绝")});};CloudAiPanel panel(&settings,&jobs,pool,nullptr,service);panel.refreshTarget(&view);start(panel);QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,5000);QVERIFY(panel.findChild<QLabel *>(s("cloud-ai-status"))->text().contains(QStringLiteral("size 参数被拒绝")));QCOMPARE(doc->snapshot().layers.size(),size_t(1));
    }
    void transparentPngSurvivesEditAndLayerInsertion(){
        auto pool=std::make_shared<PagePool>();QImage image(32,24,QImage::Format_RGBA8888);image.fill(Qt::transparent);for(int y=8;y<16;++y)for(int x=8;x<24;++x)image.setPixelColor(x,y,QColor(30,100,220,128));image.setPixelColor(16,12,QColor(30,100,220,255));QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);QVERIFY(image.save(&buffer,"PNG"));buffer.close();const auto decoded=decodeCloudAiImage(bytes,pool);QCOMPARE(decoded.pixel(0,0).alpha(),0);QCOMPARE(decoded.pixel(9,9).alpha(),128);QCOMPARE(decoded.pixel(16,12).alpha(),255);
        auto source=blankDocument({32,24},pool);QImage opaque(32,24,QImage::Format_RGBA8888);opaque.fill(Qt::red);source.layers.front().pixels=TiledImage::fromImage(opaque,pool);const auto &layer=source.layers.front();const auto edit=prepareCloudAiEdit(s("remove background"),{1024,768},layer);const auto output=completeCloudAiEdit(layer,edit,decoded);Document doc(source);const auto id=insertCloudAiLayer(doc,source,doc.visualRevision(),layer.id(),output);QCOMPARE(doc.snapshot().find(id)->pixels.size(),layer.pixels.size());QCOMPARE(doc.snapshot().find(id)->pixels.pixel(0,0).alpha(),0);QCOMPARE(doc.snapshot().find(id)->pixels.pixel(9,9).alpha(),128);QVERIFY(doc.undo());QCOMPARE(doc.snapshot().layers.front().pixels.pixel(0,0).alpha(),255);
        const Selection selection(0,0,16,24);const auto local=prepareCloudAiEdit(s("remove background locally"),{1024,768},layer,&selection);const auto localResult=completeCloudAiEdit(layer,local,decoded);QCOMPARE(localResult.pixel(0,0).alpha(),0);QCOMPARE(localResult.pixel(9,9).alpha(),128);QCOMPARE(localResult.pixel(31,0),QColor(Qt::red));
        QByteArray saved;QBuffer save(&saved);save.open(QIODevice::WriteOnly);QVERIFY(output.region(QRect({},output.size())).save(&save,"PNG"));const auto reopened=QImage::fromData(saved,"PNG");QCOMPARE(reopened.pixelColor(0,0).alpha(),0);QCOMPARE(reopened.pixelColor(9,9).alpha(),128);
    }
    void transparentPanelOptionPersistsAndApplies(){
        QTemporaryDir dir;QSettings settings(dir.filePath(s("test.ini")),QSettings::IniFormat);settings.setValue(s("cloudAi/provider"),s("openai"));Scheduler jobs;auto pool=std::make_shared<PagePool>();auto doc=std::make_shared<Document>(blankDocument({32,24},pool));CanvasView view(doc);auto service=backend();auto requested=std::make_shared<QString>();service->generate=[requested](const CloudAiConfig &config,const QByteArray &,const CloudAiRequest &request,const std::function<bool()> &){*requested=request.background;cloudAiPayload(config,request);QImage result(32,24,QImage::Format_RGBA8888);result.fill(Qt::transparent);result.setPixelColor(16,12,QColor(10,40,180,128));QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);result.save(&buffer,"PNG");return bytes;};
        CloudAiPanel panel(&settings,&jobs,pool,nullptr,service);panel.setStyleSheet(editorWorkspaceStyle());panel.refreshTarget(&view);panel.resize(340,1040);panel.show();auto *background=panel.findChild<QComboBox *>(s("cloud-ai-background"));QVERIFY(background);QCOMPARE(background->currentData().toString(),s("auto"));background->setCurrentIndex(background->findData(s("transparent")));QVERIFY(panel.findChild<QLabel *>(s("cloud-ai-background-hint"))->text().contains(QStringLiteral("预览")));auto *provider=panel.findChild<QComboBox *>(s("cloud-ai-provider"));provider->setCurrentIndex(0);QVERIFY(background->isHidden());provider->setCurrentIndex(2);QCOMPARE(background->currentData().toString(),s("transparent"));start(panel);QTRY_COMPARE_WITH_TIMEOUT(doc->snapshot().layers.size(),size_t(2),5000);QCOMPARE(*requested,s("transparent"));QCOMPARE(doc->snapshot().layers.back().pixels.pixel(0,0).alpha(),0);QCOMPARE(doc->snapshot().layers.back().pixels.pixel(16,12).alpha(),128);QVERIFY(doc->undo());capture(panel,s("transparent-background-panel"));panel.hide();
    }
    void dimensionsFollowReferenceRatio(){
        const auto config=defaultCloudAiConfig(s("openai"));for(auto source:{QSize(3000,2000),QSize(2000,3000),QSize(6000,1000),QSize(24,24),QSize(3777,2017)})for(int edge:{0,1024,2048,3840}){
            const auto size=cloudAiOutputSize(config,source,edge);QVERIFY(size.width()%16==0&&size.height()%16==0);const qint64 pixels=qint64(size.width())*size.height();QVERIFY(pixels>=655360&&pixels<=8294400);QVERIFY(std::max(size.width(),size.height())<=3840);const double ratio=double(size.width())/size.height();QVERIFY(ratio<=3&&ratio>=1./3);const double expected=std::clamp(double(source.width())/source.height(),1./3,3.);QVERIFY(std::abs(ratio/expected-1)<.02);
        }
        const auto landscape=cloudAiOutputSize(config,{3000,2000});QCOMPARE(landscape.width()*2,landscape.height()*3);const auto portrait=cloudAiOutputSize(config,{2000,3000});QCOMPARE(portrait.width()*3,portrait.height()*2);
        auto pool=std::make_shared<PagePool>();Layer source{baseLayer(s("raster"),s("test")),TiledImage(123,71,pool),{}};const auto size=cloudAiOutputSize(config,source.pixels.size());const auto edit=prepareCloudAiEdit(s("edit"),size,source);QVERIFY(edit.paddedSize.width()<=126);QVERIFY(edit.paddedSize.height()<=74);
        const auto ark=cloudAiOutputSize(defaultCloudAiConfig(s("ark")),{3000,2000});QCOMPARE(ark.width()*2,ark.height()*3);auto hunyuan=defaultCloudAiConfig(s("hunyuan"));hunyuan.model=s("hy-image-v3");const auto small=cloudAiOutputSize(hunyuan,{3000,2000});QVERIFY(qint64(small.width())*small.height()<=1048576);QCOMPARE(small.width()*2,small.height()*3);
    }
    void modelPanelOptionsPersistAndApply(){
        QTemporaryDir dir;QSettings settings(dir.filePath(s("test.ini")),QSettings::IniFormat);settings.setValue(s("cloudAi/provider"),s("openai"));Scheduler jobs;auto pool=std::make_shared<PagePool>();auto state=blankDocument({210,140},pool);QImage original(210,140,QImage::Format_RGBA8888);original.fill(Qt::green);state.layers.front().pixels=TiledImage::fromImage(original,pool);auto doc=std::make_shared<Document>(state);CanvasView view(doc);auto service=backend();auto observed=std::make_shared<CloudAiRequest>();auto modelName=std::make_shared<QString>();service->generate=[observed,modelName](const CloudAiConfig &config,const QByteArray &,const CloudAiRequest &request,const std::function<bool()> &){*observed=request;*modelName=config.model;cloudAiPayload(config,request);return request.png;};
        CloudAiPanel panel(&settings,&jobs,pool,nullptr,service);panel.setStyleSheet(editorWorkspaceStyle());panel.refreshTarget(&view);panel.resize(340,990);panel.show();auto *model=panel.findChild<QComboBox *>(s("cloud-ai-model"));auto *quality=panel.findChild<QComboBox *>(s("cloud-ai-quality"));auto *complexity=panel.findChild<QComboBox *>(s("cloud-ai-complexity"));QCOMPARE(model->count(),5);QCOMPARE(quality->count(),4);QVERIFY(complexity->isHidden());
        model->setCurrentIndex(model->findData(s("gpt-image-2.6-sunburst")));QCOMPARE(quality->count(),6);QVERIFY(!complexity->isHidden());quality->setCurrentIndex(quality->findData(s("max")));complexity->setCurrentIndex(complexity->findData(s("low")));model->setCurrentIndex(model->findData(s("gpt-image-2")));QCOMPARE(quality->currentData().toString(),s("high"));QVERIFY(complexity->isHidden());model->setCurrentIndex(model->findData(s("gpt-image-2.6-sunburst")));QCOMPARE(quality->currentData().toString(),s("max"));QCOMPARE(complexity->currentData().toString(),s("low"));panel.findChild<QComboBox *>(s("cloud-ai-mode"))->setCurrentIndex(1);capture(panel,s("openai-26-panel"));start(panel);QTRY_COMPARE_WITH_TIMEOUT(doc->snapshot().layers.size(),size_t(2),5000);QCOMPARE(*modelName,s("gpt-image-2.6-sunburst"));QCOMPARE(observed->quality,s("max"));QCOMPARE(observed->complexity,s("low"));QCOMPARE(observed->size.width()*2,observed->size.height()*3);QCOMPARE(doc->snapshot().layers.back().pixels.size(),original.size());QVERIFY(doc->undo());
        panel.findChild<QComboBox *>(s("cloud-ai-provider"))->setCurrentIndex(0);QVERIFY(quality->isHidden());QVERIFY(complexity->isHidden());panel.findChild<QComboBox *>(s("cloud-ai-provider"))->setCurrentIndex(2);QCOMPARE(model->currentData().toString(),s("gpt-image-2.6-sunburst"));QCOMPARE(quality->currentData().toString(),s("max"));panel.hide();
    }
    void localPanelUsesCapturedSelection(){
        QTemporaryDir dir;QSettings settings(dir.filePath(s("test.ini")),QSettings::IniFormat);Scheduler jobs;auto pool=std::make_shared<PagePool>();auto state=blankDocument({96,72},pool);QImage original(96,72,QImage::Format_RGBA8888);original.fill(Qt::green);state.layers.front().pixels=TiledImage::fromImage(original,pool);auto doc=std::make_shared<Document>(state);CanvasView view(doc);auto release=std::make_shared<std::atomic_bool>(false);auto calls=std::make_shared<std::atomic_int>(0);auto service=backend();service->generate=[release,calls](const CloudAiConfig &,const QByteArray &,const CloudAiRequest &request,const std::function<bool()> &cancelled){++*calls;while(!release->load()){if(cancelled())throw std::runtime_error("Cancelled");QThread::msleep(5);}if(request.regionGuidePng.isEmpty())throw std::runtime_error("Missing selection guide");QImage result(request.inputSize,QImage::Format_RGBA8888);result.fill(Qt::blue);QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);result.save(&buffer,"PNG");return bytes;};
        CloudAiPanel panel(&settings,&jobs,pool,nullptr,service);panel.refreshTarget(&view);panel.findChild<QComboBox *>(s("cloud-ai-mode"))->setCurrentIndex(2);auto *generate=panel.findChild<QPushButton *>(s("cloud-ai-generate"));QVERIFY(!generate->isEnabled());QCOMPARE(calls->load(),0);doc->selectPixels(Selection(20,20,12,10));panel.refreshTarget(&view);start(panel);doc->selectPixels(Selection(60,50,8,8));release->store(true);QTRY_COMPARE_WITH_TIMEOUT(doc->snapshot().layers.size(),size_t(2),5000);QCOMPARE(calls->load(),1);const auto &result=doc->snapshot().layers.back();QCOMPARE(result.pixels.size(),original.size());QCOMPARE(result.pixels.pixel(22,22),QColor(Qt::blue));QCOMPARE(result.pixels.pixel(62,52),QColor(Qt::green));QCOMPARE(layerTransform(result.properties),layerTransform(state.layers.front().properties));QVERIFY(doc->undo());QCOMPARE(doc->snapshot().layers.size(),size_t(1));QVERIFY(doc->snapshot().layers.front().pixels.sameContent(state.layers.front().pixels));
    }
    void layerGeometryUndoAndStale(){
        auto pool=std::make_shared<PagePool>();auto source=blankDocument({100,80},pool);auto &layer=source.layers.front();layer.properties[s("x")]=4.25;layer.properties[s("y")]=8.75;layer.properties[s("rotation")]=17;layer.properties[s("scale")]=1.4;layer.properties[s("scaleY")]=.8;layer.pixels.setPixel(3,3,Qt::red);const auto sourceId=layer.id();Document doc(source);QImage output(100,80,QImage::Format_RGBA8888);output.fill(Qt::blue);auto pixels=TiledImage::fromImage(output,pool);const auto id=insertCloudAiLayer(doc,source,doc.visualRevision(),sourceId,pixels);QCOMPARE(doc.snapshot().layers.size(),size_t(2));QVERIFY(!doc.snapshot().find(sourceId)->properties.value(s("visible")).toBool());QVERIFY(doc.snapshot().find(sourceId)->pixels.sameContent(source.layers.front().pixels));const auto before=layerTransform(layer.properties).map(QPointF(50,40)),after=layerTransform(doc.snapshot().find(id)->properties).map(QPointF(50,40));QVERIFY(QLineF(before,after).length()<.000001);QVERIFY(doc.undo());QCOMPARE(doc.snapshot().layers.size(),size_t(1));QVERIFY(doc.snapshot().find(sourceId)->properties.value(s("visible")).toBool());QVERIFY(doc.redo());
        Document changed(source);const auto revision=changed.visualRevision();changed.edit(s("move"),[&](Snapshot &state){state.find(sourceId)->properties[s("x")]=40;});const auto stale=insertCloudAiLayer(changed,source,revision,sourceId,pixels);QVERIFY(!changed.snapshot().find(stale)->properties.value(s("visible")).toBool());QVERIFY(changed.snapshot().find(sourceId)->properties.value(s("visible")).toBool());QCOMPARE(changed.snapshot().find(sourceId)->properties.value(s("x")).toInt(),40);QVERIFY(changed.undo());QCOMPARE(changed.snapshot().find(sourceId)->properties.value(s("x")).toInt(),40);
        QVERIFY_EXCEPTION_THROWN(decodeCloudAiImage(QByteArray("not an image"),pool),std::runtime_error);changed.begin(s("gesture"));QVERIFY_EXCEPTION_THROWN(insertCloudAiLayer(changed,source,revision,{},pixels),std::runtime_error);changed.cancel();
    }
    void panelDocumentBindingAndCancel(){
        QTemporaryDir dir;QSettings settings(dir.filePath(s("test.ini")),QSettings::IniFormat);Scheduler jobs;auto pool=std::make_shared<PagePool>();auto a=std::make_shared<Document>(blankDocument({64,64},pool)),b=std::make_shared<Document>(blankDocument({64,64},pool));CanvasView first(a),second(b);auto release=std::make_shared<std::atomic_bool>(false);CloudAiPanel panel(&settings,&jobs,pool,nullptr,backend(release));panel.refreshTarget(&first);start(panel);panel.refreshTarget(&second);release->store(true);QTRY_COMPARE_WITH_TIMEOUT(a->snapshot().layers.size(),size_t(2),5000);QCOMPARE(b->snapshot().layers.size(),size_t(1));QVERIFY(a->undo());
        release->store(false);panel.refreshTarget(&first);start(panel);panel.findChild<QPushButton *>(s("cloud-ai-cancel"))->click();release->store(true);QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,5000);QCOMPARE(a->snapshot().layers.size(),size_t(1));
        release->store(false);start(panel);auto *edit=panel.findChild<QPlainTextEdit *>(s("cloud-ai-prompt"));QVERIFY(!edit->isEnabled());a->begin(s("drag"));release->store(true);QTRY_VERIFY_WITH_TIMEOUT(panel.findChild<QLabel *>(s("cloud-ai-status"))->text().contains(QStringLiteral("等待当前画布操作")),5000);QCOMPARE(a->snapshot().layers.size(),size_t(1));a->cancel();QTRY_COMPARE_WITH_TIMEOUT(a->snapshot().layers.size(),size_t(2),5000);
    }
    void closedDocumentAndShutdown(){
        QTemporaryDir dir;QSettings settings(dir.filePath(s("test.ini")),QSettings::IniFormat);Scheduler jobs;auto pool=std::make_shared<PagePool>();auto doc=std::make_shared<Document>(blankDocument({64,64},pool));auto *view=new CanvasView(doc);auto release=std::make_shared<std::atomic_bool>(false);CloudAiPanel panel(&settings,&jobs,pool,nullptr,backend(release));panel.refreshTarget(view);start(panel);delete view;release->store(true);QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,5000);QCOMPARE(doc->snapshot().layers.size(),size_t(1));QVERIFY(!panel.findChild<QPushButton *>(s("cloud-ai-generate"))->isEnabled());
        CanvasView next(doc);panel.refreshTarget(&next);TiledImage recovered;panel.openResult=[&](TiledImage result){recovered=result;};for(auto *button:panel.findChildren<QPushButton *>())if(button->text().contains(QStringLiteral("作为新工程")))button->click();QVERIFY(!recovered.isNull());release->store(false);start(panel);panel.shutdown();release->store(true);QTRY_COMPARE_WITH_TIMEOUT(jobs.pending(),0,5000);QCOMPARE(doc->snapshot().layers.size(),size_t(1));
    }
    void verticalPanelAndSettings(){
        QTemporaryDir dir;QSettings settings(dir.filePath(s("test.ini")),QSettings::IniFormat);Scheduler jobs;auto pool=std::make_shared<PagePool>();CanvasView view(std::make_shared<Document>(blankDocument({640,480},pool)));CloudAiPanel panel(&settings,&jobs,pool,nullptr,backend());panel.refreshTarget(&view);panel.setStyleSheet(editorWorkspaceStyle());panel.resize(320,690);panel.show();QTest::qWait(60);auto *provider=panel.findChild<QComboBox *>(s("cloud-ai-provider"));auto *mode=panel.findChild<QComboBox *>(s("cloud-ai-mode"));auto *prompt=panel.findChild<QPlainTextEdit *>(s("cloud-ai-prompt"));auto *button=panel.findChild<QPushButton *>(s("cloud-ai-generate"));QVERIFY(provider->geometry().bottom()<mode->y());QVERIFY(mode->geometry().bottom()<prompt->y());QVERIFY(prompt->geometry().bottom()<button->y());capture(panel,s("ai-panel"));AiServiceSettings services(&settings);services.setStyleSheet(editorDialogStyle());services.resize(560,430);services.show();for(const auto &id:{s("ark"),s("hunyuan"),s("openai")}){auto *key=services.findChild<QLineEdit *>(id+s("-ai-key"));QVERIFY(key);QCOMPARE(key->echoMode(),QLineEdit::Password);QVERIFY(key->text().isEmpty());}capture(services,s("ai-settings"));
    }
    void workspaceDockIntegration(){
        QTemporaryDir dir;MainWindow window(nullptr,dir.path());window.addDocument(blankDocument({640,480},std::make_shared<PagePool>()),false);window.resize(1280,800);window.show();auto *workspace=window.findChild<PanelWorkspace *>();QVERIFY(workspace);auto *dock=workspace->findDockWidget(s("cloud-ai-dock"));QVERIFY(dock);workspace->showPanel(s("cloud-ai-dock"));QTest::qWait(100);QVERIFY(dock->widget()->findChild<QPushButton *>(s("cloud-ai-generate")));capture(window,s("ai-workspace"));window.hide();
    }
    void legacyLayoutRestoresAiPanel(){
        const auto path=qEnvironmentVariable("COMPOSITOR_LEGACY_LAYOUT_PROFILE");if(path.isEmpty())QSKIP("Requires a pre-AI workspace settings fixture");
        QSettings original(path,QSettings::IniFormat);const auto layout=original.value(s("panels/v1/layout")).toByteArray();QVERIFY(!layout.isEmpty());
        QTemporaryDir dir;{QSettings isolated(dir.filePath(s("native-settings.ini")),QSettings::IniFormat);isolated.setValue(s("panels/v1/layout"),layout);isolated.sync();}
        MainWindow window(nullptr,dir.path());window.show();auto *workspace=window.findChild<PanelWorkspace *>();QVERIFY(workspace);auto *dock=workspace->findDockWidget(s("cloud-ai-dock"));QVERIFY(dock);QVERIFY(dock->dockAreaWidget());QVERIFY(dock->isAutoHide());
        window.addDocument(blankDocument({640,480},std::make_shared<PagePool>()),false);QVERIFY(workspace->restoreLayout(layout));QVERIFY(dock->dockAreaWidget());workspace->showPanel(s("cloud-ai-dock"));QVERIFY(!dock->isClosed());QTest::qWait(100);window.hide();
    }
    void preferencesShortcutAndCancel(){
        QTemporaryDir dir;MainWindow window(nullptr,dir.path());window.addDocument(blankDocument({640,480},std::make_shared<PagePool>()),false);window.resize(1280,800);window.show();auto *button=window.findChild<QPushButton *>(s("cloud-ai-settings"));QVERIFY(button);bool inspected=false;
        QTimer::singleShot(50,&window,[&]{auto *dialog=window.findChild<QDialog *>(s("preferences-dialog"));QVERIFY(dialog);auto *services=dialog->findChild<QWidget *>(s("ai-service-settings"));QVERIFY(services);auto *key=dialog->findChild<QLineEdit *>(s("ark-ai-key"));QVERIFY(key);QVERIFY(key->isVisible());QCOMPARE(key->echoMode(),QLineEdit::Password);key->setText(s("cancelled-synthetic-key"));capture(*dialog,s("preferences-ai-tab"));inspected=true;dialog->reject();});button->click();QVERIFY(inspected);QSettings settings(dir.filePath(s("native-settings.ini")),QSettings::IniFormat);QVERIFY(!settings.allKeys().contains(s("cloudAi/ark/endpoint")));
        QTimer::singleShot(50,&window,[&]{auto *dialog=window.findChild<QDialog *>(s("preferences-dialog"));QVERIFY(dialog);dialog->findChild<QLineEdit *>(s("ark-ai-model"))->setText(s("doubao-seedream-5-0-260128"));dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();});button->click();settings.sync();QCOMPARE(loadCloudAiConfig(settings,s("ark")).model,s("doubao-seedream-5-0-260128"));for(const auto &name:settings.allKeys())if(name.startsWith(s("cloudAi/")))QVERIFY(!name.contains(s("key"),Qt::CaseInsensitive));window.hide();
    }
    void bearerRedactionAndCredentialValidation(){
        MockServer server;QVERIFY(server.isListening());auto config=defaultCloudAiConfig(s("ark"));config.endpoint=server.base();
        server.response=[](const QByteArray &){return MockServer::ok(QJsonDocument(QJsonObject{{s("error"),QJsonObject{{s("code"),s("Unauthorized")},{s("message"),s("Rejected bearer lowerSecretToken123 and BeArEr mixedSecretToken456 and BEARER upperSecretToken789")}}}}).toJson(),401);};
        try{generateCloudAi(config,QByteArray("valid-test-key"),{QStringLiteral("测试"),{2048,2048},{},{}},{},true);QFAIL("Expected 401 failure");}
        catch(const CloudAiServiceError &error){
            QVERIFY(error.failure.summary.contains(s("401")));
            QVERIFY(!error.failure.detail.contains(s("lowerSecretToken123")));
            QVERIFY(!error.failure.detail.contains(s("mixedSecretToken456")));
            QVERIFY(!error.failure.detail.contains(s("upperSecretToken789")));
        }
        QCOMPARE(server.requests.size(),1);
        const auto target=cloudAiCredentialTarget(s("isolated-validation-profile"),config);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,writeCloudAiCredential(target,QByteArray()));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,writeCloudAiCredential(target,QByteArray(2561,'a')));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,writeCloudAiCredential(target,QByteArray("bad\nkey")));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,writeCloudAiCredential(target,QByteArray("bad\rkey")));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,writeCloudAiCredential(target,QByteArray("bad key")));
        QTemporaryDir dir;QSettings settings(dir.filePath(s("ai-validation.ini")),QSettings::IniFormat);
        AiServiceSettings ui(&settings);auto *key=ui.findChild<QLineEdit *>(s("ark-ai-key"));QVERIFY(key);
        QCOMPARE(key->maxLength(),2560);
        key->setText(s("invalid key with spaces"));
        bool warned=false;QTimer::singleShot(0,&ui,[&]{if(auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())){warned=true;box->accept();}});
        QVERIFY(!ui.save());QVERIFY(warned);
        QVERIFY(!settings.allKeys().contains(s("cloudAi/ark/endpoint")));
    }
    void networkWaitReleasesSchedulerBudget(){
        // Hold real loopback HTTP response open and verify Scheduler has 0 bytes reserved
        // and runs a concurrent 384 MiB job immediately while waiting on the provider.
        QTcpServer server;QVERIFY(server.listen(QHostAddress::LocalHost,0));
        QList<QPointer<QTcpSocket>> held;
        QObject::connect(&server,&QTcpServer::newConnection,&server,[&]{
            while(server.hasPendingConnections()){
                auto *socket=server.nextPendingConnection();auto buf=std::make_shared<QByteArray>();
                QObject::connect(socket,&QTcpSocket::readyRead,socket,[&,socket,buf]{
                    *buf+=socket->readAll();const auto split=buf->indexOf("\r\n\r\n");if(split<0)return;
                    int length=0;for(const auto &line:buf->left(split).split('\n'))if(line.toLower().startsWith("content-length:"))length=line.mid(15).trimmed().toInt();
                    if(buf->size()<split+4+length||socket->property("held").toBool())return;
                    socket->setProperty("held",true);held.append(socket);
                });
                QObject::connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
            }
        });
        QTemporaryDir dir;QSettings settings(dir.filePath(s("decouple.ini")),QSettings::IniFormat);
        Scheduler jobs(nullptr,1,512LL*1024*1024);auto pool=std::make_shared<PagePool>();
        auto doc=std::make_shared<Document>(blankDocument({64,64},pool));CanvasView view(doc);
        auto service=std::make_shared<CloudAiBackend>();
        service->credential=[](const QString &){return QByteArray("synthetic-test-key");};
        const QString endpoint=s("http://127.0.0.1:")+QString::number(server.serverPort());
        service->generate=[endpoint](CloudAiConfig config,const QByteArray &key,const CloudAiRequest &req,const std::function<bool()> &cancelled){
            config.endpoint=endpoint;return generateCloudAi(config,key,req,cancelled,true);
        };
        CloudAiPanel panel(&settings,&jobs,pool,nullptr,service);panel.refreshTarget(&view);
        start(panel);
        QTRY_COMPARE_WITH_TIMEOUT(held.size(),1,5000);
        QVERIFY(panel.busy());
        QCOMPARE(jobs.pending(),0);
        QCOMPARE(jobs.reserved(),qint64(0));
        // A 384 MiB job on the single-worker 512 MiB Scheduler must complete immediately while HTTP waits.
        bool concurrentDone=false;
        jobs.submit(s("other"),s("Concurrent heavy work"),384LL*1024*1024,[](const Scheduler::Cancellation &)->QVariant{return 7;},[&](const Scheduler::Result &r){QVERIFY(!r.cancelled&&r.error.isEmpty());concurrentDone=r.value.toInt()==7;});
        QTRY_VERIFY_WITH_TIMEOUT(concurrentDone,5000);
        QVERIFY(panel.busy());QCOMPARE(jobs.reserved(),qint64(0));
        // Release the HTTP response -> Stage 3 decodes and inserts the layer cleanly.
        const auto body=QJsonDocument(QJsonObject{{s("data"),QJsonArray{QJsonObject{{s("b64_json"),QString::fromLatin1(png().toBase64())}}}}}).toJson();
        QVERIFY(held[0]);held[0]->write(MockServer::ok(body));held[0]->disconnectFromHost();
        QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,5000);
        QCOMPARE(jobs.reserved(),qint64(0));QCOMPARE(doc->snapshot().layers.size(),size_t(2));
        QVERIFY(doc->undo());QCOMPARE(doc->snapshot().layers.size(),size_t(1));
        // Cancelling during Stage 2 network wait aborts promptly without inserting a layer.
        start(panel);
        QTRY_COMPARE_WITH_TIMEOUT(held.size(),2,5000);
        QVERIFY(panel.busy());QCOMPARE(jobs.reserved(),qint64(0));
        QElapsedTimer cancelTimer;cancelTimer.start();
        panel.findChild<QPushButton *>(s("cloud-ai-cancel"))->click();
        QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,3000);
        QVERIFY(cancelTimer.elapsed()<2000);
        QCOMPARE(jobs.reserved(),qint64(0));QCOMPARE(doc->snapshot().layers.size(),size_t(1));QVERIFY(!doc->dirty());
    }
    void outpaintPreservesOriginalPixelsAndExpandsCanvas(){
        auto pool=std::make_shared<PagePool>();
        auto state=blankDocument({64,48},pool);
        QImage original(64,48,QImage::Format_RGBA8888);
        for(int y=0;y<48;++y)for(int x=0;x<64;++x)original.setPixelColor(x,y,QColor((x*3+y)%256,(x+y*5)%256,(x*7+y*2)%256,(x+y)%4?255:140));
        state.layers.front().pixels=TiledImage::fromImage(original,pool);
        const auto &layer=state.layers.front();
        // Validation guards: zero, negative, >2048, and >16MP rejected without downsampling.
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiOutpaintSize(layer,{0,0,0,0}));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiOutpaintSize(layer,{-4,0,0,0}));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiOutpaintSize(layer,{2049,0,0,0}));
        Layer huge{baseLayer(s("raster"),s("huge")),TiledImage(4096,4096,pool),{}};
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiOutpaintSize(huge,{16,0,0,0}));
        // 1. Four-side expansion with canvas sync + byte-exact interior preservation + single undo.
        const CloudAiOutpaintMargins m4{16,12,20,8};
        const auto edit4=prepareCloudAiOutpaint(QStringLiteral("延续背景风景"),{1024,1024},layer,m4);
        QCOMPARE(edit4.expandedSize,QSize(100,68));
        QVERIFY(!edit4.request.png.isEmpty()&&!edit4.request.regionGuidePng.isEmpty());
        const QImage guide=QImage::fromData(edit4.request.regionGuidePng,"PNG");
        QCOMPARE(guide.size(),edit4.paddedSize);
        QCOMPARE(qRed(guide.pixel(edit4.contentRect.x()+2,edit4.contentRect.y()+2)),255);
        QCOMPARE(qRed(guide.pixel(edit4.contentRect.x()+m4.left+2,edit4.contentRect.y()+m4.top+2)),0);
        QImage generated(edit4.paddedSize,QImage::Format_RGBA8888);generated.fill(QColor(25,180,90,255));
        const auto out4=completeCloudAiOutpaint(layer,edit4,TiledImage::fromImage(generated,pool));
        QCOMPARE(out4.size(),QSize(100,68));
        QCOMPARE(out4.region(QRect(m4.left,m4.top,64,48)),original);
        QCOMPARE(out4.pixel(2,2),QColor(25,180,90,255));
        QCOMPARE(out4.pixel(98,66),QColor(25,180,90,255));
        Document doc(state);
        const auto id4=insertCloudAiOutpaintLayer(doc,state,doc.visualRevision(),layer.id(),out4,m4,true);
        QCOMPARE(doc.snapshot().size(),QSize(100,68));
        QCOMPARE(doc.snapshot().layers.size(),size_t(2));
        QCOMPARE(doc.snapshot().find(id4)->properties.value(s("x")).toDouble(),0.);
        QCOMPARE(doc.snapshot().find(id4)->properties.value(s("y")).toDouble(),0.);
        QCOMPARE(doc.snapshot().find(layer.id())->properties.value(s("x")).toDouble(),16.);
        QCOMPARE(doc.snapshot().find(layer.id())->properties.value(s("y")).toDouble(),12.);
        QVERIFY(!doc.snapshot().find(layer.id())->properties.value(s("visible")).toBool());
        QVERIFY(doc.undo());
        QCOMPARE(doc.snapshot().size(),QSize(64,48));
        QCOMPARE(doc.snapshot().layers.size(),size_t(1));
        QCOMPARE(doc.snapshot().find(layer.id())->properties.value(s("x")).toDouble(),0.);
        QCOMPARE(doc.snapshot().find(layer.id())->properties.value(s("y")).toDouble(),0.);
        QVERIFY(doc.snapshot().find(layer.id())->properties.value(s("visible")).toBool());
        // 2. Single-side expansion without canvas expansion on a transformed layer preserves exact world alignment.
        auto rotatedState=state;auto &rotLayer=rotatedState.layers.front();
        rotLayer.properties[s("x")]=10.5;rotLayer.properties[s("y")]=5.25;rotLayer.properties[s("rotation")]=20.;rotLayer.properties[s("scale")]=1.2;
        const CloudAiOutpaintMargins m1{0,0,32,0};
        const auto edit1=prepareCloudAiOutpaint(QStringLiteral("向右延展"),{1024,1024},rotLayer,m1);
        QImage gen1(edit1.paddedSize,QImage::Format_RGBA8888);gen1.fill(QColor(80,60,210,255));
        const auto out1=completeCloudAiOutpaint(rotLayer,edit1,TiledImage::fromImage(gen1,pool));
        QCOMPARE(out1.size(),QSize(96,48));QCOMPARE(out1.region(QRect(0,0,64,48)),original);
        Document rotDoc(rotatedState);
        const auto id1=insertCloudAiOutpaintLayer(rotDoc,rotatedState,rotDoc.visualRevision(),rotLayer.id(),out1,m1,false);
        QCOMPARE(rotDoc.snapshot().size(),QSize(64,48));
        const auto oldWorld=layerTransform(rotLayer.properties).map(QPointF(10,10));
        const auto newWorld=layerTransform(rotDoc.snapshot().find(id1)->properties).map(QPointF(10+m1.left,10+m1.top));
        QVERIFY(QLineF(oldWorld,newWorld).length()<1e-6);
        QVERIFY(rotDoc.undo());QCOMPARE(rotDoc.snapshot().layers.size(),size_t(1));
        // 3. Stale document outpaint inserts hidden without mutating canvas size.
        Document staleDoc(state);const auto rev=staleDoc.visualRevision();
        staleDoc.edit(s("move"),[&](Snapshot &st){st.find(layer.id())->properties[s("x")]=5.;});
        const auto staleId=insertCloudAiOutpaintLayer(staleDoc,state,rev,layer.id(),out4,m4,true);
        QCOMPARE(staleDoc.snapshot().size(),QSize(64,48));
        QVERIFY(!staleDoc.snapshot().find(staleId)->properties.value(s("visible")).toBool());
        QVERIFY(staleDoc.snapshot().find(layer.id())->properties.value(s("visible")).toBool());
        // 4. Panel UI end-to-end integration for Outpainting mode.
        QTemporaryDir dir;QSettings settings(dir.filePath(s("outpaint.ini")),QSettings::IniFormat);
        Scheduler jobs;auto uiDoc=std::make_shared<Document>(state);CanvasView view(uiDoc);
        auto service=backend();
        service->generate=[](const CloudAiConfig &,const QByteArray &,const CloudAiRequest &req,const std::function<bool()> &){
            if(req.regionGuidePng.isEmpty())throw std::runtime_error("Missing outpaint guide");
            QImage res(req.inputSize,QImage::Format_RGBA8888);res.fill(QColor(210,130,40,255));
            QByteArray bytes;QBuffer buf(&bytes);buf.open(QIODevice::WriteOnly);res.save(&buf,"PNG");return bytes;
        };
        CloudAiPanel panel(&settings,&jobs,pool,nullptr,service);panel.refreshTarget(&view);
        auto *mode=panel.findChild<QComboBox *>(s("cloud-ai-mode"));QCOMPARE(mode->count(),4);
        auto *box=panel.findChild<QWidget *>(s("cloud-ai-outpaint-box"));QVERIFY(box&&box->isHidden());
        mode->setCurrentIndex(3);QVERIFY(!box->isHidden());
        auto *left=panel.findChild<QSpinBox *>(s("cloud-ai-outpaint-left"));
        auto *top=panel.findChild<QSpinBox *>(s("cloud-ai-outpaint-top"));
        auto *right=panel.findChild<QSpinBox *>(s("cloud-ai-outpaint-right"));
        auto *bottom=panel.findChild<QSpinBox *>(s("cloud-ai-outpaint-bottom"));
        auto *expand=panel.findChild<QCheckBox *>(s("cloud-ai-outpaint-expand-canvas"));
        QVERIFY(left&&top&&right&&bottom&&expand);
        left->setValue(0);top->setValue(0);right->setValue(0);bottom->setValue(0);
        QVERIFY(!panel.findChild<QPushButton *>(s("cloud-ai-generate"))->isEnabled());
        left->setValue(16);top->setValue(8);right->setValue(16);bottom->setValue(8);expand->setChecked(true);
        QVERIFY(panel.findChild<QPushButton *>(s("cloud-ai-generate"))->isEnabled());
        start(panel);
        QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,5000);
        QCOMPARE(uiDoc->snapshot().size(),QSize(96,64));
        QCOMPARE(uiDoc->snapshot().layers.size(),size_t(2));
        QCOMPARE(uiDoc->snapshot().layers.back().pixels.region(QRect(16,8,64,48)),original);
        QCOMPARE(uiDoc->snapshot().layers.back().pixels.pixel(2,2),QColor(210,130,40,255));
        QVERIFY(uiDoc->undo());QCOMPARE(uiDoc->snapshot().size(),QSize(64,48));QCOMPARE(uiDoc->snapshot().layers.size(),size_t(1));
    }
    void providerContractsAndPromptHistory(){
        // 1. Ark Seedream 5.0 Lite HTTP 400 detailed redacted error contract (code + param + request_id).
        MockServer server;QVERIFY(server.isListening());
        const QByteArray key("ark-secret-demo-key-999");const QString prompt=QStringLiteral("私密提示词绝不能出现在报错里");
        server.response=[&](const QByteArray &req){
            if(req.startsWith("GET /img"))return MockServer::ok(png());
            if(req.startsWith("POST /images/generations")&&req.contains("doubao-seedream"))return MockServer::ok(QJsonDocument(QJsonObject{{s("request_id"),s("req-ark-400-abc")},{s("error"),QJsonObject{{s("code"),s("InvalidParameter")},{s("type"),s("BadRequest")},{s("param"),s("output_format")},{s("message"),s("Unsupported output_format for ")+prompt+s(" Bearer ")+QString::fromLatin1(key)+s(" https://internal.example/secret.png")}}}}).toJson(),400);
            if(req.startsWith("POST /wand/hunyuan-image/v3-generation"))return MockServer::ok(QJsonDocument(QJsonObject{{s("Response"),QJsonObject{{s("RequestId"),s("req-hy-v3-777")},{s("Error"),QJsonObject{{s("Code"),s("FailedOperation.ImageAuditFailed")},{s("Message"),s("Audit rejected ")+prompt}}}}}}).toJson(),200);
            if(req.startsWith("POST /wand/hunyuan-image/v35-generation"))return MockServer::ok(QJsonDocument(QJsonObject{{s("choices"),QJsonArray{QJsonObject{{s("message"),QJsonObject{{s("image"),QJsonObject{{s("url"),server.base()+s("/img")}}}}}}}}}).toJson(),200);
            return MockServer::ok(QJsonDocument(QJsonObject{{s("error"),QJsonObject{{s("code"),s("invalid_value")},{s("type"),s("invalid_request_error")},{s("param"),s("background")},{s("message"),s("Invalid background value")}}}}).toJson(),400);
        };
        auto ark=defaultCloudAiConfig(s("ark"));ark.endpoint=server.base();
        try{generateCloudAi(ark,key,{prompt,{2048,2048},{},{}},{},true);QFAIL("Expected Ark 400");}
        catch(const CloudAiServiceError &e){
            QVERIFY(e.failure.summary.contains(s("400"))&&e.failure.summary.contains(s("InvalidParameter")));
            QVERIFY(e.failure.detail.contains(s("param=output_format")));
            QVERIFY(e.failure.detail.contains(s("request_id=req-ark-400-abc")));
            QVERIFY(!e.failure.detail.contains(prompt));
            QVERIFY(!e.failure.detail.contains(QString::fromLatin1(key)));
            QVERIFY(!e.failure.detail.contains(s("internal.example")));
        }
        // 2. Tencent Hunyuan v3 HTTP 200 embedded Response.Error + v3.5 message.image.url fallback.
        auto hy=defaultCloudAiConfig(s("hunyuan"));hy.endpoint=server.base();hy.model=s("hy-image-v3");
        try{generateCloudAi(hy,key,{prompt,{1024,1024},{},{}},{},true);QFAIL("Expected Hunyuan business error");}
        catch(const CloudAiServiceError &e){
            QVERIFY(e.failure.summary.contains(s("FailedOperation.ImageAuditFailed")));
            QVERIFY(e.failure.detail.contains(s("request_id=req-hy-v3-777")));
            QVERIFY(!e.failure.detail.contains(prompt));
        }
        hy.model=s("hy-image-v3.5-preview");
        QCOMPARE(generateCloudAi(hy,key,{prompt,{2048,2048},{},{}},{},true),png());
        // 3. OpenAI error param/type contract.
        auto openai=defaultCloudAiConfig(s("openai"));openai.endpoint=server.base();openai.model=s("gpt-image-2.6-sunburst");
        try{generateCloudAi(openai,key,{prompt,{1024,1024},{},{},{},s("high"),s("medium"),s("transparent")},{},true);QFAIL("Expected OpenAI 400");}
        catch(const CloudAiServiceError &e){
            QVERIFY(e.failure.summary.contains(s("invalid_value")));
            QVERIFY(e.failure.detail.contains(s("param=background")));
            QVERIFY(e.failure.detail.contains(s("type=invalid_request_error")));
        }
        // 4. Prompt history: max 10 unique newest-first, persisted in QSettings (text only), retained on failure/cancel.
        QTemporaryDir dir;QSettings settings(dir.filePath(s("history.ini")),QSettings::IniFormat);
        Scheduler jobs;auto pool=std::make_shared<PagePool>();
        auto doc=std::make_shared<Document>(blankDocument({64,64},pool));CanvasView view(doc);
        auto failFlag=std::make_shared<std::atomic_bool>(false);
        auto release=std::make_shared<std::atomic_bool>(true);
        auto service=backend();
        service->generate=[failFlag,release](const CloudAiConfig &,const QByteArray &,const CloudAiRequest &,const std::function<bool()> &cancelled){
            while(!release->load()){if(cancelled())throw std::runtime_error("Cancelled");QThread::msleep(5);}
            if(failFlag->load())throw CloudAiServiceError({QStringLiteral("请求失败（HTTP 400）"),QStringLiteral("模拟参数错误")});
            return png();
        };
        {
            CloudAiPanel panel(&settings,&jobs,pool,nullptr,service);panel.refreshTarget(&view);
            auto *history=panel.findChild<QComboBox *>(s("cloud-ai-prompt-history"));
            auto *edit=panel.findChild<QPlainTextEdit *>(s("cloud-ai-prompt"));
            auto *go=panel.findChild<QPushButton *>(s("cloud-ai-generate"));
            QVERIFY(history&&edit&&go);QVERIFY(!history->isEnabled());
            for(int i=1;i<=12;++i){
                edit->setPlainText(QStringLiteral("历史提示词 #%1").arg(i));
                go->click();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,5000);
            }
            // Repeat an older prompt (#5) -> moves to top without duplicating.
            edit->setPlainText(QStringLiteral("历史提示词 #5"));go->click();
            QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,5000);
            const auto stored=settings.value(s("cloudAi/promptHistory")).toStringList();
            QCOMPARE(stored.size(),10);
            QCOMPARE(stored[0],QStringLiteral("历史提示词 #5"));
            QCOMPARE(stored[1],QStringLiteral("历史提示词 #12"));
            QCOMPARE(stored.count(QStringLiteral("历史提示词 #5")),1);
            QVERIFY(!stored.contains(QStringLiteral("历史提示词 #1")));
            QVERIFY(!stored.contains(QStringLiteral("历史提示词 #2")));
            QCOMPARE(history->count(),11);QVERIFY(history->isEnabled());
            // Selecting from history fills prompt and resets dropdown to index 0.
            emit history->activated(2);
            QCOMPARE(edit->toPlainText(),QStringLiteral("历史提示词 #12"));
            QCOMPARE(history->currentIndex(),0);
            // Failure preserves current prompt and provider/model options.
            failFlag->store(true);
            edit->setPlainText(QStringLiteral("失败后必须保留此提示词"));
            go->click();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,5000);
            QCOMPARE(edit->toPlainText(),QStringLiteral("失败后必须保留此提示词"));
            // Cancellation preserves current prompt.
            failFlag->store(false);release->store(false);
            edit->setPlainText(QStringLiteral("取消后也必须保留此提示词"));
            go->click();panel.findChild<QPushButton *>(s("cloud-ai-cancel"))->click();
            release->store(true);QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,5000);
            QCOMPARE(edit->toPlainText(),QStringLiteral("取消后也必须保留此提示词"));
        }
        // Fresh panel restores saved history from QSettings.
        CloudAiPanel reopened(&settings,&jobs,pool,nullptr,service);
        auto *reopenedHistory=reopened.findChild<QComboBox *>(s("cloud-ai-prompt-history"));
        QVERIFY(reopenedHistory&&reopenedHistory->isEnabled());
        QCOMPARE(reopenedHistory->count(),11);
        QCOMPARE(reopenedHistory->itemData(1).toString(),QStringLiteral("取消后也必须保留此提示词"));
    }
    void paintRegionButtonActivatesSelectionBrushAndSubmitsRetouch(){
        QTemporaryDir dir;QSettings settings(dir.filePath(s("paint-region.ini")),QSettings::IniFormat);
        Scheduler jobs;auto pool=std::make_shared<PagePool>();
        auto state=blankDocument({120,100},pool);
        QImage original(120,100,QImage::Format_RGBA8888);original.fill(QColor(40,180,60,255));
        state.layers.front().pixels=TiledImage::fromImage(original,pool);
        auto doc=std::make_shared<Document>(state);
        CanvasView view(doc);view.resize(400,320);view.show();view.actualSize();
        view.changeTool(s("move"));
        auto calls=std::make_shared<std::atomic_int>(0);
        auto service=backend();
        service->generate=[calls](const CloudAiConfig &,const QByteArray &,const CloudAiRequest &req,const std::function<bool()> &){
            ++*calls;
            if(req.regionGuidePng.isEmpty())throw std::runtime_error("Missing painted region guide");
            QImage out(req.inputSize,QImage::Format_RGBA8888);out.fill(QColor(220,50,180,255));
            QByteArray bytes;QBuffer buf(&bytes);buf.open(QIODevice::WriteOnly);out.save(&buf,"PNG");return bytes;
        };
        CloudAiPanel panel(&settings,&jobs,pool,nullptr,service);panel.refreshTarget(&view);
        auto *mode=panel.findChild<QComboBox *>(s("cloud-ai-mode"));
        auto *paintBtn=panel.findChild<QPushButton *>(s("cloud-ai-paint-region"));
        auto *go=panel.findChild<QPushButton *>(s("cloud-ai-generate"));
        QVERIFY(mode&&paintBtn&&go);
        QVERIFY(paintBtn->isHidden());
        mode->setCurrentIndex(2); // 局部修图
        QVERIFY(!paintBtn->isHidden()&&!paintBtn->isChecked()&&!go->isEnabled());
        // Click one-click paint region button -> enters selectionBrush with red AI overlay.
        paintBtn->click();
        QVERIFY(paintBtn->isChecked()&&view.aiRegionPaintMode());
        QCOMPARE(view.tool,s("selectionBrush"));
        QCOMPARE(view.selectionMode,s("add"));
        // Paint directly on canvas to mark retouch region.
        view.selectionDiameter=28;view.selectionHardness=1.;
        const auto toScreen=[&](QPointF d){return ((d-view.documentPoint({}))*view.zoom()).toPoint();};
        const QPoint p1=toScreen({40,50}),p2=toScreen({68,50});
        QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,p1);
        QMouseEvent move(QEvent::MouseMove,p2,view.mapToGlobal(p2),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&move);
        QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,p2);
        QTRY_VERIFY_WITH_TIMEOUT(!doc->sessionSelection.isEmpty(),3000);
        panel.refreshTarget(&view);
        QVERIFY(go->isEnabled());
        // Submitting automatically exits paint mode, restores Move tool, and applies inside painted area only.
        start(panel);
        QVERIFY(!view.aiRegionPaintMode()&&!paintBtn->isChecked());
        QCOMPARE(view.tool,s("move"));
        QTRY_COMPARE_WITH_TIMEOUT(doc->snapshot().layers.size(),size_t(2),5000);
        QCOMPARE(calls->load(),1);
        const auto &result=doc->snapshot().layers.back();
        QCOMPARE(result.pixels.pixel(54,50),QColor(220,50,180,255));
        QCOMPARE(result.pixels.pixel(5,5),QColor(40,180,60,255));
        QVERIFY(doc->undo());
        QCOMPARE(doc->snapshot().layers.size(),size_t(1));
    }
    void extraReferenceExcludesMaskedPixels(){
        auto pool=std::make_shared<PagePool>();auto state=blankDocument({32,24},pool);
        QImage source(32,24,QImage::Format_RGBA8888);source.fill(QColor(180,30,40));
        auto &layer=state.layers.front();layer.pixels=TiledImage::fromImage(source,pool);
        QImage mask(32,24,QImage::Format_RGBA8888);mask.fill(Qt::black);mask.setPixelColor(12,12,Qt::white);
        layer.mask=TiledImage::fromImage(mask,pool);
        layer.properties[s("mask")]=QJsonObject{{s("x"),0},{s("y"),0},{s("scale"),1},{s("rotation"),0},{s("enabled"),true},{s("density"),1},{s("feather"),0}};
        CloudAiRequest request{QStringLiteral("test"),{2048,2048},{},{}};
        attachCloudAiExtraReferences(request,state,{state.activeId()});
        const auto decoded=QImage::fromData(request.extraReferencePngs.front(),"PNG");
        QCOMPARE(decoded.pixelColor(1,1),QColor(0,0,0,0));
        QCOMPARE(decoded.pixelColor(12,12),QColor(180,30,40));
    }
    void multiReferenceFusionPayloadsAndPanelControls(){
        // 1. Protocol & capability validation across Ark, OpenAI, and Hunyuan.
        const QByteArray baseImg=png();
        QImage refAImg(24,24,QImage::Format_RGBA8888);refAImg.fill(QColor(240,60,40,255));
        QImage refBImg(24,24,QImage::Format_RGBA8888);refBImg.fill(QColor(40,210,80,255));
        auto toPng=[](const QImage &im){QByteArray b;QBuffer buf(&b);buf.open(QIODevice::WriteOnly);im.save(&buf,"PNG");return b;};
        const QByteArray refA=toPng(refAImg),refB=toPng(refBImg);
        auto ark=defaultCloudAiConfig(s("ark"));
        auto openai=defaultCloudAiConfig(s("openai"));
        auto hy=defaultCloudAiConfig(s("hunyuan"));
        QVERIFY(cloudAiSupportsMultiReference(ark));
        QVERIFY(cloudAiSupportsMultiReference(openai));
        QVERIFY(!cloudAiSupportsMultiReference(hy));
        CloudAiRequest req{QStringLiteral("融合参考风格"),{2048,2048},baseImg,{32,24}};
        req.extraReferencePngs={refA,refB};
        const auto arkEdit=cloudAiPayload(ark,req);
        QCOMPARE(arkEdit.path,s("/images/generations"));
        QCOMPARE(arkEdit.body.value(s("image")).toArray().size(),3);
        const auto openaiEdit=cloudAiPayload(openai,req);
        QCOMPARE(openaiEdit.path,s("/images/edits"));
        QCOMPARE(openaiEdit.body.value(s("images")).toArray().size(),3);
        // Generate mode with extra refs (no base png) also sends references properly.
        CloudAiRequest genRef{QStringLiteral("参考角色生成"),{2048,2048},{},{}};
        genRef.extraReferencePngs={refA,refB};
        QCOMPARE(cloudAiPayload(ark,genRef).body.value(s("image")).toArray().size(),2);
        const auto openaiGenRef=cloudAiPayload(openai,genRef);
        QCOMPARE(openaiGenRef.path,s("/images/edits"));
        QCOMPARE(openaiGenRef.body.value(s("images")).toArray().size(),2);
        // Hunyuan rejects multi-ref explicitly (no silent drop).
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiPayload(hy,req));
        hy.model=s("hy-image-v3");req.size={1024,1024};
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiPayload(hy,req));
        // More than 2 extra refs rejected.
        req.size={2048,2048};req.extraReferencePngs={refA,refB,refA};
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,cloudAiPayload(ark,req));
        // 2. Panel UI + local MockServer end-to-end test: lists only visible non-active layers, caps at 2, sends all 3 images.
        MockServer server;QVERIFY(server.isListening());
        QJsonObject capturedBody;
        server.response=[&](const QByteArray &raw){
            const int split=raw.indexOf("\r\n\r\n");
            if(split>0)capturedBody=QJsonDocument::fromJson(raw.mid(split+4)).object();
            return MockServer::ok(QJsonDocument(QJsonObject{{s("data"),QJsonArray{QJsonObject{{s("b64_json"),QString::fromLatin1(baseImg.toBase64())}}}}}).toJson());
        };
        auto pool=std::make_shared<PagePool>();
        auto state=blankDocument({32,24},pool);
        state.layers[0].properties[s("name")]=QStringLiteral("主图");
        state.layers[0].pixels=TiledImage::fromImage(QImage::fromData(baseImg,"PNG"),pool);
        Layer lA{baseLayer(s("raster"),QStringLiteral("参考A")),TiledImage::fromImage(refAImg,pool),{}};
        Layer lB{baseLayer(s("raster"),QStringLiteral("参考B")),TiledImage::fromImage(refBImg,pool),{}};
        Layer lC{baseLayer(s("raster"),QStringLiteral("参考C")),TiledImage::fromImage(refAImg,pool),{}};
        Layer lHidden{baseLayer(s("raster"),QStringLiteral("隐藏层")),TiledImage::fromImage(refBImg,pool),{}};
        lHidden.properties[s("visible")]=false;
        const QString hiddenId=lHidden.id();
        state.layers.push_back(lA);state.layers.push_back(lB);state.layers.push_back(lC);state.layers.push_back(lHidden);
        state.properties[s("activeId")]=state.layers[0].id();state.selectedLayers={state.layers[0].id()};
        // Hidden layer must never be attached programmatically either.
        CloudAiRequest hiddenCheck{QStringLiteral("test"),{2048,2048},{},{}};
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,attachCloudAiExtraReferences(hiddenCheck,state,{hiddenId}));
        QTemporaryDir dir;QSettings settings(dir.filePath(s("multiref.ini")),QSettings::IniFormat);
        Scheduler jobs;auto doc=std::make_shared<Document>(state);CanvasView view(doc);
        auto service=std::make_shared<CloudAiBackend>();
        service->credential=[](const QString &){return QByteArray("synthetic-test-key");};
        const QString endpoint=server.base();
        service->generate=[endpoint](CloudAiConfig cfg,const QByteArray &key,const CloudAiRequest &r,const std::function<bool()> &cancelled){
            cfg.endpoint=endpoint;return generateCloudAi(cfg,key,r,cancelled,true);
        };
        CloudAiPanel panel(&settings,&jobs,pool,nullptr,service);panel.refreshTarget(&view);
        panel.findChild<QComboBox *>(s("cloud-ai-mode"))->setCurrentIndex(1); // 当前图层改图
        auto *refList=panel.findChild<QListWidget *>(s("cloud-ai-ref-layers"));
        auto *refHint=panel.findChild<QLabel *>(s("cloud-ai-ref-hint"));
        auto *scope=panel.findChild<QLabel *>(s("cloud-ai-scope"));
        QVERIFY(refList&&refHint&&scope);
        // Must list 参考A/B/C only (excludes active 主图 and 隐藏层).
        QCOMPARE(refList->count(),3);
        refList->item(0)->setCheckState(Qt::Checked);
        refList->item(1)->setCheckState(Qt::Checked);
        QVERIFY(scope->text().contains(QStringLiteral("+ 2 个参考图层")));
        // 3rd item is disabled once 2 are selected.
        QVERIFY(!refList->item(2)->flags().testFlag(Qt::ItemIsEnabled));
        start(panel);
        QTRY_VERIFY_WITH_TIMEOUT(!panel.busy()&&jobs.pending()==0,5000);
        QCOMPARE(server.requests.size(),1);
        QCOMPARE(capturedBody.value(s("image")).toArray().size(),3);
        // Switching to Hunyuan disables the reference list and shows clear Chinese explanation.
        panel.findChild<QComboBox *>(s("cloud-ai-provider"))->setCurrentIndex(1);
        QVERIFY(!refList->isEnabled());
        QVERIFY(refHint->text().contains(QStringLiteral("腾讯混元")));
    }
};
QTEST_MAIN(CloudAiTests)
#include "cloud-ai-tests.moc"
