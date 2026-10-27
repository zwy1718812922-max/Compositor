最新：2026-10-27 14:39，稳定Release/Debug1260/116与Windows/GPU/文字已过；新增旧滤镜viewport24CPU参考正在修原生缩放/边界语义，当前实现未验收，exec10080运行。准确入口：[checkpoint-20261027-1439.md](checkpoint-20261027-1439.md)。

最新：2026-10-27 14:08，Release140604 Core1260/GUI116过，Debug在运行；复制合并选区预算/取消和分块外边缘修复已验证，范围与下一条命令见[checkpoint-20261027-1408.md](checkpoint-20261027-1408.md)。完整迁移未完成。

最新：2026-10-27 13:48，Release134511 Core1251/GUI115过，Windows134616两DPI各63过；400旧渐变参考/100可编辑往返/6实际窗口流程通过。完整迁移未完成，继续入口：[checkpoint-20261027-1348.md](checkpoint-20261027-1348.md)。

最新：2026-10-27 13:30，Release132825 Core931/GUI109通过；后台缩放预览/合作取消/源足迹准入/真实旧渐变80组，未完成完整迁移。具体继续入口：[checkpoint-20261027-1330.md](checkpoint-20261027-1330.md)。

> 最新状态：checkpoint-20261027-1004.md；以下保留历史证据。

> 最新状态：checkpoint-20261027-0903.md；以下保留历史证据。

> 最新状态：checkpoint-20261027-0826.md；以下保留历史证据。

> 最新准确状态：checkpoint-20261027-0820.md；以下保留历史阶段证据。

最新继续状态见CURRENT_NATIVE_STATUS.md和checkpoint-20261027-0808.md；以下历史不覆盖当前结果。

### 2026-10-27 01:33 全局样式缓存与边界回归通过

继续完整迁移，尚未完成，无需逐阶段确认。最新Release validation/20261027-013158 Core601/GUI41全部通过，blur-ties-even-validation.log。含主画布后台样式缓存、局部采样/连续preview取消、真实PNG导出与合并undo、160组独立合成/效果（各在whole与paged两路径）、56主体边缘/40主体相交、70扩展FX、24中间alpha及3蒙版投影中间参考。数字含init/cleanup和数据行，不等于全部功能域已验。
012712真实renderPreview36组仅4场景alpha2（两路径8断言），012942 masked-shadow-stages定位native rawAlpha/maskAlpha各+1而同输入effect输出<=1。独立numpy诊断sigma2分离卷积：half-up阶段造成40处mask alpha+1，ties-even减少到8处且最终合成全部回到原容差。canvas-blur lineBlur改以整数商/余数实现half-to-even，013158所有原参考和新参考通过，premul<=2/alpha<=1阈值不变。
主通用render有样式时统一renderTiled完整场景后视口采样；CanvasView按visualRevision后台缓存且取消旧任务/拒绝迟到、释放缓存；主窗口实际交互局部取样/preview/cancel通过。paged-compositor surfaceBounds按旧local surface容量（16384单边/32MP）捕获画布外源，超界沿旧document fallback；temporary层/组预合成只服务渲染，不改可编辑文档。PNG/JPEG、PSD merged、合并路径已接；PSD独立29组011228通过早于新global-bounds，现需重验。
注意独立参考来源差异：最早effects-offcanvas-oracles.json的_backend:'cpu'被旧版忽略，普通层GPU prepared cache，styled pass-through组则uncached Canvas；012042的失败保留。新effects-offcanvas-preview-oracles通过旧实际renderPreview、明确canvas2d并断言后端，符合旧UI和tiled PNG实际入口，36组是当前UI等价标准。旧无缓存composite（尤其PSD helper merged preview）与旧UI存在边界输出差异；原参考未删除/覆盖，不声称所有历史内部路径逐像素一致，发行报告要明确该上下文与新原生显示/输出一致性策略。
当前Debug在styled-global-debug-validation.log运行session96976，禁止并行GUI；完成后串行verify-gpu.py/verify-ai-gui.py/独立PSD。下一步继续复杂PSD/所有字段、96MP带效果与多源资源、功能矩阵逐项完善、性能和最终打包；最终ZIP/Setup仍未生成，主任务未完成。备份本条后创建，旧固定回退/正式安装/用户项目/Git索引ref保护不变。

---

### 2026-10-27 01:24 恢复推进：主画布缓存与边界对照

用户再次要求继续，已恢复持续迁移，不再处于暂停。工作区/HEAD/分支与0110条相同，禁止clean/reset/提交推送正式安装。已修复gui-tests.cpp:47混合auto声明，Release validation/20261027-011153 Core528/GUI41通过（新增真实PNG导出+merge/undo）。独立PSD verify-psd.py实际29组在psd-20261027-011228 passed。
Document新增visualRevision（不改MCP revision/保存点契约），preview/cancel/undo/redo递增，CanvasView后台renderTiled样式缓存按visualRevision+serial拒绝迟到；视口局部/取色共用完整样式缓存，移除样式释放缓存，窗口销毁取消。新增effectsReady/contentPreview供原生显示与测试；产品使用Scheduler256MiB声明，临时PagePool分页。初次styled-viewport编译碰到QWidget::render名字遮蔽，已明确compositor::render，修复验证011721 Core528/GUI41通过，含局部采样和连续预览后cancel。
为解决画布外内容进入效果/全局gradient，新增36组旧composite直接参考effects-offcanvas-oracles.json。首次011841共58失败，局部bounds后012042仍40失败（600测试），发现独立参考的_backend:'cpu'是旧版不认识的值：旧版只认canvas2d，普通层实际进GPU并通过prepared cache，而带效果pass-through组退无cache CPU，导致同场景两种边界语义。诊断validation/inspect-offcanvas.cjs/json及native-inspect数据保留。旧tiled-export确实走renderPreview与surfaceCache，所以不能把该混合配置当正式UI/PNG基准。
现在新冻effects-offcanvas-preview-oracles.json，实际调用旧renderPreview，完整viewport参数、backend:'canvas2d'，逐例断言dataset.backend，源SHA含render-preview/request/gpu-renderer；原36组参考与所有失败不覆盖。核心两条路径对照改读实际预览36组；历史无缓存helper/旧PSD合成预览可能有不同边界结果，需在报告明确，不得泛称所有旧分支逐像素一致。
业务新改：paged-compositor surfaceBounds支持组/画板/几何/滤镜/蒙版外扩；符合旧local surface条件（16384单边、32MP）时捕获整层，包括画布外，其余走document fallback。通用render遇样式经renderTiled完整场景后按视口采样，避免MCP/取色/预览每视口重算效果；分页内部准备副本已去效果，不递归重复计算。原始可编辑文档不改。
当前正在effects-offcanvas-preview-validation.log（session29663），先查退出，未通过前不能更新最新成功验证。无其它GUI验证并行。下一项核对36组真实预览/蒙版差异，修正后更新备份（最新外部备份仍native-progress-20261027-011115，早于本条新代码），当前Debug/GPU/AI GUI及独立PSD重验；继续高级PSD、全部矩阵/UI细节、大图性能与最终ZIP/Setup。迁移未完成，无外部阻碍，不阶段停止。

---

### 2026-10-27 01:10 用户要求暂停：准确继续入口

用户最新指令：“先停一下，汇报一下进度”。已停止功能开发和测试启动；没有后台本轮验证任务继续执行。MSBuild可能保留/nodemode复用节点，不擅自按进程名终止。未安装正式程序、覆盖用户项目、自动提交或推送。

当前工作区 E:/Compositor-qt，分支 codex/qt-native-migration，HEAD 323a21f12c6d9ed63aed98323742ff3f0b857bff；Git .gitignore修改、整个windows-qt未跟踪。旧工作区 E:/Compositor 与固定回退快照保留。原生迁移整体仍未完成，尚无最终ZIP/Setup。

本轮新增并验证：原生主体识别/对象框选/可编辑蒙版和选区、实际CPU/NPU、美颜逐脸与局部参数/缓存保存重开/嵌套取消；组件准备与已有组件不重装；原生JobObject取消真实子进程树；56主体边缘羽化及40现有蒙版相交旧参考；70扩展样式及24中间alpha参考。修复透明工作区导致的纹理浮雕错位、先偏移后模糊顺序、分块梯度/纹理全局坐标。

最新稳定验证：Release validation/20261027-010720，Core528/GUI40全部通过（含init/cleanup及数据行）。命令 powershell -NoProfile -ExecutionPolicy Bypass -File windows-qt/scripts/validate.ps1，日志paged-effects-integration-validation.log。此前010448同样528/40；005724分块效果404/40。最近Debug004030是332/40，GPU004202、真实AI GUI004236通过，均早于最新effects/paged-compositor，最终还要当前源码重验。

新src/render/paged-compositor.cpp提供renderTiled与hasLayerEffects：按层级从深到浅预合成有样式的层/组，以512页合成raw/蒙版、applyEffectsTiled按global ink计算效果，最终分页合成；只在渲染副本改临时层，原项目可编辑属性不改。124组独立旧合成/样式参考新增pagedCompositionPreviousPixels全部通过，原premul<=2/alpha<=1阈值保持。已接PNG/JPEG导出有样式路径、PSD合成预览及图层合并；flattenReservation改为有界分页预算，源数据和取消事务保持。010720常规回归通过，但新接入口的专用GUI断言尚未成功编译，也未重跑独立PSD交换脚本。

