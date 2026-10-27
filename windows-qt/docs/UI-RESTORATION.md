# 当前任务：按旧版恢复原生界面的操作习惯

用户不接受0.12.0的UI，认为按钮和操作习惯完全不同。本轮承认原先用功能验证代替了界面/体验验收，不将此前“完整交付”当作用户认可。旧0.12.0包及全部证据保留；当前UI修复是新的未完成任务。

实现根E:/Compositor-qt，分支codex/qt-native-migration，HEAD323a21f；.gitignore修改/windows-qt未跟踪。原E:/Compositor和正式0.11.0安装不动，不安装/提交/推送。用户尽量少测试的偏好继续有效。

本轮已实际改动并编译：
- 左侧旧Tabler SVG图标、独立椭圆、前背景叠放色块和交换按钮；保留曲线/移动工具组与长按/Shift切换。
- 默认右侧上部色板/属性/蒙版标签，中部画笔，下部图层同时可见；不再将画笔/色板放左侧。新布局只在原生workspaceUiVersion2中保存，不改旧版配置。
- 菜单顺序按旧版恢复文字/选择等，重做支持Ctrl+Y和Ctrl+Shift+Z，参考线Ctrl+;。
- 图层搜索、混合模式、可输入的不透明度%、底部链接/fx/蒙版/填充调整/组/新建/删除实际连接现有原生操作。不透明度50%→undo已通过。
- 工具选项收为单行，可横向滚动；移动时显示既有变换/吸附开关；吸管99px反馈改非激活悬浮窗，不再撑高顶部。
- 首次画布适配延后到真实布局，只有镜头未被用户/脚本改变才再次fit，避免初始只占一半且不居中。

主要入口：src/ui/workspace-compatibility.cpp、editor-icons.cpp/.h/.qrc、workspace-panels.cpp、color-sampling.cpp、main-window.cpp、preferences-dialog.cpp。CMake接Qt6::Svg/AUTORCC，既有QtSvg组件无需安装；旧本地SVG复用，Tabler MIT许可已附。

当前实际通过：E:/Compositor-qt/windows-qt/validation/workspace-ui-20261027-222453，Windows Qt GUI 5例通过/0失败：familiarWorkspaceKeepsLayerActionsAndLegacyShortcuts（图标/右侧3面板可见/底部新建/CtrlZ与CtrlY/opacity实改undo）、nativeToolGroupsRememberPenCycleAndProtectDrafts、floatingCanvasKeepsPresentationShortcutsAndReleasesGpu。Release app/gui_tests编译通过；没有跑无关Core/96MP/Debug。221411与221739的截图暴露Qt拆分后面板被合为tab/隐藏的问题，现221900之后已修正并实际截图确认。222207旧工具组测试期望5项，改为椭圆独立按钮后4项+独立椭圆可见性/状态检查，未放宽其他行为或像素断言。

可运行预览：E:/Compositor-qt/windows-qt/dist/ui-restored-preview-20261027-222630；运行“运行界面预览.cmd”使用同目录PreviewProfile隔离设置，或直接运行Compositor 中文版.exe。只打了运行预览，未重打最终Setup/完整源码发行ZIP，未覆盖原candidate215028。原生依赖/当前QtSvg已部署，裁剪PATH的--diagnostics实际退出0。

真实截图：E:/Compositor-qt/windows-qt/validation/workspace-ui-20261027-222453/restored-workspace.png、restored-brush.png、restored-eyedropper.png。旧版对照C:/Compositor-qt-validation/file-open-diagnostic-20261027-192408/failure.png，旧UI定义E:/Compositor/windows/src/index.html、ui-shell.js和相关CSS；不需要重扫全仓。

仍需继续：属性面板内部的布局、文字工具选项、颜色/新建/滤镜等弹窗、真实图层缩略图与旧交互细节尚未逐项还原。需特别核对旧版自动选择等入口与实际原生行为，不能补空按钮。当前预览不声称整套界面已还原，不能再以测试数量替代用户操作习惯。
