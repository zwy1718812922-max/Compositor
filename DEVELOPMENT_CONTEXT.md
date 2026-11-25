# Prism Photo Studio 开发交接
更新：2026-11-22，Asia/Singapore。用于新对话接续；下列历史验证不是本次重新执行的测试。

## 最新接续：0.18.32 审查加固与阶段一～十功能扩展及本机覆盖安装（2026-11-25）

本节覆盖下方历史记录中的当前版本与代码状态。工作区仍为 `E:/Compositor-qt`，分支 `codex/qt-native-migration`，工程格式仍 `v19`（未改 macOS `ProjectManifest.current`）。
- **版本与本地安装**：Windows 原生版当前为 **v0.18.32**，本地 `C:\Users\17188\AppData\Local\Programs\CompositorZH-Native` 已通过 NSIS 静默安装覆盖并完成 SHA-256 与 `--diagnostics`（RC=0）校验；未触碰 `CompositorZH-Lite`、用户工程或用户设置。
- **代码审查与加固基线（`d5dba80`）**：合入 v0.18.23–0.18.32（含 Cloud AI 三服务商框架、透明 PNG、模型选项、2× 局部编辑与锚点图层插入）及全仓 P0–P2 / Low 审查修复 + 21 项复审修补，全部纳入本地 Git 历史（未推远端）。
- **分阶段路线图**：已建立 [windows-qt/docs/DEVELOPMENT-ROADMAP.md](windows-qt/docs/DEVELOPMENT-ROADMAP.md)，并执行"每步验证即本地提交"节奏。
- **阶段一已完成（4 个独立提交）**：
  - `20314e3`（Step 1.1）：浮动画布独立窗口快捷键路由（`PanelWorkspace` 绑定浮动容器快捷键，不劫持文字输入框）。
  - `a755d1c`（Step 1.2）：超大画布（>24M 像素）`ZoomPresentation` 局部增量更新与画笔起笔稳定性（`brush_tests` 35/35 全绿，6500×4200 35 updates / 11.6ms / 0 未绘制像素变化）。
  - `96de5af`（Step 1.3）：关闭最后一个文档时清理进程级 `effectCache` 并在 `contentPreview` 对全源受管预览排队去重（释放后页池归零）。
  - `cd7f277`（Step 1.4）：为 `QPainter::save()/restore()` 取消与早退路径补齐 RAII `qScopeGuard`，消除 `Painter ended with 1 saved states` 警告。
- **阶段二已完成（2 个独立提交）**：
  - `baaf63e`（Step 2.1）：在 `core-tests`、`storage-fault-tests`、`diagnostics-tests`、`cloud-ai-tests`、`gui-tests` 补齐边界/并发防回归单测，并同步修补 `filterHalo(median)` 默认半径与 `smart-warp` 透视奇异中点 `w == 0` 校验（`core_tests` 1,437/1,437、`storage_fault_tests` 13/13、`diagnostics_tests` 全绿、`cloud_ai_tests` 27/27）。
  - `fc14eb4`（Step 2.2）：将 `/outputs/` 加入 `.gitignore`（保留本地文件不删）并同步交接文档。
- **阶段三已完成（3 个独立提交）**：
  - `83c45ec`（Step 3.1）：Cloud AI 拆为三段流水线（准备阶段受管预算 → 网络等待独立线程 0 字节占用 Scheduler → 解码落页受管预算），等待期间并发 384 MiB 后台任务无阻塞。
  - `d1b6f72`（Step 3.2）：新增“智能扩图（Outpainting）”模式（四边 0–2048 px 独立配置、黑白扩图范围示意、原图区域逐字节 100% 保留、可选同步扩展画布且整体单步撤销）。
  - `9df13da`（Step 3.3）：强化火山/混元/OpenAI 错误契约（支持 HTTP 200 嵌套 `Response.Error`/`error`、脱敏透出 `param`/`type`/`request_id`、`v3.5` `message.image.url` 兜底）并新增本地最近 10 条提示词历史（仅文本，失败/取消不清空输入；实网付费冒烟严格等待用户单次显式授权）。
- **阶段四已完成（3 个独立提交）**：
  - `aae90ec`（Step 4.1）：大笔径（256px–512px）污点修复提速（2× 下采样粗匹配 + 原分辨率局部细化、16×16 超级网格分组、平铺 2D `cellGrid`、`tryDonor` 无分支快路径与持久化 `std::barrier` 多线程红黑 SOR）；512px 突发输入 `peakWorkMs` **571.2ms → 139.1ms（4.1×）**、`finishMs` **1062.0ms → 315.6ms（3.4×）**、`displayedMs` **1187.0ms → 378.3ms（3.1×）**，精度回归误差零退化且逐比特决定性（`text_color_interaction_tests` 21/21 全绿）。
  - `ac4e243`（Step 4.2）：多选图层对齐与等距分布收拢至领域命令 `alignLayers` / `canAlignLayers`（左/中/右、顶/中/底、真正包围盒间距等距分布、单图层对齐选区/画布、锁定子树保护、零位移不记撤销、移动工具栏动态启用状态及 `图层 → 对齐与分布` 子菜单）。
  - `edbe36c`（Step 4.3）：高 DPI（100% / 125% / 150% / 200%）GPU 合成对齐与回退收口（`actualSize()` 物理像素对齐、`DPR > 1` 受管预览安全回退 CPU、`gpu_gui_tests` 四档 DPI 全部 6/6 且显存归零；同步修正 `ZoomPresentation::build` 大图增量更新按自然 512 块裁剪以保证与整图重算 0 像素差异，`zoom_presentation_tests` 8/8 与 `brush_tests` 11/11 全绿）；新增结构化 `PsdStore::exportIssues()` 与带“图层 / 类型 / 降级说明”表格及“定位选中图层”跳转功能的 PSD 导出降级弹窗。
- **阶段六（高频效率 TOP 3）已完成（3 个独立提交）**：
  - `3818473`（Step 6.1）：选区精修升级（真高斯 `canvasBlur` 羽化最高 250px、新增边界选区 `border`、扩展/收缩最高 250px、通过 `MainWindow::action` 补齐 `Ctrl+Shift+I` 反选与 `Shift+F6` 羽化快捷键）+ `Ctrl+点击` 图层/蒙版缩略图直接载入选区（支持 `Shift` 加选、`Alt` 减选、`Shift+Alt` 交叉，且不改变当前选中图层），同步补充右键与菜单入口。
  - `87619a0`（Step 6.2）：导出工作流升级（支持按倍率 `0.25×/0.5×/1×/2×`、自定义宽高锁比例、限制长边像素；新增 WebP 有损质量与无损模式导出；导出范围新增“仅选中图层（透明切图）”并自动裁去四周空白透明边距；新增毫秒级采样体积预估与偏好持久化；统一导出对话框复用结构化 PSD 降级弹窗）。
  - `f83ce6f`（Step 6.3）：大型展板图层管理效率增强（新增盖印可见图层 `stampVisible` / `Ctrl+Alt+Shift+E` 且保留原图层与锁定层不受阻、拷贝/粘贴图层样式含 `fillOpacity` 与图案附件且支持多选单步撤销、新增 6 色图层颜色标签并随 `.ccompx` 持久化、图层面板新增智能对象/含样式筛选按钮及按颜色标签关键词搜索与一键清除）。
- **阶段七（专业画质与调色合成进阶）已完成（3 个独立提交）**：
  - `01abcfa`（Step 7.1）：补齐 8 种高频混合模式（颜色减淡、颜色加深、线性减淡/添加、排除、色相、饱和度、颜色、明度），打通 W3C 合成引擎、剪贴蒙版、`MoveScene` 拖动、GPU 安全回退、UI 下拉菜单与 PSD 4 字符键双向无损读写（`psd_roundtrip_tests` 5/5、`advanced_psd_tests` 6/6、`gpu_gui_tests` 6/6 全绿）。
  - `95ee0b6`（Step 7.2）：新增实时直方图可停靠面板 `HistogramPanel`（`histogram-dock`），支持 RGB 综合/明度/红/绿/蓝通道切换、120ms 防抖后台异步统计、均值/标准差/中位数读数及暗部死黑/高光溢出（>0.5%）裁切警示（`panel_workspace_tests` 9/9 全绿）。
  - `7a2fd08`（Step 7.3）：新增非破坏性画布视图水平翻转预览（`Shift+H`）与视图旋转（`R` 键拖动旋转、Shift 15° 吸附、顺/逆时针 15° 菜单、顶部 HUD 提示、`Esc` / `Ctrl+Shift+0` / `R+双击` 一键复位），通过统一 `viewTransform()` 保持翻转/旋转下的缩放锚点、平移方向、画笔/选区/文字交互坐标精确映射，且绝不改动文档像素或历史（`gui_tests`、`gpu_gui_tests` 6/6、`zoom_presentation_tests` 8/8 与 `--diagnostics` 全绿）。
- **阶段八（人像精修画笔与 Cloud AI 交互深化）已完成（3 个独立提交）**：
  - `686c22d`（Step 8.1）：新增减淡 / 加深 / 海绵（`dodge` / `burn` / `sponge`）局部光影与饱和度润饰画笔（`K` / `Shift+K` 组内切换、阴影/中间调/高光范围、加色/去色 Rec.709 亮度保持、曝光度/流量 1–100%、硬度平滑衰减、选区裁剪、透明像素保护、压感与单步撤销），同步在 `restoreFamiliarWorkspace()` 补齐阶段六/七新增菜单入口。
  - `ba6c83b`（Step 8.2）：新增涂抹与局部模糊画笔（`smudge`，快捷键 `N`，支持“涂抹 / 局部模糊”模式切换、强度 1–100%、硬度可调、预乘 Alpha 安全混合、选区裁剪与单步撤销）。
  - `eb2c1bb`（Step 8.3）：Cloud AI 交互深化——（1）局部修图模式新增“涂抹重绘区域”一键开关，直接切入选区画笔并以半透明红色高亮所涂重绘范围（`Alt` 拖动擦除），提交或切模式自动退出并还原原工具；（2）文字生成与当前图层改图模式新增“额外参考图层 / 垫图（最多 2 个，可选）”可见光栅图层勾选列表，明确公示上传范围、拒绝隐藏图层，在火山方舟 Seedream（`image` 数组）与 OpenAI（`/images/edits` `images` 数组）完整发包，并在腾讯混元侧明确禁用与提示（零静默丢弃；`cloud_ai_tests` 32/32、Phase 8 `core_tests`/`gui_tests` 及 `--diagnostics` 全绿）。
