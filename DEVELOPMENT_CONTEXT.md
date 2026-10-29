# Prism Photo Studio 开发交接（2026-10-29，Asia/Shanghai）

## 1. 先确认目录与授权

- **实际开发根目录：E:/Compositor-qt**。本文同步放在 E:/Compositor/DEVELOPMENT_CONTEXT.md，防止新对话从旧目录走错。
- E:/Compositor 是保留的旧 macOS/Windows WebView2 工作树，不能把其旧框架决策当成当前方案。
- 当前目标：独立 Windows C++/Qt 中文图像编辑器，支持 PSD 分层编辑、颜色、图层/蒙版/文字/曲线、工作区及清晰流畅的交互。
- 开始时读实际根目录 AGENTS.md；其中 Swift/Xcode 仅适用于原 macOS 项目。Windows 独立版本化，不改 macOS ProjectManifest.current。
- 最新任务第035条：用户最终选定新名称Prism Photo Studio。已完成0.18.3改名并替换正式原生安装；中文界面、内部配置身份与用户项目保留。前序画笔/曲线功能继续有效。
- 当前交付0.18.3，预览运行目录和正式原生安装均更新；实际安装目录在裁剪PATH下启动/打开/点画/撤销passed=true。保存格式仍v19，继续读取旧格式；含平滑曲线不能另存旧JSON .ccomp。等待新任务，不重复实施。
- 用户后续确认执行时，一次完成授权范围，不逐阶段询问；只做必要验证，原位更新运行目录，不要ZIP、不覆盖用户项目。第034条用户已明确授权替换正式原生安装，该授权覆盖此前“不安装到正式目录”的限制。
- 本轮允许提交Git、不推送。不要reset/clean或丢弃其他改动；新任务以届时最新授权为准。
- 不重复安装依赖、不重做研究、不扫描整个仓库；只查任务相关入口。不要结束用户正在使用的程序。
- 持续将用户需求与助手文字回复追加到 E:/Compositor-qt/需求与回复记录.md；无需在新对话读取整份长历史，已执行需求及回复见第024/025/026/027/028/029/030/031/032/033/034/035条及本文。

## 最新更新：0.18.3 Prism Photo Studio

- 用户经过中文/英文命名讨论，最终选定Prism Photo Studio。当前产品全名、窗口标题、欢迎页、关于/帮助、项目筛选器、EXE元数据、安装项与快捷方式统一；启动文件PrismPhotoStudio.exe。欢迎页侧栏Prism / Photo Studio两行，截图确认没有遮挡。图标沿用，未做商标或域名核查。
- 实际安装C:/Users/17188/AppData/Local/Programs/CompositorZH-Native/PrismPhotoStudio.exe；桌面Prism Photo Studio.lnk、开始菜单Prism Photo Studio/Prism Photo Studio.lnk均指向新文件。预览目录仍windows-qt/run/Compositor-Native，预览快捷方式也改名，仍使用PreviewProfile。
- 保留applicationName=CompositorNative、organizationName=Compositor、安装目录及卸载注册表键；新旧--diagnostics对比确认defaultProfile完全一致。项目格式仍v19，版权/第三方许可保留，历史证据不改写，旧WebView版保持。
- Release构建通过，候选和正式安装startup/open/editProof（点画及撤销）均passed=true；正式安装裁剪PATH验证，245项更新文件及清单校验通过，修改过的Python脚本语法检查通过。证据windows-qt/validation/branding-0.18.3，欢迎页candidate/prism-welcome.png及installed-final/prism-welcome.png。未跑无关全量测试。
- 三处EXE SHA256相同：37470984fc0505e0f2f2188cb034c82df4173d334505669711ad0c4699bff0e8。旧0.18.2文件和快捷方式备份E:/Compositor-backups/prism-0.18.3-20261029。无依赖安装、无ZIP、未终止用户进程、未改用户项目或推送。
- 源码基线bd8b808，提交主题Rename native app to Prism Photo Studio。名称改动限原生应用与活动入口，工作树路径/内部命名空间保留，避免失效路径或迁移设置。outputs/仍未跟踪并保持。

## 历史更新：0.18.2 应用命名与替换安装

