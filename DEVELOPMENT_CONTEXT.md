# 0.12.9 需求修复进行中 2026年10月28日

用户授权按需求检查报告修复、真实 PSD 分层和颜色验证、更新原运行目录、提交 Git。已建立源码回退点 855931e，修复内容和未完成项见 windows-qt/docs/REQUIREMENTS-FIX-STATUS.md。本轮不是整份报告全部完成，禁止对外声称全部验收。

新增工作区导入导出、缩放步进、主页缩略图、自定义形状库、图片圆角悬停；移除属性文字框。修复隐藏停靠标签内容查找、颜色历史/色板/蒙版以及小图移动与圆角热区冲突。真实 PSD 导入 36 对象/32 像素层，位移另存重开和撤销通过；3×4 原分辨率采样 RGB MAE 1.5238、最大差38，源哈希不变。GPU覆盖、语言参数、数值全字段及 PSD 高级语义仍有未完成，见上述进度说明。证据 windows-qt/validation/requirements-fixes。

以下历史记录保持供追溯。

# 最新交付：0.12.8 边栏保持展开、右侧面板压窄（2026-10-28）

用户明确要求点击其他位置时边栏展开面板不要自动缩回，并反馈右侧面板太宽、不能拖窄。本轮关闭 ADS 的 AutoHideCloseOnOutsideMouseClick（仍可再次点图标或收起按钮关闭）；保留独立向左展开方式。

原因：内置边栏占据 splitter 的大部分手柄，只留下约 2 px 可拖区；主窗口变大时右栏也按比例拉宽。PanelWorkspace 增加边栏右侧独立 8 px 的 panel-column-resize 拖动条，直接调整同一水平 splitter 的宽度；原边栏左侧的小拖动边仍只调整图标列宽度。主窗口变大时画布伸展，右栏保持宽度。首次升级将主右栏压至约 300 逻辑像素，panels/compactWidthsVersion=1 后不重复重置用户宽度；命名工作区、标签分组与关闭状态保留。

仅构建 compositor 与 panel_workspace_tests，并仅执行 persistentFlyoutAndColumnResize。100% / 150% 均 3 passed（含初始化清理）：展开后点击画布/属性仍可见、再次点图标收起、拖动 520→290、窗口放大后右栏不变、布局保存恢复宽度。证据 windows-qt/validation/panel-width-1.txt、panel-width-1.5.txt；实际截图 validation/panel-width-20261028/scale-1 和 scale-1.5。没有全量回归或重复安装。

更新同一运行目录 windows-qt/run/Compositor-Native，版本 0.12.8，EXE SHA256 ff0938d19b78bba134c2e6c8a4f126b2b12aa1e29e503e942d674962869c5099。当前用户旧版进程 PID 5840 在运行，更新时保留其运行状态，旧 exe 移至本轮备份 runtime/Compositor-0.12.7.exe；需保存工作并关闭旧窗口后从原入口启动新版，不自动终止用户进程。无压缩包、正式目录安装、用户项目覆盖、提交或推送。

回退普通文件快照 E:/Compositor-backups/panel-width-20261028-053523，manifest.json 列出修改前源码。此前原生代码仍未跟踪，禁止 git reset/clean。

以下为历史记录，最新行为以本段为准（旧文档“点击外部收起”已取消）。

# 最新交付：0.12.7 PS 习惯的边栏／面板／工作区（2026-10-28）

本轮用户要求一次性完成边栏、停靠、浮动、标签组合、尺寸调节与布局保存，更新原运行目录、不生成压缩包、不覆盖正式安装。工作中又明确：窄边栏放在画布和右侧属性之间，点击后独立展开；移除左侧单独的圆形工具按钮。均已实现，原有图层／画笔／属性内容、灰色圆角主题、Alt 滚轮与图像圆角／曲线预览保留。