- **阶段九（色彩范围、批量导出、液化、对称绘制、质感滤镜与本机覆盖安装）已完成（6 个独立提交）**：
  - `7bb3713`（Step 9.1）：新增「选择 → 色彩范围…」智能选区（`colorRangeMask` / `colorRangeSelection` / `editColorRange`），支持吸管取色与 `+ / -` 多色增减、颜色容差（0–200）、高光/中间调/阴影及六色相预设、实时黑白蒙版与原图切换预览及反选。
  - `7e63585`（Step 9.2）：新增「文件 → 批量导出…」（`Ctrl+Alt+Shift+S`），支持多画板或多顶层图层/组勾选导出、透明切图裁边、PNG/JPEG/WebP、多倍率（`0.5×/1×/2×/3×`）同批输出、前缀/后缀命名与重名自动去重，并经后台 `Scheduler` 队列带可取消进度条执行。
  - `51d7475`（Step 9.3）：新增「滤镜 → 液化…」（`Ctrl+Shift+X`），基于逆向位移场网格 `LiquifyField` 实现向前变形、膨胀、褶皱与重建还原四种交互画笔及实时原图对比，不重复模糊原图，支持选区裁剪与单步撤销。
  - `7df3db3`（Step 9.4）：新增画笔/橡皮对称绘制（垂直、水平、双轴、径向 3–12 瓣），在共享笔划缓冲上同步镜像/旋转笔尖（含 MyPaint/自定义笔尖角度镜像，跨轴不叠黑不互相覆盖），画布渲染青色对称轴与可拖动中心锚点，支持单步撤销（`brush_tests` 35/35 全绿）。
  - `9d7a9ce`（Step 9.5）：新增「添加噪点 / 胶片颗粒（`noise`）」与「镜头暗角（`vignette`）」可编辑滤镜（分块无缝决定性渲染、支持 `.ccompx` 往返持久化），并将「渐变映射（`gradientMap`）」升级为支持 3 色阶（暗部/中间调/高光）、反向渐变及 5 套内置质感预设（`adjustment_panel_tests` 6/6 与滤镜/调整回归全绿）。
  - Step 9.6：通过 `windows-qt/scripts/package.py` 生成最新不含私密源码的原生候选安装包（`dist/candidate-20261123-055642/PrismPhotoStudio-0.18.32-x64-Native-Setup.exe`，85.69 MB，含 `imageformats/qwebp.dll`），静默覆盖安装至 `C:\Users\17188\AppData\Local\Programs\CompositorZH-Native`；校验安装版与构建版 `PrismPhotoStudio.exe` SHA-256 完全一致（`370841289FB8978FFE3DD5C78E9D071DCD2CF2F69AF5AA1147E8664693E0F4E5`），并在隔离系统 `PATH` 下运行 `--diagnostics` 通过（`RC=0`，`chineseQtTranslations=true`），未触碰 `CompositorZH-Lite`、用户工程或用户设置。
- **阶段十（导航器/参考线/网格、选择并遮住、本地内容识别填充、8色 HSL、裁剪拉直/透视、高低频磨皮与本机覆盖安装）已完成（7 个独立提交）**：
  - `8f9c75e`（Step 10.1）：新增可停靠「导航器」面板 `NavigatorPanel`（`navigator-dock`，后台防抖缩略图 + 红框视口拖拽定位 + 缩放滑块/适配/100%）、`视图 → 新建参考线布局…`（多列/多行/间距/边距一键生成与去重，单步撤销）及画布网格叠加（`Ctrl+'` 开关 + `网格设置…`，支持主网格与细分网格）。
  - `50ec776`（Step 10.2）：新增「选择 → 选择并遮住 / 调整边缘…」（`selectRefineEdge`），支持平滑/羽化/对比度/移动边缘、杂边颜色净化（`decontaminateEdgePixels`）、红膜/黑底/白底/透明棋盘格 4 种实时预览，以及输出为选区、当前图层蒙版或新建带蒙版图层（单步撤销）。
  - `8ee9723`（Step 10.3）：新增本地离线「编辑 → 内容识别填充…」（`Shift+Backspace`，`contentAwareFill`），复用多尺度 PatchMatch + Poisson/SOR 引擎对任意选区（含透明孔洞）智能修补，选区外逐像素 100% 不变，后台可取消执行并支持单步撤销。
  - `74218b8`（Step 10.4）：新增 8 色独立 HSL 混色器（`hslMixer`，红/橙/黄/绿/青/蓝/紫/品红独立色相/饱和度/明度调节，饱和度渐进权重保持中性灰不变），完整接入调整面板、非破坏性调整图层、直接图像调整与 `.ccompx` 往返持久化（`adjustment_panel_tests` 6/6 全绿）。
  - `bea5fda`（Step 10.5）：裁剪工具升级——新增裁剪选项栏 `crop-options`，支持「普通裁剪」「一键拉直（拖参考线自动旋正并内接裁切零黑边）」「透视裁剪（4 角拖拽 + 3×3 透视网格单应性矫正）」，均支持单步撤销。
  - `8432924`（Step 10.6）：新增「滤镜 → 高低频磨皮（一键搭建）…」（`frequencySeparation`），同时补齐 `linear-light`（线性光）混合模式与 PSD `lLit` 双向支持；一键生成「高低频磨皮」图层组（「低频 · 光影与色彩」+「高频 · 纹理与细节」`linear-light` 无损重建 ≤ 3/255），隐藏原图非破坏性保留并支持单步撤销。
  - Step 10.7：通过 `windows-qt/scripts/package.py` 生成最新不含私密源码的原生候选安装包（`dist/candidate-20261125-161721/PrismPhotoStudio-0.18.32-x64-Native-Setup.exe`，含 `imageformats/qwebp.dll`），静默覆盖安装至 `C:\Users\17188\AppData\Local\Programs\CompositorZH-Native`；校验安装版与构建版 `PrismPhotoStudio.exe` SHA-256 完全一致（`991D18F7746E6D4D99A06DCE745E2DC50D8FD93390ED8BFB9D302097FF59C46F`），并在隔离系统 `PATH` 下运行 `--diagnostics` 通过（`RC=0`，`chineseQtTranslations=true`），未触碰 `CompositorZH-Lite`、用户工程或用户设置。
- **阶段十一（自动调色/白平衡、三色轮色彩分级、文字变形、存储/载入选区、测距标尺与取样点）已完成（5 个独立提交）**：
  - `2e11bfd`（Step 11.1）：新增一键「自动色调 / 自动色阶（`Ctrl+Shift+L`）」「自动对比度（`Ctrl+Alt+Shift+L`）」「自动白平衡（`Ctrl+Shift+B`）」（自动创建可编辑非破坏性调整图层）以及「白平衡 / 色温色调（`whiteBalance`）」调整与中性灰吸管校正。
  - `ca6be2c`（Step 11.2）：新增「色彩分级（三色轮）」（`colorGrading`），提供阴影/中间调/高光交互色轮控件、明度/混合度/明暗平衡滑块，支持调整面板、非破坏性调整图层与 `.ccompx` 持久化（`adjustment_panel_tests` 6/6 全绿）。
  - `cc7cfdf`（Step 11.3）：新增非破坏性「文字变形（`textWarp`）」（弧形/拱形/旗帜/波浪/凸起，支持弯曲度与水平/垂直扭曲），2× 超采样抗锯齿渲染，保持双击可编辑与 `.ccompx` 持久化。
  - `5f16789`（Step 11.4）：新增「选择 → 存储选区… / 载入选区…」，将命名选区以 PNG 压缩 Alpha 存入 `.ccompx` 工程，支持替换/加选/减选/交叉与删除（单步撤销）。
  - Step 11.5：新增「标尺测距（`measure`，与吸管同组 `I`/`Shift+I`）」工具（实时 HUD 距离/ΔX/ΔY/角度、`Shift` 45° 吸附、一键按角度拉直）与画布固定颜色取样点（吸管 `Shift+点击` 固定最多 4 点 `#1–#4`，`Alt+Shift+点击` 移除，在「信息」面板实时更新 RGB/HSL/HEX 数值；`panel_workspace_tests` 9/9 全绿）。
- **下一步**：如需将阶段十一成果同步到本机安装目录，执行打包与静默覆盖安装即可；后续也可继续推进批处理动作预设或阶段五发布审计流水线。

## 待开发需求 API 图像处理三服务商（2026-11-07）

用户要求增加API图像处理功能并整理开发建议，进一步明确首版支持：火山、腾讯混元、OpenAI。当前仅完成方案核对，未实施代码或进行用户图片API测试。
- 用户指定火山模型ID为 `doubao-seedream-5-0-260128`。本轮临时授权测试但强调剩余额度少；实际只执行1次GET /api/v3/models，HTTP 200且目录包含该ID，生成请求0次。仅验证鉴权与模型可见，尚未验证生图权限、余额或出图；不批量、不自动重试付费请求。临时密钥只通过不回显输入送入本次请求，未写入项目、文档、日志或界面原型，不要把密钥抄入交接。
- 火山按方舟Seedream图像接口适配，支持API Key及Model ID/Endpoint ID配置；OpenAI按Images生成/编辑接口适配。
- 腾讯优先按TokenHub当前Hy生图文档适配：hy-image-v3与hy-image-v3.5-preview是不同请求结构，文档当前为同步返回；不能把旧AIART异步接口、混元聊天接口或CAM密钥与TokenHub API Key混用。旧账号原生云API可另设适配。
- 三家统一面板、独立适配器与能力表。文生图和参考图编辑为首版基础，蒙版/扩图/透明背景/多图等按服务商和模型能力启用，不假定只改base URL即可全兼容。
- 明确选择上传范围及目的服务商，用户点击发送后才上传；不自动发送当前工程、隐藏图层或个人作品，不因失败自动把作品转发到另一家。密钥隔离保存在系统凭据库，不进入工程/日志/安装包。
- 用户最新明确：**不要结果预览，完成后直接生成新图层**，取消预览/确认应用这一步；一次撤销，保留原图。网络等待与图像编解码分离，复用现有内存预算与文档版本校验。付费请求超时不盲目重发。
- 用户纠正面板布局：指**AI面板内部上下纵向排列**，不是AI与图层两个面板上下分区；放入右侧现有面板栏。API配置建议位于编辑→首选项→AI服务，AI标题栏齿轮作为同一设置页快捷入口。
- 操作体验待落地：统一AI图像处理面板，设置页只配置密钥，面板选择服务商/模型、处理方式及输入提示；发送对象和上传范围必须清楚。生成后台进行、结果绑定发起任务的原文档和目标坐标，不能因切换文档而插错。完整图层编辑、局部编辑和扩图分别设计结果图层与撤销行为；具体交互仍处方案阶段，不代表已实现。
- 官方参考：火山 https://console.volcengine.com/ark/region:cn-beijing/docs/image-generation-api ；腾讯 https://cloud.tencent.cn/document/product/1823/135745 ；OpenAI https://developers.openai.com/api/docs/guides/image-generation 。模型可用性和参数需在实际接入时复核。

## 推文素材使用约束（2026-11-07）

用户明确反对把用于排查卡顿的个人工程截图放入对外推文。反馈截图和作品仅能用于问题排查；未获得单独授权，不得复用于宣传、示例、配图或云端文档转换。本轮Word已移除作品截图，用自制纯功能示意图替换；桌面旧交付也已修正，含作品的本地QA预览已删除，原始素材未改。修正版位于桌面 `Prism_Photo_Studio_0.18.22_图文更新推文_修正版.docx`。推文未发布到公众号，该截图未加入GitHub安装包。之前Adobe上传/初始化接口均报内部错误，之后查询也报错，无法确认失败请求是否留有云端副本；不能宣称从未传出或云端已清理。后续文档检查仅本地处理，除非用户明确授权具体素材和云端服务。

## 最新发布补充：独立公开下载仓库（2026-11-07）