- 当前源码的窗口标题、帮助、应用显示名、EXE元数据、CMake输出、安装器、部署/自动化/验证入口统一为Compositor / Compositor.exe。中文界面保留；applicationName仍为CompositorNative，安装目录和卸载注册表键仍为CompositorZH-Native，避免丢失已有配置。
- 实际安装路径C:/Users/17188/AppData/Local/Programs/CompositorZH-Native/Compositor.exe；桌面Compositor.lnk与开始菜单Compositor/Compositor.lnk均指向该文件。正式原生版从0.12.0更新到0.18.2，旧WebView版CompositorZH-Lite保留；旧桌面入口归档，旧版开始菜单保持可用。
- 备份E:/Compositor-backups/native-0.18.2-20261029，含被覆盖文件、旧EXE/卸载器/清单及旧快捷方式。运行目录PreviewProfile及用户设置、项目未迁移或重置；旧预览EXE/快捷方式移入备份。
- 使用已有Qt/NSIS生成本机更新安装器（无ZIP、不重新安装依赖）。实际候选与正式安装均启动/打开/点画/撤销passed=true，正式安装使用裁剪PATH验证部署依赖齐全。证据windows-qt/validation/branding-0.18.2，项目格式仍v19。
- 三处EXE（构建/运行/正式安装）SHA256均为cb5dd6f6f99f6d2755058af9dc088fe54cabd8df94946ba36d336a933ef2b3c3。历史发布文档、冻结旧版测试素材来源名称和旧版独立安装保留原样，不伪改历史证据。源码基线cb08f6d，提交主题Unify Compositor branding and update native installation。

## 历史修复：0.18.1 默认曲线两端点

- editableAdjustmentValues在缺少points且amount=0时只生成(0,0)/(255,255)；非零旧amount继续原转换，显式已有points原样保留。createParameterLayer新建曲线不再套用记住的adjustment控制点，其他默认属性仍使用layerDefaults。
- 新建/重置/标准预设都是两点，中间点单击添加；旧密集曲线可手动重置（会恢复标准曲线，可撤销），不静默删除用户节点。仍为项目格式v19。
- adjustment_panel_tests 6 passed/0 failed：默认两点、加点、重置和撤销/重做、记忆预设不带入新曲线，旧值转换/渲染/保存/交互通过。证据validation/adjustments-0.18.1/final，截图default-two-points.png；实际EXE启动/打开/点画/撤销runtime-verified passed=true。
- 已原位更新0.18.1，旧0.18.0备份E:/Compositor-backups/native-0.18.1-20261029。EXE SHA256 ffc012a8bff3831192b3abb1a94a997f94439fe8ab7868e136e172377b707498。基线22c2558，提交主题Start new and reset tone curves with two endpoints。

## 历史功能：0.18.0 分类调整面板与平滑曲线

- 选定视觉目标为生成图第二张exec-56b3a3c3-7ba3-4790-8cc9-ab2258398e13.png：明暗/色彩/风格分类、下方参数区。不是第一版全部展开，也不是第三版列表。早期独立HTML预览被用户叫停，未接入应用。
- 新ui/adjustment-panel.*替换旧文字按钮网格。16项分成4/6/6，点击通过createParameterLayer(...,true)创建真实调整图层并直接编辑；原菜单对话框保留。选中同种类按钮编辑已有层，同类型新层用菜单创建。复用选区蒙版准备、父组和默认值。
- slider/数值双向绑定，预览事务单次撤销，Esc取消未提交；跨文档/外部点击/隐藏提交。按住对比临时隐藏当前调整，释放/隐藏/窗口停用取消，不写历史；预览复选框是可撤销、可保存的当前调整层visible状态。锁定/无文档禁用。
- 曲线通道与预设并排，输入/输出节点编辑；标准/增强对比/提亮/压暗。render/tone-curve.h提供保形三次Hermite，UI与渲染共用，预计算256级RGB映射；旧缺失interpolation的曲线保持线性，编辑节点/应用预设后smooth。效果图背景直方图未实现，已告知；不声称PSD跨软件像素一致。
- 项目格式升级v19（CCOMP19/CCEND19），读取v16/17/18及旧JSON；新增values.interpolation=linear/smooth，旧值缺失为linear。含smooth拒绝另存旧JSON，macOS ProjectManifest.current未改。docs/windows-format-v19.md及project-format.md已更新。
- adjustment_panel_tests在100%/150%最终各6 passed、0 failed；含平滑导数、范围、像素、存储/旧v18/旧格式拒绝、撤销/重置/对比/锁定及分类创建。核心保存/容器/损坏/旧滤镜基准7 passed；原菜单19组预览通过。蒙版队列测试先等画布任务归零后3 passed；初次失败为前置条件混入后台任务，未放宽断言。
- 证据windows-qt/validation/adjustments-0.18.0/final、hidpi-final、mask-final、regression；runtime-final/result.json passed=true；最终对比结束状态同步专项3 passed。旧0.17.1备份E:/Compositor-backups/native-0.18.0-20261029。EXE SHA256 1452c6c97a6a340ada07998a0cd9bec132820ee439b3bc34411080ad4dce3b24。
- 源码基线c40a1f7；提交主题Add tabbed adjustment editing and smooth tone curves。未安装依赖、未推送、未覆盖用户项目；outputs/保留。

