#pragma once
#include <QCoreApplication>
#include <QDir>
#include <QLibraryInfo>
#include <QTranslator>
#include <memory>

namespace compositor {
inline std::unique_ptr<QTranslator> installChineseQtTranslations(){
    auto translator=std::make_unique<QTranslator>();
    for(const auto &directory:{QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("translations")),QLibraryInfo::path(QLibraryInfo::TranslationsPath)})
        if(translator->load(QStringLiteral("qtbase_zh_CN"),directory)){QCoreApplication::installTranslator(translator.get());return translator;}
    return {};
}
}