用户明确授权新建公开下载仓库，仅放安装包与校验文件，源码保持私有，并把链接补入公众号推文。已完成。
- 公开仓库：`https://github.com/zwy1718812922-max/PrismPhotoStudio-Releases`，仓库ID1449248669；源码仓库`zwy1718812922-max/Compositor`仍为private，未改可见性或源代码。
- 最新Release：https://github.com/zwy1718812922-max/PrismPhotoStudio-Releases/releases/tag/v0.18.22，ID `437502301`，tag `v0.18.22`。公开仓库main仅有`SHA256SUMS.txt`，tag指向校验文件提交`fb747ece0eaa64caed0c2c064b232de6389e43fe`；没有复制源码提交或历史。Release仅有Setup与校验文件两个上传附件。
- **必须使用公开重打包的安装器**：77,663,114字节（约74MiB），SHA256 `1451061586e1a4b235bd59fbec7220ee64909374a25d7d2090d09466ee3c1f5b`。私有仓库先前的161MiB安装包带完整项目源码ZIP，不能转发到公开仓库。
- 公开包移除了`Compositor-native-source.zip`、内部开发文档、迁移来源记录、调试符号和本地验证示例。保留必需的AI/MCP运行脚本、用户操作文档、许可与对应第三方库源码；QtADS库源码单独随包，第三方许可告知已改为实际相对路径。应用EXE仍是已验证0.18.22，哈希`35f3a3787c298e1ce696af2c53e59d4f67adfa40418b8a93765a834debc3824f`。
- 候选目录：`E:\Compositor-qt\windows-qt\dist\candidate-20261107-182734`。打包适配脚本、privacy-audit.json、匿名下载验证都在`windows-qt/validation/public-release-0.18.22/`。默认package.py仍会打入项目源码，不可直接用它的旧包公开发布；后续公开分发应沿用本轮过滤并复核。
- 解包逐文件核对、运行库/PE、启动、旧格式往返渲染及实际MCP工具检查通过；权威验证`E:\Compositor-qt\windows-qt\validation\package-20261107-182847/summary.json`。第一次公开候选漏了MCP用户手册，最终候选已补齐后才验证发布，未上传中间包。
- 通过完全不带认证信息的请求，完整下载两个公开附件并重新计算SHA256，与本地及GitHub服务器digest一致。published.json中的正式download字段已替换draft的untagged路径。
- 下载入口：`https://github.com/zwy1718812922-max/PrismPhotoStudio-Releases/releases/latest`；0.18.22直链见published.json。推文下载段应改为公开仓库入口和约74MiB，不再写私有仓库或161MiB。
- 未改本地已安装程序、源码仓库可见性或业务代码；原有未提交交接、需求记录和outputs继续保留。本节同步到旧根交接。

## 最新发布补充：GitHub 安装包（2026-11-07）

用户随后明确要求“更新GitHub上面的安装包”，已完成；本节覆盖历史“不创建安装器/ZIP”的交付范围。
- 最新正式Release：`windows-v0.18.22`，ID `437462926`，页面 https://github.com/zwy1718812922-max/Compositor/releases/tag/windows-v0.18.22 。源码仍为 `740603088a050d6cc501e39ac96301e1c0c31bba`；未改应用代码，旧0.10.0发布保留。
- **仓库为私有，保持原可见性**，浏览器下载须登录有权限的GitHub账号。匿名404不是文件缺失。正式附件URL在published.json/public-release.json中，不能使用draft上传响应里的untagged URL。
- Setup：`PrismPhotoStudio-0.18.22-x64-Native-Setup.exe`，168,989,480字节（约161MiB）；SHA256 `7f18f62285f859031aacb30a51a0d906ba491fd906b01f4d382d5adecbb63d65`。同时发布SHA256SUMS.txt；两项服务器digest与本地一致，校验文件通过认证下载读回验证。
- 安装器为未签名NSIS原生版，包含Qt/Skia/CRT、许可及对应源码。默认独立原生版目录，可覆盖同目录原生版；旧版程序目录保留。日常编辑无需Node，附带可选MCP需要Node。
- 复用已验证的0.18.22二进制和冻结依赖。旧NSIS缓存缺失，下载官方electron-builder-binaries的便携nsis-3.0.4.1，来源哈希见compiler-source.json。现有package.py一次性内存适配：源码ZIP使用git archive HEAD的已跟踪文件，排除本地交接和validation示例；未打包用户作品或未提交内容。
- 候选：`E:\Compositor-qt\windows-qt\dist\candidate-20261107-171029`；ZIP也生成并验证，但仅上传Setup及校验文件。解包逐文件哈希、x64 PE依赖、隔离系统PATH启动、旧格式往返/渲染、实际MCP launcher和9个工具检查通过。权威结果：`E:\Compositor-qt\windows-qt\validation\package-20261107-171345/summary.json`。
- 旧MCP测试假定启动即有文档而首次失败；一次性测试副本先在空欢迎页创建合成原始文档，保留全部断言后通过，未修改产品行为。仅结束已确认由测试launcher启动的进程。
- 本轮未执行安装器或覆盖本机安装，正式EXE保持原哈希。默认设置相较上一轮已变化，最后写入17:06:43，早于此次解包验证；未恢复或改写用户状态，不能声称与上一轮设置哈希一致。
- 证据根 `windows-qt/validation/github-release-0.18.22/`：published.json、public-release.json、provenance.json、package-verification-path.txt。凭据只从现有Git credential helper在内存读取，未保存到证据。未改仓库可见性，未合并main。
- 原有未提交交接/需求文档及outputs保留；以下历史验证不必重跑。

## 最新接续：0.18.22（2026-11-07）

本节覆盖下方历史记录中的当前状态。实际项目 `E:/Compositor-qt`，分支 `codex/qt-native-migration`，格式仍 v19。
- 用户明确反馈“滚轮缩放还是卡”，随后确认 **拖动素材后更卡**；继续要求运动时保持画质、素材拖动不得抖动。此前更新云端与本地覆盖安装授权持续有效。
- 最终 HEAD / origin 同为 `740603088a050d6cc501e39ac96301e1c0c31bba`；本轮含 `587990d` 与 `7406030` 两个提交，已更新 Qt 开发分支，未合并 main。Windows 版本 **0.18.22**，正式安装与预览已覆盖并验证。
- 旧的单步滚轮测量不能代表连续滚动。现用只读 FROST X PSD（8000×4500、188,469,152 字节）、实际视口2142×848、100次/8ms滚轮输入、正反向与最后交替输入；分别测试刚打开与拖动N01后立刻滚动。用户保存的步进为1.19，默认习惯保持（Alt+滚轮缩放）。
- 主要修复：缓存相机变化期间不变的变换框几何；裁剪透明中间表面且保留混合顺序；纯平移保留关联蒙版线性参数；源缓存按平移损伤局部更新，继续在后台完成；清晰视口和对应相机一起发布，连续缩小时允许有效中间帧推进；完整缓存到达时保留相同相机的最终清晰帧；旧分页资源在后台释放；缩略图独立读取缓存，邻近显示页批读。
- 清晰视口密度最终取 `min(1, zoom * DPR)`，不加推测性过采样，避免跨越原生表面内存阈值。没有低清图放大或停止后锐化。大图 mip 仍全量重建。
- 大型纯色栅格仅复用**逐字节一致的RGBA源区域**，仍走原来的裁剪/采样/混合路径。`QColor`无效值必须明确写 `QColor()`，不能用赋值 `={}`（会选到Qt颜色重载）。非纯色、编辑后失效与COW验证通过。
- **最终正式安装版**19%步进：拖动后输入+绘制平均 **6.50 ms**，p95 **11.36 ms**，峰值 **15.54 ms**；另计最长“目标仍在变化但显示缩放未推进” **61.31 ms**。前3个采样仍显示旧修订，随后持续发布当前清晰帧，最终目标未丢失。8%共同条件刚打开滚轮均值57.08→7.28ms。不能把输入耗时当成可见响应时间，也不能把32倍/最小倍率停留当卡顿；仍有约60ms首次跨倍率等待，不能声称零卡顿。
- 定向核心/GUI/缩放检查共303个QtTest通过计数（含重复初始化/清理和DPR场景，不是303个独立测试），0失败/跳过。真实PSD的417,286静止区域像素一致；移动后的实际完整源缓存逐512块与串行参考一致，SHA256仍 `8f517c3046ac6e090854d8556d17365b3325d22bca586eab895aa40d4a1c9eb3`；1×/2×DPI缩放停止前后逐像素一致。
- 候选/安装版隔离系统PATH启动、编辑撤销、保存重开和渲染通过；构建/预览/安装EXE与QtADS哈希一致，默认设置与用户原件哈希保持。没有结束用户进程，没有保存或导出用户原件，没有将真实作品截图写盘。
- **权威证据**：`windows-qt/validation/wheel-0.18.22/verification.json`、`focused-summary.json`、`installed-delivery-user-summary.json`、`installed-delivery-runtime/summary.json`。`final-*.xml`为最终像素检查；核心代码未变后复用了最终core结果，UI/缩放/真实图测试在最后相机修改后重跑。
- 中间试验不代表交付：直接用纯色填充替代原采样、局部大mip重建、全局预乘页缓存均未交付；连续取消过时相机任务会饿死中间帧、完全推迟源缓存重建也未改善，均撤回。`installed-user`是中间版，曾测到146ms等待；最后`installed-delivery-user`才是交付结果。
- 可回退0.18.21的原始备份：`E:/Compositor-backups/release-0.18.22-20261107-wheel`；最后覆盖前的中间0.18.22备份：`E:\Compositor-backups\release-0.18.22-20261107-wheel-delivery`。匹配符号路径见verification。没有创建新安装器或ZIP。
- 最终云端Qt CI（42357331063）交付时pending，Verify（42357331057）in_progress；不能声称远端通过。状态保存在ci-status.json。
- 原有 `DEVELOPMENT_CONTEXT.md`、`需求与回复记录.md`、`outputs/`保持未提交；交接同步到旧根 `E:/Compositor/DEVELOPMENT_CONTEXT.md`。后续仅检查新任务相关代码，不重装依赖或重扫仓库。

## 历史接续：0.18.21（2026-11-07）

