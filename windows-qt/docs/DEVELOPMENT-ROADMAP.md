# Prism Photo Studio 后续分阶段开发计划

> **基线版本**：`v0.18.32`（本地已覆盖安装，Git 基线提交 `d5dba80`，分支 `codex/qt-native-migration`，工程格式 `v19`）
> **制定日期**：2026-11-21
> **协同原则**：分步实施、每步独立编译与定向回归验证、**每完成一步即做一次独立 Git 提交**（不推远端，除非明确授权）。

---

## 总览与推进顺序

| 阶段 | 主题 | 核心价值 | 建议粒度 | 状态 |
|---|---|---|---|---|
| **阶段一** | 清零历史遗留测试与交互缺陷 | 14 套测试全绿、修复浮动画布快捷键与大图画笔跳变 | 4 个独立小提交 | 已完成 |
| **阶段二** | 防回归单测与工程卫生补全 | 锁死本轮 P0–P2 及 21 项复审成果，防重构回退 | 2 个独立提交 | 已完成 |
| **阶段三** | Cloud AI 实用成熟化 | 网络等待不占内存预算、补齐智能扩图、三家契约加固与提示词历史 | 3 个独立提交 | 已完成（实网付费验证待授权） |
| **阶段四** | 专业创作性能与高频功能深化 | 512px 污点提速、8K 缩放更稳、高 DPI GPU 与对齐分布 | 3 个独立提交 | 已完成 |
| **阶段五** | 一键发布与隐私审计流水线 | 固化公开版过滤、校验与冒烟测试，降低发版风险 | 1–2 个独立提交 | 暂缓 |
| **阶段六** | 高频效率 TOP 3 功能深化 | 选区精修与缩略图载入选区、导出升级（缩放/WebP/切图）、展板图层管理效率 | 3 个独立提交 | 已完成 |
| **阶段七** | 专业画质与调色合成进阶 | 补齐 8 种高频混合模式、实时直方图面板、非破坏性画布翻转与旋转预览 | 3 个独立提交 | 已完成 |

---

## 阶段一：清零历史遗留测试与交互缺陷（优先执行）

> **目标**：解决 `HEAD (7406030)` 既有的 4 处已知缺陷与测试失败，使全部 14 套原生测试稳定绿灯。

### Step 1.1 — 浮动画布窗口快捷键路由
- **背景**：画布停靠面板拖出为独立浮动窗口后，`MainWindow::action()` 默认采用 `Qt::WindowShortcut`，在浮动窗口激活时 `Ctrl+Z`、`Ctrl+S` 等快捷键不触发。
- **主要涉及文件**：
  - `windows-qt/src/ui/main-window.cpp`
  - `windows-qt/src/ui/panel-workspace.cpp`
  - `windows-qt/tests/gui-tests.cpp`
- **关键要求**：
  - 浮动画布处于焦点时，`Ctrl+Z` / `Ctrl+Shift+Z` / `Ctrl+Y` / `Ctrl+S` / 常用工具快捷键可正常触发；
  - 画布处于文字编辑态（`QPlainTextEdit`）或普通输入框获焦时，不劫持输入框自身的撤销/复制/粘贴；
  - 浮动与停靠反复切换后 GPU 显存计数归零。
- **验收标准**：`gui_tests.exe floatingCanvasKeepsPresentationShortcutsAndReleasesGpu`、`textToolShortcutKeepsInlineInputAndRestoresAfterCommit`、`toolShortcutsSupportHeldGesturesAndFocusCancellation` 全通过。

### Step 1.2 — 超大画布（>24M 像素）增量 Mip 与画笔起笔稳定性
- **背景**：像素超过 24M（如 6500×4200）时，`ZoomPresentation::build` 每次画笔更新都会按 `baseScale < 1` 全图重渲染（~70ms/帧），且点击起笔时在 `sharpCameraPixels_` 与 `zoomTiles_` 之间切换会造成大面积未绘制区域重采样跳变。
- **主要涉及文件**：
  - `windows-qt/src/ui/canvas-view.cpp`
  - `windows-qt/src/render/paged-compositor.cpp`
  - `windows-qt/tests/brush-tests.cpp`