暂停时唯一最新失败：新增GuiTests::styledPngExportAndMergeKeepGlobalCoordinates测试后编译失败，windows-qt/tests/gui-tests.cpp:47，C3538。同一const auto声明写了 id=top.id(),identity=top.pixels.contentIdentity()，QString与内容identity类型不同；应拆成两个const auto声明。失败日志windows-qt/validation/paged-effects-gui-validation.log。此为测试代码编译错误，未执行该新测试，不能称新增GUI断言已通过；用户要求暂停，当前未修复。原生主程序上一轮010720已成功构建。该新增测试覆盖630×190样式渐变跨512页与64行PNG条带、真实导出对话框、像素比对、原文档不变、合并可见/undo；下一次从这条编译错误开始。

恢复后明确顺序：
1. 先读本条、AGENTS和任务书，核对当前树，不重装依赖、不重做研究。
2. 拆开gui-tests.cpp:47的const auto；重跑validate.ps1，将新GUI输出与全量结果记录。
3. 串行运行独立PSD、当前Debug/GPU/实际AI GUI；继续paged effects组/蒙版/剪贴与大图场景。
4. 主视口render仍未接分页全局样式缓存，局部视口梯度/halo仍是重要缺口；renderTiled当前按传入矩形捕获raw，画布外内容投影入画布及更极端尺寸/效果半径要补验。不能把新分页API或528测试当成所有大图样式已完成。
5. 继续任务书剩余：高级PSD/完整形状和渐变交互/全部矩阵，96MP多独立源/长期资源/公平性能，最终同源回归、ZIP/Setup/依赖许可与隔离运行。只有用户再次说继续才恢复工作。

没有必须用户解决的外部阻碍；当前暂停来自用户明确指令。源码备份将在本条写入后创建，最新路径以Compositor-backups的native-progress验证记录为准。

---

### 2026-10-27 00:55 扩展样式参考与分块效果核心

持续完整迁移，未完成。最新完整成功Release validation/20261027-005304 Core403/GUI40通过。之前AI阶段串行同源Debug004030 Core332/GUI40、GPU gpu-20261027-004202 100/150%、真实AI GUI ai-gui-20261027-004236（4业务+init/cleanup）全部通过；003517两张AI截图均已实际查看。最新外部备份004110含221文件SHA e85ee3c82f0a6914f060a63c9b13d792f48125c0d825a7433f84afd633090f9b，早于本条effects改动，稳定后需新备份。
新增freeze-effects-advanced-oracles.cjs原始70旧输出，涵盖10种样式×fillOpacity0/.35/1×2参数/半透明+挖洞，另5渐变type×reverse。004315发现3纹理bevel严重差异、7阴影/光泽alpha2，最后10梯度输入误含start/end导致schema异常（旧validateGradient也拒绝）。保留原夹具和脚本不覆盖，新增freeze-effects-advanced-valid-oracles.cjs先用旧validateStyles校验并去掉禁止字段后生成独立valid夹具；70组输出与首次逐字相同，004505没有schema异常，仍10渲染失败。核心baselineComposition现在读取valid夹具，颜色premul<=2/alpha<=1原阈值不变，并保存失败PNG。
effects.cpp applyEffects增加透明外围workspace后裁回，修复bevel texture原点（旧layerSurface局部缓存会保留画布外透明边界），004647只剩7alpha2。最初改4bit后先floor004728剩4阴影，round004833剩2。新增freeze-effect-alpha-oracles.cjs直接提取旧effects.js blurAlpha helpers冻结24组中间alpha；effectAlphaPreviousSampling独立最大1阈值，005102仍4组中间alpha2+2最终案例失败。诊断脚本validation/analyze-effect-sampling.py枚举先后顺序/采样精度，仅先4bit截断偏移再blur满足全部中间<=1（总误差688）；原生原来先blur再偏移。已改effectAlphaBlur为先构造premul白色alpha偏移场（4bit权重，/256截断），再canvasBlur；005304所有中间和70最终参考全过，没有放宽阈值。exported effectAlphaBlur供测试和复用，decl在effects.h。
随后新增applyEffectsTiled：512页+effectPadding halo、raw.contentBounds全局ink传入workspace、梯度按globalInk而非tile ink、纹理按全局ink-pad原点，取消保留原页；目前只新增核心API，尚未接主compositor/导出链路，不能称大图样式已完成。核心tiledEffectsKeepGlobalGradientTextureAndCancel用1100×760半透明内容跨页比较4种样式whole vs tiled max1及取消；正在effects-tiled-validation.log，session40300，先等退出再编辑测试/构建。主compositor仍逐viewport surface/applyEffects，依旧缺全局内容边界/halo和大图接入；16M整体workspace限制尚在。
下一条：核验40300结果，修复分块一致性后更新备份；将全局ink/halo分块效果接入主渲染与输出（需要源/滤镜/蒙版/组的真实global ink和缓存生命周期），补旧独立对照及大图容量。随后高级PSD、完整矩阵/UI细节、96MP多源/长期资源和公平性能、最终同源ZIP+Setup。没有外部阻碍，禁止阶段停止或请求继续；不提交推送正式安装。

---

### 2026-10-27 00:41 主体相交参考修复与当前复验

继续完整迁移，无需阶段确认。最新Release验证 ai-combined-transform-validation.log exit0（目录见日志，Core预计332/GUI40，以XML为准）。新增 subject-combine-oracles.json：直接提取旧cutout refined +实际editor maskSurface/localPoint/affine，40组平移/负坐标/2倍缩放/90度/17度加倾斜，density1/.4、feather0/2、default0/255。首次003836仅复杂仿射6组失败RGBA67；开启Qt抗锯齿后003916轴对齐缩放6组失败RGBA84。最终仅有旋转/倾斜时开启逆向蒙版贴图抗锯齿，所有40参考固定RGBA<=2通过，原夹具不改、失败证据保留。最初003800失败是冻结脚本漏state.project导致文件未生成，修复隔离oracle环境后才冻结40组；不属于产品失败。
真实AI GUI ai-gui-20261027-003517全部通过（6含init/cleanup，4业务），原图/移除背景preview切换新增精确恢复断言。native-beauty-dialog.png已实际再次检查：新增准备入口、中文确定/取消均完整可读。subject截图随后待查看。
当前Debug全验 ai-complete-debug-validation.log运行session39975，禁止并行其它GUI；结束后再运行verify-gpu.py、verify-ai-gui.py。最新稳定备份仍002419，早于AI准备/进程树和相交修复，当前文档更新后立即备份。
下一项当前AI复验/备份后继续effects全局内容边界/渐变坐标/分块halo/16MPworkspace和PSD高级交换。已有effects.cpp distance-field算法和compositor.cpp surface已定向读；全局gradient目前按每个raw视口ink重算是已知缺口，不能声称支持完整大图效果。其余任务书剩余范围、首次完整模型转换/下载与取消残留、全部矩阵/大图多源/公平性能/最终ZIP+Setup仍未完成。禁止自动提交、推送、正式安装或覆盖用户项目。

---

### 2026-10-27 00:35 AI准备入口、真实NPU和进程树取消

仍持续完整迁移，未完成，当前无外部阻碍，不阶段停工。最新准备入口测试前Release validation/20261027-003025通过；后续preview常规验证ai-preview-validation.log已exit0，具体目录见日志。Windows真实AI GUI ai-gui-20261027-003131（4业务+init/cleanup）全部通过：已有完整运行时/模型的准备操作不重新安装（python.exe与ready.json时间未变），局部框选取消/保存、双脸计算/独立参数/嵌套取消、主体蒙版/选区/对象框选。003517真实GUI正在运行（session41425），增加原图/移除背景预览切换的像素不等和切回精确断言，先查退出。
本机实际NPU验证 ai-npu-20261027-002517 passed，device=NPU、executionDevices=[NPU]、fallback=null、推理409ms；不能称已测无NPU机器回退。新增verify-ai-npu.py，已用现有模型和独立cache实跑，无下载。本轮较早Debug002420 Core291/GUI40通过，GPU gpu-20261027-002601 100/150%通过，均早于随后安装/进程树代码；当时Debug offscreen GUI与GPU时间有重叠，最终必须严格串行复验，不以该次作为最终GUI环境证据。
runAi现支持install/beautyInstall，并通过Windows JobObject的PROC_THREAD_ATTRIBUTE_JOB_LIST在创建时原子归属子进程，KILL_ON_JOB_CLOSE清理自建树；不按名字杀进程。Core aiCancellationOwnsDescendantProcesses实际从临时install.ps1启动隐藏PowerShell孙进程，等待PID标记后取消、验证该PID已退出，003025通过。真实CPU桥重验 ai-20261027-002746 5任务通过。
ui/ai-setup-dialog.h + ai-dialog.cpp原生组件准备对话框接入主体和美颜界面，明确目录、准备/停止/进度，先status，已有组件直接验证，无重复安装。复用旧install.ps1/runtime.json、beauty-install.py/export/manifest及网络定义与许可，源SHA在ai/migration-source.json；未对实际AI根目录执行安装。独立本地伪归档bootstrap验证 ai-bootstrap-20261027-003225 passed：有效SHA解包/路径配置，错误SHA保留旧runtime和models并清理自建staging；这不代表实际联网全量下载或首次完整模型转换已跑。初次0032失败Get-FileHash无法加载，现install.ps1以.NET SHA256流替换该cmdlet；原源码未改。
修复CMake四个目标POST_BUILD并发复制同一个ai目录的sharing violation，现唯一ai_scripts依赖目标；失败ai-process-tree-build.log保留，修复build-fixed与后续build通过。主体补旧版“预览移除背景”开关，原图/处理图保留两份小预览，不重跑模型；AI/滤镜按钮明确中文。所有正式程序/用户项目/Git索引ref未改，依赖未重装。
最新稳定备份native-progress-20261027-002419含195文件，SHA e3a4baf25c7a1f7e5bfdb230b9abeb88d758d74b810c463e4e9fd4d4ed3db435，早于本条安装/进程树/预览代码，待新备份。下一步确认003517、更新备份与Debug/GPU，继续AI相交/仿射/资源细节及完整矩阵；更大剩余是effects全局bounds/分块halo/16MP限制、高级PSD、形状/渐变全部入口、96MP多源/同口径性能、最终同源回归ZIP/Setup。任务书完成条件尚未满足，不能宣布完整交付。

