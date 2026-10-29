# Windows 架构升级实施记录

日期：2026-10-24（Asia/Shanghai）。对应规划：`docs/windows-architecture-upgrade-plan.md`。

## 当前状态

2026-10-24 P6：0.11.0/v16资产容器、两代自动恢复、v1–v15读取/另存升级及v15无损导出、双宿主故障与实际多文档崩溃恢复完成；真实96MP工程保存重开与全部像素通过。186模型/6MCP/40UI/20专项及81颜色/96非纯色最终参考通过，发行与迁移回滚见[P6执行记录](windows-p6-execution.md)。WinForms/WebView2保留，无新依赖，本轮不安装。以下旧记录保留当时状态。

2026-10-24容量增补：双宿主96MP真实高熵PNG工作流、24个独立4096²源至实际2GiB分页/512MiB内存边界及3层真实UI保存重开通过；173模型/6MCP/37UI/20专项和原像素矩阵通过。P5容量的本机验证完成，仍有v15超128MiB图层编码的项目保存拒绝及96MP耗时边界，详见[容量验收](windows-raster-capacity-validation.md)。其他硬件和P6保留，未安装。

2026-10-24 P3–P5 连续实施：P3 本机像素出口、P4 调度/预算与双宿主 PNG 流式输出主线已验收；P5 分块源默认接入完整编辑链路，磁盘分页的配额/SHA256/双份修复/失败保留/关闭释放/孤儿清理已实现并通过专项。最终累计复验全部通过，P3–P5本机软件出口完成。最新结果和边界见 [连续实施记录](windows-p3-p5-execution.md)。171模型、6MCP模型及双宿主各20次强制磁盘生命周期通过；分页接入后的37相关UI、20组双宿主专项及两端81颜色/ICC和96非纯色场景最终参考均通过。仅开发构建更新，未安装。下面旧批次保留当时状态。

2026-10-24按用户新增 MCP 自动化独立专项：第一版 9 工具和 [AI 操作手册](compositor-mcp-ai-guide.md)（同时为 compositor://guide）已实现，双宿主实际 stdio/命名管道/事务链路验证通过。详见 [MCP 实施记录](windows-mcp-implementation.md)。只更新源码/开发构建，不安装，不改变下述升级阶段结论；保存/导出/长任务等 MCP 扩展仍待后续。

2026-10-24按用户要求先补齐P0，**实施阶段P0固定场景基线/诊断出口完成**。双宿主三档画布普通/复杂、主线程/Worker/自动后端/完整PNG，720正式时长样本及P50/P95、进程树曲线、48组短操作内存包络、独立启动、两类20循环、取消与尺寸边界已归档；155模型通过。见[P0完成报告](windows-p0-completion.md)和[问题账本](windows-p0-known-issues.md)。这是当前重构后构建的完整基准，不能回填升级前性能，也不表示P3/P4目标已通过；无产品改动/打包/安装。以下批次描述保留当时状态，以本节首条和当前阶段表为准。

2026-10-24补齐P3非纯色PNG入口：形状渐变/图案与启用的图层渐变/图案叠加统一网格，双宿主10场景原6项参数相关归零，默认结果保持哈希；153模型、14交互、原12大文档回归通过。见[入口补齐](windows-png-paint-coverage.md)。仅开发构建更新，未安装。

2026-10-24按用户要求继续且不安装：非纯色PNG大于单块时固定512×64文档渲染网格，编码参数不再决定渲染原点。双宿主12场景×3参数，原10项参数依赖归零，默认结果哈希不变；152模型/14交互、边界及取消重试通过。详见[固定PNG网格](windows-png-render-grid.md)。仅更新开发构建，安装需用户明确指定。

2026-10-24继续P3：有界非纯色PNG复用一次合成，双宿主32组原12项小块差异全部归零，原CPU/Worker/GPU/patch/整幅字段不变。150模型、14交互、各81场景/27PNG旧矩阵通过；正式安装241文件一致。512以内合成图最多名义1MiB，小块临时空间有所增加；大文档保留原路径。详见[PNG修复](windows-png-single-tile.md)，P3剩余边界仍保留。

2026-10-24按规划继续P3参考矩阵：双宿主各96非纯色/旋转/蒙版投影场景、32组小块/整幅PNG对照完成；Worker/整幅PNG精确一致，保留GPU/patch/小块差异基线，未改运行代码或重复安装。详见[非纯色边界验收](windows-render-nonsolid-edges.md)。这些已测组合从待验证转为有基线，差异定位及其他组合/硬件仍待验，P3尚未完成。

2026-10-24并发补验：修复ICC同步/异步重复创建及并行结果提前回收两项竞态，新增2项常规模型测试；150模型、14交互、双宿主81场景/27PNG严格对照通过。正式安装241文件核对一致；旧安装遗留测试profile已保留归档。详见[竞态修复](windows-icc-races.md)，P3整阶段仍未完成。

2026-10-24审查后续：填充尺寸/ICC整帧缓存遗漏已修复；ICC文档归属、最后引用释放、闲置缓存上限及迟到初始化处理完成，详见[ICC生命周期](windows-icc-lifecycle.md)。148模型、14交互、双宿主81场景/27PNG及专项通过，正式安装241文件哈希一致。P3阶段剩余验收继续保留。

前八批迁移及收口已完成实施路线图的 **P1 契约与会话骨架、P2 编辑事务迁移**。P3已完成七批共享渲染/颜色/边界/缓存与渐变优化；最新修复整数画板像素读写越界，见[第七批记录](windows-artboard-pixel-clipping.md)。P0固定基线已补齐，完整升级尚有P6及容量/硬件验收等后续。应用与格式仍为0.10.0/v15，正式宿主沿用既定WinForms/WebView2。

