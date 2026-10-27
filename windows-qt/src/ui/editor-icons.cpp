#include "editor-icons.h"
#include <QPainter>
#include <QSvgRenderer>
#include <QHash>
static void initializeEditorIcons(){Q_INIT_RESOURCE(editor_icons);}
namespace compositor {
QIcon applicationIcon(){static const QIcon icon=[] {initializeEditorIcons();return QIcon(QStringLiteral(":/editor/icons/application.ico"));}();return icon;}
QIcon editorIcon(const QString &name){
    static const bool initialized=[] {initializeEditorIcons();return true;}();Q_UNUSED(initialized);
    static QHash<QString,QIcon> cache;if(cache.contains(name))return cache.value(name);QSvgRenderer renderer(QStringLiteral(":/editor/icons/")+name+QStringLiteral(".svg"));if(!renderer.isValid())return {};
    QIcon icon;for(const int size:{16,18,20,22,24,27,28,32,33,36,40,44,48,54,64,66}){QPixmap pixels(size,size);pixels.fill(Qt::transparent);QPainter painter(&pixels);painter.setRenderHint(QPainter::Antialiasing);renderer.render(&painter);painter.end();icon.addPixmap(pixels);}cache.insert(name,icon);return icon;
}
}