## 历史修复：0.17.1 属性布局紧凑化

- 画笔分类取消88px固定宽度，按内容和下拉箭头尺寸显示；搜索提示缩短，搜索功能保持。
- 工具属性通过CompactPropertyRow成组并排：画笔大小/硬度、不透明度/流量；曲线阶数/线宽、线型/端点、虚线长度/间距。空间不足时整组换行并增加行高。
- 单值数字框最大104px，保留至少64px；图片不透明度/圆角缩短，变换配对保持。未缩小字体、重置工作区或修改项目格式（18）。
- curve_properties_tests 5 passed；150%布局和同步专项4 passed；panel_workspace_tests editingRequirements在100%/150%均3 passed（含初始化/清理），0 failed。220/260/300/360逻辑像素宽度检查控件边界、相互遮挡和分类文字空间；实际截图复核。
- 证据windows-qt/validation/property-layout-0.17.1：final、hidpi、inspector-verified、inspector-hidpi为最终UI；normal、inspector-final包含修复前中间截图，勿作为最终结果。原位EXE启动、打开、点画及撤销passed=true。
- 旧0.17.0备份E:/Compositor-backups/native-0.17.1-20261029；当前EXE SHA256 d959401fb04329e8cf99d198c0f634ba9a7134364d8dac6b7387485ce3341cda。用户原进程保持运行，没有覆盖用户设置/项目。
- 源码基线66747a2，提交主题Compact property controls and prevent clipped labels；准确HEAD用git log -1获取。发布说明windows-qt/docs/RELEASE-0.17.1.md。

## 历史功能：0.17.0 设备校准、诊断、稳定及导入

- 用户选择建议1–4，第5项改为多格式画笔导入，并明确最常用Photoshop ABR。入口：画笔库顶部“导入”；工作室“压力响应 / 压感诊断 / 笔迹与稳定”。
- 修复零压仍出墨和抬笔沿用上帧压力延伸到离开坐标；低压连续、稳定器补最后接触点，鼠标等宽及单击点画保持。忽略笔侧键的非左键接触/释放，不把悬停当作绘画。
- 新PressureDevices按设备序列（缺失时型号+笔端）保存轻/重压范围；画笔独立保存gamma。旧非默认画笔范围通过useDevicePressure=false保留独立校准，新画笔默认共用设备校准。实际CanvasView和试画区都在笔画开始选择有效profile，保持原始压力逐落点插值。工作室取消不提交设备修改，恢复画笔默认不清除设备范围。
- 压感诊断显示设备、能力、样本数、压力范围和最近一笔原始/输出轨迹；可提示鼠标输入、未收到正压力、恒压和画笔压力控制未开启。三档稳定写入smoothing 0/.3/.75，仍可自定义；直接模式清除隐藏逐落点跟踪。
- 新interop/brush-import独立限界读取ABR 1/2/6.1/6.2/10.1/10.2的8位采样笔尖（原始/RLE、多笔尖），MYB v3、GBR v1/v2灰度/RGBA、PNG。后台读取、缩略图预览、勾选、取消和重复跳过，导入“我的画笔”。自定义tipPng参与实际渲染，随QSettings保存，项目格式仍18。
- 不宣称完整Photoshop画笔引擎兼容。ABR高级动态/双重画笔/纹理/混色未还原；现代ABR顺序名称和默认间距。位图笔尖保留边缘/颗粒，禁用不适用的硬度/颗粒控件，其他主要设置可用。超过512像素的笔尖等比缩小；文件/解压/素材/库容量有限界，详见RELEASE-0.17.0.md。
- brush_tests完整36 passed/0 failed，1辅助fixture按设计跳过、子进程验证设备/旧设置/导入笔尖重启恢复；150%专项11 passed。最终导入UI样式后100%/150%交互及重启专项通过。合成抖动方差3.13/2.76/1.59；快速输入P95约1.9ms，普通/大画布预览帧年龄约22/21ms（150%约33/28ms）。
- 真实外部ABR测试样本解码31笔尖，两个GBR通过；样本只在validation不提交/分发。证据windows-qt/validation/brush-0.17.0，最终UI截图ui-final/hidpi-ui-final。实际部署EXE启动/打开/点画/撤销passed=true。真实数位板尚未实机验证，既有缩小采样失败保持原记录。
- 源码基线e15d16d；提交主题Improve pen input and add multi-format brush import，准确HEAD用git log -1获取。发布说明windows-qt/docs/RELEASE-0.17.0.md。