| 阶段 | 已完成 | 待完成 |
| --- | --- | --- |
| P0 | 工作树/产物快照、正确性夹具、双宿主三档渲染/Worker/完整导出时长与进程内存、启动/回收/取消/尺寸边界、固定数据与问题账本；阶段出口完成 | 本阶段固定场景无待办；硬件/真实项目扩展与性能优化分属后续阶段 |
| P1 | DesktopPort、双宿主连接/订阅清理、格式同源、PSD 白边修复、会话接口与状态/保存 token、DTO/版本迁移边界；阶段验收完成 | 本阶段无待办 |
| P2 | 参数/历史/延迟/像素事务、画板与曲线剩余命令、跨工具调度、失败恢复 UI、会话/设置隔离；阶段验收完成 | 本阶段无待办 |
| P3 | RenderRequest/Plan、边界/缓存/颜色及剪贴填充修复；双宿主81场景/27PNG和96非纯色/32PNG最终参考通过；本机软件出口完成 | 已登记GPU/patch/ICC小差异保持基线；其他硬件仍待独立验收 |
| P4 | 公共任务元数据/公平有界队列/取消/预算和源历史登记；双宿主PNG背压流式写入、CRC、原子提交、故障和画板验收 | 本机软件出口完成；完整AI模型性能和跨硬件过程仍未覆盖 |
| P5 | 分块源/COW历史及完整编辑存取链路；双宿主磁盘分页、2GiB配额、SHA256/双份修复、失败保留及正常/异常缓存清理；双宿主各20循环释放 | 本机软件出口完成；96MP高熵源/独立源极限及实际多层UI已补验；v15编码上限、其他硬件保留；未保存项目恢复属P6 |
| P6 | v16容器/RFC、原子流式资产保存与校验、两代恢复/日志/领取/配额、迁移与旧版导出、双宿主故障/实际崩溃/96MP工程验收、0.11.0双宿主打包及迁移回滚文档 | 正式安装和用户环境实际回滚待用户明确要求；旧版工作区/性能与未覆盖硬件边界保留 |

旧三项 advanced 坐标断言已改用明确尺寸的位图夹具，保留原精确断言，8 项全部通过；最终定向 Playwright 共 14 项通过。旧批次中的“待完成”描述是当时状态，以本节和末尾收口记录为准。

## 首批变更

### 宿主连接与订阅

- 新增 `windows/src/platform/request-channel.mjs`：管理请求 ID、响应关联、重复/迟到响应、同步发送异常及关闭清理。失败保留原有 `ok/error` 响应形态并增加 code。
- 超时是显式选择，原生文件对话框和既有长任务不自动套用固定期限；尚未实现宿主心跳或全链路任务取消。
- WebView2 桥接接入通道，pagehide 时释放 pending 请求、监听和 PSD Worker。
- WebView2 / Electron 的 `onCommand`、`onAiProgress` 都返回可重复调用的 unsubscribe；页面关闭释放订阅。
- Electron 仍使用平台 IPC 请求机制，尚未迁移所有请求到公共错误包装。没有修改现有业务 API 参数与返回值约定。

### 项目格式同源规则

- 新增 `windows/src/persistence/project-format.mjs`，统一 Windows 格式标识、当前/最低版本及尺寸常量。
- 校验器、编辑器序列化和 PSD 导入使用同源格式/版本。
- `scripts/generate-native-format.cjs` 在原生构建时生成 `dist/native-generated/ProjectFormat.cs`；`Host.cs` 消费生成常量并拒绝小数版本。
- 仍读 v1–v15、写 v15；本次未改变磁盘字段或旧版本语义，未改 Mac 格式。
- 全部尺寸判断和功能级版本门槛尚未提取，不能将本批描述为完整 schema 架构升级。

### PSD 预览白 matte

- 新增 alpha 为 0/1/32/128/254/255 的预览对照测试。
- 修改前，4 个半透明样本与标准非惰性解码不一致；修复后全部逐字节一致。
- `readPsdPreview` 的 RGB 合成改为在原始 reader 中解码，保留 global-alpha 标志；不再通过丢失该标志的惰性 helper 取合成。
- 带 profile 的 CMYK 继续走独立 ICC 校正路径。新增确定性转换 stub 测试覆盖通道和 alpha，不代表新增真实 ICC/多显示器验证。
- 分层导入的其他惰性合成/复杂内容回退路径不在本次修复范围，后续按实际反馈另验。

## 备份与证据

- 升级前快照：`windows/validation/architecture-upgrade/baseline-20261023-012727/`。
- `manifest.json` 记录分支、完整 HEAD、Git 状态及 95 个备份文件 SHA256；包含已有修改、未跟踪文件和被忽略的交接文档。
- `tracked.patch` 保存相对 HEAD 的已跟踪二进制补丁；恢复应先比较当前工作树，不能直接覆盖后来修改。
- 本次双宿主结果保存在 `windows/validation/architecture-upgrade/batch-01/{native,electron}-result.json`；包含证据文件哈希的 `evidence.json`。

## 已执行验证

1. 修改前：形状、渐变、曲线和项目模型 24 项通过。
2. 新契约与缺陷回归：先确认 PSD 的 4 组半透明样本失败，再修复并复验。
3. 修改后：9 份定向测试文件合计 **46 项通过**，覆盖宿主请求/订阅、格式 v1–v15、PSD 预览/分层、原生 PSD 读取、项目/形状/渐变/曲线。
4. `npm run build:lite` 成功，实际编译并链接生成的 C# 格式契约。
5. `node scripts/verify-shape-tools.cjs` 原生开发构建通过。
6. 随后串行运行 `node scripts/verify-shape-tools.cjs --electron` 通过。
7. 两宿主各 18 组描边边界场景无切边；最大预乘差约 2.659/255。PNG 最大差 3/255 且没有邻域外差异；PSD 合成最大差 0；重启重开、创建默认值通过，页面错误均为 0。
8. Git 空白检查通过。测试使用隔离 profile 与测试文档，未运行全屏取色脚本。

复验命令（项目根目录下）：

```powershell
node --test windows/tests/desktop-contract.test.cjs windows/tests/psd-preview.test.cjs windows/tests/project-format-contract.test.cjs windows/tests/psd.test.cjs windows/tests/native-psd-input.test.cjs windows/tests/project.test.cjs windows/tests/shape-paints.test.cjs windows/tests/gradients.test.cjs windows/tests/curves.test.cjs
```

构建/宿主专项在 `windows/` 目录执行，按上面的顺序串行运行。产物仅为开发构建，未验证正式安装版包含新代码。

## 下一批入口