本节覆盖后文历史版本和限制。实际根目录仍为 `E:/Compositor-qt`，分支 `codex/qt-native-migration`。
- 最近用户要求优化素材拖动、缩放，运动时保持画质，尤其不得抖动。实际只读复现文件为 `D:/2026/2026中山市工业设计大赛/FROST X 零界_展板01.psd`（188,469,152 字节、8000×4500），截图对应 N01 主视觉素材。
- **当前版本 0.18.21，保存格式 v19**。提交 `222b65ec147d9ddadb4d4eb0c08b8dc14c174fd1` 已推送 origin 的 Qt 开发分支；已覆盖正式安装和预览，未合并 main。沿用本轮此前授权的推送和本地覆盖交付方式。
- TranslationPlan 固定手势基线，仅逐次校验变化图层；移动按下即准备缓存。超大无效果栅格预热当前显示密度，但不把该显示图写入全尺寸合成表。
- 移动显示保持未受影响像素、统一物理像素坐标、只重绘原位置和当前位置；移动素材 mip 满足当前屏幕密度。最终清晰帧在同一相机上保留，后台缓存完成不再次跳图；相机/内容变更仍失效。
- 吸附获取/释放为 6/9 屏幕像素，保持相邻参考线稳定。变换框使用本次计算内的图层索引，避免逐层扫描；fit/actualSize 不再触发全图层面板刷新。
- 本机基线关闭吸附/变换框：拖动输入+绘制平均 24.30 ms、峰值135.94 ms、首次准备339.02 ms。候选同条件平均3.38 ms、峰值4.26 ms、准备28.39 ms。
- **正式安装版**开启自动选择、吸附和变换框：平均 **3.07 ms**、峰值 **6.47 ms**、准备 **25.39 ms**；滚轮缩放约3.44–4.36 ms、实际像素4.24 ms、末次fit2.60 ms。首次fit26.91 ms；不是所有文件/硬件的帧率保证。吸附使输入保持同一位置时，有效修订数减少不能视为丢帧；后台空闲等待也不能视为首帧延迟。
- 定向验证去重 **99 个计数**（含初始化/清理及1×/2× DPI场景），0失败/跳过；未跑全套。真实 PSD 417,286 个静止区域像素完全一致，移动帧与松开后帧完全一致；移动后完整源合成与串行参考 SHA256 同为 `8f517c3046ac6e090854d8556d17365b3325d22bca586eab895aa40d4a1c9eb3`。撤销恢复原元数据。
- 候选和安装版通过隔离系统 PATH 启动、编辑撤销、保存重开和渲染检查；三处 EXE/DLL一致，默认设置/用户原件哈希保持；未保存、导出、截图用户作品到文件，未结束用户进程。
- 证据根目录：`windows-qt/validation/motion-0.18.21/`。以 `verification.json`、`focused-summary.json`、`installed-controls-measurement.json` 为准；中间 candidate-fit/warmed-fit 的首次缓存等待失败已由最终结果覆盖。
- 备份 `E:/Compositor-backups/release-0.18.21-20261107-motion`，匹配符号路径见 verification。Qt 远端 CI 已触发（run 42348043001），交付时仍运行，不能声称远端通过。
- 保留原有未提交 `DEVELOPMENT_CONTEXT.md`、`需求与回复记录.md` 和 `outputs/`；本节追加仍为本地文档改动。下一步按用户新任务定向检查，不重扫仓库、不重装依赖。

## 历史接续：0.18.20（2026-11-07）

本节覆盖下方 0.18.19 历史记录中的当前版本、HEAD、推送限制和性能状态；历史证据保留。
- 用户本次明确要求继续优化、更新云端仓库并覆盖安装，已授权本次提交和推送。
- 实际工作树仍为 `E:/Compositor-qt`，分支 `codex/qt-native-migration`。HEAD/远端同为 `4be6373288f5af3255b6fd0734a6a0eff59e37f9`，已推送到用户自己的 origin；没有合并 main。
- 当前 Windows 版本 **0.18.20**，格式仍 v19。效果计算改为每个表面解析一次 range/noise/fxContour，保留原数值计算顺序；新增 raw/effects/finalTiles 分段计时。
- 定向 core/gui/zoom 共 **400 个 QtTest 计数通过，0 失败/跳过**（含初始化/清理）。真实工程合成 SHA256 与历史相同；即时/停止后缩放、派生投影移动撤销通过。
- 旧安装版与候选版各三次：首清晰画布中位数 **4.354→3.342 秒**，读取后等待 **3.028→2.014 秒**，合成 **2.703→1.688 秒**。效果计算约 1.70→0.68 秒，最终分页约 0.92 秒；仅此本机样本。
- 正式安装和预览均已覆盖，候选/正式版系统 PATH 隔离启动、编辑撤销、保存重开和渲染一致通过；三处 EXE/DLL 哈希一致。正式版单次复查首画布 3.623 秒、读取后 2.263 秒。默认设置及用户原件哈希未变，没有结束用户进程。
- 证据：`windows-qt/validation/canvas-0.18.20/verification.json`、`comparison.json`、`focused-summary.json`、`installed-final/result.json`。
- 备份：`E:/Compositor-backups/release-0.18.20-20261107-display`；匹配符号见 verification 中 symbols。
- 云端 Qt CI 已触发，交付时尚在运行，不能声称远端通过；旧 WebView2 Windows 流程在 npm ci 因 temp@^0.10.0 不存在（ETARGET）失败，未修改旧项目；详见本轮 ci-status.json。
- 本次仅提交 8 个代码/测试/版本/发布说明文件；保留原有 `DEVELOPMENT_CONTEXT.md`、`需求与回复记录.md` 未提交内容及 `outputs/`。本节追加在本地交接文件中。

## 1. 目录、任务边界与用户偏好
- **实际开发根目录：`E:/Compositor-qt`**；本文同步到 `E:/Compositor/DEVELOPMENT_CONTEXT.md`。
- `E:/Compositor` 是保留的旧 Swift/macOS + Windows WebView2 工作树，不是当前 Windows 实现。
- 开始开发先读实际根目录 `AGENTS.md`。其中 Swift/Xcode 指原 macOS 项目；Windows 使用下面的 Qt 命令。
- 当前请求仅更新交接文档：**不修改业务代码，不擅自提交 Git**。后续提交以用户当次授权为准。
- 持续约束：**不推送；只做必要的定向验证；不能牺牲缩放清晰度和流畅度**。
- 之前已授权优化完成后覆盖正式安装；不要重复询问已授权动作，也不要把历史授权扩展到无关操作。
- 不结束用户正在使用的编辑器，不覆盖用户作品或默认工作区配置，不重复安装依赖，不制作 ZIP/新安装器。
- 保留未提交文件和 `outputs/`；不要 `git reset/clean`。不为接续工作重扫整个仓库或重读全部长历史。

## 2. 项目目标与关键架构（已确认）
- 产品：Prism Photo Studio，独立中文 Windows 图像编辑器，支持分层合成、PSD 编辑、文字/蒙版/样式及绘画。
- 技术栈：C++20、Qt 6.11.3 Widgets、CMake/MSVC；Skia、LittleCMS、QtADS 项目分支、libmypaint/json-c、libpng/libjpeg。
- 当前 Windows 版本 **0.18.19**；原生 `.ccompx` 保存格式 **v19**，保留旧 `.ccomp` 兼容路径。
- Windows 独立版本化；不要因 Windows 修改去改 macOS `ProjectManifest.current`。持久化结构变更须核对对应格式文档。
- `Snapshot/Document` 使用不可变/COW 状态及事务；一次操作一次撤销，异步结果必须校验 revision/transaction。
- `TiledImage` 为 512×512 分页，边缘页只保留实际范围；共享 PagePool 预算为驻留 192 MiB、磁盘 2 GiB。
- 冷页压缩与 COW 共用预算；Scheduler 工作区准入预算 512 MiB，支持 owner 取消及过期结果丢弃。
- 原尺寸分页合成缓存 + 满足当前显示密度的 mip；放大使用原像素页，不允许低清图放大后停止才锐化。
- 全局效果按视图缓存；并行块最多 2 个，准入必须计算 halo 扩展后的实际工作区；取消须 join 后再释放捕获对象。
- 主要入口（相对实际根目录）：`windows-qt/src/ui/canvas-view.*`、`windows-qt/src/render/paged-compositor.cpp`、`windows-qt/src/raster/tiled-image.*`、`windows-qt/src/jobs/scheduler.*`。

## 3. 已完成功能与重要决策
- 已有原生图层/组/蒙版、可编辑文字、曲线与颜色、选择/修复/变换、26 笔刷库及工作区持久化。
- PSD 支持上述多类内容及智能对象，但不声称覆盖 Photoshop 全部语义；兼容边界保留在现有文档/测试中。
- 0.18.13：修复全面审查的 8 项问题及相关崩溃/测试失败，接入 `.github/workflows/windows-native.yml`。
- 该阶段曾完成 18 套测试、1696 通过/0 失败/15 明确可选跳过，以及生命周期检查；这是历史结果，不必重跑。
- Qt 原生 CI 仅完成本地配置/验证；用户明确拒绝推送，**没有实际远端 Actions 验证**。
- 0.18.14：完成第 3～5 阶段，原生 PNG 分带流式读入、同资产 COW 复用、大附件临时映射、取消/预算保护。
- 旧 JSON 格式仍需整体解析，可能因预算拒绝；不能声称所有格式路径已完全流式化。详见 `windows-qt/docs/STAGES-3-5.md`。
- 0.18.15：选择/修复等移到后台、笔划队列独立撤销、预览避免多余 alpha 计算；这些有效修复保留。
- **已否决决策**：0.18.15 的低清概览即时重投影导致“拖动模糊、松开才清晰”，用户明确不接受，不能重新引入。
- 0.18.16～18：恢复完整源像素准备、复用图层表面、预编译 PresentationPlan、限制并发、PixelReadScope 和逐行精确合成。
- 大小图九个缩放级别的即时/停止后画面已逐像素对照；之前 188 MB PSD 的时间不能代表下面的原生工程。

## 4. 最近任务：原生工程读完后画布迟显（已交付 0.18.19）
- 用户截图工程名“跟着暴宝旦宝游恐龙园”，反馈“打开还好，显示画布特别久”。已完成针对性优化和正式安装覆盖。
- 实际只读样本：
  `D:/2026/重生纪元·恐龙AI创作专项赛/跟着暴宝旦宝游恐龙园/06_展板交付/跟着暴宝旦宝游恐龙园.ccompx`
- 文件 67,456,336 字节，3508×4961，31 层（22 栅格、9 可编辑文字）、15 个 spread=0 投影，多处非整数位置。
- 原件没有保存、修改、截图或导出；使用元数据、只读测量与像素哈希验证。旧 PSD 快路径不足以覆盖此文件。
- `windows-qt/src/render/effects.cpp`：spread=0 投影/外发光跳过无贡献的距离场与增长数组，alpha 范围逐行扫描。
- `windows-qt/src/render/canvas-blur.h/.cpp`：共享 `lineBlur<Channels>`，新增 Alpha8 路径，保持旧 RGBA 整数窗口/除数/舍入。
- `windows-qt/src/render/paged-compositor.cpp`：精确合成使用有界 PixelReadScope；最终块在原预算内最多双块并行，顺序写出。
- `SourcePresentationStats.layerSurfaces` 保留已生成的派生页及 worldBounds，避免尾部再次计算同一投影。
- 派生页只收集非组/非调整层；单层 ≤16 MP，总名义大小 ≤64 MiB，仍受共享 PagePool 管理。
- `windows-qt/src/ui/canvas-view.*`：MoveScene 复用派生页，保留分数世界坐标、位移、混合/不透明度/父组/剪贴关系。
- 复用检查除 activeId 外的全局绘制属性、颜色配置、图层/像素/蒙版/附件；画布尺寸等上下文改变必须失效。
- MoveScene 准备完成递增 `previewSerial`，修复首次拖动要等下一次输入才能刷新的问题。
- `windows-qt/src/app/ui-benchmark.cpp`：actualSize/fit 也记录即时派发和实际首帧，区分画面与后台队列空闲。
- 新增 `windows-qt/tests/alpha-blur-tests.cpp`；相关移动/原生像素 oracle 位于 `windows-qt/tests/gui-tests.cpp`。
- 尝试过的全局文字缓存未交付；分数坐标仍会走回退。不要取整图层位置或改变插值以换取速度。

