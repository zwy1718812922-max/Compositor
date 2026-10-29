> 当前状态（2026-10-29）：应用名称统一为 Compositor，版本0.18.2，已按用户新授权替换原生版正式安装。最新交接见根目录 DEVELOPMENT_CONTEXT.md。以下内容为历史记录，其中不安装/不提交的限制已被后续授权更新。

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


以下是修复前历史交付状态：


# 原生迁移已完成本地交付（0.12.0）

2026-10-27，Asia/Shanghai。用户任务书范围内的独立C++/Qt迁移、验证和本地ZIP/Setup打包已完成。最终状态见 [交付报告](E:/Compositor-qt/windows-qt/docs/DELIVERY-0.12.0.md) 和 [验收JSON](E:/Compositor-qt/windows-qt/validation/final-acceptance-20261027.json)。历史checkpoint中的待办是对应时点记录，不是当前未完成项。

- 原生工作区：E:/Compositor-qt，分支codex/qt-native-migration，HEAD323a21f12c6d9ed63aed98323742ff3f0b857bff；.gitignore修改/windows-qt未跟踪，未提交推送。
- 产物目录：E:/Compositor-qt/windows-qt/dist/candidate-20261027-215028；便携ZIP、Setup、SHA256SUMS、DELIVERY.md、final-acceptance.json俱全；可直接运行Compositor-Native/Compositor 中文版.exe。
- 最终包隔离核验package215238通过4209文件/35PE、依赖/许可/中文翻译、原生Qt/Skia运行、旧项目往返/渲染、九MCP与拒绝未授权。150源码及EXE匹配当前Release；Debug主程序也编译通过。
- 功能矩阵所有登记项已按实际证据闭合。最后补齐LabD50/ICC CMYK、100自定义色板、画布/系统取色、异步平均吸管、颜色预览/撤销/默认值取消。最后GUI2149419过、菜单2140483过、真实屏幕/最近2136175过；不重跑无关全套。
- 核心190532的唯一AI失败已经191052定向修复并通过；原失败保留。普通/美颜138旧软件参考、PNG/PSD独立交换、真实96MP/多独立大源/资源释放/恢复等按矩阵证据复用，影响分析final-impact-20261027.json明确未改文件管线。
- 公平文件性能192648三对、12工程+12PNG/1152000000像素独立核验通过，无回归警告；P95=null。旧/新P50导入52.707/8.904s、保存49.068/11.472s、PNG81.816/12.435s。不是所有性能样本来自最终EXE。
- 本机Windows Qt DPR1/1.5和中文preedit/commit已验；真实OS候选窗/混合多屏/HDR/其他GPU没有冒称覆盖。PSD/CMYK写出等沿既有支持边界。
- 未运行正式安装器，未覆盖用户项目/正式外置AI；旧工作区818基线文件SHA逐项一致，固定回退标签/备份分支不变，正式0.11.0程序未改。

下一步仅按用户反馈处理具体问题，或在用户明确要求时安排正式安装；不要把“继续”自动理解为安装、提交或再跑全部测试。画笔升级/Krita移植仍按任务书暂缓。使用现有工具链，无需例行安装依赖。最终仓库外源码备份见本轮native-progress归档及verification.json。


最终仓库外源码备份：E:/Compositor-backups/native-progress-20261027-215651，480文件，归档SHA256 a4e895016045b90b5ded16606ff188d23a76cfe645074c479eef515549a4ade0；归档内容逐项验证通过。此后仅补记该备份指针，未改实现或发行包字节。
