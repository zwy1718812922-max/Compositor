#include "ui/main-window.h"
#include "ui/editor-icons.h"
#include "ui-benchmark.h"
#include "version.h"
#include "persistence/project-store.h"
#include "interop/psd-store.h"
#include "render/compositor.h"
#include "platform/translations.h"
#include "platform/runtime-diagnostics.h"
#include "interop/image-export.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QFontDatabase>
#include <QStandardPaths>
#include <QSysInfo>
#include <QSaveFile>
#include <cstdio>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include "raster/pixel-budget.h"
int main(int argc, char *argv[]) {
#ifdef Q_OS_WIN
    MEMORYSTATUSEX memory{};memory.dwLength=sizeof(memory);
    if(GlobalMemoryStatusEx(&memory)){
        // Bound the entire process's image-page cache by available headroom.
        compositor::configurePixelBudget(qint64(memory.ullAvailPhys/12));
    }
#endif
    QApplication application(argc,argv);application.setWindowIcon(compositor::applicationIcon());application.setApplicationName(QStringLiteral("CompositorNative"));application.setApplicationDisplayName(QStringLiteral("Prism Photo Studio"));application.setOrganizationName(QStringLiteral("Compositor"));application.setApplicationVersion(QStringLiteral(COMPOSITOR_PRODUCT_VERSION));const auto translator=compositor::installChineseQtTranslations();
#ifdef Q_OS_WIN
    if(QGuiApplication::platformName()==QStringLiteral("offscreen")){const QDir fonts(QDir(qEnvironmentVariable("WINDIR",QStringLiteral("C:/Windows"))).filePath(QStringLiteral("Fonts")));for(const auto &file:{QStringLiteral("msyh.ttc"),QStringLiteral("segoeui.ttf"),QStringLiteral("arial.ttf")})QFontDatabase::addApplicationFont(fonts.filePath(file));application.setFont(QFont(QStringLiteral("Microsoft YaHei"),9));}
#endif
    QCommandLineParser parser;parser.setApplicationDescription(QStringLiteral("Prism Photo Studio"));parser.addHelpOption();parser.addVersionOption();parser.addOption({QStringLiteral("diagnostics"),QStringLiteral("输出运行环境与依赖诊断 JSON")});
    parser.addOption({QStringLiteral("roundtrip"),QStringLiteral("验证并另存项目"),QStringLiteral("input")});
    parser.addOption({QStringLiteral("output"),QStringLiteral("输出项目或图像"),QStringLiteral("path")});
    parser.addOption({QStringLiteral("legacy"),QStringLiteral("显式导出 v15")});
    parser.addOption({QStringLiteral("render"),QStringLiteral("渲染项目为 PNG"),QStringLiteral("input")});
    parser.addOption({QStringLiteral("no-proof"),QStringLiteral("导出未软打样的 sRGB 合成（互操作验证）")});
    parser.addOption({QStringLiteral("import-psd"),QStringLiteral("导入 PSD 并另存原生项目"),QStringLiteral("input")});
    parser.addOption({QStringLiteral("export-psd"),QStringLiteral("导出 PSD"),QStringLiteral("input")});
    parser.addOption({QStringLiteral("cmyk-profile"),QStringLiteral("无嵌入 ICC 时的源 CMYK 配置文件"),QStringLiteral("path")});
    parser.addOption({QStringLiteral("profile"),QStringLiteral("配置与恢复资料目录"),QStringLiteral("directory")});
    parser.addOption({QStringLiteral("benchmark-plan"),QStringLiteral("运行隔离的本地 UI 测量计划"),QStringLiteral("json")});
    parser.addPositionalArgument(QStringLiteral("files"),QStringLiteral("要打开的项目或图片"),QStringLiteral("[files...]"));
    parser.process(application);
    std::unique_ptr<compositor::RuntimeDiagnostics> diagnostics;
    try {
        if(parser.isSet(QStringLiteral("benchmark-plan")))return compositor::runUiBenchmark(application,parser.value(QStringLiteral("benchmark-plan")));
        const auto profileDirectory=parser.isSet(QStringLiteral("profile"))?parser.value(QStringLiteral("profile")):QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        diagnostics=std::make_unique<compositor::RuntimeDiagnostics>(profileDirectory);
        if(!diagnostics->available())std::fputs("Runtime diagnostics could not be initialized\n",stderr);
        if(parser.isSet(QStringLiteral("diagnostics"))){const auto result=QJsonDocument(QJsonObject{{QStringLiteral("name"),application.applicationDisplayName()},{QStringLiteral("version"),application.applicationVersion()},{QStringLiteral("qt"),QString::fromLatin1(qVersion())},{QStringLiteral("platform"),QGuiApplication::platformName()},{QStringLiteral("architecture"),QSysInfo::currentCpuArchitecture()},{QStringLiteral("chineseQtTranslations"),bool(translator)},{QStringLiteral("diagnosticsDirectory"),diagnostics->available()?diagnostics->directory():QString()},{QStringLiteral("defaultProfile"),QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)}}).toJson(QJsonDocument::Compact);std::printf("%s\n",result.constData());return 0;}
        if (parser.isSet(QStringLiteral("import-psd"))) {
            QByteArray profile;if(parser.isSet(QStringLiteral("cmyk-profile"))){QFile file(parser.value(QStringLiteral("cmyk-profile")));if(!file.open(QIODevice::ReadOnly)||file.size()>32LL*1024*1024)throw std::runtime_error("Cannot read source CMYK profile");profile=file.readAll();}
            const auto result=compositor::PsdStore::load(parser.value(QStringLiteral("import-psd")),std::make_shared<compositor::PagePool>(),profile);
            const auto output=parser.value(QStringLiteral("output"));if(output.isEmpty())throw std::runtime_error("--output required");compositor::ProjectStore::save(output,result.snapshot);for(const auto &warning:result.warnings)std::fprintf(stderr,"%s\n",warning.toUtf8().constData());return 0;
        }
        if (parser.isSet(QStringLiteral("roundtrip")) || parser.isSet(QStringLiteral("render"))||parser.isSet(QStringLiteral("export-psd"))) {
            auto pool = std::make_shared<compositor::PagePool>();
            const auto input = parser.value(parser.isSet(QStringLiteral("roundtrip")) ? QStringLiteral("roundtrip") : parser.isSet(QStringLiteral("export-psd"))?QStringLiteral("export-psd"):QStringLiteral("render"));
            const auto snapshot = compositor::ProjectStore::load(input,pool); const auto output = parser.value(QStringLiteral("output"));
            if (output.isEmpty()) throw std::runtime_error("--output required");
            if(parser.isSet(QStringLiteral("export-psd"))){for(const auto &warning:compositor::PsdStore::save(output,snapshot))std::fprintf(stderr,"%s\n",warning.toUtf8().constData());}
            else if (parser.isSet(QStringLiteral("roundtrip"))) compositor::ProjectStore::save(output,snapshot,parser.isSet(QStringLiteral("legacy")));
            else{QSaveFile file(output);if(!file.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot open rendered image output");compositor::writeRenderedImage(file,snapshot,QStringLiteral("png"),92,!parser.isSet(QStringLiteral("no-proof")));if(!file.commit())throw std::runtime_error("Cannot commit rendered image output");}
            return 0;
        }
        compositor::RuntimeDiagnostics::record("info","ui.start",QGuiApplication::platformName());
        compositor::MainWindow window(nullptr,profileDirectory); window.show();const auto files=parser.positionalArguments();if(!files.isEmpty())QTimer::singleShot(0,&window,[&window,files]{for(const auto &path:files)window.run([&]{window.openPath(path);});}); return application.exec();
    } catch (const std::exception &error) { compositor::RuntimeDiagnostics::record("error","application.failed",QString::fromUtf8(error.what()));std::fprintf(stderr,"%s\n",error.what()); return 1; }
}