## 历史功能：0.16.4 压感校准与实时压力反馈

- 入口「画笔工作室 → 压力响应」。当前画笔独立保存pressureMin/pressureMax，默认0/1，沿用已有pressureGamma；提供轻手感/标准/重手感曲线和重置原始压力。项目格式仍18，QSettings向后兼容。
- 点击采集轻压/重压，在试画区用数位笔画一段，抬笔取中位数/第90百分位；至少3个正压力样本、区间至少5%。鼠标不参与采集，无效采样可重试或取消。
- 新PressureFeedback只观察输入，画笔库/试画区显示原始与输出压力，曲线显示实时采样点；抬笔归零，鼠标显示固定粗细。绘画端仍逐落点插值原始压力后映射，未添加模拟压感或渐尖。
- 工作室预览设置更新等待当前笔画结束，避免中途重置。880×590与150%显示缩放无横向溢出，压力控制勾选在页面上方。
- brush_tests完整30 passed/0 failed，1个辅助fixture按设计跳过，由子进程完成重启保存验证；最终布局在100%/150%单独通过。150%起笔等宽、反馈及快速绘画通过。带反馈普通/大画布输入P95约2.12/1.84ms，预览帧年龄约25/24ms（150%约36/28ms）。
- 证据windows-qt/validation/brush-0.16.4，最终布局截图在studio-final和hidpi-studio；初轮布局失败已修复，勿将旧hidpi.txt的布局失败误判为最终状态。实际交付EXE启动/打开/点画/撤销passed=true。真实数位板硬件仍未实机验证；既有底层采样失败未扩大修复。
- 发布说明windows-qt/docs/RELEASE-0.16.4.md；源码基线f6430d6，提交主题Add brush pressure calibration and live feedback，准确HEAD用git log -1获取。

## 历史修复：0.16.3 起笔大圆点与线宽规则

- 用户明确：鼠标无压感，线宽不随快慢改变；数位板按实际压力及已有设置变化，不人为加起笔渐尖/渐粗；单击点画保留。
- 复现确认部分预设隐藏的速度、笔程尺寸和硬度映射造成首印粗、线身细。24px精细钢笔修复前起笔/慢画/快画为26/16/12px，修复后24/24/24px。
- ArtisticStroke清除隐藏半径和随机半径映射，重建用户压力大小映射；清除非压力硬度映射及额外压力增益。首样本以真实压力/倾斜初始化，仍立即产生正常大小的首印。无需重置已保存预设。
- brush_tests 27 passed/0 failed，辅助fixture跳过1项；150%显示缩放的4组起笔、7组稳定性通过。鼠标精确比较起笔/慢画/快画/单击宽度；笔输入轻重粗细有效，恒压不随速度变细。实际部署EXE打开/点画/撤销passed=true。
- 证据windows-qt/validation/brush-0.16.3；发布说明windows-qt/docs/RELEASE-0.16.3.md。真实数位板仍未实机验证；旧底层缩小采样失败记录保持，未扩大本轮范围。

## 历史优化：0.16.2 快速画线与自然压感