1. 收口渐变拖动/蒙版、绘画、画板/圆角/FX 等剩余生命周期，建立跨工具事务管理；主要文字、移动/变换和参数弹窗已完成接入，勿重复提取。异常后的恢复 UI 和旧固定坐标测试仍需整理。
2. 扩充 P0 Worker/导出/进程峰值和大量源像素夹具；性能优化收益尚未测量。
3. 扩展 DesktopPort 的取消、错误和文件会话契约；不把现有订阅测试当成全部平台协议完成。
4. 前置阶段完成后再进入渲染/资源/存储阶段，不直接放大画布常量、不先变更格式。

## 第二批：会话登记与初始性能基准

### 实际修改

- `windows/src/app/document-sessions.mjs` 管理会话登记、切换、当前快照、路径查找、dirty 汇总和关闭释放；不依赖 DOM 或宿主。
- `workspace.js` 接入该模块并保留原有标签页/主页接口。活动变量仍在 app.js，后续继续迁移，不把登记模块等同于完整 DocumentSession。
- 关闭前采集最新运行时资源；无当前会话时关闭为空操作，避免删除其他标签页。
- 新增 `scripts/lib/validation-host.cjs`，仅启动/关闭自建隔离测试进程，供本批专项和基准复用；不会接管正式应用。
- 新增 `verify-document-sessions.cjs`、`benchmark-architecture.cjs`；固定夹具、原始计时、机器/GPU/运行时和关键源哈希落盘。
- 决策和测量边界见 `windows-architecture-decisions.md`。

### 验证与结果

- 本批会话单测 3 项，加格式契约 2 项，共 **5 项通过**；没有重复跑上批所有测试。
- 原生构建成功；原生和 Electron 的多文档专项分别通过：独立撤销、另存路径、取消关闭、放弃关闭、主页返回、最后文档关闭，页面错误均为 0。
- 首次原生专项末尾失败是测试把隐藏的活动标签 DOM 也计入数量；改成统计可见标签后通过，未因此修改应用行为。
- 每宿主 12 组渲染基准：3 档尺寸 × 2 类场景 × 2 个请求后端。每组保留冷耗时、3 次预热后 10 次原始热样本，中心像素非空。
- 本机最终样本：原生热渲染 P95 范围约 0.5–11.3 ms，Electron 约 0.4–10.7 ms。测量范围为 fit-to-view 同步渲染和像素回读，不是 UI 延迟，不据此声称所有场景实时。
- 每宿主 20 次创建/渲染/释放循环后，受管资源从 0 回到 0；未测整个进程或 GPU 峰值，也未证明无所有类型的内存泄漏。
- 原生/Electron 自动后端均实际使用 WebGL2；Canvas2D 单独采集。不根据单批微基准自动修改后端选择。
- 备份：`windows/validation/architecture-upgrade/batch-02/before/`；结果：同目录 `{native,electron}-sessions.json`、`{native,electron}-benchmark.json`，文件和产物哈希见 `evidence.json`。

复验（`windows/` 目录，UI/基准串行）：

```powershell
node --test tests/document-sessions.test.cjs tests/project-format-contract.test.cjs
npm run build:lite
node scripts/verify-document-sessions.cjs
node scripts/verify-document-sessions.cjs --electron
node scripts/benchmark-architecture.cjs
node scripts/benchmark-architecture.cjs --electron
```

应用和保存格式版本未变；正式安装仍是升级前版本，本批未安装、提交或推送。

## 第三批：活动修改状态、保存点与形状填充事务

### 实际修改

- 新增 `src/app/document-state.mjs`：dirty、活动 revision、成功保存 revision 及可消费一次的保存 token；app.js 的 dirty 布尔变量已移除，统一从该状态对象读取。
- 创建/打开/关闭/切换文档正确创建或恢复该对象；会话快照保留引用，不影响 `.ccomp` 字段。
- 保存捕获文档状态和 revision，拒绝外来/过时/已取消 token；失败/取消不移动保存点。保存期间又发生编辑时，成功返回也不清除 dirty。跨活动文档的迟到结果保守忽略；尚未实现完整后台文档保存服务。
- 新增 `src/app/edit-transaction.mjs`；形状填充弹窗接入 preview/commit/cancel，原有形状命令负责最终校验、单笔历史和默认值提交。
- 新增无变化确认行为：未修改直接确认不产生历史，也不修改创建默认值。预览/取消保持原文档 dirty 和默认值；目标文档、选择、对象或锁定条件失效时拒绝提交。
- revision 是活动计数；撤销回保存内容后自动变干净仍未实现，旧数值/拾色器/曲线事务尚未统一。

### 验证

- 会话、保存状态和参数事务 **10 项模型测试通过**，包括延迟保存期间编辑、外来/取消/被替代 token、失败后保存点保留、参数恢复和失效目标。
- 原生构建成功；两宿主事务专项 `verify-edit-transactions.cjs` 通过：无变化无历史、Esc 取消、默认值保持、确认后保存、单笔撤销与重做。
- 两宿主多文档专项通过，独立历史/路径与取消关闭保持；结果从 batch-02 专项目录复制到本批证据。
- 两宿主完整形状专项通过：多选、嵌套拾色器、填充/图案、数值取消、默认值、重启重开和 PNG/PSD 导出；页面错误 0。
- PNG 最大差 3/255，PSD 合成最大差 0；未修改渲染算法，不宣称新的性能收益。
- 备份及证据在 `windows/validation/architecture-upgrade/batch-03/`，包含源文件与验证结果 SHA256。
- 未更新正式安装、未改变格式、未提交或推送。

复验（项目根目录）：

```powershell
node windows/scripts/verify-edit-transactions.cjs
node windows/scripts/verify-edit-transactions.cjs --electron
node windows/scripts/verify-document-sessions.cjs
node windows/scripts/verify-document-sessions.cjs --electron
```

UI 专项串行，原生需先构建。无需重复前一批性能基准：本批没有渲染路径修改。

## 第四批：数值/拾色器历史事务与内容保存点

### 实际修改

