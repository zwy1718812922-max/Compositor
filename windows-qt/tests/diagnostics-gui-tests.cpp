#include "platform/runtime-diagnostics.h"
#include "ui/main-window.h"
#include <QAction>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

class DiagnosticsGuiTests:public QObject {
    Q_OBJECT
    QUrl opened_;
public slots:
    void captureUrl(const QUrl &url){opened_=url;}
private slots:
    void diagnosticsAccessAndUiErrors(){
        QTemporaryDir profile;QVERIFY(profile.isValid());
        compositor::RuntimeDiagnostics diagnostics(profile.path());QVERIFY(diagnostics.available());
        compositor::MainWindow window(nullptr,profile.path());window.show();
        QDesktopServices::setUrlHandler(QStringLiteral("file"),this,"captureUrl");
        auto *button=window.findChild<QPushButton *>(QStringLiteral("welcome-openDiagnostics"));QVERIFY(button);QVERIFY(button->isVisible());button->click();
        QCOMPARE(opened_.toLocalFile(),QDir(profile.path()).filePath(QStringLiteral("Diagnostics")));
        QImage source(32,32,QImage::Format_ARGB32_Premultiplied);source.fill(Qt::white);const auto path=QDir(profile.path()).filePath(QStringLiteral("fixture.png"));QVERIFY(source.save(path));window.openPath(path);QTRY_VERIFY(window.canvas());
        opened_=QUrl();auto *action=window.findChild<QAction *>(QStringLiteral("openDiagnostics"));QVERIFY(action);QVERIFY(action->isEnabled());action->trigger();QVERIFY(!opened_.isEmpty());
        QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
        QTimer::singleShot(0,[]{for(auto *widget:QApplication::topLevelWidgets())if(auto *message=qobject_cast<QMessageBox *>(widget))message->accept();});
        window.run([]{throw std::runtime_error("fixture UI failure");});
        QFile log(QDir(diagnostics.directory()).filePath(QStringLiteral("run.jsonl")));QVERIFY(log.open(QIODevice::ReadOnly));const auto bytes=log.readAll();QVERIFY(bytes.contains("ui.operation_failed"));QVERIFY(bytes.contains("fixture UI failure"));
    }
};
QTEST_MAIN(DiagnosticsGuiTests)
#include "diagnostics-gui-tests.moc"