---

### 2026-10-27 00:23 主体识别、美颜界面与边缘像素修复

持续执行完整迁移，尚未完成，不能阶段结束交付。实现工作区 E:/Compositor-qt，codex/qt-native-migration，HEAD 323a21f12c6d9ed63aed98323742ff3f0b857bff；.gitignore 修改及整个 windows-qt 未跟踪，禁止 clean/reset/自动提交推送。原工作区和固定快照标签已重新核对；旧回退 verification.json passed（818源、27838补充、4发行），未修改正式安装或用户项目。
新增 domain/ai-commands、ui/ai-dialog：真实 QProcess 模型→原生主体预览→可编辑蒙版或选区，羽化/边缘/已有蒙版相交，后台预算/取消/revision守卫；W 对象框选接同一管线并传模型 region。新增 ui/beauty-dialog：检测多人、逐人计算真实 blend/repair、5参数、逐脸启停、局部框选；滤镜栈原生入口接入子对话框，保存重开仍可编辑，原像素身份保持。schema 补美颜32脸/参数/区域/缓存尺寸及总量限制。所有 AI 脚本随原生exe部署到 ai/，外置现有runtime/models只读复用，cache隔离。
Release validation/20261027-000858 Core235/GUI40通过。真实 Windows validation/ai-gui-20261027-001131 实际双人识别/计算、独立参数、保存重开、子和父取消，以及主体蒙版/选区/取消通过；两张截图已实际检查。新增局部框选交互测试及修复 Esc/失焦/捕获丢失/窗口失活取消拖动；ai-gui-20261027-001913 的3个业务测试及init/cleanup全部通过，局部范围/启停/0.5滤镜强度保存重开通过。
新增 freeze-subject-oracles.cjs 从旧 cutout.js 提取实际 refined 函数（只替换外围会话/UI/预算依赖），冻结 subject-oracles.json 共56组：72与530宽、边缘-20/-4/-1/0/1/4/20、羽化0/.5/2/7，不含现有蒙版相交。首次002051失败48组，发现扩大tile缓冲时未裁切原图边界，羽化混入原边界外数据；Qt平移采样也异于旧Canvas。修复为原边界裁切和旧4bit双线性灰度偏移；原固定RGBA<=2容差未放宽，002205 Core291/GUI40通过（XML确认），含跨512页参考。失败日志及差异图保留。
新增 scripts/verify-ai-gui.py 可复现真实Windows专用AI验证并记录exeSHA/用例/退出码。ai-gui-20261027-002308 已全部通过（脚本summary passed、exit0），新增实际对象框选自动推理与主体选区成功。此前002205后只修改采样方向容器避免逐像素heap分配，并新增对象GUI路径，Release build subject-object-build.log通过。
下一步：确认对象GUI，更新源码外部备份；补当前Debug/GPU与AI NPU回退。仍未完成：AI准备/安装入口、所有边缘/相交/仿射语义资源边界；形状/渐变全部细节、复杂样式/PSD/96MP多源与长期性能、完整F01–F17矩阵、最终同源回归和ZIP/Setup。当前无外部阻碍，不应请求逐阶段继续。旧条目是历史状态，诸如“尚无AI业务/UI”已被本条取代。

---


### 2026-10-26 23:53 AI真实模型与可编辑美颜像素

持续执行完整迁移，未完成。最新Release validation/20261026-235108通过Core235/GUI40（XML）。AI新增src/platform/ai-process：QProcess JSON stdin/行式progress/result/error，输入输出192MiB限额、错误尾64KiB、30min超时、cancel只kill自建进程、环境不写pycache；现支持status/infer/beautyStatus/beautyAnalyze/beautyInfer，install尚未迁移。ai/segment.py与beauty.py从旧源码复制，仅增加job.cacheRoot私有编译缓存，migration-source.json记原SHA；不修改原scripts/模型/profile。CMake ai_fixture与scripts/verify-ai.py已加入，原生桥实际本机CPU模型验证目录validation/ai-20261026-234510：status、beautyStatus、u2netp分割、真实portrait人脸检测、完整beautyInfer都passed。使用旧validation/beauty/portrait.jpg（SHA a52922661766a222cff5529c397d96b89277d6ee2b9dce4c2d7ca3505ff692db），模型u2netp先SHA校验不偷偷下载；cache私有验证目录。测试运行session1623已结束但未poll；日志passed。
render/beauty.cpp新增真实blend/repair可编辑参数合成，alpha不变，auto/local/disabled/zero；512缓存→rect用原Canvas4bit bilinear，validate缓存大小，decode<=4MP，暂每tile重解码未优化cache。filterImage新增可选origin，filteredRegion传入expanded.topLeft修正局部人脸坐标。原beauty throw已替换，但UI editFilters仍拒绝添加beauty，菜单仍排除，尚未接UI。schema只粗验faces，完整beauty-model validateBeauty未迁移。
旧beauty-model实际4组真实缓存冻结beauty-oracles.json +scripts/freeze-beauty-oracles.cjs；初始234815失败auto13，发现portrait输入PNG有ICC（532B），旧Canvas转sRGB后才算beauty；Qt独立color转换235022残差2。新beauty-input-oracle.json由原Canvas实际生成输入像素（独立脚本freeze-beauty-input-oracle），原冻结输出保持；同一输入下RGBA max1（原容差不变）、alpha字节精确、分块局部与整图精确在235108全过。不要把色彩路径分离测试称原ICC照片全链路已验。
下一条实际工作：接原生AI移除背景/主体选区/对象框选对话框与受管job、应用蒙版/selection单事务/取消/晚结果保护；随后完整多脸beauty UI/stack重开/局部repair/原图不改。旧cutout.js全文已读；输入原raster canvas无filters，模型可NPU回退CPU，region对象框，refined8方向lighten/darken边缘±20、feather0..20、combine已有mask，输出linkedmask按layer仿射/default0/density1/feather0或putSelection。不应静默降采样输入，旧segment限64MP/128MiB。需代码运行路径部署ai脚本到bin/ai，当前ai_fixture显式脚本路径，正式程序路径尚未部署。
真实环境已有本地AI_RUNTIME默认LOCALAPPDATA/CompositorZH/AI/runtime/python.exe与完整models，勿重复安装或假称缺模型。其它原任务所有剩余范围继续：shape/gradient全部细节、复杂效果/PSD/大图性能、最终同源验证与ZIP/Setup，未提交推送安装。最新备份native-progress-20261026-234246 173files SHA f2f6d3bca4bb8aa46b7fbb603f5c9a83a8964a3395b6859d5b5ef3ce85ccb453早于AI，下次稳定后更新。

---

### 2026-10-26 23:42 渐变画布与旧像素对照

持续完整迁移，未完成，不停在本阶段。Release validation/20261026-234028通过Core234/GUI40；233438画布渐变、233556默认值通过。新增ui/gradient-view：G工具，创建可编辑fill层/parent定位，起终点与线段平移，Shift15度，原快照preview/单history/Esc，选区新层后台加蒙版，mask渐变后台分页/revision/取消。工具栏五类型/三预设/新建/编辑，gradientDefaults+opacity私有settings，currentGradientOpacity避免改类型重置现有alpha。填充对话框新增30ms本地预览，不是文档画布实时preview；旧全文档livepreview/色标拖动/快捷键/默认值跨文档完整验证仍缺。
40组旧gradient-model实际Electron渲染冻结fill-oracles.json。初始233718失败线性透明色标误差19，改Qt QGradient ComponentInterpolation后线性/径向通过。233752/233821失败为旧procedural Canvas no-repeat仿射贴图边缘10像素全透明。另冻fill-source-oracles.json捕获旧canvasGradient内部生成的实际位图：40组最终png与原冻结逐字相同；12组变换procedural恰好仅x=0,y=5..14丢失10像素。核心测试逐像素验证旧final与旧generated差异位置/透明值/数量，再以原max2 premultiplied容差对照generated（native无缺口）。未重写参考/放宽数值容差，但这是明确的旧版输出视觉差异：原生不复制旧边缘缺口，不能宣称40组最终画面全像素零差；失败证据与截图都保留。
最新Debug232903 Core233/GUI39通过、真实Windows native-fill-20261026-232802 GUI39通过且native-fill-dialog.png已实际查看、GPU gpu-20261026-233003 100/150通过：均早于gradient-view和插值修复，最终需重验。最新源码备份native-progress-20261026-232902 168文件SHA af918df9ce2be37a5f7374b2d4667b512aa3f60d1ddc07d16941f4a442f7f067，同样早于gradient-view。当前无活动构建；GPU会话55901已工具进程结束但尚未poll返回，日志passed。
下一块AI已定向读旧AiService.cs、segment.py、beauty.py；本机实际AI_ROOT默认C:/Users/17188/AppData/Local/CompositorZH/AI存在runtime、u2net/u2netp、beauty-v1、portrait，不得称模型缺失或重装。尚未实际status/推理。原AI接口JSON stdin / newline progress,result,error，Python/OpenVINO；segment任务status/infer(64MP输入上限、region)，beautyStatus/beautyAnalyze/beautyInfer(4MP区域)。准备实现原生QProcess受管任务/私有cache/真实模型验证和编辑事务，模型可读复用、不要改旧源码或正式profile。原生尚无AI业务代码。
仍须：渐变/shape更多交互与复杂像素、完整F01-F17、AI/UI/真模型、高级PSD和styles边界/96MP多源性能、最终同源全测ZIP+Setup。所有native未跟踪，不提交推送正式安装。