- 原始压力由libmypaint逐落点插值，流量/不透明度在落点求压力曲线，大小使用64点映射；零压力移动有效。画布与试画区按输入时间戳计算速度，快画降低稳定器滞后。
- 缓存着色笔尖、最多16个工作瓦片；压力覆盖仅处理笔尖局部。普通根级像素层按变化页合成，复用清晰源；整数原比例变换无需额外邻接瓦片。全局效果/滤镜/组/智能对象仍保守处理。
- 160次输入计算耗时从291/716ms降至139/308ms（普通压力大小/压力不透明度）。4ms定时器模拟笔输入，普通/大画布输入P95约1.94/1.88ms，预览帧年龄P95约21/24ms；150%显示缩放约28/25ms。并非真实硬件端到端延迟。
- brush_tests 23 passed/0 failed，辅助重启fixture主流程跳过1项；高分屏9个主要场景、清晰缩放、核心笔画及事务通过；实际交付EXE打开/绘画/撤销passed=true。落笔稳定性仍为未涂画区域0像素变化。
- 额外核心测试tiledRasterSamplingPreservesFullSourceAcrossViewports在zoom=.15 angle=0失败（alpha125/color164）。隔离重编本次改动的三个核心实现单元为898dc71版本后同样失败，确认既有问题，本轮未修。不要把全部核心测试写成通过。
- 证据：windows-qt/validation/brush-0.16.2，发布说明windows-qt/docs/RELEASE-0.16.2.md。真实数位板手感仍未验证。

## 历史修复：0.16.1 落笔显示稳定性

- 根因是静态源/交互预览采样不同，以及小画布落笔GPU/CPU切换；并非笔迹坐标需要取整。
- 画笔/橡皮擦使用一致的原像素清晰源和缩放层级；大画布保留清晰视口的范围、采样密度及插值。后台增量合成，同一事务允许连续发布中间帧；取消后的过期任务主动刷新当前版本。
- 7组新增测试覆盖小/中/6500×4200大画布、37%/83%/137%缩放、橡皮擦、连续绘画、撤销和Esc；100%和150%显示缩放下，未涂画区域变化像素均为0。
- brush_tests 17 passed/0 failed（辅助重启fixture主流程跳过1项）；sourcePixelsAndToolbar通过；实际交付EXE打开/落笔/撤销通过。
- 证据：windows-qt/validation/brush-0.16.1；发布说明：windows-qt/docs/RELEASE-0.16.1.md。后文0.16.0测试记录保留为历史，不混作本轮结果。

## 2. 技术栈与关键架构（已确认）

- C++20、Qt 6.11.3 Widgets、CMake、MSVC；Qt Advanced Docking System 管理停靠/浮动/自动隐藏面板。
- 源码在 windows-qt/src：domain（Snapshot/Document/事务与历史）、raster（512像素瓦片/共享分页）、render、jobs、ui、interop、persistence。
- Document 使用快照、写时复制像素及视觉版本；编辑事务对应一次撤销，不能为了提速丢掉最终输入或撤销语义。
- QPainter/CPU 是主要显示路径，部分场景支持 GPU，不是“全部已GPU化”。清晰显示源、原像素表面、可见区域缓存共同支撑交互。
- Scheduler 使用独立 QThreadPool，后台工作返回 GUI 线程发布；缩略图/恢复检查点低优先级。相机工作有独立调度器。
- 默认像素分页驻留192MiB；原像素表面256MiB、显示表面64MiB；近期清晰源逻辑上限256MiB/4份，显示效果分页缓存96MiB。
- 项目格式18，PSD 由原生导入/导出模块处理。保留用户源文件，不把扁平预览当成完成分层兼容。
- 必要时查 docs/windows-format-v18.md、windows-qt/docs/PSD-ADVANCED-EDITING.md；格式改变才按规范升版本。

## 3. Git、版本与运行目录（本次核对）