- PanelWorkspace 统一管理 11 个面板（含画布）；原 QDockWidget 在初始化完成后转移内容并销毁。运行时用 MainWindow::showPanel，不能再查找旧 QDockWidget。ui-benchmark 的 viewport 调整也已适配；历史 gui-tests 中依赖旧 QDockWidget 的结构断言尚未逐一重写，本轮没有运行它们。
- 默认布局仍为属性／色板／蒙版顶部标签组、画笔中部、图层下部。窄边栏在画布与右栏之间；点图标在左侧展开独立面板，不替换或覆盖右侧属性。再次点击或点击外部收起；可拖宽显示名称。
- 标签拖动合并／排序、整组标题/握柄拖动、上下左右停靠、浮动组重新停靠、拖入边栏、关闭/菜单重开、分隔条和浮动窗口尺寸调节。整列收起和展开保留分组。浮动组的客户区标题也能拖回，非仅系统标题栏。
- 当前布局 debounce 自动保存；窗口→工作区可保存/切换/重置/删除命名布局；重置全部与屏幕外浮窗找回。新键 panels/v1，旧 layout 键保留。无项目格式变更。F5/F7/F8 面板快捷键；Tab/Shift+Tab 面板隐藏，输入框仍按正常焦点导航。
- 左侧独立椭圆按钮移除，形状工具菜单、顶部形状选项与 O 快捷键保留。用户问到的蓝色透明底是当前工具选中状态，不进入导出。

引入可替换的共享库 Qt Advanced Docking System 4.4.1，pin 258340842056271ec207f9b112ac5efc45d9b5f5；源码仅一份在 windows-qt/third_party/qtads，修改记录 UPSTREAM.txt，LGPL 许可/来源在 licenses。新库有必要，未重复安装既有依赖。仅构建 compositor 与 panel_workspace_tests。

验证：100% 生命周期/命名工作区重开通过，拖放最终通过（panel-workspace-final-1.txt）。150% 生命周期通过（panel-workspace-final-1.5.txt 中该用例），拖放最终通过（panel-workspace-overlay-debug.txt，含初始化/清理共 3 passed）。早期拖放日志有失败，不能把任一混合结果日志宣称全通过。最终高缩放拖放用实际 Qt 组件鼠标事件路径和 ADS 落点检测，过滤模拟拖动中系统无按键移动；Windows SendInput 尝试未通过，不能写成硬件验收通过。未跑全量测试、容量夹具或重做既有研究。详见 windows-qt/docs/PANEL-WORKSPACE.md。

截图为真实编译窗口，审核页 outputs/panel-workspace-20261028/index.html，引用既有截图、不复制素材。交付目录固定 windows-qt/run/Compositor-Native，入口 Compositor 中文版.lnk / 启动界面.cmd。0.12.7 EXE SHA256 d430f4e7846792da3f08caa236090a52af8a967872c945e170b6ac159d1cc525；ADS DLL SHA256 b55e6ac3a0f33eb72ce83ca12bb62321b2739b8ebc3775711dbe34b714e02fdc。部署后无 SDK PATH 的运行诊断见 validation/panel-workspace-20261028/deployed-diagnostics.json。

回退：E:/Compositor-backups/panel-docking-20261028-044857，manifest.json 记录修改前源码；runtime/ 保存 0.12.6 EXE 和更新前隔离设置（若存在）。恢复旧 EXE 使用现有 Qt/Skia 运行库；新 ADS DLL 不影响旧版。当前分支 codex/qt-native-migration，原生源码仍未跟踪，禁止 git reset/clean。无提交、推送、ZIP、Setup、正式目录安装或用户项目覆盖。

以下为历史记录，最新状态以本段为准。

# 最新交付：0.12.6 PSD 进度、应用图标、图片圆角手柄和曲线实时预览（2026-10-28）

用户要求 PSD 导入只显示进度条、恢复原应用图标，并明确图片圆角缺少的是画布上的拖拽手柄。随后追加要求：控制点/内插点曲线移动鼠标时实时预览，不等点击落点。四项已实现，保持现有界面布局、Alt 滚轮约定和项目格式。