- **关键要求**：
  - 为 `baseScale < 1` 的 `ZoomPresentation` 实现按 `damage` 区域的局部增量更新，避免整图重建；
  - 严格遵守架构红线：**不得使用低清图放大再在停止后锐化**；
  - 统一静止态与起笔态显示采样源，消除未绘制区域像素跳变。
- **验收标准**：`brush_tests.exe fastCanvasFeedback`（`standard` 与 `large` 均满足 `updates >= 24`）及 `canvasContactStability`（含 `large`、`large-reduced-eraser` 全部 0 像素变化）通过。

### Step 1.3 — 静态 `effectCache` 释放边界 & 受管预览排队去重
- **背景**：
  1. 关闭最后一个文档后，进程级 `static QCache<QByteArray, TiledImage> effectCache` 仍持有先前投影页，导致页池无法归零；
  2. `contentPreview()` 在 `effectsJob_` 已入队等待时重复提交 `framePreviews_[1]`，导致受管预算测试中排队数为 `3` 而非 `2`。
- **主要涉及文件**：
  - `windows-qt/src/render/paged-compositor.h` / `.cpp`
  - `windows-qt/src/ui/main-window.cpp`
  - `windows-qt/src/ui/canvas-view.cpp`
  - `windows-qt/tests/gui-tests.cpp`
- **关键要求**：
  - 提供显式 `clearEffectCache()`（在关闭最后一个文档或内存裁剪时调用），保证无打开文档时 `PagePool::globalStats().pages == 0`；
  - 同一视觉修订已有受管全源任务排队时，`contentPreview()` 避免提交重复的独立帧任务，同时不破坏跨区域/不同缩放比的显式预览语义。
- **验收标准**：
  - `gui_tests.exe derivedShadowPagesKeepMoveOriginAndUndo closingFinalDocumentReleasesInspectorPixelsAndUndo` 连续运行通过；
  - `gui_tests.exe expensiveAppearancePreviewsWaitForManagedBudget effectsViewportCachePreservesOriginsPixelsAndCancelledPreviews` 全通过。

### Step 1.4 — 消除 `QPainter::end: Painter ended with 1 saved states` 警告
- **背景**：`gui_tests` 部分用例（含滤镜/调整和早期预览路径）输出 `QPainter` 保存状态未配对警告。
- **主要涉及文件**：
  - `windows-qt/src/ui/canvas-view.cpp`
  - `windows-qt/src/render/compositor.cpp`
- **关键要求**：对 `painter.save()` / `painter.restore()` 异常或早退路径改为 RAII 守卫（`qScopeGuard`），确认无任何功能变更。
- **验收标准**：运行 `remainingLayerAndFilterMenusPreserveUndoAndCancel`、`restoredInspectorAndDialogsVisualReview`、`expensiveAppearancePreviewsWaitForManagedBudget` 时日志中不再出现 `Painter ended with 1 saved states`。

---

## 阶段二：防回归单测与工程卫生补全

> **目标**：把本轮 P0–P2 及 21 项复审修复固化为自动化回归测试，并同步仓库文档与忽略规则。

### Step 2.1 — 补齐核心边界与并发回归测试
- **主要涉及文件**：
  - `windows-qt/tests/core-tests.cpp`
  - `windows-qt/tests/cloud-ai-tests.cpp`
  - `windows-qt/tests/storage-fault-tests.cpp`
  - `windows-qt/tests/diagnostics-tests.cpp`
  - `windows-qt/tests/gui-tests.cpp`