## 5. 最近验证与性能事实
- 证据根目录：`E:/Compositor-qt/windows-qt/validation/canvas-0.18.19/`。
- 以 `verification.json` 和 `focused-summary.json` 为最终汇总：63 个 QtTest 计数通过（含 4 套初始化/清理），0 失败/跳过。
- 仅执行相关测试，没有跑现有全 22 套。覆盖 Alpha8/旧模糊一致、零 spread oracle、分页/取消、分数投影移动/撤销和清晰缩放。
- 用户工程完整合成与独立串行参考 RGBA SHA256 一致：
  `cdb369501f6c66e294f18cac445ee03b45235e9f42e3d717f5b0a47622ed4006`
- 候选与正式安装均通过隔离配置、系统 PATH 下的启动、编辑撤销、保存重开和渲染一致性检查。
- 同一用户样本，本机单次测量（毫秒；受系统缓存/负载影响，不能泛化或保证）：

| 阶段 | 旧正式版 0.18.18 | 新正式版 0.18.19 |
|---|---:|---:|
| documentReady | 1326.60 | 1473.84 |
| 实际首张清晰画布 | 8444.55 | 4860.58 |
| 像素合成 compose | 4846.69 | 3019.87 |
| 尾部 warm | 2059.74 | 310.61 |
| 读取完成后的画布等待 | 7117.95 | 3386.74 |

- 安装版缩放实际首帧约 4～39 ms，actualSize 约 11 ms、平移约 8 ms；峰值 commit 约 487.39 MiB。
- 某些步骤约 2.8 秒是在等恢复等后台任务全部空闲，不能当成界面冻结或停止后锐化。
- `baseline/result.json` 为旧安装；`final/result.json` 为候选（首帧约 4.35 秒）；正式安装以 `installed-project/result.json` 为准。
- `installed-project-measurement.json` 记录进程内存/原件保持；`candidate-runtime/summary.json`、`installed-runtime/summary.json` 为运行时验证。
- 中间移动失败已由最终 `move-guards.xml` / `gui-delivery.xml` 通过结果覆盖；不要把旧失败日志当成尚未修复。

## 6. 未解决问题、限制与推测
- **确认仍有性能空间**：该文件读取后仍等约 3.39 秒才能显示完整清晰画布，主要成本是约 3.02 秒 compose，尚非瞬时。
- **确认当前状态**：最近任务实现、定向验证、正式安装均已完成；没有记录中的未处理生产正确性失败。本次只做交接。
- **未验证推测**：效果预处理、最终精确块合成/复制可能继续优化；必须重新分段测量，不把推测写成已定位热点。
- 不能由本机单样本推导所有大文件性能；旧 188 MB PSD、候选版与正式版测量需分别标注。
- 未完成真实数位板硬件、所有外部 PSD、高 DPI/断电故障的穷尽验证；CI Mesa 只用于正确性，不能声称实测硬件 GPU 性能。
- 历史测试已通过不代表新修改免测；也不构成重跑全套的理由。后续按影响范围选必要用例。

## 7. Git、安装与证据位置
- 实际根目录分支：`codex/qt-native-migration`。
- HEAD：`854f10d530bc8df46240de8a2cb434a17dfe38fb`。
- 提交标题：`Avoid repeated shadow preparation and accelerate exact native canvas display in 0.18.19`；仅本地提交，没有推送。
- 交接前未提交状态：`M DEVELOPMENT_CONTEXT.md`、`M 需求与回复记录.md`、`?? outputs/`；业务代码已在上述提交。
- 旧根 `E:/Compositor` 分支 `codex/windows-advanced`；其交接文档被 `.gitignore` 忽略，因此同步后可能仍显示 Git 干净。
- 正式程序：`C:/Users/17188/AppData/Local/Programs/CompositorZH-Native/PrismPhotoStudio.exe`。
- 预览程序：`E:/Compositor-qt/windows-qt/run/Compositor-Native/PrismPhotoStudio.exe`。
- 构建程序：`E:/Compositor-qt/windows-qt/build/Release/Release/PrismPhotoStudio.exe`。
- 三处 EXE SHA256 一致：`7c30f600d37ccabbcb0108ac99db4cbe393f799631191bed55406f809fe82b61`。
- QtADS DLL、PE/注册 DisplayVersion、payload/preview 清单已核对；详细哈希见 `verification.json`。
- 正式安装注册项：`HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\CompositorZH-Native`。
- 用户设置：`C:/Users/17188/AppData/Local/Compositor/CompositorNative/native-settings.ini`，此次部署前后哈希不变。
- 旧版备份：`E:/Compositor-backups/release-0.18.19-20261107`；符号：`E:/Compositor-backups/symbols/prism-0.18.19/<EXE SHA256>`。
- 发布说明：`E:/Compositor-qt/windows-qt/docs/RELEASE-0.18.19.md`；长历史按需查 `需求与回复记录.md`。
- 验证目录中的 `update-local.py` / `finalize-local.py` 是一次性交付脚本，含排他备份/输出要求，不要直接重跑。

## 8. 下一步可直接执行的任务（若用户继续要求优化）
1. 进入实际 Qt 根目录，检查 Git 状态；保留上述文档改动和 outputs，不从旧 WebView2 工作树着手。
2. 复用第 4 节真实工程，只读打开；新建唯一 benchmark outputRoot 和隔离 profile，不修改用户工程/默认配置。
3. 先分开记录 documentReady、firstPaint、compose、warm、后台 idle；优先测量仍占主导的精确 compose 阶段。
4. 优化时保持分数坐标、可编辑文字/样式、像素 oracle、剪贴基底、halo 预算、取消/join 和缓存失效规则。
5. 仅按改动选择 alpha/core/paged/gui/zoom 用例；原生 oracle 与派生投影移动检查适合本次路径。
6. 若进入已授权交付，备份并覆盖预览/正式程序，核对 EXE/PDB/DLL 和隔离运行结果；不杀用户进程、不推送。

## 9. 必要命令（PowerShell；按需执行，不是要求现在重测）
```powershell
Set-Location E:/Compositor-qt
git status --short --branch
$env:PATH = 'E:/Compositor-qt/windows-qt/.tools/bin;' + $env:PATH
cmake --build windows-qt/build/Release --config Release --target compositor --parallel 4
# 仅构建受影响测试；其他 target 先核对 CMakeLists.txt
cmake --build windows-qt/build/Release --config Release --target gui_tests --parallel 4
& ./windows-qt/build/Release/Release/gui_tests.exe -functions
# 针对派生页移动；QtTest 输出参数包含逗号时加引号
& ./windows-qt/build/Release/Release/gui_tests.exe derivedShadowPagesKeepMoveOriginAndUndo
# 原生完整像素对照（只读、相对耗时，仅必要时运行）
$env:COMPOSITOR_SOURCE_ORACLE = 'D:/2026/重生纪元·恐龙AI创作专项赛/跟着暴宝旦宝游恐龙园/06_展板交付/跟着暴宝旦宝游恐龙园.ccompx'
& ./windows-qt/build/Release/Release/gui_tests.exe nativeProjectSourcePixelReference
Remove-Item Env:COMPOSITOR_SOURCE_ORACLE
# 安装版隔离检查；output 必须使用新的、不存在的目录
$handoffRun = 'windows-qt/validation/runtime-' + (Get-Date -Format 'yyyyMMdd-HHmmssfff')
python windows-qt/scripts/verify-native-runtime.py --output $handoffRun --installed 'C:/Users/17188/AppData/Local/Programs/CompositorZH-Native/PrismPhotoStudio.exe'
```
- 通用入口：`PrismPhotoStudio.exe --benchmark-plan <plan.json>`；可参考最近证据中的 plan，替换 outputRoot 为全新路径。
- 诊断入口：`PrismPhotoStudio.exe --diagnostics --profile <isolated-dir>`；不要让测试写入默认配置。
- 单套 runner：`python windows-qt/scripts/verify-native-suite.py --suite <executable-name-without-exe> --output <new-dir>`。
- 缩放测试源为 `windows-qt/tests/zoom-presentation-tests.cpp`；关注 `sourcePixelsAndToolbar`、`largeSourceStaysSharpDuringEveryGesture`。
- SDK/依赖复用 `windows-qt/.tools`。CI 软件 GL：`QT_OPENGL=software`，`QT_OPENGL_DLL` 指向 `.tools/ci-opengl-26.2.6/opengl32.dll`；不要将 Mesa 部署到正式安装。


## 2026-11-07 续接：云端 AI 面板首版代码（未发布）
- 实际目录仍为 `E:/Compositor-qt`，分支 `codex/qt-native-migration`，基线 HEAD `7406030`。本轮代码未提交；原有交接文档、需求记录、outputs 改动保留。
- 用户确认后开始实现：右侧 AI 面板内部单列上下排列；配置入口为“首选项 → AI 服务”，面板设置按钮直达该页。不是强制将 AI 与图层拆成上下两块。
- 已实现火山方舟、腾讯 TokenHub 混元和 OpenAI 的文字生成/当前图层改图适配。火山默认 `doubao-seedream-5-0-260128`。混元支持 v3、v3.5；仅展示已实现的两个操作，局部重绘、扩图尚未实现。
- 结果直接写为新栅格图层，原素材保留并隐藏，单步撤销；改图按原位置等比放置，无输出像素重采样。源工程改变则结果隐藏并标记旧版本；关闭工程后可将结果另开为新工程。切换标签不会写错工程；取消不会添加图层。
- 密钥通过 Windows Credential Manager 按 profile/服务商/接口地址绑定，不写 INI、工程、源码。没有预填聊天中的临时密钥。本轮付费生图调用 0 次，未上传个人作品。
- 编码、HTTP、解码和切片在后台任务运行。当前版本每任务保留 384 MiB 预算至请求结束；等待期间其他后台工作可能排队。没有自动付费重试、失败切换服务或自动降质。
- 新模块：`platform/cloud-ai.*`、`domain/cloud-ai-commands.*`、`ui/cloud-ai-panel.*`、`ui/ai-service-settings.*`。入口与兼容修改涉及 panel-workspace、preferences-dialog、dialog-layout、main-window、workspace-panels；无工程格式变化，仍 v19。
- 构建 compositor / cloud_ai_tests / panel_workspace_tests / gui_tests 已通过。最终 Windows 原生测试：cloud_ai_tests 13/13（含初始化清理）、首选项保存 3/3、面板生命周期及跨进程恢复 4/4；详见 `windows-qt/validation/cloud-ai-development/summary.json` 和 `*-final.xml`。早期首选项布局崩溃已经修复，不能把旧 preferences.xml 当作当前结果。
- 实际界面截图位于该验证目录 `native-screenshots/ai-workspace.png`、`preferences-ai-tab.png`。截图只用空白合成工程，设置截图的密码圆点来自已取消的模拟密钥。
- 说明和官方 API 合同链接见 `windows-qt/docs/CLOUD-AI.md`。只完成编译与本地模拟/原生 UI 验证，未真实付费生图验收、未打包、未覆盖安装、未推送 GitHub。编译产物仍沿用 0.18.22 开发版本号；正式交付前需单独升版并按公开包过滤规则打包。