- PSD：MainWindow::openPath 显示仅含 QProgressBar 的小窗口，PsdStore::load 从实际导入阶段/图层处理回报进度；成功后保留图层直接打开，不再弹出转换报告/素材对比或状态栏素材说明。错误与缺失 ICC 等必要输入仍正常处理，源 PSD 不改。
- 图标：复用 windows/assets/icon.ico 原始文件，嵌入 Qt 资源和 Windows EXE 资源，设置应用/主窗口图标；deploy-preview.py 创建固定运行目录内的 Compositor 中文版.lnk，使用原图标和隔离 PreviewProfile，不创建桌面/开始菜单安装项。
- 图片圆角：shape-view.cpp 的圆角控件扩展到选中的单张像素图片，画布四个圆形手柄可拖；同步属性数值和四角联动开关，支持单角、撤销、Esc 取消，避免与外侧变换方块混淆。蒙版编辑/锁定/隐藏层不显示可操作圆角。沿用已有 cornerRadii，没有格式变更。
- 曲线：curveHover_ 仅保存在 CanvasView，鼠标无按键移动生成显示用临时点，paintCurves 在副本中绘制下一段；支持两种模式、已有旋转曲线续画、吸附/闭合预览。点击固定节点；Enter/取消不把临时点写进文档或历史。离开画布清除预览。

证据 windows-qt/validation/import-icon-radius-20261028/final-1 和 final-1.5，三项定向 GUI 用例（含初始化清理共 5 passed/档）通过：PSD 进度与窗口图标、图片手柄/联动/撤销/取消、两种曲线悬停/续画/提交隔离。截图为实际 Qt 组件；没有全量回归或大型新夹具。曲线最终验证通过 Qt QWindow 无按键鼠标事件路径；早期直接控制系统光标受桌面焦点影响，不能将这些失败尝试写成产品失败或真实硬件验收。EXE 的 Windows 图标组已检查为 1。

版本 0.12.6，仅原位更新 windows-qt/run/Compositor-Native；优先入口 Compositor 中文版.lnk，旧 启动界面.cmd 继续可用。没有 ZIP/Setup、正式目录安装、用户项目覆盖、提交或推送。源码回退普通文件快照 E:/Compositor-backups/import-icon-radius-20261028-034727，manifest.json 包含本轮受改旧文件；新增图标/说明不在旧文件快照中。原生源码未跟踪，禁止 git reset/clean。

已验证无 SDK PATH 下版本为 0.12.6，部署与构建 SHA256 一致：2406c6cd69ee02f897d882ad6e6a159c77c39c782c055ff4472b0c2816851641。原图标资源和快捷方式目标/隔离配置参数已核对；证据 deployed-diagnostics.json。实际界面总览 outputs/ui-interaction-fixes-20261028/index.html，直接引用既有截图，没有复制图片或生成压缩包。

以下为历史记录，最新状态以本段为准。

# 最新交付：0.12.5 Windows Alt + 滚轮缩放修复（2026-10-28）

用户反馈 0.12.4 按 Alt 仍不能缩放。本轮通过 Windows SendInput 的真实系统输入路径复现，而不是直接构造纵轴 QWheelEvent：按住左 Alt 后，Qt 向 canvas 发送 AltModifier + angleDelta(120,0)，原实现只读取 y，得到 0。证据 windows-qt/validation/alt-wheel-fix-20261028/before-native.txt，比例 0.526563 → 0.526563，断言失败。