---

### 2026-10-26 23:29 曲线输入、选区复制和填充对话框

继续完整迁移，未完成，用户未要求暂停。最新Release validation/20261026-232730全部通过；Core233/GUI39（含init/cleanup，具体以XML为准）。之前232250曲线输入修复、232408选区复制通过。231529失败已保留：全局Backspace动作抢先结束曲线草稿，现clearSelection在曲线工具转deleteCurvePoints，草稿撤点，不提交新层；原失败回归与新增坐标/定距/Ctrl吸附旁路/切换工具完成/撤点均过。曲线snapping/reference/distance已存私有settings。
新增pixelCommand copySelection：按旧selection-copy.js只渲染当前非组非调整图层raw+filters+mask（不烘焙styles/fillOpacity），裁切selection与画布交集，512分页，保留opacity/blend/styles/fillOpacity/parent，空像素拒绝、取消/修订守卫。CtrlJ有选区走后台复制并选中新层/清选区/图像目标，无选区仍普通复制。GUI裁切/透明度/原页COW/undo/空像素不修改通过；完整旧复杂像素对照仍缺。
新增ui/fill-dialog：纯Qt代码，滚动表单/固定确认取消，五渐变类型、2–32色标（位置/颜色/alpha，稳定排序）、reverse/useOpacity、起终点、整体opacity、内置/PNG图片图案（导入先检查<=512）、缩放/偏移。LayerInspector独立fill及shape.paint入口，局部草稿preview、不修改Document直到确认，revision/transaction守卫、嵌套QColorDialog取消保留。GUI三色标/diamond/reverse/取消/单次undo通过。补solid/pattern时移除gradient避免schema冲突，shape.paint同步shape.fill。仍缺画布渐变工具/蒙版渐变、实时色标拖动/预设/默认值、完整嵌套取消/图案像素对照等，不算F09完整。
真实Windows全GUI正在native-fill时间目录，会话39826，先查退出再启动其它GUI；截图native-fill-dialog.png待查看。当前工具链既有无需安装；所有native源码未跟踪，禁止clean/reset，无提交推送/正式安装。
接下来：核验真实Windows结果/截图、Debug/GPU和源码备份；继续gradient-tool.js对应画布控制点/15度Shift/平移/selection蒙版/蒙版绘制。旧gradient-tool.js和gradient-model.mjs已定向读取，native paintFill已有五类型。之后仍须完成AI真实接口/模型、复杂样式/PSD、全部矩阵、96MP多源与性能、最终ZIP/Setup，不允许阶段停止。

---
# 原生迁移执行记录

2026-10-26，Asia/Shanghai。状态：执行中，未完整交付。

- 工作区 E:\Compositor-qt；分支 codex/qt-native-migration；基线 323a21f12c6d9ed63aed98323742ff3f0b857bff。没有提交或推送迁移改动。
- 原 E:\Compositor 工作区只读；固定标签、仓库外备份恢复报告核对成功。
- 工具链：Qt 6.11.3 官方最小 SDK（私有 .tools，已校验）；CMake 4.4.3；MSVC 19.51.36260 / SDK 10.0.26100。Release 构建与当前模型/UI测试通过。
- 范围清点：75 个菜单命令、140 个控件入口；参数冻结为 12 滤镜、16 调整、10 样式数据。矩阵仍逐项待完整实现/验证。
- 已实现：文档/事务/保存 token/内容身份；512 页 COW、驻留预算与磁盘分页；原生 QWidget 画布、基础多文档、图层、绘画/擦除/选区和文本；原生 v16/v15 存储及旧版导入；PNG 流式写入；基础形状与曲线；滤镜/调整和参数 UI。
- 当前验证：9 个初始核心行为、3 个 GUI 行为；新增 27 组旧滤镜/调整像素对照、16 组曲线几何及跨 512 页滤镜接缝/全局坐标。测试数字按 XML 原始用例和数据子项区分，不代表全部能力。
- 独立进程兼容：v1–v15 → 原生 v16 → 原生 v15，30 次原生进程；未改旧版 Node/pngjs 独立读取、参数及非纯色 RGBA/蒙版校验通过。证据 validation/compat-20261026-131401。
- 已修复：编译限定名、验证脚本输出参数、Gaussian 多轮在全幅边缘与瓦片边缘的 clamping 差异。失败日志均保留，未放宽已冻结参考容差。
- 最新有效构建/测试：validation/20261026-132437；源码清单与 core.xml/gui.xml 保存于该目录。这里只覆盖当前用例，不是完整回归。
- 仍未完成：完整 schema、各类图层/蒙版/混合/效果与全 UI；GPU/ICC；PSD；后台调度/恢复；AI/MCP；96MP 与性能；最终 ZIP/Setup/隔离包验收。不能宣称完整迁移。
- 下一步：补原生后台任务与双代恢复，补参数对话框 GUI 确认/取消验证，然后继续所有未迁移入口。
- 当前无已知外部阻碍。尚未安装到正式目录或改用户项目/配置；没有持续运行的测试进程。

继续命令：powershell -NoProfile -ExecutionPolicy Bypass -File windows-qt/scripts/validate.ps1
不要重跑 freeze-render-oracles.cjs 覆盖参考；它会拒绝覆写。不要重装旧 npm 依赖。

## 后续进展（持续执行中）

- 20261026-133036：真实子进程异常退出后的双代恢复、损坏回退、领取防重、活跃锁、epoch拒绝通过。修复了 Windows 临时文件句柄导致原子替换失败；不使用占用目标的 QTemporaryFile 路径，改用私有 staging 目录。
- 后台调度接入保存/导出/检查点：2 并发、16 任务、512MiB 声明预留，独立取消和完成回调错误处理。预算不是 OS 工作集上限。同步预览和部分导入仍待进一步后台化。
- 20261026-134622：22 个独立旧 Canvas 合成参考通过，含9混合、剪贴链、组穿透/隔离、蒙版浓度、颜色叠加/填充透明度及5个无CSS模糊的样式。完整10样式、CSS模糊与分块样式边界仍未验证。
- 20261026-135339：真实原生进程 + 原 Node MCP companion + SDK stdio client 验证9工具和guide；ACL/token 默认opt-in、批量回滚、重复operationId、冲突/过期revision/非活动文档保护通过。证据 automation-20261026-135339。尚需补完整安全边界和GUI/忙碌测试。
- 20261026-135837：真实12000x8000 RGB24噪声保存/关闭源/重开/全图导出，全部RGBA哈希一致，旧Node容器与pngjs独立解码通过。原生峰值1373179904字节；保存5127ms、重开含hash14878ms、导出3099ms；这是单轮容量验证，不是旧新版性能结论。此轮PNG为未压缩stream；随后编码器已改，需重跑。
- 新依赖：LittleCMS 2.19.1（MIT）、zlib 1.3.2（Zlib），官方源码归档和SHA256已核验，仅私有.tools源码构建静态库。锁文件 third_party/native-source-lock.json。
- 原生CMYK采用LittleCMS，RGBA8 sRGB代理合成后执行sRGB→CMYK→sRGB，relative colorimetric + BPC，owner快照共享转换且线程锁串行。729个旧WASM颜色样本通过；ICC原件仅从旧证据读取，不随产品重分发。
- PNG现使用原生zlib流式压缩，内存保持行/64KiB块；支持0–9级压缩。项目资产默认1级；GUI导出默认6级。
- 最新有效完整当前测试 validation/20261026-140914：core.xml 40、gui.xml 7，包含init/cleanup和数据行；0失败/0跳过。原生Release可构建，不代表17个功能域齐全。
- 没有使用Krita、MolecularMatters PSD SDK或simdjson代码。PSD SDK读写字段不足，尚未选择它作为底座；需要按现有MIT PSD适配和Adobe规范实现完整原生支持。外部研究仅作依据，没有交付功能可计通过。
- 当前没有活动测试进程。下一步先重跑修改编码器后的96MP验证；继续完成未迁移UI、PSD、GPU、AI和发行，不能停止在当前中间成果。

## 2026-10-26 15:00 继续状态