## 2026-11-07 0.18.23 覆盖安装完成
- 用户明确要求覆盖安装，随后要求不要多余测试。本轮仅在打包前验证候选程序，收到该限制后不再运行功能测试；安装后只核对安装退出码、文件哈希、版本和设置。
- 版本已升至 0.18.23，NSIS 安装退出码 0。正式目录 `C:/Users/17188/AppData/Local/Programs/CompositorZH-Native` 与预览目录 `windows-qt/run/Compositor-Native` 已同步更新。未结束用户进程，未自动打开用户工程。
- 构建、预览、安装 EXE SHA256 一致：`80fabea73ce0277d4ee11cd5ca391b1730f0a46f49c258649dafb772eead0892`。系统卸载项 DisplayVersion=0.18.23；原 native-settings.ini 哈希保持不变。
- 旧版完整备份：`E:/Compositor-backups/release-0.18.23-20261107-cloud-ai`。安装证据：`windows-qt/validation/cloud-ai-install-0.18.23/installation.json`；独立候选启动/编辑/保存/重开检查结果在该目录 candidate-runtime/summary.json。
- 安装包：`windows-qt/dist/candidate-20261107-213503/PrismPhotoStudio-0.18.23-x64-Native-Setup.exe`，同目录有 SHA256SUMS.txt。沿用过滤打包流程，排除应用源码、内部文档、PDB 和个人作品，保留第三方对应源码/许可。
- 尚未提交或推送本轮 AI 代码，也未更新公开 GitHub Release；真实付费生图调用仍为 0。不要把前一节“未安装/仍0.18.22”当成当前部署状态。


## 2026-11-07 0.18.24 启动崩溃修复，已本地覆盖
- 用户反馈双击打不开。0.18.23 在真实旧配置下崩溃，转储确认 `ads::CDockWidget::setAutoHide → PanelWorkspace::initialize`：恢复旧工作区后，新 AI dock 没有 dock area/container，迁移代码对其调用 setAutoHide 导致空指针访问。与 API 密钥无关。
- 修复 `PanelWorkspace::restoreLayout`：成功恢复旧布局后，若 AI dock 被 ADS 留为 detached，通过 manager 的 addAutoHideDockWidget 挂回右侧栏；随后迁移、主页切换、再次导入旧布局均可安全执行。
- 升版 0.18.24，构建 compositor 和 cloud_ai_tests。只运行 `legacyLayoutRestoresAiPanel`：从真实旧 INI 只读提取布局，写入临时配置，验证首次启动和再次恢复旧布局，结果通过；遵循用户不要多余测试的要求，未重跑全套。
- 已覆盖正式安装及本地预览 EXE，更新卸载项版本和本地 payload 清单，保留全部用户设置与 Windows 凭据。热修复备份在 `E:/Compositor-backups/release-0.18.24-20261107-startup-fix`。证据：`windows-qt/validation/startup-fix-0.18.24/deployment.json`。
- 已使用正式默认配置打开安装程序，PID 34664，窗口 Prism Photo Studio 可见、响应正常、无新崩溃记录，留给用户操作。没有强制结束用户进程，没有发起 AI 请求。
- 本轮是本地热修复，尚未重打独立安装包或推送。0.18.23 的候选安装器包含启动缺陷，不应继续分发或重装；下次发布须从 0.18.24 或更新源码重新打包。
- 火山 API 已在前一轮按用户授权保存到 Windows 凭据管理器，默认配置选择 ark，模型 doubao-seedream-5-0-260128；记录中不要写入密钥。


## 2026-11-07 0.18.25 局部修图及尺寸保持，已覆盖安装
- 用户确认实施局部修图，整图/局部改图保持画布中的原尺寸，完成后覆盖安装，明确不做多余测试；安装期间又授权配置 OpenAI API。
- AI 面板新增“局部修图”，以当前素材和发起时的选区为目标。空选区禁用生成。只发送选区包围框加 8%（16～128 像素）邻近参考与灰度范围示意，三家服务分别映射多参考图格式。选区通过原图层逆变换映射到局部像素，沿用选区 alpha/羽化。
- 整图/局部改图使用不缩小原素材的补边对齐接口比例，结果去除补边并映射回原像素网格；保留原图层像素宽高、x/y、scale/scaleY、rotation、skew 和翻转。结果比例异常拒绝回填，不再等比缩小放入原图范围。
- 局部结果以原像素 COW 页为底，通过选区 alpha 融合生成区域；覆盖为 0 的源 RGBA 字节保持不变。直接写入完整新图层并隐藏原层，单步撤销。蒙版/图层样式沿用；画布扩图仍未实现。
- 仅检查 5 个直接相关用例：整图尺寸/比例回填、含旋转缩放的局部像素保护与羽化、三家范围示意格式、面板选区快照、几何/撤销/旧状态保护。全部通过。早期 QImage 格式/色彩空间元数据比较差异已改为真实像素哈希对比验证通过，见 geometry-final.xml；其余见 focused.xml。没有付费生图、没有重跑全套。
- NSIS 安装器退出码 0；正式安装与本地预览均更新至 0.18.25，原设置在启动前哈希保持。EXE SHA256：`9e02ab0c7b4d9084ae83eee4986395b68868c9eb162d30b5d1502fd52879ba9e`。原默认配置启动后窗口可见、响应正常，PID 53120，留给用户操作。
- 旧版备份：`E:/Compositor-backups/release-0.18.25-20261107-local-retouch`。安装器：`windows-qt/dist/candidate-20261107-225651/PrismPhotoStudio-0.18.25-x64-Native-Setup.exe`，同目录有校验文件。仅过滤后的应用包，无应用源码、个人作品、内部文档或 PDB；保留第三方源码与许可。
- 安装证据：`windows-qt/validation/local-retouch-0.18.25/installation.json`。实现/说明在 cloud-ai-commands、cloud-ai-panel、cloud-ai 适配器以及 docs/CLOUD-AI.md、RELEASE-0.18.25.md。工作树仍未提交/推送，公开 GitHub Release 未更新。
- OpenAI 密钥按用户授权保存在 Windows Credential Manager，作用域是正式默认 profile + openai + 官方 https://api.openai.com/v1。回读一致，不写入 INI/仓库。应用已有默认模型 gpt-image-2；当前服务商选择仍是 ark，用户在 AI 面板切换 OpenAI 即可使用。火山凭据保留。不要在交接、日志或说明中记录密钥。


## 2026-11-07 0.18.26 OpenAI 模型档位与自动比例，已覆盖安装
- 用户确认加入 Image 2/2.5/2.6 的模型设置，并延续前面确认的改图比例跟随素材方案。没有调用付费 API，未验证账号的新模型权限，不做自动服务/模型降级。
- 面板模型下拉包含 gpt-image-2、2.5 Sunburst/Flare、2.6 Sunburst/Flare，并保留首选项中的自定义 ID。Image 2 显示 low/medium/high/auto，2.5/2.6 加 xhigh/max；仅 2.6 显示并发送 complexity=low/medium/high。默认 high 质量、medium 复杂度，各模型分别保存选项，切换服务隐藏不支持的字段。网络请求传递明确字段，错误组合在提交前拒绝。
- 生成比例默认跟随整图、选区加上下文或文字生成的画布比例；支持手选常见比例及自动/指定近似长边。cloudAiOutputSize 选择满足模型边长、面积和比例限制的尺寸，优先保留比例，面板显示实际宽高与补边提示。OpenAI 使用 16 倍数、3:1 比例上限、3840 边长及 655360～8294400 像素范围；超范围原图仅调整请求分辨率，回填仍保持原尺寸和变换。
- prepareCloudAiEdit 改为最少整数像素补边，避免旧 gcd 整倍数算法对小图产生不必要的大面积补边。cloudAiEditRect 共用整图/局部参考范围计算，结果比例按请求尺寸校验并允许像素取整误差。
- 本轮只检查参数映射/能力限制、模型切换保存及实际请求参数、自动比例、原几何/像素保护共 5 个相关用例，全部通过。早期超宽比例边界用例失败已修正：先约束到模型比例上限再选尺寸，dimensions-final.xml 通过；其余通过见 focused.xml。无全套回归。实际面板图：validation/ai-options-0.18.26/screenshots/openai-26-panel.png（合成素材、测试配置）。
- 已完成 0.18.26 NSIS 覆盖安装并同步本地预览，安装退出码 0，原设置启动前哈希不变，火山/OpenAI 凭据保留。EXE SHA256：`1329d76db9194b67f65c38f15b9e7b1c3f324f5a337bf165da63ce3ddd36dde6`。正式程序已打开，PID 10420，窗口可见且响应正常，留给用户。
- 安装包：`windows-qt/dist/candidate-20261107-234613/PrismPhotoStudio-0.18.26-x64-Native-Setup.exe`；同目录有 SHA256SUMS.txt。旧版备份：`E:/Compositor-backups/release-0.18.26-20261107-ai-options`。安装证据：`windows-qt/validation/ai-options-0.18.26/installation.json`。
- 打包继续排除应用源码、内部文档、PDB、个人作品，保留第三方对应源码和许可。未提交/推送本轮工作树，公开 GitHub Release 尚未更新。后续不要把 0.18.25 当成最新本地安装版本。


## 2026-11-08 0.18.27 透明 PNG、Ark 参数与错误说明，已覆盖安装
- 用户要求生成图片支持 PNG 透明底；开发期间又反馈火山 HTTP 400，并要求核对 Doubao-Seedream-5.0-lite 官方文档。两个请求均纳入本轮；没有发起真实生图或反复消耗额度。
- OpenAI 已加入“输出背景”：auto / transparent / opaque，按模型记忆。已知支持模型固定请求 output_format=png，不发送有损压缩参数。透明模式追加真实透明背景要求，保留 alpha/半透明边缘；Image 2 标注为预览能力。三项针对性检查（参数、图层/PNG alpha、面板设置）通过，证据 focused.xml。
- 官方核对：当前 Ark Model ID doubao-seedream-5-0-260128 正确，支持别名 doubao-seedream-5-0-lite-260128；文/图生图均用 /api/v3/images/generations，参考图用 image。Lite 支持 output_format=png/jpeg、2K/3K/4K 或明确宽高，总像素 3686400～16777216，比例 1/16～16。Lite 不支持 fast 优化；background=transparent 当前官方仅列 Pro/Flash，并有单张带 alpha 参考图的限制，不应给 Lite 混传该参数。
- 明确纠正：用户截图的 1920×1920=3686400 符合官方最低像素条件，不能把它直接判定为 HTTP 400 根因。旧版本丢弃了响应正文，因此当前根因仍未确认；需下一次用户主动请求返回的具体服务商说明。尚未验证真实接口恢复，不能宣称已修好服务端错误。
- 本轮 Ark 5.0 请求 PNG，Lite/4.x 显式 sequential_image_generation=disabled。Lite 隐藏 1024/1536 长边选项，低分辨率目标优先选择常规 2048 方形像素预算；有效性下限仍是官方 3686400，并非强制改成 4194304。面板说明 Lite PNG 不代表透明，透明底可选 OpenAI。
- HTTP 错误解析受限 JSON 的 error.code/message，保留安全状态/错误码；正文说明脱敏（密钥、提示词、URL、长数据）后只在内存传入请求面板，不经 Scheduler 错误日志写入。错误不自动重试。CloudAiServiceFailure/CloudAiServiceError 是该桥接类型。新增 mock 400/尺寸回归通过，证据 service-error.xml。
- 已完成 0.18.27 NSIS 覆盖安装与预览同步，原配置启动前哈希保持、Windows 凭据保留，安装退出码 0。EXE SHA256：`5004c8aad681970d741d32a176edfc736f83f496ac99ae6c1ef4c3a26db633cd`。安装版启动后窗口可见、响应正常，PID 38620，留给用户操作。未强制结束用户进程。
- 最终安装包：`windows-qt/dist/candidate-20261108-002604/PrismPhotoStudio-0.18.27-x64-Native-Setup.exe`。同版本先前打的中间包未交付，不应用它们替代最终包。备份：`E:/Compositor-backups/release-0.18.27-20261108-transparent-ai`。安装记录：`windows-qt/validation/transparent-ai-0.18.27/installation.json`（ark400CauseConfirmed=false）。未提交、未推送、未更新公开 Release。
- 官方来源：https://console.volcengine.com/ark/region:cn-beijing/docs/image-generation-api 、https://docs.volcengine.com/docs/ark/model-list 、https://developers.openai.com/api/docs/guides/image-prompting 。仅使用对应 Ark 直连文档，不混用 LAS 或第三方代理的限制。