- 新增 `src/app/history-transaction.mjs`：连续命令式预览只建立一个 checkpoint；取消或恢复原值时，恢复文档、原有 undo/redo 栈及内容身份，并调用历史 trim 更新预算。解码失败不提前丢弃可恢复的历史。
- 数值拖动、文档拾色器复用该适配器，替代 app.js 的两套手工历史栈回滚；取消恢复期间设 busy，数值控件等待异步恢复，不再在恢复后无条件派发额外变更。
- 拾色器输入值接入参数事务。嵌套拾色器只管理输入值，父弹窗保留文档提交权；打开/确认相同颜色不会触发无意义 input/change，关闭恢复尚未结束时阻止重入。
- 形状/曲线工具默认值仅在确认后持久化，取消恢复草稿；无变化操作不创建空默认值记录。曲线宽度拖动和颜色确认/取消都已专项覆盖。
- document-state 使用 WeakMap 登记快照内容身份；snapshot→history→travel 路径可在撤销/重做回到最近保存内容时清除 dirty。保存期间编辑后取消回相同内容，也能正确完成保存点。
- 不把内容身份写入 `.ccomp`，不复制/扫描全幅像素；未知快照保守保持 dirty。旧文字/变换/其他弹窗的事务生命周期仍未全部统一。

### 验证与证据

- 会话、参数/历史事务、保存状态合计 **16 项模型测试通过**。
- 原生构建成功；原生/Electron 历史事务专项均通过：数值 Esc 取消、改回原值、重做栈保留、一笔撤销、保存点跨 undo/redo、颜色取消、嵌套父取消、嵌套无变化、曲线宽度取消、曲线颜色取消和确认后撤销。
- 原生曲线专项曾未收到 Esc，事件记录确认焦点不在输入框；测试显式聚焦输入框后通过。未用系统级输入接管掩盖该限制，失败诊断保留。
- 两宿主曲线编辑专项通过，包含默认值重启、选择不污染默认值、重建/连接/撤销、虚线间距等；两宿主多文档专项通过。
- 最终两宿主完整形状专项均通过；页面错误 0，PNG 最大差 3/255，PSD 合成最大差 0，默认值及重启重开通过。
- 源码改动前备份、结果与 SHA256 在 `windows/validation/architecture-upgrade/batch-04/`。旧脚本结果另复制到该目录，避免后续运行覆盖本批证据。
- Git 空白检查通过。本批没有渲染算法变更，未重复性能基准；没有更新正式安装、变更格式、提交或推送。

复验（项目根目录，宿主专项串行）：

```powershell
node --test windows/tests/history-transaction.test.cjs windows/tests/document-state.test.cjs windows/tests/edit-transaction.test.cjs windows/tests/document-sessions.test.cjs
npm --prefix windows run build:lite
node windows/scripts/verify-history-transactions.cjs
node windows/scripts/verify-history-transactions.cjs --electron
node windows/scripts/verify-curve-editing.cjs
node windows/scripts/verify-curve-editing.cjs --electron
```

## 第五批：多项编辑生命周期与失败恢复

### 已完成的八项工作

1. **同步预览事务与恢复**：新增 `src/app/deferred-transaction.mjs`，预览不提前写历史，确认后单笔提交，取消/原值操作保留重做。提交失败恢复模型、内容身份和历史；恢复失败保留 before 快照供撤销，并支持适配器 recover 重试。
2. **文字编辑**：点/段落编辑接入；取消、改回原文、空文字新建取消均不留多余历史或默认值。会话切换先结束上一编辑，再捕获新基线，撤销后保存点正确。
3. **移动与 Alt 复制**：确认前不清空 redo，取消恢复原图层树、选择与活动对象；无位移操作不留历史；多选、链接蒙版、组蒙版和锁定成员保护已定向验证。
4. **缩放与旋转**：接入单笔延迟提交和取消恢复；按实际指针起点计算增量，拖回起点恢复原参数并删除预览新增变换字段，避免浮点/可选字段导致假修改。
5. **渐变弹窗与默认值**：颜色节点弹窗接入，无变化确认无历史；渐变工具栏数值拖动只修改内存默认值草稿，取消恢复、确认持久化。
6. **填充/调整弹窗**：普通纯色、图案、渐变、调整统一提交；已有对象无变化确认不产生历史；新建对象确认仍生成一笔历史。图案/LUT 异步导入添加会话有效性检查。
7. **滤镜确认**：无变化确认不写历史及默认值；目标/锁定检查在资产准备后重新执行；提交异常可回到原滤镜并重新启用确认按钮。未运行新的 AI 美颜推理验证。
8. **验证与诊断**：新增跨流程及变换不变量两套双宿主专项，并建立本批前代码隔离对照。原有业务文件的已有修改全部保留。

### 验证结果

- 原生构建成功；相关模型测试合计 **21 项通过**，含提交失败、恢复失败、保留快照和恢复重试。
- `verify-deferred-workflows.cjs` 两宿主通过：文字/空文字/连续会话、移动/Alt 复制、缩放/旋转、渐变弹窗与数值默认值、填充/调整、滤镜无变化及撤销保存点，页面错误 0。
- `verify-transform-invariants.cjs` 两宿主通过：链接蒙版缩放与取消、整组位移一致、组蒙版跟随、撤销/重做和锁定成员保护。
- 两宿主原有渐变专项通过，包括蒙版渐变、仿射控制点、共享填充和 FX 渐变、重启重开；PNG 最大差 2/255，PSD 合成最大差 0。
- 两宿主上一批历史事务、多文档、形状填充专项和完整形状专项通过，页面错误 0。完整形状 PNG 最大差 3/255，PSD 合成最大差 0。
- Electron 滤镜相关 3 项通过：旋转/蒙版/效果组导出无接缝，透明边缘/分块缓存复用及关闭释放，曲线和 cube LUT 保存/导出。
- 最终 Electron 点/段落文字交互和 PSD 文字缓存专项 2 项通过；初次扩展 advanced 运行中，另一个拖动预览专项也通过。

### 明确保留的失败与范围

- `advanced.spec.cjs` 6 项扩展运行有 3 项通过、3 项失败。失败分别为缩放取消后 X 期望 100 实际 96、移动吸附 X 期望 100 实际 98、多选移动 X 期望 480 实际 478。
- 在 `batch-05/baseline-app/` 独立副本中恢复本批修改前的 7 个业务入口，复跑上述 3 项，同样在相同断言得到 **96 / 98 / 478**。`baseline-comparison.json` 记录两边错误字段一致。本批未改旧断言，未把这 3 项标为通过；固定坐标/当前栅格边界约定的具体修订仍待单独处理。
- 新的确定像素夹具改验相对变换和蒙版关系，不依赖上述历史坐标假设。它们补足本批验证，不能替代或掩盖旧失败。
- 新跨流程脚本调试时发现测试复用同一路径会激活旧标签页，以及文字属性默认折叠；改为每次生成唯一夹具路径并通过 UI 展开属性。失败诊断保留，没有据此改业务以迎合测试。
- 仍未统一所有工具；渐变拖动的像素蒙版提交、绘画、画板/圆角和 FX 等路径继续使用既有实现。恢复接口不等于崩溃恢复或完整恢复 UI。