- 保存输出路径使用共享 WriteTicket。新请求使旧请求失效，原子提交阶段也检查序号；项目保存、图像导出和PSD导出共用同一路径保护。同一文档保存任务完成前拒绝重复保存，历史内容身份仍决定 dirty。
- 新增原生PSD模块：严格大端分段读写、PackBits、原生zlib ZIP/逐行预测，图层/组/蒙版/剪贴/Unicode名、RGB和ICC CMYK输入、RGB输出、dpi/参考线/ICC、文本EngineData、填充、16调整及常用FX映射。通道采用临时文件和64行条带，未引入Node主程序后端。
- UI文件菜单接入后台打开/导出PSD；导入PSD为无保存路径的脏文档；不覆盖PSD源。外观转换先显示说明和文件内合成/原生合成双预览，导出转换提前提示。
- 独立证据psd-20261026-145830：28组双向对照通过，包括RGB raw/RLE/ZIP/预测、3个ICC CMYK编码、16调整、中文单样式/混排降级、偏移蒙版/组/剪贴及常用FX。原Node ag-psd/PSD适配和pngjs只在测试进程运行，所有输入哈希保持。按像素、属性、图层树及合成premult误差逐项校验。
- validation/20261026-150016 当前核心42/UI8，包含init/cleanup、数据行；0失败。新增PSD原子失败/过期请求/损坏头和真实后台打开保护测试。随后又加强了合成区截断校验和ZIP合成读取，需再次验证。
- PSD仍需补：原始复杂FX全部保真（轮廓/图案/多项/高级字段）、所有历史PSD夹具、复杂文字缓存首次编辑/移动、形状和滤镜边界、更多错误注入与96MP交换。现有28组不是完整PSD支持验收。
- 已通过后续容量证据capacity-20261026-141537（native zlib压缩）：全96MP保存/重开/导出及独立RGBA哈希通过，峰值1321033728字节；保存11199ms/重开含hash15550ms/导出12647ms。单次容量数据，不作性能改善结论。
- 属性面板和10样式对话框已经扩展；全界面仍有大量入口待做。GPU、AI推理、布局/预设/系统、选择/变换/图层工具完整度、同口径性能及最终ZIP/Setup均未完成。
- 最新MCP与兼容复测分别automation-20261026-142758、compat-20261026-142759；后续PSD与写入票据改动后还需针对性复测。
- 继续：先运行validate.ps1及verify-psd.py验证最新合成区改动；再补PSD剩余语义和现有笔触parity/UI。不要重装SDK、重写冻结参考、提交/推送或安装。无外部阻碍。

## 2026-10-26 15:52 继续状态

- 新增独立Canvas blur（整数三窗卷积、premultiplied、透明扩展），匹配冻结旧CPU路径。14个sigma用例通过。原有普通高斯滤镜未更换，仍按27旧滤镜参考校验。
- 另冻结32组CSS样式/蒙版羽化参考：4个模糊样式×3半径×2角度 + 8羽化/defaultColor用例。全部通过原maxAlpha1/premult2，未放宽容差。修复Qt drawImage对小数平移取整的差异，采用显式双线性alpha采样。
- 新BrushStroke用分页覆盖层和COW基线整笔应用一次opacity；选择约束用变换路径，不再分配全尺寸选择图；蒙版橡皮为白色source-over，灰色用Rec709权重；大小1–500。测试跨512页、重复回画、遮罩、96MP小选区驻留预算通过。完整旧笔触抗锯齿逐像素参考仍待冻结/验证，不能计全通过。
- Qt画笔面板提供代码绘制硬/软圆预览、搜索、大小、不透明度，工具设置随文档同步。恢复旧20px/100%硬度默认值。未进行画笔升级/Krita移植。
- 异步保存后自动关页；失败保留文档/dirty，保存中再编辑仍开页。GUI成功和故障目标测试通过。状态尺寸另置永久标签，错误消息不再被普通刷新立即覆盖。
- Snapshot新增仅运行期selectedLayers，随事务/历史恢复，不写文件；Document显示名称也改为session字段，MCP新建不再添加新持久字段。
- domain/layer-commands：多选相邻分组、严格解组、带子树复制/COW、子树删除、上下排序、剪贴、重设父组和拖放排序。循环/锁定/深度/原子回滚与选择恢复测试通过；Qt extended selection/拖放已接入，实际鼠标拖放复杂组合仍待验。
- 文字改为按旧token/字符断行规则、fontSize行高、独立段落、首行/左右缩进、段前后、编号/项目符号、方向、7种对齐、手动装饰线；属性面板接入列表/方向。平台字形/分数字号等完整视觉对照仍待补。
- clearTextCache共享于属性/MCP/画布编辑；保留非轴对齐PSD的仿射基线，撤销还原像素缓存。PSD导出缓存原字号/矩阵修复，避免缩放重复；复杂段落按旧范围降级独立图层并提前说明。
- Canvas支持T点击编辑已有文字、拖出段落文字、完成/取消按钮、IME预编辑不提交、正式commit后更新、撤销/取消。Qt事件注入已验；真实Windows中文输入法候选窗/组合键及带旋转的输入框显示仍待现场验证，当前输入框按轴对齐外包框显示。
- 20261026-155230：Core90/GUI13（含init/cleanup和数据行），0失败/跳过。界面截图已加载本机中文字体，修复此前offscreen方框字；截图验证属性面板实际可见。离屏测试用字体来自Windows原目录，未复制/分发系统字体。
- 最近独立全链路：psd-20261026-155106（28组）、automation-20261026-155106（9工具真实进程）、compat-20261026-155106（15旧版本）均通过。之后PSD脚本新增uniform/affine字号与矩阵检查，需运行到30组验证。
- 后续：补公共仿射操作及链接蒙版/多选组变换，再继续选择/裁剪尺寸/形状钢笔/全填充等。PSD复杂FX/边界、GPU、AI、全部UI、性能和最终发行仍未完成。无外部阻碍，不停在这里交付。

## 用户要求暂停：2026-10-26 16:16

- 原话：“先停一下，记录一下进度。我的额度没了。”已停止实现和测试，仅写入交接记录。
- 完整、最新继续入口：RESUME_NATIVE_MIGRATION.md。恢复前必须读取，勿依据旧追加段落认为GPU已完成。
- 最近完整检查20261026-155744：Core91/UI13通过。其后GPU代码有改动，完整检查尚未覆盖。
- PSD30组psd-20261026-155438通过。Git仍在323a21f，没有新增提交/推送；旧工作树和正式安装保留。
- GPU模块已编译，硬件上下文已核对，但尚未接画布；最新gpu-20261026-161547的12层premult最大误差10（标准2），passed=false。9种2层用例通过，不能替代12层失败。
- 所有本轮测试/构建进程已退出；没有正在运行的待续任务。不安装、不打包为最终版、不继续功能开发，等待用户恢复。

## 2026-10-26 恢复执行

- 用户明确恢复，核对AGENTS/任务书/续接记录/回退材料，分支HEAD未变，未提交源码保留，旧27项tracked修改仍在。
- GPU逐层诊断定位到opacity截断与byteDivide/soft-light中间量化：修复后gpu-20261026-175041在9种2层和12层独立随机源逐层比较alpha及premult最大均0（固定标准仍1/2），缓存COW/clear通过。
- 旧失败gpu-20261026-161547及恢复后失败174829/174857/174943保留。
- 正在接入真实QOpenGLWidget画布；仅已验证整数平移/1:1平面像素走GPU合成，其余保留CPU编辑与原生显示。尚未验证该接入，不计完成。

## 2026-10-26 18:23 原生GPU显示与选择工具

- 已接入QOpenGLWidget画布，主程序没有GPU读回显示链路。仅DPR=1、zoom=1、整数平移、平面像素/缓存文字且无蒙版/滤镜/样式的已验证场景走GPU合成；其他场景完整保留CPU合成，再由原生窗口显示。实际像素按钮对齐画布原点到整数像素。
- GPU采用字节边界量化：opacity向256刻度截断，再映射coverage；普通混合和artistic覆盖分开，中间soft-light整数边界及互补alpha与CPU一致。没有放宽alpha1/premult2标准。
- 最新完整GPU专项 `validation/gpu-20261026-181945`：9个双层、9个20层（任意alpha、不同opacity/负偏移）、12层逐层比较通过；12层alpha和premult最大0。oversize帧拒绝、缓存COW、重复上传、clear计数通过。
- 同专项真实Windows原生窗口：CPU/GPU全画面比较、像素修改、旋转和缩放回退、隐藏恢复、reparent引发上下文重建、多个窗口及反复关闭，计入GPU资源归零。100%实际GPU、150%用CPU回退，截图RGB最大0。150%是Qt缩放模拟，不冒充实体混合DPI多屏。
- 混合QPainter的首次父级grab会重复叠加，这是截图重定向产生的伪差异；使用QOpenGLWidget.grabFramebuffer验证真实帧。边框以及背景/覆盖控件改为按设备DPI在CPU视口图像绘制，避免Qt的GL与raster边界采样不一致。没有绕过核心内容的GPU合成。所有失败目录保留。
- 新增raster/selection：矩形和其布尔组合保持向量，采样alpha使用分页COW，阈值128路径和真正边缘轮廓。BrushStroke按每个受影响页建立选择约束，不分配整幅96MP选区位图。
- 魔棒/快速选择有真实原生工具入口、容差/连续/全部图层取样/大小/4种组合/停止按钮；后台Scheduler执行，revision/serial/QPointer拒绝迟到、取消、关闭后结果。M矩形支持Shift添加/Alt减去；Ctrl+A/D入口；选择状态不产生编辑历史。
- 冻结旧selection-model.mjs独立参考：20个色彩选择精确mask、4种灰度组合均通过。96MP矩形减去小孔不分配mask页，画笔遵守孔边界。新增GUI验证实际控件、非连续/连续、快速选择、矩形组合、取消后全选和并发编辑保护。
- 最新Release回归 `validation/20261026-181819`：Core92/GUI14（含init/cleanup/数据行），0失败/跳过；之后仅将捕获的diameter变量重命名，GPU专项源清单涵盖该改动。最新Debug回归 `validation/20261026-182022`：Core92/GUI14，0失败/跳过。真实Windows完整GUI14也在 `validation/native-gui-20261026-182230` 通过，系统IME候选窗仍未做真实人工键盘验证。
- 选择仍未完成：AI主体/对象选择、剪贴板、填充/清除与蒙版完整集成；>1024快速选择缩小/上采样的旧Canvas独立像素对照未做。采样前对原始最大源和工作区保守准入，超出512MiB声明预算会明确拒绝，不声称可处理任意96MP魔棒；原生CPU按原始可见范围抓取源导致大图快速选择过于保守，需继续改为分块采样后补容量证据。
- 新命令：`python windows-qt/scripts/verify-gpu.py [Release|Debug]`。真实GUI串行，100%/150%各独立进程；失败返回非零，证据含EXE哈希和源清单。
- 完整迁移尚未完成：其余任务书范围全部保留，不提交/推送，不安装，不覆盖用户项目。