## 2026-11-08 0.18.28 首页最近项目临界换行闪烁，已覆盖安装
- 用户明确圈出首页“最近项目”列表，补充窗口宽度刚好放不下时会闪。定位范围是 RecentGrid，而不是编辑画布或 AI 面板；不要将此前笼统“画布闪烁”当成 GPU 问题。
- 复现证据：三张合成卡片，窗口 1442×920，viewport 1074×566，原 grid 358×308，第三张被 QListView 放到 (0,308)，虽然 3×358 恰好等于 viewport 宽。错误多出一行、scroll maximum=50。baseline-repro.txt 明确失败。静置事件统计本身为 0，未声称复现无限空闲重绘。
- 修复 workspace-welcome.cpp::RecentGrid：垂直滚动条固定占位、横向滚动条关闭；计算可用宽度减去 1 个逻辑像素，防止精确右边界触发额外换行；先设置真正变化的 grid，再让 base resize/doItemsLayout 完成本次布局。
- 唯一定向回归 recentGridSettlesWithoutRepaintLoop 通过，涵盖 12 个临界窗口宽度、三张卡片的预期行号、静置 resize/paint/layout 次数。修复后同尺寸 grid=357×308，第三张位于 (714,0)，scroll maximum=0，静置计数仍为 0。证据 windows-qt/validation/home-flicker-0.18.28/fixed.xml、fixed.txt。没有重跑其他性能/AI 测试。
- 使用 Computer Use 的 @oai/sky 查看实际运行窗口，确认首页没有待编辑文档后正常 Alt+F4 退出旧版。没有强制结束用户进程。所有截图仅用于排错，不保存/打包用户作品。
- 已通过 NSIS 覆盖安装 0.18.28，预览版同步，配置文件安装前后哈希一致，工程/密钥保持。备份 E:/Compositor-backups/release-0.18.28-20261108-home-flicker。最终 EXE SHA256：d9eac3fc3a550742f328881a6e524e439f7c66ce2c3f86c70ebb5b6e2da39be9。
- 安装包 windows-qt/dist/candidate-20261108-004016/PrismPhotoStudio-0.18.28-x64-Native-Setup.exe；安装记录 validation/home-flicker-0.18.28/installation.json。正式启动 PID 54880，使用 Computer Use 重新获取窗口后确认版本 0.18.28 可见；在用户原先会换行的同宽窗口，三张真实最近项目卡片已同排展示。launch_app 首次报告未找到窗口，但随后 list_windows/get_window_state 成功；这是发现延迟，不是启动崩溃。
- 工作树仍未提交或推送，公开 GitHub Release 未更新。此前 Ark HTTP 400 根因仍未收到用户的新服务商说明，不要因本轮首页修复而标记它已解决。


## 2026-11-08 0.18.29 AI 结果位于原图层正上方，已覆盖安装
- 用户要求生成图片放在原图层的上一层。此前整图/局部改图通常已相邻，但文字生成和旧状态结果会放到工程顶层。本轮统一插入位置。
- insertCloudAiLayer 使用 sourceId（改图）或任务捕获 Snapshot.activeId（文字生成）作锚点，插在当前文档中该图层的后一项，继承其当前 parentId，保持同组相邻。完成时选中其他图层不会改变目标；新层仍被选中。文字生成不上传/隐藏原层，改图保留既有隐藏原层、旧状态结果隐藏标注和单步撤销行为。
- 原锚点被删除时，在 edit 事务前拒绝放到无关位置；面板原有保留结果/作为新工程打开流程承接。没有图像/API 参数改动，无格式升级，仍 v19。
- 仅两项定向用例：generatedLayerUsesCapturedAnchor（普通层序、切换选择、改图、旧状态、删除锚点、撤销）和 generatedLayerKeepsAnchorGroup（组内相邻）。均通过。初始组测试缺少 collapsed 字段导致假数据校验失败，补齐 fixture 后 group-final.xml 通过；普通用例通过记录在 focused.xml。没有真实生图或全套回归。
- 已通过 NSIS 覆盖安装 0.18.29、同步预览版，配置安装前后哈希一致，API 凭据保留。备份 E:/Compositor-backups/release-0.18.29-20261108-layer-placement。EXE SHA256：eb728e747effc378919d39f8ecd769846d0612ad03ea5ae1de4d01d446d34ccb。
- 安装包 windows-qt/dist/candidate-20261108-005311/PrismPhotoStudio-0.18.29-x64-Native-Setup.exe。证据 validation/ai-layer-placement-0.18.29/installation.json。Computer Use 重新获取窗口后确认正式版首页显示 0.18.29；用户浏览器在前，未为验证再打断其阅读。没有强制关闭用户进程。
- 本轮仅更新后续生成结果的自动插入逻辑，没有重新排列用户现有工程中的图层。源码/文档仍未提交或推送，公开 GitHub Release 尚未更新。此前 Ark 400 根因仍待用户提供新版服务商说明。


## 2026-11-08 0.18.30 污点修复画笔性能，已覆盖安装
- 用户反馈污点画笔太卡。本轮仅检查 retouch-view/canvas-view 相关路径，未扫描整个仓库、未重新安装依赖、未调用任何付费接口。
- 热点：原 retouchDabs 每个队列点重建取样缓存，污点匹配复制并转换约 5 倍笔径的邻域；hasLayerEffects 时 compositor::render 还会先合成整张画布。光标只在后台结果发布后得到刷新。
- 新 RetouchSampler 每笔捕获不可变取样基线，污点匹配按原分辨率读取 512×512 像素块，QCache 上限 32 块（32 MiB；不含原文档/分页效果底图）。带效果的基线在后台每笔只 renderTiled 一次，再从分页图取样。缓存跨该笔后台任务复用，结束/取消释放，旧任务持有独立 shared_ptr 不影响新笔。
- 保留 16 个方向、24 个环采样、原步距/压感/渐变/选区/混合算法，不简化质量。普通 heal 和 clone 经像素对照发现瓦片方式在样本中有差异，因此保留原取样路径，只优化用户要求的 spotHeal；不要把中间 candidate.xml 中的 heal 失败当成最终问题。
- retouchTo 独立刷新光标；修复工具加入已有普通画笔的原生源图增量呈现路径（managed preview、source presentation、sharp camera、priority），保持画布取样一致并避免同步界面合成。源/目标工程内容和文件格式未变，仍 v19。
- 3 项定向检查通过：retouchStrokePixelOracle（spotHeal/heal/clone 与修改前的像素哈希相同）、spotHealingAndSelectionBoundary、spotHealingCursorAndCancellationStayResponsive（后台阻塞时光标仍刷新，异步完成/撤销/取消无迟到写入）。证据 validation/spot-heal-0.18.30/final.xml、final.txt、comparison.json。
- 同一合成样本（1200×900、带半透明纹理及分数坐标/旋转、污点笔径 384、19 个输入点）：旧版 433.4604ms → 新版 37.166ms，约 11.66 倍，spotHeal 像素哈希完全一致。heal/clone 保持原哈希。光标输入检查约 0.2407ms。仅为本机定向样本，不应推广成所有工程性能保证。
- 已完成 0.18.30 NSIS 覆盖安装和预览版同步，原设置安装前后哈希不变，API 凭据保留。EXE SHA256：3cff6d19bdb39b2e5df65f15139069485bdc2690dbbdea4df0254c38f5319e93。备份 E:/Compositor-backups/release-0.18.30-20261108-spot-heal。
- 安装包 windows-qt/dist/candidate-20261108-022418/PrismPhotoStudio-0.18.30-x64-Native-Setup.exe；安装记录 validation/spot-heal-0.18.30/installation.json。Computer Use 重新列窗后确认正式程序首页显示 0.18.30，已打开给用户；没有关闭/修改用户工程，没有强制结束用户进程。未跑其他全套测试。
- 源码与交接仍未提交或推送，公开 GitHub Release 未更新；Ark 400 根因仍需用户提供新版服务商说明。此前 AI/首页改动全部保留。


## 2026-11-08 0.18.31 污点修复松开后等待（已打包，未覆盖）
- 用户反馈 0.18.30 仍慢，并明确是“松开鼠标后还要等很久”。上一轮 37ms 是小图同步计算样本，不能代表完整异步显示延迟。本轮按实际鼠标输入节奏测 4096×3072 带效果场景，分离输入、计算、排队、提交和显示。
- 基线 0.18.30：第一笔工作约 2229ms，积压 60 点；release=936.22ms、finish=3307.29ms、displayed=3369.87ms，松开至显示 2433.65ms。证据 validation/retouch-latency-0.18.31/baseline.json。
- 修复：RGB 取样基线与 effectsSnapshot_ 的 presentationIdentity 完全一致且 effectsCache_ 是完整原分辨率图时共享不可变 TiledImage。范围不同但有图层效果时，使用 renderPresentationSource 的预热精确图层表面路径，避免未缓存的全图效果重建。非 RGB 则用新增 renderRetouchRegion 精确区域路径，复用有界效果页缓存且 proof=false。保持原采样方向/点数/像素密度。
- pumpRetouch 改为有界连续批处理：按压期间最多 16 个排队点、约 8ms；松开后最多 64 点、约 32ms。每个输入点仍逐一调用原算法，时间片剩余点按原顺序放回队首；保留压感、原事务/serial/取消保护，只减少派发与发布次数。
- 最终同场景松开至显示 188.18ms，峰值队列 2；不参与取样的上层图像存在时 298.62ms，峰值队列 10。所有最终修复像素哈希与基线一致。瞬时突发 60 点也保持全部点与相同像素，最终约 0.75s。数据仅限本机定向场景，不能保证所有工程固定耗时。
- 检查：main-final.xml、partial-final.xml、burst-final.xml；pixel-final.xml 验证原 spotHeal/heal/clone 像素哈希、光标与取消/撤销，均通过。没有全套回归和付费 API 调用。中间 partial.json 仍有长等待，已由 partial-final.json 覆盖；不要把中间结果当最终效果。
- 已编译 compositor/text_color_interaction_tests，并生成过滤安装包 `windows-qt/dist/candidate-20261108-030531/PrismPhotoStudio-0.18.31-x64-Native-Setup.exe`，附 SHA256SUMS.txt。交付状态见 `windows-qt/validation/retouch-latency-0.18.31/delivery-status.json`。
- **当前尚未覆盖安装，正式版与预览版仍 0.18.30。** Computer Use 看到用户当前 3508×4961 RGB 工程标签有 *，工具为所有可见图层取样、新建修复图层勾选。已用 request_user_input_async 请求用户保存需要保留的修改并关闭 Prism；窗口仍存在（最近 window id 1377594）。没有强制退出，也没有擅自保存/覆盖用户工程。待用户确认关闭或观察到正常退出，再备份并用最终安装器覆盖安装、同步预览、核对版本/设置与启动。
- 新源码改动主要是 retouch-view.cpp、render/compositor.h、render/paged-compositor.cpp 及 text-color-interaction-tests.cpp；CMake 已升至0.18.31，文件格式仍v19。未提交/推送，公开 Release 未更新，旧 Ark 400 根因仍待服务商说明。