- 原生仓库：E:/Compositor-qt，分支 codex/qt-native-migration。0.17.0基线e15d16d；提交主题 Improve pen input and add multi-format brush import，准确HEAD用git log -1获取。
- 产品版本 **0.18.3**；构建入口 windows-qt/CMakeLists.txt。
- 本轮修改BrushProfile/ArtisticStroke、CanvasView笔输入、画笔库/工作室、设备校准/诊断、画笔导入、相关UI及回归、版本和文档。outputs/是既存未跟踪设计输出，不加入Git；以git status为准。
- 原运行目录：E:/Compositor-qt/windows-qt/run/Compositor-Native。
- 预览快捷方式：该目录/Prism Photo Studio.lnk；EXE为PrismPhotoStudio.exe，快捷方式使用该目录/PreviewProfile隔离配置。日常正式运行用桌面Prism Photo Studio.lnk。
- 最终0.17.0 EXE SHA256：0e8e6dd04507987a2c957a8884a62076a782409e1279d23d8b0837fdcecae119。
- 本轮回退：E:/Compositor-backups/native-0.17.0-20261029，含旧0.16.4 EXE与rollback.json；源码基线e15d16d。此前备份保持不变。
- 本轮部署时未发现运行中的Compositor。此前0.16.3部署保留的运行目录/Compositor 中文版.previous-0.16.2.exe仍保留，不在本轮清理。
- 旧仓库：E:/Compositor，分支 codex/windows-advanced，HEAD 9b43e80；核对时27项已跟踪修改、25项未跟踪条目。
- 旧仓库改动集中在 windows/宿主、前端、存储、测试及 docs/，包含未提交迁移任务书等。它们是历史遗留，全部保留，不代为提交或清理。
- 本轮只同步旧根目录的交接说明；精确状态用下方Git命令获取，勿把旧业务工作树当干净基线。

## 4. 已完成与必须保留的产品决策

- 已从WebView2迁至独立C++/Qt；当前开发不回到旧前端，也不再讨论更换框架。
- 启动默认首页，不自动创建画板；首页与编辑工作区分开。布局按已审核设计实现，灰色系、圆角、小图标可原创调整，不能擅自重排。
- Alt+滚轮缩放，普通滚轮上下滚动；空格/抓手平移。移动工具只移动素材，画板移动由画板工具负责。
- 缩放步进滑轨位于顶部工具选项后的内部空白处，不能放回最左或窗口最右边；面板边缘留白保留。
- 现有停靠/浮动/拖放组合/大小调节功能已存在，不能为简化按钮而删掉窗口管理能力。
- 曲线两种模式、实时预览、双击节点编辑、悬停提示和工具属性跟随已在0.15.7交付，见 RELEASE-0.15.7.md。
- 0.15.8优化PSD首次清晰源准备；0.15.9优化公共刷新、局部重绘、撤销缓存、属性预览、相机复用、分页锁和在途任务合并。
- 0.15.9不再因任务开始/结束重建整棵图层树；结构不变时保留行对象。无实际内容变化不再上涨视觉版本。
- 数值拖调仍一次事务，松手完整校验，Esc回滚；位置/透明度可复用已准备场景。其他属性保留后台预览。
- 局部编辑保留小数坐标与精确像素；全局调整、填充、剪贴等保守走完整路径。绝不能用低清放大或强制坐标取整换取速度。
- 先前高级PSD、智能对象、图层效果等兼容范围见 RELEASE-0.14.0.md、REQUIREMENTS-FIX-STATUS.md；不宣称完整Photoshop兼容。

## 5. 九项清单已完成（0.15.10，第024条授权）

| 项目 | 已交付行为 |
| --- | --- |
| 锁定图层 | 图层行锁标识；移动工具仍可选，属性跟随；不能移动/缩放/旋转/改内容。隐藏交互手柄，禁止行重命名与拖动。 |
| 属性旋转 | 绕图片自身中心，中心不漂移；独立旋转图标和提示。 |
| 角外旋转 | 角外旋转光标、角点与边缘缩放光标，命中互不冲突。 |
| 点击防抖 | 超过系统拖动阈值才开始移动事务、场景准备和吸附；单击不改坐标、不增加撤销记录。 |
| 图层右键 | 重命名/复制/删除/锁定解锁/编组取消编组/样式；保留已有多选，锁定和类型控制可用项。 |
| 整数不透明度 | 属性面板和图层列表均整数0～100%、1%步进；内部仍0～1。 |
| 面板简化与恢复 | 去掉重复收起、单独浮动及重复最小化按钮；保留拖放停靠/浮动/组合/宽高调节。重开和重启恢复；侧栏展开状态、收起组位置尺寸及整体隐藏标记都保存。 |
| 顶部双箭头 | 已删除撤销/重做两个图标按钮及空位，保留命令和快捷键。 |
| 上次颜色 | 选色确认即持久化并同步所有文档，新建/重启继承双颜色；蒙版临时黑白不污染。 |