CanvasView::wheelEvent 改为 Alt 分支优先读取纵轴，纵轴为零时读取横轴；pixelDelta 和 angleDelta 均采用同样规则，普通滚轮逻辑不变。100% / 150% 的 Windows 系统输入测试均通过：按住 Alt 放大 0.526563 → 0.605547，反向恢复原比例，松开 Alt 后上下滚动且比例不变。48 次连续事件重绘用例也通过。证据 after-native-1.txt / after-native-1.5.txt。nativeAltWheelInput 仅在 windows 平台且 COMPOSITOR_NATIVE_INPUT_TEST=1 时运行；保存/恢复前台窗口和鼠标位置，并释放自身注入的 Alt。未安装依赖，未跑全量测试。

0.12.5 已原位更新 windows-qt/run/Compositor-Native，仍用 启动界面.cmd。更新时用户旧版进程 PID 25000 占用 exe，不能直接替换；已将该单一 exe 重命名为 Compositor.previous.exe 后放入新 exe，未终止旧进程，不影响其未保存工作。用户需要保存工作并关闭旧窗口，再从原入口启动，才会加载 0.12.5。旧 exe 仅一份，约数 MB，不复制运行环境，不创建 ZIP/Setup。此文件仍被旧进程使用时不可清理。

回退源码快照 E:/Compositor-backups/alt-wheel-fix-20261028-033806。源码未跟踪，禁止 git reset/clean。正式目录、用户工程和 E:/Compositor 原工作树未改，无提交推送。

以下为历史记录，最新状态以本段为准。

# 最新交付：0.12.4 滚轮后画面停住修复（2026-10-28）

用户反馈 0.12.3 滚轮缩放/滚动卡死。已复现为镜头参数改变但画布没有重绘：48 次滚轮后 presentedFrames 仍为 2，等待后自然重绘断言失败。原因是 0.12.3 的不透明 CanvasSurface 子控件完全遮住 CanvasView，父控件 update() 会被 Qt 裁掉，不能再靠父 paintEvent 间接更新画布。

修复在 CanvasView::update() 直接更新实际 CanvasSurface，没有该子控件时仍用 QWidget::update()。因此滚轮、缩放、编辑和后台预览完成等现有调用都通知实际显示层；不改变 UI、快捷键、缓存或 GPU 路径。普通滚轮上下滚动、Alt + 滚轮围绕鼠标缩放保持不变。

新增 continuousWheelResponsiveness 用例逐次确认自然绘制次数增加，不依赖 grab()/repaint() 强制绘制。2400×1800 三层图像，24 次普通滚轮和 24 次 Alt 滚轮，两档系统缩放均从 2 增到 50 帧；100% P95 16.22 ms，150% P95 17.02 ms。窗口拉伸和文字输入检查均通过，GPU 图像对照通过。证据 windows-qt/validation/wheel-fix-20261028。此前 0.12.3 的单次参数检查和强制截图没有捕捉该缺陷，不能再作为滚轮体验通过的依据。没有全量测试或大型磁盘夹具；这些样本不是所有工程性能保证。

交付 0.12.4 原位更新 windows-qt/run/Compositor-Native，入口 启动界面.cmd；不生成 ZIP/Setup，不安装，不覆盖用户项目，不提交推送。回退普通文件快照 E:/Compositor-backups/wheel-fix-20261028-032925；源码仍未跟踪，不能 git reset/clean。仅使用 scripts/deploy-preview.py 更新运行目录。

以下为历史记录，最新状态以本段为准。

# 最新交付：0.12.3 窗口拉伸性能修复（2026-10-28）

用户明确确认 0.12.2 新版拖动窗口仍卡，不能把下方旧记录当作通过验收。此次仅修复窗口显示路径，保持第一版文档布局、圆角、按钮位置和普通滚轮滚动 / Alt + 滚轮缩放。

CanvasSurface 从 QOpenGLWidget 改为普通 QWidget；实际 GPU 合成保留在独立离屏上下文，缓存结果由普通窗口显示。顶层窗口已验证为 RasterSurface，连续拉伸复用已有画面，60 ms 停顿后补绘。详情和限制见 windows-qt/docs/UI-RESIZE-PERFORMANCE.md。

