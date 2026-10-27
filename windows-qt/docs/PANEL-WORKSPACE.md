# 面板与工作区（0.12.8）

默认窄边栏位于画布与右侧属性面板之间。点图标在边栏左侧独立展开，保留右侧属性／画笔／图层的位置；点击画布或其他位置保持展开，再次点击图标或收起按钮才收起。拖边栏的窄边可以切换图标与图标＋名称。

- 拖标签：移动一个面板；拖到另一组标签栏合并，横向拖动调整标签顺序。
- 拖组标题空白或左侧小握柄：移动整组；浮动组也支持拖组标题回到停靠区。
- 拖到窗口边缘或面板区域的停靠提示：左右／上下拆分；松开鼠标前显示落点预览。拖到边栏成为图标；拖到停靠区以外成为浮动窗口。
- 拖边栏右侧的独立分隔条可将右侧面板压窄；窗口放大时右栏保持宽度，新增空间留给画布。拖组之间的分隔条调整宽高；浮动窗口可从边框调整大小；独立展开的边栏面板从左边框调整宽度。
- 标题上的双箭头可将整列收起为图标；边栏顶部双箭头展开整列，保留标签组合。面板标题右键有浮动、收起、关闭选项。
- “窗口”菜单打开／关闭各面板；F5 画笔、F7 图层、F8 信息。画布获焦时 Tab 隐藏／显示面板和工具栏，Shift+Tab 只操作面板；文本输入框内仍保留正常 Tab 导航。
- 当前布局自动保存。“窗口 → 工作区”可保存命名布局、切换、重置与删除；“重置面板布局”返回默认布局。“找回屏幕外的浮动面板”处理显示器变化。
- 左侧独立圆形按钮已移除；椭圆仍在形状工具菜单、顶部形状选项及原快捷键 O 中。蓝色半透明是选中工具的高亮，不进入画布或导出文件。

## 开发记录

PanelWorkspace 使用 Qt Advanced Docking System 4.4.1 共享 DLL。原有控件转入同一管理器，面板移动／关闭／恢复不重建文档或复制编辑器。字符、段落是独立面板，调整面板调用已有的调整图层命令。

配置仍为隔离 profile/native-settings.ini。新增 panels/v1/layout 和 panels/v1/workspaces；保存标签顺序、选中项、分隔尺寸、浮动位置、边栏宽度与折叠分组。旧 layout 键保留，未更改项目文件格式。损坏布局不覆盖当前布局；不可见屏幕外的浮动窗口在布局恢复后归位。

核心实现：src/ui/panel-workspace.{h,cpp}。原有 QDockWidget 只用于现有 UI 构建阶段，随后转移内容并销毁；运行时显示面板统一用 MainWindow::showPanel。勿再添加依赖旧 QDockWidget 的运行时查找。主窗口、菜单、缩放、画布显示路径及工具操作保留。

第三方对应源码：third_party/qtads；精确版本与四处本地改动见 UPSTREAM.txt。动态库可替换，完整 LGPL 许可和声明位于 licenses。新库源码约数 MB，仅保留一份，不重复下载或拷贝成大归档。

## 验证与证据

仅构建 compositor 与 panel_workspace_tests，没有运行全仓测试、PSD 大夹具或重新安装既有依赖。定向检查覆盖面板身份、关闭／打开、浮动组合、命名工作区保存／重开、损坏状态保护、窗口归位和默认重置；拖动检查覆盖标签合并、整组浮动／重新停靠、拖入边栏、整列折叠／展开及边栏宽度。

100%：panel-workspace-final-1.txt（拖放），panel-workspace-floating-drag-before.txt 的 lifecycleAndPersistence 已通过；150%：panel-workspace-final-1.5.txt 的 lifecycleAndPersistence 已通过，panel-workspace-overlay-debug.txt 的拖放已通过。每个用例的结果独立记录；早期拖动失败日志也保留，不能写成全套均通过的日志。

拖动证据为真实 Qt 窗口的鼠标事件处理与 ADS 落点检测；最终 150% 检查直接投递 Qt 鼠标事件，并过滤同一次模拟拖动中系统光标移动产生的无按键事件。不是所有显示器／硬件的人工验收；曾尝试的 Windows SendInput 检查未通过，不将它写成通过的证据。

实际截图：validation/panel-workspace-20261028/final-1、final-1.5 与 debug；审核页 outputs/panel-workspace-20261028/index.html。运行目录沿用 run/Compositor-Native，未生成 ZIP/Setup、未覆盖正式安装或用户项目、未提交推送。

回退快照：E:/Compositor-backups/panel-docking-20261028-044857。manifest.json 列出已备份旧文件；runtime/ 保留 0.12.6 EXE 与更新前的隔离设置（若存在）。恢复旧 EXE 使用现有 Qt/Skia DLL 即可，新增 docking DLL 对旧 EXE 没有影响。原生代码仍未跟踪，禁止 git reset/clean。


0.12.8 定向验证：persistentFlyoutAndColumnResize 在 100% / 150% 均通过，右侧面板可由 520 拖窄至 290 逻辑像素，点击外部不收起，宽度保存恢复与主窗口放大均已检查。见 validation/panel-width-1.txt 和 panel-width-1.5.txt。
