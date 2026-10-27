#pragma once
#include <QDockWidget>
#include <QMainWindow>
#include <QTabBar>

namespace compositor {
inline void activateDock(QDockWidget *dock) {
    if (!dock) return;
    dock->show();
    dock->raise();
    auto *window = qobject_cast<QMainWindow *>(dock->parentWidget());
    if (!window || dock->isFloating()) return;
    // Selecting the dock tab also works when the widget is already at the top
    // of the child stack and QWidget::raise emits no ZOrderChange event.
    for (auto *tabs : window->findChildren<QTabBar *>(QString(), Qt::FindDirectChildrenOnly)) {
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->tabText(i) == dock->windowTitle()) {
                tabs->setCurrentIndex(i);
                return;
            }
        }
    }
}
}