### 证据与继续入口

- 所有改动前文件备份和证据在 `windows/validation/architecture-upgrade/batch-05/`，含模型/测试/构建哈希、双宿主结果、本批前对照和保留 trace。`baseline-app/node_modules` 是本地依赖 junction，不打包或递归归档它。
- 本批不改变保存格式，不重新安装依赖，不更新正式安装，不提交或推送。未重新采集性能收益；P0 的 Worker/进程峰值仍待补。

复验（项目根目录，UI 串行）：

```powershell
node windows/scripts/verify-deferred-workflows.cjs
node windows/scripts/verify-deferred-workflows.cjs --electron
node windows/scripts/verify-transform-invariants.cjs
node windows/scripts/verify-transform-invariants.cjs --electron
```

下一批优先补跨工具事务调度、余下手势的取消/失败边界和旧坐标测试整理，再进入渲染契约与资源调度阶段。


## 第六批：圆角、渐变控制点、画板与 FX 事务

### 已完成

1. **形状圆角**：手柄采用指针增量，避免零圆角的最小可见手柄产生参数跳变；矩形及独立多边形圆角均接入延迟提交。取消/拖回起点恢复参数和内容身份，确认改变才持久化默认值。
2. **图片圆角**：接入同一事务，保留源像素；Alt 单角、取消、返回起点和保存点撤销/重做已覆盖。混合圆角返回起点时恢复各角原值，不把第一角数值复制到其他角。
3. **渐变控制点**：已有渐变拖动与新建填充层统一延迟提交，取消恢复图层树及选择；端点按指针增量计算；返回原位保留旧填充字段，避免隐式升级旧参数。新建拖回零长度不保留临时层；仅成功新建后写默认值。像素蒙版渐变仍使用原提交路径。
4. **画板手势**：标题、画布内部、尺寸手柄、Alt 复制及普通移动工具共用延迟事务/布局恢复。新增 `app/artboard-layout.mjs`，保留图层与像素引用，恢复所有图层/蒙版坐标、画板尺寸、文档尺寸、参考线和标尺原点；UI 适配器同时恢复视图位置与画布尺寸。普通移动工具搬动画板也接入全局布局回滚，单独移动蒙版不触发画板归一化。
5. **FX 弹窗**：新增 `app/layer-style-state.mjs` 统一捕获/比较/恢复样式参数。仅浏览效果产生的未启用默认对象和 `stylesModified` 标志不算内容编辑；原有禁用效果参数仍属于内容。打开弹窗不自动开启已禁用样式，实际编辑效果才开启。取消及无变化确认保留 redo/保存点；关闭预览后确认仍提交工作草稿。
6. **实际缺陷修复与验证**：新增跨入口双宿主专项。测试发现普通移动工具下带链接蒙版的画板拖回原位仍补入 `scaleY/flipX/flipY/skew` 默认字段，造成空历史；已跳过零位移变换，回归通过。

### 验证

- 相关模型测试 **25 项通过**，包括样式语义比较、恢复不共享可变参数、全局画板归一化后提交失败的资源/历史恢复。
- 原生最终构建成功。`verify-remaining-gestures.cjs` 原生/Electron 均通过：矩形/独立多边形圆角、图片 Alt 单角、渐变端点/新建、FX 浏览/开关/取消/关闭预览后提交、禁用样式保留、画板移动/缩放/复制/指针取消/负坐标归一化及普通移动工具入口；页面错误 0。
- 两宿主原有渐变专项通过：蒙版渐变、仿射控制点、选区蒙版、共享填充/FX、保存重开和导出；PNG 最大差 2/255，PSD 合成最大差 0。
- 两宿主完整形状专项通过：18 组描边边界、填充/多选/默认值、重启重开及导出；PNG 最大差 3/255、邻域外差异 0，PSD 合成最大差 0。
- 两宿主变换不变量专项通过：链接蒙版缩放、整组/多选移动、组蒙版、取消/撤销/重做及锁定保护。Electron 原有“所有 FX”专项 1 项通过，包括实际效果渲染、预览、取消、样式预设及保存重开。
- 新脚本最初夹具缺少参考线/标尺必需字段、工具定位不适配分组按钮，现已先调用正式文件校验器并通过 Shift+V 切换画板工具；诊断文件保留。业务零位移问题的失败文档与后续成功结果分别保留，不能把旧失败日志当最终结果。
- 本批证据、改动前备份、差异补丁和 SHA256 在 `windows/validation/architecture-upgrade/batch-06/`；最终源文件与开发构建前端逐文件一致。未安装、未改格式、未提交或推送。

### 待办及复验

绘画、像素蒙版渐变提交、画板新建/尺寸命令等仍未统一；跨工具调度、失败恢复 UI、完整 DesktopPort、Worker/进程峰值基准及 P3–P6 仍待继续。三项旧坐标断言保留第五批结论，不将本批通过项表述为全套测试通过。

```powershell
node --test windows/tests/deferred-transaction.test.cjs windows/tests/layer-style-state.test.cjs windows/tests/artboard-layout.test.cjs windows/tests/document-state.test.cjs windows/tests/history-transaction.test.cjs windows/tests/edit-transaction.test.cjs windows/tests/document-sessions.test.cjs
npm --prefix windows run build:lite
node windows/scripts/verify-remaining-gestures.cjs
node windows/scripts/verify-remaining-gestures.cjs --electron
node windows/scripts/verify-transform-invariants.cjs
node windows/scripts/verify-transform-invariants.cjs --electron
```


## 第七批：像素草稿、绘画与蒙版渐变

### 已完成

