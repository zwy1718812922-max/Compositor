#include "editor-theme.h"
#include "editor-icons.h"
#include <QWidget>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#endif

namespace compositor {
QString editorControlStyle(){
    // Shared by the workspace, dialogs and nested pickers. Keep compact hit areas.
    return QStringLiteral(R"(
QLabel,QCheckBox,QRadioButton{color:#dedede;background:transparent;}
QPushButton,QToolButton{color:#dedede;border:1px solid #707070;border-radius:5px;background:#4c4c4c;padding:2px 6px;}
QToolButton{border-color:transparent;background:transparent;padding:2px;}
QPushButton:hover,QToolButton:hover{background:#606060;border-color:#858585;}
QPushButton:pressed,QToolButton:pressed{background:#3b3b3b;}
QPushButton:checked,QToolButton:checked{background:#3c3c3c;border-color:#929292;}
QPushButton:default{background:#1479e5;border-color:#268df0;color:#ffffff;}
QPushButton:focus,QToolButton:focus{border-color:#9aafc7;}
QPushButton:disabled,QToolButton:disabled{color:#929292;border-color:#5e5e5e;background:#505050;}
QToolButton::menu-indicator{width:6px;height:6px;}
QLineEdit,QSpinBox,QDoubleSpinBox,QComboBox,QPlainTextEdit,QTextEdit{color:#eeeeee;background:#454545;border:1px solid #707070;border-radius:4px;min-height:20px;selection-background-color:#596f87;selection-color:#ffffff;}
QLineEdit{padding:0 4px;}
QSpinBox,QDoubleSpinBox{padding-left:3px;}
QLineEdit:focus,QSpinBox:focus,QDoubleSpinBox:focus,QComboBox:focus,QPlainTextEdit:focus,QTextEdit:focus{border-color:#9aafc7;}
QLineEdit:disabled,QSpinBox:disabled,QDoubleSpinBox:disabled,QComboBox:disabled{color:#939393;border-color:#606060;background:#4c4c4c;}
QSpinBox::up-button,QDoubleSpinBox::up-button{border:0;border-top-right-radius:3px;width:14px;}
QSpinBox::down-button,QDoubleSpinBox::down-button{border:0;border-bottom-right-radius:3px;width:14px;}
QComboBox{padding-left:5px;padding-right:18px;}
QComboBox::drop-down{width:17px;border:0;border-top-right-radius:4px;border-bottom-right-radius:4px;}
QComboBox::down-arrow{image:url(:/editor/icons/chevron-down.svg);width:12px;height:12px;}
QComboBox QAbstractItemView{background:#414141;color:#eeeeee;border:1px solid #757575;border-radius:5px;selection-background-color:#596779;outline:0;}
QCheckBox,QRadioButton{spacing:5px;}
QCheckBox::indicator{width:12px;height:12px;background:#454545;border:1px solid #939393;border-radius:3px;}
QCheckBox::indicator:checked{background:#dddddd;border-color:#dddddd;image:url(:/editor/icons/check.svg);}
QCheckBox::indicator:indeterminate{background:#909090;}
QRadioButton::indicator{width:12px;height:12px;border-radius:7px;border:1px solid #939393;background:#454545;}
QRadioButton::indicator:checked{image:url(:/editor/icons/radio-dot.svg);}
QCheckBox::indicator:disabled,QRadioButton::indicator:disabled{border-color:#666666;background:#505050;}
QMenu{color:#eeeeee;background:#414141;border:1px solid #717171;border-radius:6px;padding:4px;}
QMenu::item{padding:5px 22px;border-radius:4px;}
QMenu::item:selected{background:#596779;}
QMenu::item:disabled{color:#909090;}
QMenu::separator{height:1px;background:#606060;margin:4px 8px;}
QToolTip{color:#eeeeee;background:#373737;border:1px solid #808080;border-radius:4px;padding:5px;}
QTabWidget::pane{border:1px solid #3b3b3b;border-radius:6px;}
QTabBar::tab{color:#dedede;background:#414141;border:1px solid #3a3a3a;border-top-left-radius:5px;border-top-right-radius:5px;padding:3px 9px;margin-right:1px;}
QTabBar::tab:selected{background:#535353;border-top-color:#8c8c8c;border-bottom-color:#535353;}
QTabBar::tab:hover:!selected{background:#595959;}
QListWidget,QTreeWidget,QTableWidget{background:#454545;color:#dedede;border:1px solid #646464;border-radius:6px;outline:0;selection-background-color:#596779;}
QListWidget::item,QTreeWidget::item{border-radius:4px;}
QListWidget::item:selected,QTreeWidget::item:selected{background:#596779;color:#ffffff;}
QListWidget::item:hover,QTreeWidget::item:hover{background:#595959;}
QHeaderView::section{color:#dedede;background:#494949;border:0;border-bottom:1px solid #666666;padding:4px;}
QScrollArea{border:0;border-radius:6px;background:transparent;}
QScrollBar:vertical{background:#454545;width:10px;margin:0;border-radius:5px;}
QScrollBar:horizontal{background:#454545;height:10px;margin:0;border-radius:5px;}
QScrollBar::handle{background:#757575;border:2px solid #454545;border-radius:5px;min-height:22px;min-width:22px;}
QScrollBar::handle:hover{background:#929292;}
QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0;border:0;}
QScrollBar::add-page,QScrollBar::sub-page{background:transparent;}
QSlider::groove:horizontal{height:4px;background:#393939;border-radius:2px;}
QSlider::sub-page:horizontal{background:#8c8c8c;border-radius:2px;}
QSlider::handle:horizontal{width:10px;height:10px;margin:-4px 0;background:#dddddd;border:1px solid #404040;border-radius:6px;}
QSlider::handle:horizontal:hover{background:#ffffff;}
QProgressBar{color:#eeeeee;background:#3e3e3e;border:1px solid #686868;border-radius:5px;text-align:center;min-height:16px;}
QProgressBar::chunk{background:#718398;border-radius:4px;}
)");
}
QString editorWorkspaceStyle(){
    return QStringLiteral("QMainWindow,QWidget{background:#535353;color:#dedede;font-size:13px;}")+editorControlStyle()+QStringLiteral(R"(
QMenuBar,QToolBar,QDockWidget::title{background:#494949;}
QMenuBar{spacing:3px;}
QMenuBar::item{padding:5px 8px;border-radius:3px;background:transparent;}
QMenuBar::item:selected{background:#626262;}
QToolBar{spacing:5px;border:0;border-radius:0;background:#494949;}
QToolBar#workspace-options-row{border-bottom:1px solid #383838;}
QToolBar QToolButton{border-radius:3px;padding:3px;}
QToolBar QLabel{background:transparent;}
QWidget[toolOptionGroup="true"]{background:transparent;}
QWidget#context-options-body{background:#494949;}
QPushButton#brush-soft,QPushButton#brush-hard{border:0;background:#454545;border-radius:4px;}
QPushButton#brush-soft:hover,QPushButton#brush-hard:hover{background:#5b5b5b;}
QTabBar::tab{padding:5px 12px;}
QToolBar#tools{spacing:0;background:#454545;border-right:1px solid #292929;padding:2px;}
QDockWidget{border-radius:6px;}
QDockWidget::title{padding:5px 8px;border-bottom:1px solid #353535;border-top-left-radius:4px;border-top-right-radius:4px;}
QTreeWidget{border:0;}
QTreeWidget::item{min-height:32px;border-bottom:1px solid #393939;}
QTreeWidget::indicator{width:18px;height:18px;}
QTreeWidget::indicator:checked{image:url(:/editor/icons/eye.svg);}
QTreeWidget::indicator:unchecked{image:url(:/editor/icons/eye-off.svg);}
QGroupBox{border:0;border-radius:6px;margin-top:14px;}
QGroupBox::title{subcontrol-origin:margin;}
QStatusBar{background:#494949;border-top:1px solid #383838;border-radius:5px;}
QStatusBar::item{border:0;}
)");
}
QString editorDialogStyle(){
    return editorControlStyle()+QStringLiteral(R"(
QDialog{background:#535353;color:#dedede;font-size:13px;}
QGroupBox{color:#dedede;background:transparent;border:1px solid #6b6b6b;border-radius:6px;margin-top:16px;padding:8px;}
QGroupBox::title{subcontrol-origin:margin;left:8px;}
QPushButton{padding:3px 10px;min-height:18px;}
QDialogButtonBox QPushButton{min-width:72px;min-height:20px;}
QMessageBox QPushButton,QInputDialog QPushButton{min-width:72px;min-height:20px;}
QListWidget#preferences-navigation::item,QListWidget#help-navigation::item{padding:8px 10px;margin:2px;}
QListWidget#welcome-recents::item{padding:8px;margin:2px;}
QListWidget{background:#454545;}
)");
}
void prepareEditorWindow(QWidget &widget){
    // Initialize the icon resource for standalone dialogs as well as main windows.
    editorIcon(QStringLiteral("check"));
#ifdef Q_OS_WIN
    if(!widget.isWindow())return;
    const auto handle=reinterpret_cast<HWND>(widget.winId());
    const BOOL dark=TRUE;
    DwmSetWindowAttribute(handle,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
    const DWM_WINDOW_CORNER_PREFERENCE corners=DWMWCP_ROUND;
    DwmSetWindowAttribute(handle,DWMWA_WINDOW_CORNER_PREFERENCE,&corners,sizeof(corners));
    const COLORREF caption=RGB(73,73,73),text=RGB(222,222,222);
    DwmSetWindowAttribute(handle,DWMWA_CAPTION_COLOR,&caption,sizeof(caption));
    DwmSetWindowAttribute(handle,DWMWA_TEXT_COLOR,&text,sizeof(text));
#endif
}
}