## 2026-11-08 0.18.31 已完成覆盖安装
- 用户确认“已保存并关闭”，进程检查确认 Prism 已退出后，备份旧安装、预览目录和配置，使用最终 0.18.31 安装器静默覆盖；退出码 0。此前“未覆盖”状态现已完成。
- 正式安装与本地预览已同步 0.18.31；4246 个安装负载文件哈希核对通过，设置文件启动前哈希不变。EXE SHA256：4319d276502ac8ca5822d842d3de7a055a9dd4a4ff168b483bc26d11cc47c7d5。
- 备份：E:/Compositor-backups/release-0.18.31-20261108-retouch-latency。证据：windows-qt/validation/retouch-latency-0.18.31/installation.json、delivery-status.json。
- Computer Use 启动后确认首页显示 0.18.31，已留给用户使用。未修改工程、未做额外性能测试或付费 API 调用。源码未提交/推送，公开 Release 未更新。

## 2026-11-08 污点修复再次反馈卡顿及效果差：开源实现定向调研
- 用户要求查相关开源项目、学习实现。本轮只读 retouch-view.cpp 和官方源码/文档；没有改应用代码、安装依赖、跑测试或调用付费接口。当前仍 0.18.31；先前定向性能结果不能代表用户工程已解决。
- 当前代码事实：spotHeal 每 dab 固定 16 个方向、距离 1.6×笔径，24 点环颜色 SSD 选源；没有整笔损坏区域 mask，来源可能含笔迹其他位置的瑕疵。融合是环状均值加线性颜色斜坡和 alpha 羽化，不是梯度域求解。每个输入事件至少生成一个 dab，局部多次 pixelColor/setPixelColor/QLineF、读写瓦片；重叠区域重复处理。8/32ms 预算在一整个输入点执行后才检查，不是单任务硬上限。当前用户实际剩余耗时尚未重新测量，不把这些代码风险全部声称已证实为实际热点。
- Krita Smart Patch：kis_inpaint.cpp 的 PatchMatch 使用邻域传播+收缩随机搜索、排除 mask 像素作为可靠来源、金字塔逐级重建、局部 mask 包围框加上下文。最终重建使用更高层源像素，而非仅放大小图。源码 GPL-2.0-or-later。kis_tool_smart_patch.cpp::endPrimaryAction 提交后调用 waitForDone，因此不能把它宣传为松开无等待或照搬其交互。
  来源：https://raw.githubusercontent.com/KDE/krita/master/plugins/tools/tool_smart_patch/kis_inpaint.cpp
  https://raw.githubusercontent.com/KDE/krita/master/plugins/tools/tool_smart_patch/kis_tool_smart_patch.cpp
  https://docs.krita.org/en/reference_manual/tools/smart_patch.html
- GIMP gimpheal.c：源/目标差值的 Laplace 边界求解、红黑 Gauss-Seidel/SOR、收敛提前退出、float buffer 和可用时 SIMD。用于借鉴纹理与背景明暗衔接；它是有来源的 healing，不是自动找源算法。源码 GPL-3.0-or-later。
  来源：https://raw.githubusercontent.com/GNOME/gimp/master/app/paint/gimpheal.c
  https://developer.gimp.org/core/algorithm/healing/
- Resynthesizer：来源区域与目标区域分离、patch matching、多轮收敛；官方说明随机访问导致较大内存开销，且实现内部 8-bit，不能宣称直接替换可同时得到实时与高位深无损。GPL-3.0，作为效果/算法参考，不直接导入私有产品。
  来源：https://github.com/bootchk/resynthesizer
  https://github.com/bootchk/resynthesizer/wiki/About-the-algorithm
- OpenCV cv::inpaint 提供 Telea/Fast Marching 与 Navier-Stokes。可评估小点/细划痕路径；邻域传播不等于纹理块重建，不以它单独代替复杂纹理修复。
  来源：https://docs.opencv.org/4.13.0/df/d3d/tutorial_py_inpainting.html
- 建议实施方向（尚未实现）：以整笔覆盖 mask+局部上下文为计算单元；排除已涂区域取样；复用邻近 patch 匹配并原分辨率精修；加入保纹理的边缘明暗融合；连续输入合并为增量 mask，只算变更区域并控制发布频率，最终事务单步撤销。低分辨率只用于搜索初值，不能作为最终放大结果。当前不能承诺具体加速倍数。
- 后续验收关注原尺寸小点、长划痕、纹理/边缘三类效果与连续笔迹 release-to-display；旧像素哈希只能检查没有意外行为变化，不能证明修复质量。保留用户作品本地，不上传，不做全套无关测试。开源代码许可证需按实际引入范围核对；本轮仅参考算法与设计，未复制代码。

## 2026-11-08 0.18.32 污点修复算法与笔径快捷键
- 用户确认参考开源方案修改，重点解决卡顿和效果，并要求【】调节笔径。新增 raster/spot-heal.{h,cpp}，独立编写整笔覆盖 mask、8px 纹理块匹配、多半径+随机+局部细化搜索、邻块偏移传播及相干代价；mask 内像素和近全透明像素不作为 donor。没有复制 GPL 源码或新增外部依赖。
- 每笔 worker 独占 SpotHealStroke，笔迹压力/位置全部合并为 max coverage；已有效且 donor 未被后续覆盖的对应关系复用。单次任务消化当前所有待输入点，只发布一次。原 halo 取样缓存保留，不把修复结果写回取样底图。正常 heal/clone 继续原路径，旧 spotHeal 固定16候选分支已移除。
- 明暗衔接使用对称的 donor 梯度与原图边界、带弱 screen 的红黑 SOR，避免不同块梯度不一致导致亮斑；只处理变更区域加16px collar，全程原分辨率。光标/界面与后台任务分离，保留 serial/transaction 取消保护。当前算法仍可能对复杂几何/无法找到合理纹理的区域修复不佳，不能保证所有内容自动重建。
- 写入从该笔原始目标像素恢复受影响形状后再叠加修复 patch，避免多次发布积累不透明度；选区 alpha、opacity/flow、图层变换和单步撤销保持。透明源 alpha 用于输出覆盖，不将半透明素材直接变成不透明。
- canvas keyPressEvent 将原 brush/eraser 的 [ ] 与【 】扩展至 spotHeal/heal/clone；笔径1..512（spotHeal）/1..1000（其余），通知工具栏并更新光标。文字编辑器保持自身输入行为，Ctrl/Alt/Meta 组合不截获。
- 有针对性的检查：合成渐变/周期纹理/明暗边缘划痕（最终平均红通道误差68.8/73.2/69.1 -> 0.26/0.77/5.14）、快捷键与上限、连续覆盖与半透明取样、选区保护、取消/撤销/光标、大图端到端。main.xml 中半透明 fixture 曾误用 QRgb 隐式转 QColor 生成不透明瑕疵，修正 fixture 后 alpha-and-large-final.xml 通过；不要将中间失败当产品 alpha 问题。检查过合成结果 PNG，未用用户作品测试。没有全套回归/付费API。
- 最终本机4096x3072带效果，60次约8ms间隔输入：256px笔径松开至提交51.5ms/至显示232.9ms；512px提交313.1ms/显示436.9ms。512px瞬时60点突发显示935.96ms。输入回调均<1ms。0.18.31 的256px样本约188ms，因此本轮不能宣称所有场景比前版更快；主要改进算法质量与重复涂抹处理，仍有大笔径剩余延迟。comparison.json 保存精确数据。
- CMake版本0.18.32，格式仍v19。已编译，过滤安装包正在生成，应用已退出（Computer Use list_windows 无 Prism），准备备份后覆盖；安装最终状态见后续记录。工作树未提交/推送，公开Release未更新。

### 0.18.32 覆盖安装已完成
- Prism 进程已正常退出后，备份正式安装/预览及配置，NSIS覆盖安装退出码0，4246个payload文件校验通过，正式安装与预览EXE一致，配置启动前哈希不变。Computer Use 确认正式首页显示0.18.32，软件留给用户使用。
- 安装包：windows-qt/dist/candidate-20261108-034056/PrismPhotoStudio-0.18.32-x64-Native-Setup.exe。备份：E:/Compositor-backups/release-0.18.32-20261108-retouch-quality。
- EXE SHA256：e68010af867d3a5bc94a2019bdfbf848a3d4acc45f7eaf4971cb6e5dfd5b9e39。证据：windows-qt/validation/retouch-quality-0.18.32/installation.json。没有关闭未保存工程、没有调用付费API、没有更新公开Release。

## 2026-11-16 0.18.32 公开安装包及 AI 功能推文
- 用户要求制作 AI 新功能公众号 Word 推文并更新公开 GitHub 安装包。沿用已本机安装和启动验证的 0.18.32，未修改应用功能或升级版本号。
- 已发布 https://github.com/zwy1718812922-max/PrismPhotoStudio-Releases/releases/tag/v0.18.32 并设为 Latest。上传附件只有 `PrismPhotoStudio-0.18.32-x64-Native-Setup.exe` 和 `SHA256SUMS.txt`。两个附件已完整匿名下载并核对 SHA256。安装器 77,732,515 字节，SHA256 `29fb0097a944c60338127bb830cda9234b958870f92266850016650c58bedf60`。
- 公开仓库 tag 指向仅含校验文件的提交 `1ffc2e38967744561138a0c5c6a695244d99a7e0`。应用源码库仍为私有。已核对 4246 个 NSIS 负载文件清单和最终安装器哈希，包内保留第三方许可与对应源码。发布证据 `windows-qt/validation/public-release-0.18.32/published.json`。
- Word 位于 `C:/Users/17188/Desktop/Prism_Photo_Studio_0.18.32_AI功能推文.docx`。一页图文，封面提取自上一份推文 PDF 的原图，配内置生图制作的灯罩改色功能示意。Word 渲染检查通过，安装链接和二维码都已核对为公开 0.18.32，证据在发布验证目录的 `article/verification.json`。