相同 60 次窗口尺寸变更：100% 总处理时间 2539.80 → 681.15 ms，P95 48.36 → 14.87 ms；150% 总处理时间 8054.04 → 861.66 ms，P95 590.25 → 16.96 ms。证据 windows-qt/validation/resize-isolation-20261028。两档缩放的四个定向 GUI 用例通过；GPU 专项通过，八个显示状态与 CPU 对照最大通道差均为 0。这不是鼠标帧率/全部大型项目保证，也不代表用户验收。没有全量回归。

固定运行目录仍为 windows-qt/run/Compositor-Native，入口 启动界面.cmd。仅用 scripts/deploy-preview.py 原位更新；禁止再次创建 ZIP/Setup 或复制多份源码包。正式安装、用户项目和 E:/Compositor 原工作树未改，无提交推送。源文件回退快照 E:/Compositor-backups/resize-fix-20261028-031528；原生源码仍未跟踪，禁止 git reset/clean。

交付后已在无 SDK PATH 环境验证版本 0.12.3 和隔离 startup 测量计划通过。构建/部署 exe SHA256 一致：6a27445772d0e18a4e0904ebcc7b5f2f357fa6fe09820a93c8b8f3e02eb29730。

以下为历史记录，版本及完成状态以本段为准。

# 最新交付：0.12.2 文档布局与窗口交互修复（2026-10-28）

本轮用户反馈的边界溢出、窗口拉伸卡顿、滚轮语义、顶部参数和粗糙图标已做针对性修复。实现和验证细节见 windows-qt/docs/UI-REFERENCE-FIX.md。不要把之前 0.12.1“完成”记录当作用户验收。最新第一版 Word 仍为视觉依据；小图标可不同，全部控件保留圆角。

当前固定本机运行目录 windows-qt/run/Compositor-Native（约 53.4 MiB），入口 启动界面.cmd；版本 0.12.2。今后只用 scripts/deploy-preview.py 原位更新，禁止习惯性运行 package.py / verify-package.py 或创建 ZIP / Setup / 多份源码压缩包。已在无 SDK PATH 的环境验证独立运行；用户工程、正式安装和 E:/Compositor 原工作树未改。没有提交推送。最新 exe SHA256：594d12dfb9705e56005a0ef5e8baf1b10ea8387a23220a5d3b3ee37875ddb694。

实际界面：outputs/ui-reference-fix-20261028/index.html，图片直接引用 validation/ui-reference-fix-20261028，两档 100% / 150%。必要的六个定向 GUI 用例通过；后续字段越界修复和拖动缓存补充验证均通过。不重跑容量、全量研究或依赖安装。150% 窗口拉伸短样本从 9832 ms 降到 2939 ms / 30 次变更；不要将其写成所有场景帧率保证。

修改前普通文件快照 E:/Compositor-backups/ui-fix-source-20261028-022029。旧 validation 19.14 GiB、dist 2.87 GiB 未擅自清理。原生源码仍未跟踪，不能 git reset/clean 当作完整回退。

以下为本轮开始和更早历史。

# 最新任务：用户否定 0.12.1 UI，严格按第一版图片修复（停止重复打包）

2026-10-28 用户实际反馈：还原窗口时边界溢出、调整窗口大小卡顿，顶部参数尺寸与说明混乱，图标粗糙；要求严格按照第一版文档图片布局，小图标可不同。滚轮语义明确改为普通滚轮上下滚动、Alt + 滚轮缩放。本轮继续实现修复，不能将下方 0.12.1 的测试通过称作用户验收。今后不再每轮生成 ZIP/Setup、不复制多份运行环境；交付固定可运行目录并保留正式安装和用户工程。只做直接相关的验证。

本轮修改前以普通文件保存源代码快照 E:/Compositor-backups/ui-fix-source-20261028-022029（约 1.53 MB，manifest.json 记录逐文件 SHA256），不再生成源码 ZIP。空间统计：windows-qt/validation 19.14 GiB、dist 2.87 GiB、build 1.60 GiB、.tools 0.50 GiB、outputs 0.07 GiB。旧容量验证夹具是主要占用，未获明确清理授权前不删除用户可能需要的旧证据。