- **新增覆盖点**：
  - `ToneCurve` 未排序控制点、重复 `x` 及 `NaN`/`Inf` 输入安全；
  - `median` 滤镜半径 `0` / 负值 / 超限 / `NaN` 与 `filterHalo()` 一致性；
  - `smart-warp` 奇异透视中点校验与超大包围盒裁剪；
  - `ColorProfile::digest()` 同名不同 ICC 缓存隔离；
  - `RecoveryStore` 根目录缺失与符号链接拒绝；
  - `RuntimeDiagnostics` 崩溃处理器启停与无死锁退出；
  - `CloudAi` 大小写无关 `Bearer` 脱敏、2560 字符密钥上限及非法字符拦截；
  - 文档关闭后迟到异步回调不再修改已关闭文档状态；变形提交重入不提交 640px 预览。
- **验收标准**：新增测试在 `Release` 下全部一次通过，且不引入外部网络或真实作品依赖。

### Step 2.2 — 仓库卫生与交接文档更新
- **主要涉及文件**：
  - `.gitignore`
  - `DEVELOPMENT_CONTEXT.md`
- **关键要求**：
  - 确认是否将本地生成物目录 `outputs/` 加入 `.gitignore`（保持原文件不删除，仅清理 `git status` 干扰）；
  - 将 `DEVELOPMENT_CONTEXT.md` 顶部现状更新至 `v0.18.32` + 本轮代码审查加固状态，归档过时的 0.18.19–0.18.22 细节。

---

## 阶段三：Cloud AI 面板实用成熟化

> **目标**：解决当前 AI 生图阻塞前台后台队列的瓶颈，补齐扩图能力，完成三服务商真机闭环。

