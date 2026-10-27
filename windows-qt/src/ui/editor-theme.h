#pragma once
#include <QString>
class QWidget;
namespace compositor {
QString editorControlStyle();
QString editorWorkspaceStyle();
QString editorDialogStyle();
void prepareEditorWindow(QWidget &widget);
}