- 工作区先恢复再显示，首页保存编辑布局快照，避免启动/新建时把列宽挤成160px；用户未重置就不恢复默认布局。
- “展开并停靠”恢复组顺序、当前标签、隐藏成员及原邻接位置。浮动窗口位置超出当前屏幕时仍有找回逻辑。
- 详情 windows-qt/docs/RELEASE-0.15.10.md，实际界面 windows-qt/validation/interaction-0.15.10/runtime-verified/workspace-restored.png。
- 历史原件：E:/Compositor/需求文档/Compositor统一需求文档_20261028.docx；UI稿：E:/Compositor-qt/outputs/ui-review-20261027/Compositor全套UI设计审核稿.docx。

## 5A. 画笔库与工作室已完成（0.16.0，第025条）

- 26支内置笔刷（22支CC0 MyPaint classic参数＋4支本项目定义），分类、搜索、收藏、最近使用、自定义副本、重命名、重置/删除。
- libmypaint 1.6.1（ISC），json-c 0.18（MIT），fastapprox（BSD）；没有引入Krita/MyPaint应用GPL代码。依赖源码已在third_party，不重新下载/安装。
- 自建Qt画笔工作室：六组设置、真实引擎试画、暖白/深色底、保存/另存/取消。大小1～1000，硬度、不透明度、流量、间距、稳定、圆度、角度、颗粒、散布、压力大小/流量/不透明度、最小直径、曲线、喷枪。
- 保留选区、图层变换、蒙版、橡皮、锁定拦截、一笔一次撤销/Esc；修复初次单击未产生笔迹，并在收笔补齐平滑末点。
- 压力不透明度是逐区域覆盖上限，与可累积的压力流量不同。鼠标恒定压力。数位笔压力/倾斜事件已接入并做Qt事件模拟测试，但没有真实数位板硬件手感验证。
- 参数按笔刷保存；画笔/橡皮分别记住选中笔刷。独立进程重启及新建文档继承已验证。
- 画笔专项8个主要用例通过；旧画笔/选区/事务3项、上一轮编辑交互/面板重启2项通过。未跑全量测试。
- 16000×12000画布、1000px柔边、24次输入引擎合计164ms，驻留22MiB；不是帧率/复杂PSD性能保证。
- 原位运行EXE首页、打开测试画布、真实单击绘画及撤销验证passed=true。证据windows-qt/validation/brush-0.16.0/；界面截图verified/，最终专项verified/，runtime-verified/为交付EXE验证。
- 使用说明windows-qt/docs/BRUSH-STUDIO.md；发布说明RELEASE-0.16.0.md；许可证licenses/BRUSH-NOTICES.md。
- 尚不支持Procreate笔刷文件、任意图像笔尖导入、双重笔刷或完整湿颜料模拟。旧版性能与PSD边界仍适用。

## 6. 相关代码入口（只检查本次需要的部分）

- 画笔：src/raster/brush-profile.*、artistic-stroke.*、brush-stroke.*；UI：src/ui/brush-library.*、brush-studio.*；资源：src/brushes/；输入：canvas-view.*；专项：windows-qt/tests/brush-tests.cpp。

- 锁定选择/点击手势/移动预览：windows-qt/src/ui/canvas-view.cpp、canvas-view.h。
- 变换命中、光标：windows-qt/src/ui/transform-view.cpp；几何语义：src/domain/free-transform.cpp、affine.cpp、layer-commands.cpp。
- 属性旋转/不透明度/图标：src/ui/layer-inspector.cpp、inspector-layout.cpp、editor-number.h；图标资源在src/ui/icons/。
- 图层行、锁图标、右键菜单：src/ui/main-window.cpp、layer-thumbnails.cpp、workspace-compatibility.cpp；复用现有QAction/图层命令。
- 面板标题栏/保存恢复：src/ui/panel-workspace.cpp、panel-workspace.h、panel-rail.cpp、reference-workspace.cpp；配置入口main-window.cpp、preferences-dialog.cpp。
- 顶部撤销/重做图标：src/ui/reference-workspace.cpp及workspace-compatibility.cpp，定位按钮而不是删除其命令。
- 前景/背景色：src/ui/canvas-view.cpp::setToolColors、color-sampling.cpp、main-window.cpp和preferences-dialog.cpp中的初始化/设置保存。
- 性能约束：src/render/paged-compositor.cpp、compositor.cpp；src/raster/tiled-image.cpp；src/jobs/scheduler.cpp。
- 现有专项：windows-qt/tests/panel-workspace-tests.cpp、curve-tools相关测试入口curve_properties_tests、zoom-presentation-tests.cpp、psd-open-tests.cpp、core-tests.cpp。