1. **独立像素草稿**：新增 `src/app/pixel-edit.mjs`，准备独立工作画布，预览不修改源画布或提前清空 redo；复用 deferred-transaction，确认且像素改变才建立一笔历史。取消/无效果/失败恢复原 canvas、数据字段和内容身份，回收脱离文档的工作表面；提交成功保留工作画布为文档内容。
2. **画笔与橡皮擦**：主画布、普通蒙版和旋转/缩放蒙版均接入。Esc、pointercancel、丢失指针捕获、窗口失焦可取消笔画；绘制或像素检查异常也走恢复。预览复用不可变历史基线，不再额外复制一张全幅 before 临时画布；仍保留工作画布和笔画覆盖表面。
3. **像素历史与无效果比较**：`drawHistoryPixels` 清除后重绘基线，避免透明内容多次恢复时累积；与恢复历史缓存的入口分开。未改变的复制画布可声明已知 revision，直接共享已有像素快照。笔画沿用变化区域标记，最终比较实际像素块；透明区域擦除、选区未命中、精确相同像素操作不产生历史。
4. **蒙版渐变**：松开确认时创建像素草稿，取消/零长度预览不改文档。实际渐变无效果不留历史或写默认值；成功后单笔撤销。局部蒙版扩展若没有像素改变，恢复原来的紧凑尺寸/位置/变换和 PNG 数据，源图像保持原值。
5. **蒙版绘制变换修复**：发现 `expandMask` 在生成画布时遗留原蒙版的上下文变换，导致后续笔画偏移；现用 save/restore 收口。旋转蒙版的笔画/橡皮擦/渐变、原始参数取消和撤销已验证。
6. **缓存和失败释放**：源与工作草稿不共享可被销毁的 `_surface` 外观缓存；切换/回滚时先失效当前缓存，避免恢复已经释放的缓存引用。绘制上下文使用 finally 恢复，模型验证准备失败、确认失败、像素检查失败、缓存释放和表面回收。

7. **旧源滤镜缓存释放**：成功替换像素源时定点释放旧源 FilterStore，取消时释放工作源缓存再回收画布。新增 sources 统计；两宿主 CPU 曲线滤镜下连续 12 次确认/取消后最多保留 1 个当前源，释放 owner 后受管字节回到 0。此专项不包含新的 AI 美颜推理或异步资源调度。

### 验证

- **33 项模型测试通过**，其中 pixel-edit 新增 8 项；涵盖像素隔离、延迟历史、取消/无效果、扩展蒙版恢复、提交/检查异常、准备失败与缓存生命周期。
- 原生最终构建成功；`verify-pixel-transactions.cjs` 两宿主各 **13 组通过**，页面错误 0。包括四种笔画取消/中断、渲染画面恢复、透明擦除/选区未命中、跨块半透明笔画、主图橡皮擦、局部/旋转蒙版笔画、蒙版橡皮擦、渐变无效果/取消/默认值及确认、失败注入和保存点 undo/redo。
- 小范围历史验证：768×512 的确定夹具复制时共享基线，2×2 修改只生成 1 个历史块；观测到 2 次 256×256 读取，重复绘制透明基线 alpha 保持 128。此为局部行为证明，不是整应用耗时/进程内存收益基准。
- 原有 Electron 编辑器 3 项定向回归通过：绘画/橡皮擦/锁定、变换图层下的选区填充/绘画/清除、PSD 局部蒙版扩展。选区测试旧 helper 每次点击会切换属性面板，造成字段隐藏；该项改为打开一次面板后通过可见控件连续设置坐标/旋转，像素断言未改。初始失败报告保留。
- 两宿主原有渐变专项通过：仿射控制点、选区与蒙版渐变、共享填充/FX、重启重开和 PNG/PSD 导出；PNG 最大差 2/255，PSD 合成最大差 0。
- 两宿主第六批手势专项通过，覆盖圆角、渐变控制点、画板和 FX；页面错误 0。补验 Electron 原有滤镜 3 项通过（旋转/蒙版导出、修改缓存与释放、cube LUT），没有重跑所有滤镜或全部编辑器测试。

### 诊断与边界

- 脚本最初错误设置最小值为 1 的画笔不透明度为 0，已改用有效 UI 范围内的透明擦除/选区夹具；没有改变产品控件范围。
- 同色抗锯齿笔画样本出现 484 个字节差、最大 2/255；实际像素确有改变，因此继续视为编辑。未放宽像素相等比较或使用容差删除真实历史；样本前后文档与摘要保留在本批证据。
- 原生蒙版变换遗留的失败上下文记录保留，最终成功结果在 `{native,electron}-pixels.json`；不要将早期失败日志当最终状态。
- 当前源仍为完整 Canvas。像素草稿不是分页源，蒙版扩展和覆盖全幅的渐变仍可能需要全幅快照/读取；未完成 P5，也未重新测进程峰值或作性能收益承诺。
- 直接填充/清除、蒙版形状绘制、画板新建/尺寸等旧入口、统一跨工具调度与恢复 UI 仍待继续。P0/P1 的剩余契约/基准、P3–P6 未完成；第五批旧 3 项固定坐标断言仍待整理，本批未重跑。
- 改动前备份、补丁、模型/宿主结果和 SHA256 在 `windows/validation/architecture-upgrade/batch-07/`；开发构建前端与最终源码一致。格式仍 v15、应用 0.10.0，未更新正式安装、未提交或推送。

复验（UI 串行）：

```powershell
node --test windows/tests/pixel-edit.test.cjs windows/tests/deferred-transaction.test.cjs windows/tests/document-state.test.cjs windows/tests/history-transaction.test.cjs windows/tests/edit-transaction.test.cjs windows/tests/document-sessions.test.cjs windows/tests/artboard-layout.test.cjs windows/tests/layer-style-state.test.cjs
npm --prefix windows run build:lite
node windows/scripts/verify-pixel-transactions.cjs
node windows/scripts/verify-pixel-transactions.cjs --electron
```


## 第八批：直接像素命令与蒙版形状

### 实施

- app.js 新增 commitPixelEdit，复用上一批独立像素草稿，为同步像素命令收口准备、绘制上下文、变化区域标记、单笔确认、异常恢复和刷新。
- 直接填充/清除不提前 checkpoint。主图填充先在草稿上扩展源范围，失败或无效果恢复旧画布、位置与 PNG；清除不扩展源。矩形与位图选区使用实际尺寸构建扩展范围，仍沿用现有 clipSelection。
- 蒙版形状仅在有效松开时绘入草稿，取消不分配最终像素或动历史。Esc、pointercancel、丢失捕获、失焦均取消预览；无效果保留紧凑蒙版、redo 和保存点。
- 水平/竖直蒙版直线按长度判定有效，不再因另一维为零被忽略。矩形等面形状继续要求宽高有效；普通可编辑形状路径未改。