以下为此前交付记录，仅保留历史。

最终源码快照：E:/Compositor-backups/native-progress-20261028-013634/native-source.zip，553 文件，SHA256 f97198cf9e1326d1ba8848d5bd7bf11dc1842b3554b53135628214f66a25b1ce。已逐文件校验；修改前快照 011225 也保留，可用于撤回本轮 UI 修改。二者不改变 Git 索引或分支。

2026-10-28 本轮已完成实现、必要验证和独立打包，等待用户查看实际界面。交付目录 windows-qt/dist/candidate-20261028-013233：0.12.1 ZIP（178933690 字节，SHA256 b864bcf95124bd72e8ec5be9644f51168dca83d7c77c1710cc4804e5209bf65b）与 Setup（164375348 字节，SHA256 d93c3feac5ce47b3ef6bcacfc2c28c91e90ce4ac8c92b6899187056e22dc0278）。artifact-verification.json 已通过，验证目录 windows-qt/validation/package-20261028-013459；仅解包，没有安装，正式应用哈希未变。package.json 状态 artifact_verified 不代表用户已验收视觉。

实际界面总览 outputs/ui-implementation-20261028/index.html，26 个 Qt 窗口/状态，各有 100% 和 150% 截图。最终证据 windows-qt/validation/rounded-release-20261028-013055（每种缩放 3 passed，含初始化/清理）；定向交互证据 rounded-final-20261028-012613（6 用例加初始化/清理共 8 passed，0 failed）。未重跑 Core 全套、96MP、性能或 AI 模型下载推理。实现记录 windows-qt/docs/UI-ROUNDED-IMPLEMENTATION.md。

本轮代码入口：editor-theme.cpp/.h 统一圆角灰色控件与 Windows 11 标题栏；rounded-preview.h 及各 UI 绘制入口覆盖预览/曲线/渐变；scripts/generate-editor-icons.py 重绘 46 个 SVG；workspace-welcome.cpp 实现空工作区、关于与可搜索许可；dialog-layout.cpp 落实首选项/帮助导航与统一按钮；export-dialog.cpp 修复游离空下拉框并增加 JPEG 数值同步；package.py 预览启动器改为明确 --profile。主布局、现有命令/快捷键与用户项目格式不变。原 E:/Compositor、固定回退标签、正式安装、用户工程未改，无提交或推送。后续只按用户实际反馈修改，不将设计图误写或非实际能力增为假按钮。

2026-10-28 用户明确授权“按照文档去做代码，小图标可以调整一下，UI 全部做圆角处理”，覆盖下方所有暂停实现的历史记录。依据 outputs/ui-review-20261027/Compositor全套UI设计审核稿.docx 第一版：保持中灰配色、紧凑布局、按钮位置与操作习惯；统一控件圆角并重绘小图标，不沿用被否定的 v2 配色。继续在 E:/Compositor-qt 的 codex/qt-native-migration 工作，不修改 E:/Compositor 原工作区，不覆盖正式安装或用户工程，不提交或推送。验证仅限必要编译、定向 GUI 截图和独立打包检查。

本轮修改前源码快照 E:/Compositor-backups/native-progress-20261028-011225，536 文件，SHA256 cd3438aa257eeed6a5384d7be34421a9e3e0f155d4019f8e50357bcf8c21a8cf。HEAD 323a21f12c6d9ed63aed98323742ff3f0b857bff，原生代码仍未跟踪，不得用 git reset/clean 代替快照恢复。

以下是设计审核期间的历史记录，冲突以本段授权为准。