## 7. 已知问题与证据边界

### 已确认

- 本轮根因：移动命中跳过锁定图层；点击松开仍执行吸附；排版阶段覆盖不透明度精度；ADS未保存侧栏弹出状态；首次首页恢复顺序覆盖默认列宽。这些已修复。
- 本轮专项通过：editingRequirements、restartPersistence、dragAndColumn、persistentFlyoutAndColumnResize、collapsedGroupPlacement（panel_workspace_tests）。没有运行全量测试。
- 独立进程连续两次重启：分组、标签、关闭成员、侧栏展开、双颜色一致；面板340×425、浮动(168,157,340,420)；收起再停靠300×313。
- 最终原运行目录EXE真实PSD打开/连续拖动/撤销通过，runtime-verified/result.json passed=true。41个不同状态34次显示更新；打开8.73s、撤销131ms。这不是帧率保证。
- 首次GUI计划缺少immediateScreenshot而退出，修正计划后在runtime-final重新运行；原runtime失败证据保留，不是像素或拖动断言失败。
- 0.15.9既有性能证据：局部更新445ms vs全幅13.25s，RGBA差0；大图重采样准备仍33.97s、辅助工作约4.99s。本轮未重跑这些基准，仍可能等待。
- Qt测试期间已有QFont::setPointSize(-1)警告，本轮未扩展修复字体初始化。
- 不宣称所有PSD/复杂效果完整兼容；兼容边界见PSD-ADVANCED-EDITING.md及RELEASE-0.14.0.md。

### 未验证

- 本轮没有对所有外部PSD、跨显示器DPI组合、异常断电做穷举验证；不能把已通过的正常退出重启说成异常断电保证。
- 新的流畅度问题应先复现并定位，不假定都由同一缓存或刷新路径造成。

## 8. 下一步直接入口

1. 切到E:/Compositor-qt，读取本文、AGENTS.md、git status和git log -1。当前九项交互与画笔库/工作室已交付，等用户给出新的任务，不重复实施。
2. 若用户反馈面板，先保留其PreviewProfile/native-settings.ini；从panel-workspace.cpp及0.15.10专项复现。不要默认重置用户布局。
3. 新问题只检查相关代码；延续原生架构和现有布局，不降低清晰度，不重复安装依赖。
4. 有明确修改授权后完成必要GUI验证，原位更新运行目录；按当轮授权提交，不推送、不ZIP。

## 9. 必要命令（PowerShell）

```powershell
Set-Location E:/Compositor-qt
git status --short --branch
git log -1 --oneline
git -C E:/Compositor status --short --branch
$env:PATH='E:/Compositor-qt/windows-qt/.tools/bin;'+$env:PATH
cmake --build windows-qt/build/Release --config Release --target compositor --parallel 4
# 按改动选择已有目标；不要默认构建/运行整个测试集。
cmake --build windows-qt/build/Release --config Release --target panel_workspace_tests --parallel 4
& 'windows-qt/build/Release/Release/panel_workspace_tests.exe' -functions
# 从列出的实际函数中选择必要用例，勿猜测函数名或改低验收阈值。
& 'windows-qt/run/Compositor-Native/Compositor 中文版.exe' --diagnostics
# 实施并验证后才运行以下原位更新；无ZIP/安装步骤。
python -X utf8 windows-qt/scripts/deploy-preview.py
```

- 既有构建产物：windows-qt/build/Release/Release；无需重新安装Qt/MSVC或依赖。
- 扩展必要性能验证才用psd_open_tests、zoom_presentation_tests、core_tests，具体已验证函数见RELEASE-0.15.9.md；不是compositor_tests。
- 真实PSD只读样本：D:/2026/2026第五届“文化西藏”创意大赛/藏境拾光_03_扑克牌与包装.psd。
- PSD测试变量：COMPOSITOR_ZOOM_PSD；证据变量COMPOSITOR_TEST_EVIDENCE或COMPOSITOR_ZOOM_EVIDENCE，分别对应具体测试程序。
- 实际GUI计划入口：EXE --benchmark-plan <JSON>；复用validation/flow/release-plan.json格式，但必须指定**不存在的新outputRoot**，不要覆盖既有证据。
- 本轮已完成构建和必要GUI检查。没有新改动/失败/未解决疑点时不要重复跑测试。