## 2026-10-26 18:58 选择大图与像素/蒙版命令

- 原始无滤镜、轴对齐像素层改为逐512页、带采样足迹halo绘制；内部裁剪关闭AA以避免接缝覆盖重复，保留旧source区域边缘。旋转/倾斜/过滤输入仍沿用旧CPU区域路径，有界采样尚未覆盖所有仿射与效果。
- 新增12组采样比较（6缩放×2角度）。最初“全源Qt参考”在裁出的viewport边缘与此前原生crop2语义不同，改为逐字保留原有source裁剪计算的Qt参考；未放宽alpha1/RGB2。旋转瓦片出现56误差，未启用，保留原路径。所有失败记录在tiled-sampling-validation/sampling各目录。
- 快速选择上采样独立冻结旧Electron CPU Canvas，5个普通case加1024→12000边界case。发现恰好落在像素边界时旧Canvas取前一像素，已用整数公式((2*x+1)*src-1)/(2*dst)实现，6组alpha精确通过，不采用浮点epsilon猜测。
- 新增sampling-capacity-fixture及verify-sampling-capacity.py。`validation/sampling-capacity-20261026-183933`通过：真实12000×8000独立RGB24噪声，与141537旧容量RGBA哈希完全相同；32MiB页预算、Qt前一路径整图独立参考、pngjs与未改旧colorSelection精确mask/上采样边界均验证。采样alpha差1/premult差0.9687；瓦片夹具进程峰值55533568B，整图参考进程782479360B，sample3683ms/selection811ms。单次专项，不是整个程序或旧新性能报告。
- 选择准入不再为已验证轴对齐无滤镜源预留整图RGBA副本，96MP快速选择可走分页采样。旋转/过滤/大蒙版的保守预算仍保留，需后续继续完成。
- `domain/pixel-commands`已实现填充/清除、添加显示/隐藏蒙版、启停/链接/反相/删除/扩展/应用蒙版。保持旧像素清除忽略画笔opacity、蒙版清除按opacity涂黑、灰度Rec709、选区裁剪及扩展保留图像；新蒙版为文档坐标而非错误复用图层尺寸/变换。
- `raster/paint-result`恢复绘画未改变的原始straight RGBA字节，避免低alpha与透明隐藏颜色在PM转换时被选区外改坏；BrushStroke和填充共用。新增逐像素保护、mask应用/扩展外观、取消保留输入和偏移扩展测试。
- MainWindow真实菜单接后台像素命令；同文档重入拒绝，取消/revision/事务/关闭守卫，提交保留期间更改的图层选择，不改用户项目或自动保存。新增UI填充→切层→完成、undo/redo、mask清除/应用、取消不变。
- 修复Qt QJsonValueRef链式赋值：插入排序键会使右侧ref索引失效，导致flip字段变null。改为独立逐键赋原始bool/number；未弱化schema。
- 修复Scheduler计算已完成但结果尚未投递时的取消窗口，完成回调再核对取消标记。独立核心用例确认future finished且尚未processEvents后cancel仍丢弃结果。
- 最新Release完整回归 `validation/20261026-185353`：Core96/GUI15（含init/cleanup/数据行），0失败/跳过。最新GPU Release `gpu-20261026-184109`，PSD30组 `psd-20261026-184120`，Debug Core94/UI14 `20261026-184241`及GPU Debug `gpu-20261026-184310`均通过；最后这些发生在pixel命令/Scheduler修复之前，不能称覆盖最新修改。最新真实Windows完整GUI仍182230的14条，新增pixel GUI尚仅offscreen。
- 蒙版样式应用为保留正确全局渐变等语义，样式启用时使用当前完整CPU图层表面；大样式工作区受准入限制。非样式应用按页+羽化halo处理。完整F10全局边界/大图样式仍须修复和验证，不能算全迁移完成。
- 下一项：剪贴板与系统图片导入/拖入、裁剪/画布大小/图像大小/画板，以及其余形状/钢笔/填充/合并、AI/PSD高级/性能/发行。全部原任务书范围保留。没有提交、推送或安装。当前没有需要续等的本轮进程。

## 2026-10-26 19:10 裁剪/画布大小

- 新增domain/document-geometry：画布大小9锚点、裁剪坐标平移，所有源像素/蒙版COW身份原样保留；同时平移guides和ruler.origin；支持锁定内容的全局坐标变更。负半值按原Math.round向上取整，未用Qt负半值规则。
- 原生C裁剪工具拖动/Enter完成/Esc取消、菜单裁剪到选区；M矩形改为原floor/ceil边界，不再有QRect端点包含引入的多1像素。
- 画布大小原生对话框支持px/in/cm/mm/pt，以当前ppi实际转换，6位显示精度和canonical像素保持单位切换不漂移；9位置锚点，确认/取消真实历史；画布外源像素保留。
- Release完整validation/20261026-190531：Core97/UI16，0失败/跳过。包括物理单位输入/取消/裁剪/撤销及源identity不变、奇数中心锚点和guide/ruler位移。
- 下一项正准备系统图像/剪贴板导入与共享重采样，原UIimportImage仍是同步QImage(path)且未做旧版fit/parent居中，不得称F16完成。clipboard尚未实现。图片大小及画板/标尺/吸附仍缺。


## 2026-10-26 20:21 原生重采样、导入剪贴板和图像大小

- raster/resample 使用分页私有PM金字塔和16页采样缓存；最近邻整数边界、双线性4位fraction乘积截断、高质量严格双轴放大Mitchell，否则旧几何平均mipmap/trilinear。float inverse emulates Chromium legacy scale。45个旧Electron44.7/Chromium152普通/非均匀/窄尺寸Canvas冻结参考均通过alpha1/PM2原容差；未放宽或重写参考。旧Skia/Chromium官方源码只保存于validation研究，不引入依赖或复制实现。
- 高质量算法定位经过原始失败：最大轴mipmap选择9个非均匀case不符，Chromium SkUserConfig实际定义SK_SUPPORT_LEGACY_ANISOTROPIC_MIPMAP_SCALE，按geometric mean改正；精确数学坐标在1×63 float边界不符，改为旧float矩阵逆坐标。所有失败日志保留。尚未验证96MP完整重采样容量与所有分页Canvas边缘。
- interop/image-import：QImageReader元数据准入、EXIF autoTransform、有效嵌入色空间转sRGB、拥有RGBA后按旧fit逻辑实际重采样/居中；当前组/父级/最近祖先画板区域保留，多源一次原子结果，坏第二项/取消不改输入。输入尺寸/数量1–200、16K界限、解码工作预算检查。QImageReader全局allocationLimit统一1100MiB，调度默认声明512MiB上限。
- 实际UI批量文件导入/文件拖入走后台；图片系统剪贴板用QApplication.clipboard，测试注入私有读写器避免改用户剪贴板。复制合并按选区ROI/灰度mask/ppi/sRGB，立即粘贴等待对应复制快照；重复粘贴串行队列，最多16项/128MiB独立缓冲，出错/取消/revision/关闭守卫。复杂样式复制仍保留整表面以维持当前全局语义，大容量可能明确预算拒绝，不能算F10完成。
- GUI已验copyROI孔洞/ppi、copy→立即paste、连续两次paste、剪贴板写故障、真实合成Qt文件drop、源PNG字节不变、undo。尚缺真实OS剪贴板跨程序/各格式ICC和EXIF独立fixture/96MPUI导入。
- 键盘补齐CtrlShiftV/C、有选区Delete清像素/无选区删图层、方向键1或Shift10和独立蒙版、画笔[]及中文【】动态步进、Space临时平移；拖动/修饰键/焦点丢失/自动重复保护。长按工具临时切换等仍缺。
- domain/image-resize 预检全部元数据后逐源COW重采样；按旧resizeImageProject保留图层/蒙版/文字缓存/形状/渐变/图案/样式/画板/guide/ruler缩放语义。4组冻结旧operations.js混合文档元数据（等比缩小/放大、非等比、仅DPI）数值1e-8和像素尺寸对照通过；失败/取消输入hash和identity不变。完整曲线缩放旧行为还须专项对照。
- 原生GeometryDialog与图像/画布入口共用，像素/英寸/厘米/毫米/点、ppi、比例联动、5预设、4采样方式、关闭采样改物理打印大小；预览由实际C++渲染背景任务输出。真实任务运行时禁编辑字段、保留取消，取消等worker结束后丢结果；出错留对话框，过期revision拒绝后可重新应用。不栅格化文档或丢图层。新增GUI核验预览、尺寸联动、DPI-only身份、取消无历史、过期拒绝重试、undo；查看native-image-size.png中文可读。
- 当前Release完整 validation/20261026-201959：Core145/GUI21，0失败/跳过（包括数据行及init/cleanup）。先前194634 Debug Core144/UI18发生在键盘和图像大小前，不能代表最新源。真实Windows全GUI/GPU/PSD/MCP专项待复验当前代码。
- 原工作树/正式安装/用户项目未改，没有提交推送。所有剩余任务保留，未完整交付。