2026-10-28 最新产品决定覆盖前述否定方向：用户明确指定 outputs/ui-review-20261027/Compositor全套UI设计审核稿.docx 第一版为基础，保持与 PS 参考相同的灰色色系、原布局和按钮位置，只做适度圆角处理；小图标留到执行时统一重新设计、绘制。本轮更新第一版设计图和 Word，输出 outputs/ui-review-20261028-rounded；停止第二版配色和布局方向。图标此时仅占位，不能据此复用 Adobe 图标资源。仍未授权恢复应用实现与打包。

2026-10-28 精修生图实际阻碍：内置 image_gen 两次调用（cell 302、304）均以 image generation failed: network error: error sending request 结束，没有产出 01-workspace-refined.png，不能声称新版精修图完成。初版 v2 主界面与属性图已生成但被用户认为不够精致，均未获认可。准确继续入口：outputs/ui-review-20261028-v2/work/generation-prompts.json 中的 01-refined 提示词，恢复内置生图后先生成并检查主界面，之后再延展全套及新版 Word。没有切换外部 API/CLI，也未读取或要求用户提供凭据；代码与打包继续暂停。

2026-10-28 v2 追加反馈：用户认为新的主界面仍不够精致。停止将初版 v2 扩展为整套，先重做主界面视觉细节：收窄右属性区、减小字段与画笔预览、统一细线图标、精确对齐、弱化装饰。初版 v2 的主界面与属性板不代表用户认可，不得用于代码实现。精修主界面输出名 images/01-workspace-refined.png；所有本轮提示词记录在 work/generation-prompts.json。新版 Word 尚未完成，须以最终认可方向重新生成全套，不得将旧 61 页 Word 改名交付。

2026-10-28 最新反馈：用户认为第一版过度复制 Photoshop，已要求重新生成。第一版 61 页审核稿已被否定，不再作为实施依据。现重新制作 v2 生图与 Word，保留紧凑、旧操作位置和右窄边栏，重新设计图标、控件、面板细节与拾色器，不再把 PS 参考图或第一版设计图输入生图模型。输出目录 outputs/ui-review-20261028-v2。此段优先于下方第一版交付记录，应用实现继续暂停。

2026-10-28 设计审核稿已完成：outputs/ui-review-20261027/Compositor全套UI设计审核稿.docx，61 页，12 组内置生图模型设计图，含单窗放大、右侧边栏、拾色器及审核表。原图在 images；排版脚本、界面清单在 work。已通过本机 Word 导出 PDF 并检查全部 61 页；打包的 render_docx.py 因缺少 LibreOffice 无法执行转换，改用已有 Word COM 与 Poppler，无新增安装。生成图的附加控件、误字、示例数据已在对应页说明，不作为已实现能力或已批准需求。等待用户审阅 DOCX；不得将“文档完成”误当作允许恢复代码与打包。此阶段没有修改应用实现、运行应用测试、安装、提交或推送。

2026-10-27 用户最新要求：停止代码修改和打包；使用生图模型生成所有 UI 界面，整理为 Word 文档交用户审核。审核通过前不得恢复实现。当前任务是设计稿与 .docx，不是再出 MD 任务书或运行包。

当前原生实现停在 0.12.1，Release 程序最后编译 23:42:49；gui_tests 最后编译 23:45 前。右侧窄边栏、紧凑 UI、参考拾色器已落入代码，但均未获用户验收。没有生成新的 0.12.1 ZIP/Setup，没有安装。最后代码证据 ui-final-20261027-234331（6 pass）、ui-scaled-20261027-234518（4 pass，1.5 倍缩放），只代表定向检查。版本 0.12.0 的旧包不能当作此版交付。

设计输出目录：E:/Compositor-qt/outputs/ui-review-20261027。用户参考保存在 windows-qt/validation/ui-user-references-20261027。实现清单见 windows-qt/docs/UI-RESTORATION-RESULT.md。原工作区、用户工程、正式安装、固定 Git 回退点保持不变。未提交推送。

以下为此前状态，遇到冲突以本段为准。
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