### 验证与证据

- 原生构建成功；相关模型测试 33 项通过，复用既有事务模型，没有新增镜像实现的测试。
- verify-pixel-commands.cjs 原生/Electron 各 12 组通过，页面错误 0：无效果填充、透明清除、扩展/撤销、矩形选区边界、局部/旋转蒙版清除、四种形状取消、矩形确认及无效果、旋转蒙版椭圆、水平直线、绘制失败注入恢复。
- 两宿主上一批像素专项各 13 组通过，包含笔画/蒙版渐变、保存点、局部历史块和滤镜源释放；结果已复制到 batch-08。旧脚本固定输出 batch-07，会覆盖其部分夹具；第七批原 SHA 记录代表当时内容，不保证与复跑后的夹具匹配，本次复验以 batch-08 归档为准。
- Electron 原有绘画/锁定、变换选区填充绘画清除、PSD 局部蒙版扩展共 3 项通过。未重跑完整滤镜、形状导出或全套编辑器测试。
- 新脚本曾匹配到两个椭圆工具按钮，以及在黑底绘制黑色无效果；现用分组按钮定位，并用白色验证旋转蒙版。保留失败诊断，未放宽像素断言。位图选区尺寸分支已实现，本批 UI 选区专项使用矩形；不宣称覆盖全部位图选区/混合变换组合。
- 改动前备份、源码补丁、双宿主结果及哈希在 windows/validation/architecture-upgrade/batch-08/。未更改磁盘字段、仍 0.10.0/v15；未更新正式安装、提交或推送。

下一步：画板新建/尺寸等旧命令的事务边界、统一跨工具调度与恢复 UI；完整 DesktopPort、Worker/进程峰值与 P3–P6 仍未完成。第五批 3 项旧坐标断言未改、未重跑，不宣称全套通过。

```powershell
npm --prefix windows run build:lite
node windows/scripts/verify-pixel-commands.cjs
node windows/scripts/verify-pixel-commands.cjs --electron
```


## P1/P2 收口：桌面契约、DTO、会话与剩余事务

- 新增 desktop-port / desktop-bootstrap，统一全部 21 个既有桌面调用；能力表、结构化状态、操作 ID、显式期限/本地取消、迟到响应和订阅释放。Electron contextBridge 只读，使用独立导入对象；窗口按钮和屏幕取色也经该入口。
- 提取浏览器/Node 共用 project-schema；迁移前验证原始版本，运行时提升为 v15。持久化元数据剔除缓存/画布，PSD 像素传输走显式导入例外。每宿主读取 v1–v15 并保存为 v15，源 PNG 和坐标保持。
- DocumentSession 明确允许字段，保留资源引用并复制瞬时集合；工具、蒙版目标和原颜色随会话恢复，preferences 不进入会话。app.js 保留 UI 别名，未整体替换界面架构。
- 画板新建/首次归属、相邻复制、尺寸/位置/背景/命名原子提交；回滚覆盖父级与全局布局。无变化不建历史；数值取消不将恢复事件误写为新默认值。越界/锁定专项通过。
- 曲线点拖动、确认参数、新建/续画、重建与连接收口到延迟事务；草稿不提前标脏。协调器阻止异步恢复中切换，关闭取消手势；文字切换工具先完成编辑。
- 恢复失败保留快照，通过恢复按钮/稍后恢复/状态栏重试完成，失败队列不互相覆盖；恢复原 undo/redo 和保存身份。补验最终快照读取/像素比较失败，不留下无法恢复的事务。
- **全量模型 120 项通过，最终 Playwright 14 项通过，原生构建成功；12 个专项脚本 × 两宿主最终均通过，页面错误 0。** 最终核心失败路径变更后，补跑两宿主 P1/P2、历史事务和像素事务。
- 两项旧 v7/v8 模型夹具误带新虚线字段，在修改前校验器也失败；修正历史夹具，未放宽版本校验。旧 advanced 三项用明确尺寸位图替代带描边留白的矢量输入，精确坐标断言未改。
- 原生像素命令椭圆曾一次无变化，诊断与最终复验通过，保留失败记录及事件诊断。新文字测试初次命中变换手柄，改为空白画布落点；不作为产品失败或通过证据。
- 本轮证据与补丁：`windows/validation/architecture-upgrade/p1-p2-completion/`。旧回归脚本仍会覆盖历史批次的固定夹具；本轮以独立归档日志/JSON/哈希为准。
- 没有更新正式安装、提交或推送，没有增加依赖或持久化字段；未实现 P3–P6、完整分页源或崩溃后恢复。详细矩阵见独立完成记录。


## P1/P2 安装交付

用户要求安装后人工测试。安装器退出 0，231 个 ZIP 运行文件与安装目录 SHA256 全部一致；旧安装与旧包已备份，用户配置及外置 AI 目录未写入，程序保持关闭。安装记录：`windows/validation/architecture-upgrade/p1-p2-completion/install-20261023-140209/installed-package.json`。本次复用验收构建，仅重新打包并安装，未重跑功能测试。


## 参数交互修复与 P3 第一批

线宽数值拖动按帧合并更新并避免每次重建图层列表；阶数拖动约 12 CSS px/阶，整数输入步长不变。渐变不透明度保留聚焦输入，后台刷新不覆盖尚未确认的值。双宿主原有历史、曲线、形状、渐变与新增参数专项通过。

随后开始共享 RenderRequest，原 previewRegion/previewSize/nativePreviewView 迁入纯模块，几何公式未改；主线程/Worker 共用区域与尺寸，导出块明确 exact 目标。125 项模型通过，双宿主三个缩放预览像素差最大 0、释放后受管字节 0。P3 其余工作尚待实施，详细接口、性能测量边界与下一批见 [P3 首批记录](windows-render-request.md)。证据：`windows/validation/parameter-drag/20261023-202407`。

本轮修复与 P3 首批已更新正式安装，退出 0，233 个运行文件与 ZIP SHA256 全部一致。旧安装/旧包备份、校验清单见本轮证据目录的 `install-20261023-203527/installed-package.json`；用户配置、外置 AI 保留，未自动打开正式程序。