## 2026-10-26 22:03 标尺吸附和画板

- domain/guides + Canvas原生绘制标尺/物理单位刻度、参考线、原点，鼠标从标尺拖入/移动/Shift10px/移出删除/双击删除/原点拖动和复位，Esc及失焦取消，同一事务历史，200条/±100000边界、锁定。右键单位和视图菜单真实生效。默认ruler只读时不修改文档。
- domain/snapping冻结原snap-model.mjs的126组结果，边缘/中心/等距/对齐优先/同值稳定排序/间距全部对照通过。Qt移动从原始位移按Math.round计算，6屏幕像素阈值，Ctrl绕过，粉色智能线和距离标签；Alt第一次移动才复制，原图层和像素COW保留，Esc完整撤销复制。普通/多选/整组/独立蒙版规划，锁定子树预拒绝。
- TiledImage.contentBounds：小源精确alpha边界在不可变Page上受mutex保护缓存，页面换出后缓存命中无磁盘读；>8Mpx按旧默认paged-canvas sparseBounds采用已分配512页边界（不是冒称精确alpha边界）。不在每个鼠标move重新扫描像素。旧显式legacyCanvas大源边界不同仍应在最终差异报告说明。
- Release20261026-202919：Core147/GUI23全过。GPU专项gpu-20261026-203107含真实Windows100%和150%全部通过，已包含标尺吸附，但早于画板新代码。
- domain/artboards：第一画板收纳根级图层，负坐标归一化整体移动像素/蒙版/guide/ruler，画板并集16K限制，复制相邻画板及完整子树COW、背景、改变尺寸保持内容世界位置、移动整组、单画板导出保留层/坐标与范围内guides。最后画板删除沿用既有空白层回退。创建/修改均由Document候选事务实现失败回滚。
- 独立旧版artboards.js真实setupArtboards fixture5组：首建负坐标、向左复制、尺寸调整、移动与单画板导出。首次about:blank无secure crypto.randomUUID失败，改隔离file URL页面后通过。第一次输出artboard-oracles.json的guides因JS引用别名被后续步骤修改，已判为无效、保留原件；新artboard-snapshot-oracles.json每步structuredClone，唯一用于对照，不改旧算法或覆写冻结文件。
- 原生画板工具Shift+V、8手柄/Shift比例/标题拖动/Alt复制/4向+新增或复制/空白区拖创建/标题双击改名；选项预设、宽高、交换、复制删除；属性X/Y移动完整子树，尺寸/透明/背景；画板间隙显示深色工作区。负坐标完成后视图反向平移保持内容屏幕位置。PNG/JPEG、PSD、工程独立导出入口新增。
- GUI验证真实创建、缩放、Esc、复制COW、透明背景、属性移动、删除/撤销。隔离QFileDialog实际导出PNG与ccompx，重开验证尺寸/像素和独立图层，源文档revision/path/dirty/identity不变。测试只在自身进程临时禁native file dialog，不读写用户项目。native-artboards.png已查看，稍后补事件循环让新属性面板完成布局再截图。
- 最新Release20261026-215951 Core148/GUI25全过。其后仅修正normalize触发与旧app.js一致：层命令仅duplicate/delete，普通移动仅实际移动画板/缩放画板，不因移动非画板内容重设手工画布大小。该修正正在artboard-scope-validation回归。Core/GUI计数含init/cleanup和参数行，不能当完整功能证明。
- 较早真实Windows GUI25尚未跑；现有native-gui-20261026-202202为21条（图像大小阶段）。Debug20261026-202126 Core145/GUI21早于guides/snapping/artboards。当前源须专项复验后写新证据，不能沿用旧报告。
- 下一模块已定向读旧shapes.js和transform-controls.js：变换需8仿射手柄/旋转/Shift等比15°/Alt中心/多选与组蒙版/独立蒙版/取消，复用affine及contentBounds；形状5绘制/圆角手柄/无填充描边/曲线节点等仍缺。不重复整仓研究。
- 其他完整范围见任务书和矩阵，未缩减、未完成发行。没有提交、推送或安装。


### 2026-10-26 22:09 同源复验补充

Release220223、Debug220520 Core148/GUI25均0失败/跳过；native-gui-20261026-220426真实Windows GUI25通过。GPU E:\Compositor-qt\windows-qt\validation\gpu-20261026-220436 100%/150%通过。最后源归一化范围修正已覆盖。当前无待等待测试进程；继续变换/形状等完整任务。


## 2026-10-26 22:25 自由变换与继续执行

用户再次明确继续完整迁移；阶段结束必须继续实施，不能以进度汇报终止。原分支、回退快照与未提交源码已核对，仍不提交、推送、正式安装。
自由变换 domain/free-transform 的75组旧实际transform-controls参考全部通过，覆盖单层/独立及链接蒙版/形状/组、缩放/旋转/修饰键；像素COW保留。Canvas新transform-view绘制8仿射手柄、旋转柄及外角命中，Alt中心/Shift等比和15度、原快照预览、一次历史、Esc/失焦取消、锁定保护。View显示开关和CtrlT已接。
Release validation/20261026-222430：Core223/GUI26全部通过，包含新增真实Qt合成手势。尚未覆盖本次变换的新Debug、WindowsGPU实际窗口、多选/蒙版全部GUI边界；75组核心对照不替代这些验证。
接续形状：新domain/shapes与ui/shape-view已经写入，五种拖动创建、父级/画板归属、圆角几何和手柄、三角形/多边形圆角渲染。旧shape-model30组几何参考已冻结。正在运行shape-geometry-ui-validation.log（首次构建），先等结果再改代码。形状蒙版绘制、完整工具默认值、独立圆角属性与多选、描边旧像素对照仍待补，不算F08完成。
最新仓库外稳定备份native-progress-20261026-220902（140文件），早于自由变换与形状，应在新模块稳定后补新源码备份。完整迁移、AI、复杂效果/PSD、大图性能及ZIP/Setup全部剩余范围保持。

### 2026-10-26 22:33 形状实现与稳定源码备份

Release validation/20261026-223112 Core225/GUI28全部通过；GPU真实Windows100%/150% validation/gpu-20261026-223154全部通过。Debug正在shapes-debug-validation.log（进程68302），不能并行启动真实GUI，先确认其退出。
新增domain/shapes：五形状默认值、绘制矩形与负斜率线、父组/画板定位与锁定、圆角顶点/方向/相邻边长度约束；30组冻结旧shape-model几何数值1e-8通过。原先多边形未绘制vertexRadii已修复，使用真实圆弧。
UI五工具拖动创建、预览、Esc取消；8变换柄和圆角手柄优先命中；圆角从原快照预览、单次历史。属性补无填充/无描边/独立及统一圆角、边数动态重建/尺寸缩小夹紧圆角。GUI28覆盖五种创建、撤销、取消、圆角拖动、独立多边形角及9边属性重建。
shapeMask后台路径已接，不新增图层；分页绘制保留原像素，遵守选区/灰度/opacity/蒙版变换与扩展、revision与cancel守卫。核心跨512边界/选区外/取消保留source已通过；实际mask GUI和旧Canvas抗锯齿像素对照仍待补。形状默认值持久化、多选属性/工具栏、完整描边像素参考、长按快捷键等仍未齐。
仓库外源码备份 E:/Compositor-backups/native-progress-20261026-223251：150文件，ZIP逐文件SHA校验passed；archive SHA256 acf51296424b15d730deaf1b009c80c764d8a25e06431f18760e502afc49f426。备份含自由变换和形状/蒙版当前代码，非发行包，无提交推送。
接下来继续钢笔曲线：旧pen.js/curve-model.mjs/curve-operations.js已定向读取。现有原生curveSegments支持控制/内插/周期/次数，16旧参考曾过；尚缺frameCurve、草稿创建、节点编辑、重建/连接UI。先补精确frameCurve与独立旧参考，再原生交互。全部原迁移剩余范围保留，不在这里停止或交付最终版。

### 2026-10-26 22:45 曲线创建、重建与连接