### Step 3.1 — 网络等待与 384 MiB 内存预算解耦
- **背景**：当前 [cloud-ai-panel.cpp](file:///e:/Compositor-qt/windows-qt/src/ui/cloud-ai-panel.cpp#L81) 在长达几十秒的 HTTP 等待期间一直占用 Scheduler `384 / 512 MiB` 预算，导致其他滤镜、保存、预览排队阻塞。
- **主要涉及文件**：
  - `windows-qt/src/ui/cloud-ai-panel.h` / `.cpp`
  - `windows-qt/src/platform/cloud-ai.h` / `.cpp`
  - `windows-qt/tests/cloud-ai-tests.cpp`
- **设计方向**：
  - 将单次生成拆为三段状态机：
    1. **编码准备阶段**（在 Scheduler 申请对应源图预算，生成请求体后立刻释放）；
    2. **网络等待阶段**（在独立非预算阻塞线程/异步通道执行 HTTP 与 CDN 下载，保留取消令牌与大小/超时上限）；
    3. **解码与落页阶段**（收到响应字节后再向 Scheduler 申请解码与 `TiledImage` 落页预算，完成后回到 UI 线程绑定原文档与目标图层位置插入）。
  - 保持“单次点击仅 1 次付费请求、绝不自动重试、绝不跨服务商兜底”红线。
- **验收标准**：在 `cloud_ai_tests` 中模拟慢速 HTTP 响应（如 2 秒挂起），验证等待期间 Scheduler 可正常并发运行其他 `256 MiB+` 任务且取消、关闭文档恢复、单步撤销全部正常。

### Step 3.2 — 智能扩图（Outpainting / 画布外扩）模式
- **背景**：[CLOUD-AI.md](file:///e:/Compositor-qt/windows-qt/docs/CLOUD-AI.md#L13) 已预留扩图边界，尚未落地。
- **主要涉及文件**：
  - `windows-qt/src/domain/cloud-ai-commands.h` / `.cpp`
  - `windows-qt/src/ui/cloud-ai-panel.h` / `.cpp`
  - `windows-qt/src/ui/canvas-view.cpp`
  - `windows-qt/docs/CLOUD-AI.md`
  - `windows-qt/tests/cloud-ai-tests.cpp`
- **关键要求**：
  - 支持在原图层/画布四边按像素或比例指定扩展范围，提交前明确展示上传范围与实际请求尺寸；
  - 保持原像素区 100% 保留、仅将扩展外圈按羽化边界融合生成为新图层（或可选同步扩展画布尺寸，且整体为单步撤销）；
  - 不隐式缩放原图，超预算时明确提示。
- **验收标准**：扩图单测覆盖四边扩展、单边扩展、原图区域逐字节保持、撤销恢复原画布尺寸与图层栈。

### Step 3.3 — 三服务商实网联调闭环 & 提示词历史
- **主要涉及文件**：
  - `windows-qt/src/platform/cloud-ai.cpp`
  - `windows-qt/src/ui/cloud-ai-panel.cpp`
  - `windows-qt/tests/cloud-ai-tests.cpp`
- **关键要求**：
  - 使用单次受控请求确认火山 Seedream 5.0 Lite 此前 HTTP 400 的服务端脱敏报错原因，并针对性修正请求参数；
  - 核验腾讯混元（`hy-image-v3` / `hy-image-v3.5-preview`）与 OpenAI 透明 PNG 的实网响应结构；
  - 在 AI 面板加入本地最近 10 条提示词快捷复用（仅存文本，绝不存图、绝不存密钥），失败或取消不清空当前输入。

---

## 阶段四：专业创作性能与高频功能深化

> **目标**：针对真实 8K 多投影展板、大笔径修图及日常排版场景进一步拉升流畅度与完整度。

### Step 4.1 — 大笔径（256px–512px）污点修复性能加速
- **主要涉及文件**：
  - `windows-qt/src/raster/spot-heal.cpp`
  - `windows-qt/tests/core-tests.cpp` / 修图基准用例
- **优化方向**：
  - 对 `cellSize` 搜索引入 **2× 下采样粗匹配 + 原分辨率局部细化**，减少大笔径多环搜索像素访问量；
  - 在保持决定性结果与可取消的前提下，对大面积 cell 匹配和红黑 SOR 做分块并行或 SIMD 友好的循环展开；
  - 保持原图精度指标（划痕/周期纹理/明暗边缘回归误差不退化），目标将 512px 突发输入延迟从 ~936ms 压至 300ms 级别。

### Step 4.2 — 多选图层对齐与等距分布工具
- **主要涉及文件**：
  - `windows-qt/src/domain/layer-commands.h` / `.cpp`
  - `windows-qt/src/ui/main-window.cpp` / 工具选项栏
  - `windows-qt/tests/core-tests.cpp`、`windows-qt/tests/gui-tests.cpp`
- **功能范围**：
  - 移动工具选项栏在选中 ≥2 个未锁定图层（或单图层对齐选区/画布）时启用：左/水平居中/右、顶/垂直居中/底、水平/垂直等距分布；
  - 单步撤销、尊重图层变换与可见包围盒、不破坏锁定层和剪贴组关系。

### Step 4.3 — 高 DPI GPU 合成路径评估 & PSD 导出降级可视化提示
- **主要涉及文件**：
  - `windows-qt/src/ui/canvas-view.cpp`
  - `windows-qt/src/render/gpu-compositor.cpp`
  - `windows-qt/src/interop/psd-store.cpp`
  - `windows-qt/src/ui/main-window.cpp`
- **关键要求**：
  - 评估在 Windows 常见 125% / 150% / 200% DPI 屏下启用 GPU 合成的像素对齐精度与零显存泄漏保障，任何异常仍无感回退 CPU；
  - PSD 导出前提示列表支持列出具体图层名与原因（如特殊样式/滤镜/非支持模式），方便用户定位调整。

---

## 阶段五：一键发布与隐私审计流水线

> **目标**：将手工发布核验沉淀为可重复执行的一键脚本，杜绝私密源码、个人路径或测试垃圾误入公开安装包。

### Step 5.1 — 统一发布与隐私审计脚本
- **主要涉及文件**：
  - `windows-qt/scripts/package.py`
  - `windows-qt/scripts/verify-native-suite.py`
  - 新增 `windows-qt/scripts/release-check.py`
- **流水线步骤**：
  1. 校验 Git 工作区干净且版本号与最新 `RELEASE-x.y.z.md` 一致；
  2. 编译 Release 主程序与全部必选测试集并运行 `verify-native-suite.py`；
  3. 调用 `package.py` 生成不含私密源码的公开安装器与便携 ZIP；
  4. 自动扫描负载清单：确认无私密源码 ZIP、无 `.env`/密钥、无 WebView2/Electron DLL、无绝对本地开发路径泄漏；
  5. 在隔离临时目录静默解包/校验 SHA-256，并在隔离系统 PATH 下运行 `--diagnostics` 与基础文档往返冒烟测试。

---

## 全局开发红线（每阶段通用）

1. **像素与兼容契约**：不破坏既有像素 oracle、冻结的 `psd-effects-oracles.json` 与 [STAGES-3-5.md](STAGES-3-5.md) 契约；不因 Windows 修改去改 macOS `ProjectManifest.current`。
2. **渲染画质底线**：放大和移动必须保持清晰源像素，不允许“拖动/缩放时降清模糊、松开再锐化”。
3. **付费与隐私安全**：Cloud AI 绝不自动重试付费请求、绝不跨服务商转发作品、密钥只存 Windows 凭据管理器、任何错误日志与公开包不得泄漏密钥/提示词/个人作品。
4. **本地环境与 Git 规范**：不强制结束用户正在使用的编辑器、不改写用户工程与默认配置；**每完成一个子步骤并通过编译+回归验证后，立即做一次独立本地 Git 提交**。

---

## 执行进度清单

- [x] **Step 1.1**：浮动画布窗口快捷键路由
- [x] **Step 1.2**：超大画布（>24M 像素）增量 Mip 与画笔起笔稳定性
- [x] **Step 1.3**：静态 `effectCache` 释放边界 & 受管预览排队去重
- [x] **Step 1.4**：消除 `QPainter` 保存状态未配对警告
- [x] **Step 2.1**：补齐 P0–P2 与 21 项复审核心回归单测
- [x] **Step 2.2**：仓库卫生与 `DEVELOPMENT_CONTEXT.md` 同步
- [x] **Step 3.1**：Cloud AI 网络等待与 384 MiB 内存预算解耦
- [x] **Step 3.2**：Cloud AI 智能扩图（Outpainting）模式
- [x] **Step 3.3**：三服务商契约加固（脱敏错误诊断）& 提示词历史（实网付费冒烟待用户显式授权）
- [x] **Step 4.1**：大笔径（256px–512px）污点修复性能加速
- [x] **Step 4.2**：多选图层对齐与等距分布工具
- [x] **Step 4.3**：高 DPI GPU 合成路径评估 & PSD 导出降级可视化提示
- [ ] **Step 5.1**：一键发布与隐私审计脚本（暂缓）
- [x] **Step 6.1**：选区精修（高斯羽化、边界选区、`Ctrl+Shift+I`/`Shift+F6`）与 `Ctrl+点击图层/蒙版缩略图` 载入选区
- [x] **Step 6.2**：导出工作流升级（倍率/尺寸缩放、WebP、选中图层透明切图、预估体积与 PSD 结构化提示）
- [x] **Step 6.3**：大型展板图层管理效率（搜索与类型筛选、盖印可见图层、拷贝/粘贴样式、图层颜色标签）
- [x] **Step 7.1**：补齐 8 种专业混合模式（颜色减淡/加深、线性减淡、排除、色相/饱和度/颜色/明度）及 PSD 双向无损支持
- [x] **Step 7.2**：实时直方图面板（RGB/明度/单通道分布、高光溢出与暗部死黑裁切警示、后台异步防抖统计）
- [x] **Step 7.3**：非破坏性画布视图水平翻转预览与画布视图旋转（`R` 键旋转、15° 吸附、复位与精确坐标交互）
- [x] **Step 8.1**：减淡 / 加深 / 海绵（Dodge / Burn / Sponge）局部光影与饱和度润饰画笔（`K` / `Shift+K`、范围/模式/曝光度、选区裁剪与单步撤销）
- [x] **Step 8.2**：涂抹与局部模糊画笔（Smudge / Local Blur，强度与硬度可调、选区裁剪与单步撤销）
- [x] **Step 8.3**：Cloud AI 交互深化（一键画笔涂抹重绘区域 + 多参考图融合垫图）
- [x] **Step 9.1**：「色彩范围」智能选区（Color Range，取样/加减吸管、颜色容差、高光/中间调/阴影与六色相预设、实时黑白蒙版预览与反选）
- [x] **Step 9.2**：多画板 / 多图层批量导出（Batch Export，多倍率、前缀后缀、PNG/JPEG/WebP 与透明切图后台队列）
- [x] **Step 9.3**：液化滤镜（Liquify，向前变形/膨胀/褶皱/重建还原交互弹窗与单步撤销）
- [x] **Step 9.4**：画笔对称绘制（Symmetry Painting，垂直/水平/双轴/径向对称轴可视化与单步撤销）
- [x] **Step 9.5**：成片质感调色补强（渐变映射 Gradient Map / 胶片颗粒 Add Noise / 镜头暗角 Vignette）
- [x] **Step 9.6**：将阶段一～九全部成果打包并静默覆盖安装至本机（含 SHA-256 与 `--diagnostics` 核验）
- [x] **Step 10.1**：导航器面板（Navigator Dock，缩略图红框实时拖拽定位 + 缩放滑块）、新建参考线布局（多列/多行/间距/边距一键生成）与画布网格叠加（`Ctrl+'` + 网格设置）
- [x] **Step 10.2**：「选择并遮住 / 调整边缘」精细抠图弹窗（平滑/羽化/对比度/移动边缘、杂边颜色净化、红膜/黑底/白底/透明预览与三类输出）
- [x] **Step 10.3**：本地离线内容识别填充（Content-Aware Fill，复用多尺度 PatchMatch + Poisson/SOR 引擎对任意选区智能修补与单步撤销）
- [x] **Step 10.4**：8 色独立 HSL 混色器（红/橙/黄/绿/青/蓝/紫/品红独立色相/饱和度/明度调节，支持非破坏性调整图层与直接调色）
- [x] **Step 10.5**：裁剪工具进阶（一键拉直水平/垂直参考线自动旋正裁切 + 四角透视裁剪矫正，单步撤销）
- [x] **Step 10.6**：一键高低频磨皮架构（Frequency Separation，自动构建低频光影与高频纹理 `linear-light` 无损重建图层组）
- [x] **Step 10.7**：将阶段一～十全部成果打包并静默覆盖安装至本机（含 SHA-256 与 `--diagnostics` 核验）
- [x] **Step 11.1**：一键自动调色（自动色调/自动对比度/自动白平衡，生成可编辑非破坏性调整图层）与白平衡调整（色温/色调 + 中性灰吸管校正）
- [x] **Step 11.2**：色彩分级三色轮（Color Grading：阴影/中间调/高光三色轮交互控件 + 平衡与混合度滑块，支持调整图层与持久化）
- [x] **Step 11.3**：非破坏性文字变形（Text Warp：弧形/拱形/旗帜/波浪/凸起，弯曲度与水平/垂直扭曲，保持双击可编辑）
- [x] **Step 11.4**：存储与载入命名选区（Save / Load / Delete Selection，随 `.ccompx` 持久化，支持替换/加选/减选/交叉）
- [x] **Step 11.5**：画布测距标尺工具（距离/ΔX/ΔY/角度 + 一键按角度拉直）与固定颜色取样点（最多 4 点，信息面板实时 RGB/HSL 对比）