## P3 第二批：计划、边界、缓存与回退

实现见 [P3 第二批记录](windows-render-plan.md)。CPU 组合与 GPU 候选层级共用运行时计划，原边界/halo 计算进入公共模块；移动补绘包含剪贴依赖与祖先，背景调整层保守全幅重绘。表面缓存区分渲染上下文，主线程/Worker 返回后端和回退诊断。

135 项模型通过；原生/Electron 各 33 个 CPU/GPU 像素及边界基线不变。缓存、GPU 故障/丢失/恢复、Worker 与局部补绘对照通过，受管字节释放为 0。两宿主原有形状/渐变/手势/变换专项通过。证据：`windows/validation/architecture-upgrade/p3-plan-20261023-204821`。P3 仍待完整参考矩阵，未推进 P4–P6。

本批定向 Playwright 11 项通过。正式安装已更新，退出 0，236 个运行文件与 ZIP SHA256 一致；安装与备份记录：`windows/validation/architecture-upgrade/p3-plan-20261023-204821/install-20261023-210554/installed-package.json`。用户配置和外置 AI 保留，正式程序未自动启动。

## P3 第三批：颜色策略与扩展参考

共享颜色策略接入请求、CPU/GPU 与表面缓存，Worker 遵循 proof，PNG 准备滤镜遵循 backend。修复末级平均滤镜小数裁剪，保留其他滤镜执行语义。真实 SWOP ICC 独立色块通过；双宿主各81场景、27个PNG保存修改前/后哈希与差异图，除明确修复的两项平均滤镜结果外均保持原路径像素。

138模型通过，14个GPU/滤镜Playwright场景通过（初次13项及旧v11断言修正后的单项补跑）；双宿主缓存、GPU故障/恢复和脏区回归通过。P3仍未达到完整出口：既有小数右下角覆盖差、复杂组/ICC边缘和独立画板参考优先下一批，详见 [第三批记录](windows-render-color-policy.md)。

本批安装退出0，237个ZIP运行文件SHA256全部一致，旧安装和旧包备份，配置/外置AI保留，程序关闭。证据目录：`windows/validation/architecture-upgrade/p3-color-20261023-212459`，安装记录：`install-20261023-213906/installed-package.json`。未装依赖、提交、推送或推进P4–P6。

## P3 第四批：小数覆盖与画板裁切

轴对齐纯色填充按解析面积划分设备像素矩形带；带透明度/蒙版的穿透画板恢复背景和边界覆盖，小数画板保留背景混合语义。141模型、22交互通过；两宿主各12纯色、48独立画板及81场景矩阵通过，支持的纯色混合GPU alpha差44→2。独立画板主线程参考逐字节一致，跨上下文量化单独报告。双宿主缓存/脏区/GPU恢复通过。详见[第四批记录](windows-render-edges.md)。

正式安装退出0，238个ZIP文件哈希一致，旧版/旧包备份，配置/AI保留，程序关闭。证据：`windows/validation/architecture-upgrade/p3-edges-20261023T134716`；安装记录：`install-20261023-220351/installed-package.json`。P3剩余复杂组/ICC、非纯色/旋转边缘及缓存/硬件边界，P4–P6尚未开始。

## P3 第五批：滤镜缓存内容与尺寸

修复曲线控制点/通道、LUT样本/范围原地修改及源尺寸导致的旧缓存；保留等值替换/返回原参数复用。双宿主各15场景及主线程/Worker/PNG逐字节对照通过，旧最大差102现为0；预算回收、140次前缀滚动及资源释放通过。144模型、14滤镜/GPU交互、双宿主缓存/故障恢复及81场景/27PNG严格哈希对照通过。大LUT新增约6.3MiB与0.6–1.6ms热路径P50成本，见[第五批记录](windows-filter-cache-boundaries.md)。

用户保存退出并要求继续安装后，已备份旧安装并更新，退出0、239个ZIP文件SHA256一致。旧包保留，配置/AI未写入，未杀用户进程，程序保持关闭。证据：`windows/validation/architecture-upgrade/p3-cache-20261023-224236`，安装记录：`install-20261023-225444/installed-package.json`。P3其余参考与P0/P4–P6保留。

## P3 第六批：程序化渐变局部求值与共享颜色表

按规划7.3先测量后优化。填充图层按变换后边界及1px保护区缩小ImageData求值，4096项颜色表按文档与有效内容复用，纳入预算/LRU并随文档释放；保留原pattern尺寸/变换，纠正初版裁小pattern引入的哈希变化。固定1024×768视口/192×128渐变，Native角度P50 109.5→6.6ms，Electron87→6.5ms。收益只适用于实测热点，完整数据见[第六批记录](windows-procedural-gradient-optimization.md)。

148模型、14滤镜/GPU交互及双宿主原渐变UI通过；各30新场景/10PNG和原81场景/27PNG哈希全部不变，13缓存状态及双端故障恢复通过，释放字节0。正式版安装退出0、241文件哈希一致，旧版/旧包备份，配置/AI保留，程序关闭。证据：`windows/validation/architecture-upgrade/p3-gradient-20261023-232154`，安装记录`install-20261023-233524/installed-package.json`。WebView2沿文档既定架构保留；P3其余参考和P0/P4–P6仍待后续。

## P3 第七批：画板像素读写边界

修复整数画板的Canvas clip未约束调整层/透明度穿透组像素写回：画板与继承区域显式求交，限定子组合的pixelRegion并恢复调用方上下文。两宿主各48项修改前均越界，修复后主线程/Worker/16PNG、局部patch/脏区、后续兄弟层/根调整层与独立参考逐字节一致。148模型、22交互及原纯色/画板参考、缓存/GPU恢复通过；原81场景/27PNG所有路径哈希不变，释放字节/页面错误0。详见[第七批记录](windows-artboard-pixel-clipping.md)。

正式安装退出0、241文件SHA256一致，旧安装/旧包备份，配置/AI保留，程序保持关闭。证据：`windows/validation/architecture-upgrade/p3-artboard-20261024-003627`，安装记录`install-20261024-004109/installed-package.json`。P3其余颜色/边缘/缓存/硬件验收及P0/P4–P6保留；版本0.10.0/v15、WebView2宿主不变。