持续完整迁移，用户未要求暂停，阶段完成不得停止。新增curveSettings/validateCurve/frameCurve/curveAsBezier/rebuildCurve/connectCurves/curveDeviation；旧版curve-frame-oracles30组与curve-operation-oracles34组冻结后通过，点坐标/误差容差1e-8，frame输出完全相等。旧curve-model原件未修改。
ui/curve-view：控制点/内插点工具、离线草稿、Enter/右键完成、Backspace撤点、Esc取消、点击首点闭合；实际曲线/控制多边形/节点绘制；Shift选多节点、原快照拖动/单次历史、独立节点删除、端点延长、已有曲线开闭。shape工具和曲线创建共享drawingParent以保留画板/组归属。
ui/curve-operation-dialog：后台有界重建/连接预览，蓝色原曲线橙色候选，生成后Apply/Cancel，关闭取消任务、QPointer/revision/事务拒绝迟到、出错留对话框。连接限制同parent并拒绝蒙版/滤镜/效果/自身及后继剪贴链；目标先curveAsBezier再仿射映射，避免非均匀缩放改变内插参数。重建采样偏差按文档变换后计算。应用连接保留当前外观、删除目标，一次撤销可恢复两层。
最新Release validation/20261026-224330通过（Core227/GUI32预计，以XML实际计数为准）：含curve创建/节点/延长/取消、重建实际对话框预览应用undo、连接预览cancel/apply/undo、形状蒙版实际后台绘制选区保护undo。其后仅新增native-curves.png截图到GUI测试；Debug正在curves-debug-validation.log（会话50481），先等退出，勿与其它GUI并跑。最近成功Debug223217为形状阶段225/28；GPU223154也早于曲线，不当成曲线验证。
当前曲线仍缺：插点（内插模式依赖旧curveSegments参数元数据，原生只有Cubic）、框选、点坐标输入、点吸附/定距/参考曲线、完整默认值持久化、全部快捷键/草稿与保存关闭边界、连接多种仿射/父级故障GUI、真实Windows截图检查。尚不能标F08完成。shape多选属性/默认值/全描边旧像素对照也仍需补。
下一项先完成Debug与真实WindowsGUI/截图核对和当前源备份，再继续上述曲线缺项及图层合并栅格化等。已定向读旧operations.js rasterize和app.js入口，mergeLayers函数尚待读。全部原任务剩余范围（AI、复杂效果/高级PSD、96MP综合性能、最终ZIP/Setup等）保持，不提交推送安装。

### 2026-10-26 22:47 同源曲线复验

Release224330 Core227/GUI32通过（确定值）。之后仅补截图，Debug224416 Core227/GUI32通过，真实Windows Debug GUI32在native-gui-20261026-224545全部通过；native-curves.png已实际查看：曲线工具栏、内插曲线/节点、属性与图层面板可读完整，无截断。当前无活动本轮测试进程。GPU223154仍早于曲线，最终需新源重验。
接下来继续剩余功能。已读旧app.js mergeLayers完整逻辑与operations.js rasterize：mergeVisible保留隐藏后代；mergeDown仅相邻同parent/normal/无剪贴及后继clip；rasterize保留图层外观属性但只烘焙原始矢量内容，需要本地坐标与文字墨迹边界。未开始这些新代码。

### 2026-10-26 23:05 图层转换、首选项与新建文档

持续完整迁移，未完成；不在阶段结束停下，用户仍授权继续。最新Release validation/20261026-230328：Core232/GUI35全过（含初始化/数据行）。当前GPU复验preferences-new-document-gpu-validation.log正在运行，会话74418，必须先确认完成再启动其它GUI。最后Debug224416、真实WindowsGUI224545为曲线阶段，尚不覆盖后续合并/首选项/新建。
新增domain/layer-flatten：栅格化文本/形状/填充，仅烘焙raw局部内容，保留图层仿射/opacity/蒙版/样式，形状padding与旧operations15组元数据对照通过。mergeDown同parent/normal/无剪贴及后继clip，mergeVisible保留隐藏后代，锁定子树拒绝，取消输入不变；分页合成+mask羽化halo，有styles仍整表面保全局语义并保守准入，不冒称96MP复杂样式可用。菜单走现有后台pixelJobs事务/revision/关闭守卫；合并结果activeId不再被已删除旧id覆盖。核心像素一致/隐藏COW/取消及GUI实际3命令/undo通过。文字栅格化旧墨迹边界、复杂效果、全部旧合并像素/高容量仍待验。
修复shape strokeWidth=0错误Qt hairline；默认round join、visible虚线gap补round cap、dot间隔与内外描边双宽dash比例。零宽度核心测试通过，但全旧Canvas形状/描边AA对照仍未齐。
原生preferences-dialog与私有profile/native-settings.ini：QSettings原子保存canvas背景#262626/#404040/#606060、checker8/16/32、history5/10/25/50、recent5/10/20、snap/showTransform、窗口geometry/layout及基础brush/curve默认值。原正式配置未读写；MainWindow无传入profile时继续临时隔离。Document历史默认25、可修剪undo/redo且保持dirty/savepoint；测试确认5步保留与redo。GUI隔离profile重建窗口验证设置持久化通过。recent-projects菜单成功打开/保存后记录、去重/上限/清除，仅记录路径；跨重启实际最近项目打开专项待补。
new-document-dialog替代两次QInputDialog：由旧new-document.js原始42预设导出generated/new-document-presets.h（含源SHA），类别/搜索/预设选择、px/in/mm/cm/pt、ppi/ppcm、方向互换、白黑透明/自定义背景、artboard、RGB/CMYK ICC（Windows RSWOP或选择有效CMYK profile）、saved30/recent10预设。实际创建走16MiB声明后台页写/取消/QPointer，禁字段但Cancel可点，不写用户项目。GUI英寸→厘米、ppi→ppcm、100×200黑背景画板、保存预设后重开以及取消不增加文档通过。CMYK与所有预设/大图取消及真实新建窗口截图仍待验。新建默认名未做旧sequence编号；完整默认值/主页/最近项目体验与任务书仍需继续。
下一步：确认GPU完成，补当前源Debug/真实Windows界面专项与新源码备份；继续曲线插点/框选/坐标/吸附及工具默认值、填充渐变/图案/色板、选区CtrlJ、AI真实模型、复杂效果/PSD、大图资源全链路和性能、最终ZIP/Setup。所有既定剩余范围保留。绝不提交/推送/正式安装。

### 2026-10-26 23:10 当前精确继续入口

GPU gpu-20261026-230421和Debug validation/20261026-230608均通过，Debug Core232/GUI35（以XML核对）。最新稳定源备份 E:/Compositor-backups/native-progress-20261026-230656，164文件逐SHA验证passed，ZIP SHA256 0938f4ed6d3af96f68d269b7dc913225c06f486640453a29b910ce8ab5ded8e9。新增scripts/backup-progress.py可重复建新时间目录，使用git ls-files cached+others，仅备份，无Git索引/ref变化。
随后继续曲线插点：curves.h新增CurveParameters（每个Cubic的参数区间spans与内插节点参数nodes），curveSegments增加默认空指针输出，fit记录每个递归子段[a,b]，不改变Cubic及现有求解。旧curve-model30组参数已冻结curve-parameter-oracles.json，新增核心对照。当前正在运行curve-parameter-validation.log，会话13143；先查结果，勿重复启动构建/GUI。
下一项在参数通过后实现原pen.js nearCurve/insertPoint：每段48采样线段找最近参数，内插节点取下一个大于参数的节点索引；control按控制多边形最近边。旧pen.js111–123已读，Shift空白处框选、点击曲线选层、按近点编辑，节点移动3屏幕像素阈值，参考曲线/吸附/点坐标等仍需接。当前原生curvePress尚只点命中/建草稿，没有插点/框选/曲线命中选层。
新建对话框源在src/ui/new-document-dialog.cpp，预设42个编译头（仅生成时用Node），异步创建Cancel父控件禁用问题已提前修复。当前仍需真实Windows新建截图/CMYK及大图取消、最近项目跨重启、完整默认值等专项，不能把232/35或Debug通过称全部完成。
全部迁移范围仍保持，继续执行，不停在本阶段。正式程序/用户工程/旧工作树未动，无提交推送。


## 2026-10-27 15:34 滤镜软件基准与全量回归

Release validation/20261027-152910 Core1284 / GUI116全通过；源身份见source-manifest.json。新24滤镜参考来自实际旧WebView2禁GPU软件Canvas，alpha1/premul2不变，旧硬件参考保留为后端差异诊断。canvas2d标签此前误解已更正。详checkpoint-20261027-1534.md；预算、旋转、AI及最终发行等仍未完成。


## 2026-10-27 15:49 预算与滤镜窗口补齐

Release154511 Core1285/GUI118全过，包含分配前保护/真实菜单独立局部旧像素参考/预设持久化/取消与source保护。实际代码窗口截图native-filter-stack.png已检查。真实新AI runtime下载启动在C:/Compositor-qt-validation/ai-fresh-runtime-20261027-153826通过，不代表fresh美颜与取消验证。54扩展软件滤镜参考当前targeted仍运行，详checkpoint-20261027-1549.md。整体未完成。


## 2026-10-27 16:17 78滤镜参考/真实96MP

Release155446 Core1339/GUI118全部过。轴向软件drawImage tile边界与clip修复、average prefix缓存见checkpoint1617。新block遍历后真实96MP160622通过完整滤镜菜单/取消/undo/可编辑存取/PNG/源hash/释放，峰值1.25GiB/心跳最大93ms，非公平性能。全部96M旧软件独立对照当前081554运行，不计为通过；原始CSP验证通道失败/停止样本保留。最终同源收口/其它必需项仍缺。


## 2026-10-27 16:30 96MP全部像素独立验证已通过

filter-capacity-old-2026-10-27T08-26-33-888Z exit0：真实旧WebView2软件filterRegion不改算法，125×64行传输384000000bytes后刷盘/checksum完成再主动关闭owned host并独立pngjs比较全部96000000像素，alpha0/premulRGB1/超容差0。sourceSHA988e72...，oldRGBA386275...，nativeRGBA546930...。先前两次参考已完成所有像素但页面末尾返回异常，失败summary及recovered-pixels保留；最终数据接收边界避免等待无关旧页面返回，包含source-transfer/output-transfer与GPU/module/exe身份。CSP仅私有验证数据传输放行，非公平性能。原生容量160622全部通过；block改后完整Release/Debug/Windows仍待同源回归，旋转/beauty、AI取消/最终发行仍未完成。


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
