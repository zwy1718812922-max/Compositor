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

### 2026-10-26 23:10 当前精确继续入口

GPU gpu-20261026-230421和Debug validation/20261026-230608均通过，Debug Core232/GUI35（以XML核对）。最新稳定源备份 E:/Compositor-backups/native-progress-20261026-230656，164文件逐SHA验证passed，ZIP SHA256 0938f4ed6d3af96f68d269b7dc913225c06f486640453a29b910ce8ab5ded8e9。新增scripts/backup-progress.py可重复建新时间目录，使用git ls-files cached+others，仅备份，无Git索引/ref变化。
随后继续曲线插点：curves.h新增CurveParameters（每个Cubic的参数区间spans与内插节点参数nodes），curveSegments增加默认空指针输出，fit记录每个递归子段[a,b]，不改变Cubic及现有求解。旧curve-model30组参数已冻结curve-parameter-oracles.json，新增核心对照。当前正在运行curve-parameter-validation.log，会话13143；先查结果，勿重复启动构建/GUI。
下一项在参数通过后实现原pen.js nearCurve/insertPoint：每段48采样线段找最近参数，内插节点取下一个大于参数的节点索引；control按控制多边形最近边。旧pen.js111–123已读，Shift空白处框选、点击曲线选层、按近点编辑，节点移动3屏幕像素阈值，参考曲线/吸附/点坐标等仍需接。当前原生curvePress尚只点命中/建草稿，没有插点/框选/曲线命中选层。
新建对话框源在src/ui/new-document-dialog.cpp，预设42个编译头（仅生成时用Node），异步创建Cancel父控件禁用问题已提前修复。当前仍需真实Windows新建截图/CMYK及大图取消、最近项目跨重启、完整默认值等专项，不能把232/35或Debug通过称全部完成。
全部迁移范围仍保持，继续执行，不停在本阶段。正式程序/用户工程/旧工作树未动，无提交推送。

---

### 2026-10-26 23:05 图层转换、首选项与新建文档

持续完整迁移，未完成；不在阶段结束停下，用户仍授权继续。最新Release validation/20261026-230328：Core232/GUI35全过（含初始化/数据行）。当前GPU复验preferences-new-document-gpu-validation.log正在运行，会话74418，必须先确认完成再启动其它GUI。最后Debug224416、真实WindowsGUI224545为曲线阶段，尚不覆盖后续合并/首选项/新建。
新增domain/layer-flatten：栅格化文本/形状/填充，仅烘焙raw局部内容，保留图层仿射/opacity/蒙版/样式，形状padding与旧operations15组元数据对照通过。mergeDown同parent/normal/无剪贴及后继clip，mergeVisible保留隐藏后代，锁定子树拒绝，取消输入不变；分页合成+mask羽化halo，有styles仍整表面保全局语义并保守准入，不冒称96MP复杂样式可用。菜单走现有后台pixelJobs事务/revision/关闭守卫；合并结果activeId不再被已删除旧id覆盖。核心像素一致/隐藏COW/取消及GUI实际3命令/undo通过。文字栅格化旧墨迹边界、复杂效果、全部旧合并像素/高容量仍待验。
修复shape strokeWidth=0错误Qt hairline；默认round join、visible虚线gap补round cap、dot间隔与内外描边双宽dash比例。零宽度核心测试通过，但全旧Canvas形状/描边AA对照仍未齐。
原生preferences-dialog与私有profile/native-settings.ini：QSettings原子保存canvas背景#262626/#404040/#606060、checker8/16/32、history5/10/25/50、recent5/10/20、snap/showTransform、窗口geometry/layout及基础brush/curve默认值。原正式配置未读写；MainWindow无传入profile时继续临时隔离。Document历史默认25、可修剪undo/redo且保持dirty/savepoint；测试确认5步保留与redo。GUI隔离profile重建窗口验证设置持久化通过。recent-projects菜单成功打开/保存后记录、去重/上限/清除，仅记录路径；跨重启实际最近项目打开专项待补。
new-document-dialog替代两次QInputDialog：由旧new-document.js原始42预设导出generated/new-document-presets.h（含源SHA），类别/搜索/预设选择、px/in/mm/cm/pt、ppi/ppcm、方向互换、白黑透明/自定义背景、artboard、RGB/CMYK ICC（Windows RSWOP或选择有效CMYK profile）、saved30/recent10预设。实际创建走16MiB声明后台页写/取消/QPointer，禁字段但Cancel可点，不写用户项目。GUI英寸→厘米、ppi→ppcm、100×200黑背景画板、保存预设后重开以及取消不增加文档通过。CMYK与所有预设/大图取消及真实新建窗口截图仍待验。新建默认名未做旧sequence编号；完整默认值/主页/最近项目体验与任务书仍需继续。
下一步：确认GPU完成，补当前源Debug/真实Windows界面专项与新源码备份；继续曲线插点/框选/坐标/吸附及工具默认值、填充渐变/图案/色板、选区CtrlJ、AI真实模型、复杂效果/PSD、大图资源全链路和性能、最终ZIP/Setup。所有既定剩余范围保留。绝不提交/推送/正式安装。

---

### 2026-10-26 22:47 同源曲线复验

Release224330 Core227/GUI32通过（确定值）。之后仅补截图，Debug224416 Core227/GUI32通过，真实Windows Debug GUI32在native-gui-20261026-224545全部通过；native-curves.png已实际查看：曲线工具栏、内插曲线/节点、属性与图层面板可读完整，无截断。当前无活动本轮测试进程。GPU223154仍早于曲线，最终需新源重验。
接下来继续剩余功能。已读旧app.js mergeLayers完整逻辑与operations.js rasterize：mergeVisible保留隐藏后代；mergeDown仅相邻同parent/normal/无剪贴及后继clip；rasterize保留图层外观属性但只烘焙原始矢量内容，需要本地坐标与文字墨迹边界。未开始这些新代码。

---

### 2026-10-26 22:45 曲线创建、重建与连接

持续完整迁移，用户未要求暂停，阶段完成不得停止。新增curveSettings/validateCurve/frameCurve/curveAsBezier/rebuildCurve/connectCurves/curveDeviation；旧版curve-frame-oracles30组与curve-operation-oracles34组冻结后通过，点坐标/误差容差1e-8，frame输出完全相等。旧curve-model原件未修改。
ui/curve-view：控制点/内插点工具、离线草稿、Enter/右键完成、Backspace撤点、Esc取消、点击首点闭合；实际曲线/控制多边形/节点绘制；Shift选多节点、原快照拖动/单次历史、独立节点删除、端点延长、已有曲线开闭。shape工具和曲线创建共享drawingParent以保留画板/组归属。
ui/curve-operation-dialog：后台有界重建/连接预览，蓝色原曲线橙色候选，生成后Apply/Cancel，关闭取消任务、QPointer/revision/事务拒绝迟到、出错留对话框。连接限制同parent并拒绝蒙版/滤镜/效果/自身及后继剪贴链；目标先curveAsBezier再仿射映射，避免非均匀缩放改变内插参数。重建采样偏差按文档变换后计算。应用连接保留当前外观、删除目标，一次撤销可恢复两层。
最新Release validation/20261026-224330通过（Core227/GUI32预计，以XML实际计数为准）：含curve创建/节点/延长/取消、重建实际对话框预览应用undo、连接预览cancel/apply/undo、形状蒙版实际后台绘制选区保护undo。其后仅新增native-curves.png截图到GUI测试；Debug正在curves-debug-validation.log（会话50481），先等退出，勿与其它GUI并跑。最近成功Debug223217为形状阶段225/28；GPU223154也早于曲线，不当成曲线验证。
当前曲线仍缺：插点（内插模式依赖旧curveSegments参数元数据，原生只有Cubic）、框选、点坐标输入、点吸附/定距/参考曲线、完整默认值持久化、全部快捷键/草稿与保存关闭边界、连接多种仿射/父级故障GUI、真实Windows截图检查。尚不能标F08完成。shape多选属性/默认值/全描边旧像素对照也仍需补。
下一项先完成Debug与真实WindowsGUI/截图核对和当前源备份，再继续上述曲线缺项及图层合并栅格化等。已定向读旧operations.js rasterize和app.js入口，mergeLayers函数尚待读。全部原任务剩余范围（AI、复杂效果/高级PSD、96MP综合性能、最终ZIP/Setup等）保持，不提交推送安装。

---

### 2026-10-26 22:33 形状实现与稳定源码备份

Release validation/20261026-223112 Core225/GUI28全部通过；GPU真实Windows100%/150% validation/gpu-20261026-223154全部通过。Debug正在shapes-debug-validation.log（进程68302），不能并行启动真实GUI，先确认其退出。
新增domain/shapes：五形状默认值、绘制矩形与负斜率线、父组/画板定位与锁定、圆角顶点/方向/相邻边长度约束；30组冻结旧shape-model几何数值1e-8通过。原先多边形未绘制vertexRadii已修复，使用真实圆弧。
UI五工具拖动创建、预览、Esc取消；8变换柄和圆角手柄优先命中；圆角从原快照预览、单次历史。属性补无填充/无描边/独立及统一圆角、边数动态重建/尺寸缩小夹紧圆角。GUI28覆盖五种创建、撤销、取消、圆角拖动、独立多边形角及9边属性重建。
shapeMask后台路径已接，不新增图层；分页绘制保留原像素，遵守选区/灰度/opacity/蒙版变换与扩展、revision与cancel守卫。核心跨512边界/选区外/取消保留source已通过；实际mask GUI和旧Canvas抗锯齿像素对照仍待补。形状默认值持久化、多选属性/工具栏、完整描边像素参考、长按快捷键等仍未齐。
仓库外源码备份 E:/Compositor-backups/native-progress-20261026-223251：150文件，ZIP逐文件SHA校验passed；archive SHA256 acf51296424b15d730deaf1b009c80c764d8a25e06431f18760e502afc49f426。备份含自由变换和形状/蒙版当前代码，非发行包，无提交推送。
接下来继续钢笔曲线：旧pen.js/curve-model.mjs/curve-operations.js已定向读取。现有原生curveSegments支持控制/内插/周期/次数，16旧参考曾过；尚缺frameCurve、草稿创建、节点编辑、重建/连接UI。先补精确frameCurve与独立旧参考，再原生交互。全部原迁移剩余范围保留，不在这里停止或交付最终版。

---
## 2026-10-26 22:25 自由变换与继续执行

用户再次明确继续完整迁移；阶段结束必须继续实施，不能以进度汇报终止。原分支、回退快照与未提交源码已核对，仍不提交、推送、正式安装。
自由变换 domain/free-transform 的75组旧实际transform-controls参考全部通过，覆盖单层/独立及链接蒙版/形状/组、缩放/旋转/修饰键；像素COW保留。Canvas新transform-view绘制8仿射手柄、旋转柄及外角命中，Alt中心/Shift等比和15度、原快照预览、一次历史、Esc/失焦取消、锁定保护。View显示开关和CtrlT已接。
Release validation/20261026-222430：Core223/GUI26全部通过，包含新增真实Qt合成手势。尚未覆盖本次变换的新Debug、WindowsGPU实际窗口、多选/蒙版全部GUI边界；75组核心对照不替代这些验证。
接续形状：新domain/shapes与ui/shape-view已经写入，五种拖动创建、父级/画板归属、圆角几何和手柄、三角形/多边形圆角渲染。旧shape-model30组几何参考已冻结。正在运行shape-geometry-ui-validation.log（首次构建），先等结果再改代码。形状蒙版绘制、完整工具默认值、独立圆角属性与多选、描边旧像素对照仍待补，不算F08完成。
最新仓库外稳定备份native-progress-20261026-220902（140文件），早于自由变换与形状，应在新模块稳定后补新源码备份。完整迁移、AI、复杂效果/PSD、大图性能及ZIP/Setup全部剩余范围保持。

---

# 当前已验证状态：2026-10-26 22:09 Asia/Shanghai

继续执行完整迁移，未完成；用户询问进展不等于暂停。当前没有待等待的本轮构建/测试进程。
Release validation/20261026-220223 和 Debug validation/20261026-220520：Core148 / GUI25，0失败/跳过。真实 Windows GUI25：validation/native-gui-20261026-220426；GPU真实100%/150%：E:\Compositor-qt\windows-qt\validation\gpu-20261026-220436，均通过。
画板真实Qt截图 native-gui-20261026-220426/native-artboards.png 已查看，属性面板/8手柄/4向新增/图层组可见。PNG及画板工程由真实UI导出到临时隔离目录并重开验证，源文档无变化。
最新代码内容与下一步细节见migration-progress.md22:03。下一项完整仿射变换手柄，再形状绘制/圆角/曲线钢笔。旧transform-controls.js和shapes.js已定向读取，不重复研究。
工具链已就绪，不安装依赖。所有源仍未跟踪，不能clean/reset；未提交/推送/正式安装；完整迁移、AI/复杂效果/PSD高级/96MP性能与ZIP+Setup仍未完成。

---

# 最新继续入口：2026-10-26 22:04 Asia/Shanghai

用户已恢复，持续执行完整迁移；最近用户问“做到哪里了”已用commentary报告状态，不是暂停指令。不得停在当前部分成果。
工作区 E:\Compositor-qt / codex/qt-native-migration / HEAD323a21f；代码仍全部未跟踪，禁止clean/reset，不提交/推送/安装。原 E:\Compositor 和正式安装未改。
最新已通过Release validation/20261026-215951：Core148 / GUI25（含init/cleanup/数据行），0失败/跳过；之后对画板归一化触发范围进行了修正，当前正在运行artboard-scope-validation.log，应先核对最新结果。
新增到当前：完整图像大小对话框/后台取消；标尺参考线交互；126组旧版吸附对照和Ctrl绕过/Alt拖动复制；画板核心5组旧版布局对照，原生工具/八手柄/相邻新增复制/属性/独立PNG与工程导出实际UI测试。
源码备份最近 native-progress-20261026-202151（128文件，SHA fe47b761d236b4f8497ac483b435b9236d4424923af1030686cbc3880d270be1），早于guides/snapping/artboards，须补新备份。没有自动Git提交。
下一步：完成当前源真实Windows GUI/GPU/Debug复验、更新证据和备份，再补完整变换手柄与形状/钢笔。完整AI、样式全局边界/大图仿射、合并/栅格化、PSD高级、96MP多路径/性能和ZIP+Setup等仍未完成，全部任务范围保留。

---

# 最新开发状态：2026-10-26 20:21 Asia/Shanghai

用户已恢复，正在持续执行完整迁移，尚未完成。活动工作树 E:\Compositor-qt / codex/qt-native-migration / HEAD323a21f；.gitignore修改，windows-qt仍全部未跟踪；无自动提交/推送/安装。
Release完整回归 validation/20261026-201959：Core145 / GUI21（含init/cleanup和数据行），0失败/跳过。真实图像大小对话框截图 native-image-size.png 已查看。旧版回退点和原工作树保持原状。
新增自19:10：原生分页 nearest/bilinear/high 重采样，与冻结旧Electron/Chromium45组RGBA参考对照；图像批量导入/EXIF方向+sRGB转换/fit居中/父级/画板范围；原生剪贴板与文件拖入、复制后立即粘贴和重复粘贴队列；键盘Delete/Space/方向/画笔尺寸；图像大小（单位/DPI/联动/预设/采样方法）与共用画布预览、真实后台取消/过期结果重试。
详细代码、证据及限制见migration-progress.md最新段落。Debug尚需覆盖新尺寸界面；真实Windows GUI/GPU/PSD/MCP专项仍须当前源复验。96MP重采样/系统格式和ICC/EXIF独立证据待补。全局样式边界、大图仿射、完整形状钢笔/变换/画板标尺吸附、图层合并、AI、PSD高级、性能和最终ZIP/Setup等全部原任务范围仍须完成。
继续入口：先完成当前源Debug和真实Windows GUI验证、保存源码备份，再继续画板/标尺参考线吸附等缺项。依赖已就绪，禁止重复安装；禁止clean/reset删除未跟踪原生代码。

---

# 最新继续入口：2026-10-26 19:10

正在持续执行，未完成。最新Release Core97/UI16在validation/20261026-190531全过。裁剪/画布大小含物理单位与9锚点已新增，源像素COW身份不变。
准确入口见migration-progress.md19:10段落。下一步系统图片/剪贴板导入+旧版重采样对照（原importImage同步QImage尚未迁完）。其他全部剩余范围继续，不停在这里交付。
最近备份native-progress-20261026-182414早于新采样、pixel和几何代码，需要再做未提交源码备份。所有新代码仍untracked，未提交/推送/安装。

---

# 最新准确继续入口：2026-10-26 18:58

用户已经恢复，当前持续执行；下方16:16暂停是历史。
最新状态见migration-progress.md 18:58段落。Release Core96/UI15在185353通过；GPU/PSD/Debug较早，pixel/Scheduler改动之后尚待受影响复验。
96MP分页采样/快速选择容量通过sampling-capacity-20261026-183933。像素填充/清除与完整常用mask菜单已接异步，RGBA原字节保护和取消投递竞态已修复。
下一项按最新progress具体入口继续，完整迁移未完成，所有未完范围仍保留。没有正式安装/提交/推送；工作树所有代码仍未跟踪，要保护windows-qt目录。

---

# 续接记录：用户已经恢复

2026-10-26 18:23，Asia/Shanghai：用户说“继续”后已恢复。本文件下方16:16暂停内容是历史，不表示现在仍暂停。
当前准确状态见migration-progress.md 18:23段落及verification-report.md。GPU原失败已修复并接画布，最新gpu-20261026-181945通过；选择模块与魔棒/快速选择后台已新增，Core92/UI14含新用例、Debug和真实Windows GUI均通过。
完整任务未完成；下一步先补选择大图分块采样/快速选择重采样对照，再补填充清除/蒙版/裁剪尺寸等。保持所有原限制，不停止在当前阶段交付。

---

# 原生迁移暂停记录与准确继续入口

记录时间：2026-10-26 16:16，Asia/Shanghai。
状态：**用户因额度用尽明确要求暂停。不要自行继续开发；等待用户恢复指令。**
完整迁移尚未完成，没有最终ZIP/Setup交付，不得把当前开发版作为完成版。

## 恢复顺序

1. 在 `E:\Compositor-qt` 恢复工作，读取本文件、根目录 `AGENTS.md`、`DEVELOPMENT_CONTEXT.md`、`NATIVE_CPP_QT_MIGRATION.md`，以及 `windows-qt/docs/migration-progress.md` 的最新追加记录。
2. 核对Git，保留全部未提交代码。不要重新初始化、清理或覆盖现有工程。工具链已就绪，不要重复安装Qt或旧npm依赖。
3. 首先修复GPU多层正确性，或在明确保留未通过标记的前提下推进独立任务。不要放宽冻结容差。之后再接入实际画布GPU显示与CPU回退。
4. 继续任务书所有未完成项。用户恢复后仍按完整迁移目标持续实施，不逐阶段请求继续。

## 工作区与安全状态

- 活动工作树：`E:\Compositor-qt`，分支 `codex/qt-native-migration`。
- HEAD：`323a21f12c6d9ed63aed98323742ff3f0b857bff`，本轮没有自动提交或推送。
- 当前Git：`.gitignore` 修改；整个 `windows-qt/` 仍未跟踪。**代码已写入磁盘，但尚未进入Git提交，后续必须保留该目录。**
- 原 `E:\Compositor` 仍在 `codex/windows-advanced`，HEAD `9b43e80a86fdf04572baceae18e71b95204e3b6e`。没有在原工作树实现迁移。
- 固定回退标签 `pre-qt-20261026-043159` 的提交为上述323a21f；标签是annotated tag，直接rev-parse可能显示标签对象678694e，核对提交须用 `git rev-parse 'pre-qt-20261026-043159^{commit}'`。
- 备份：`E:\Compositor-backups\pre-qt-20261026-043159`，原始恢复演练已通过，说明见 `docs/native-qt-rollback.md`。此旧版备份不自动包含后来未提交的原生代码。
- 没有安装到正式目录，没有覆盖用户项目或AI配置。暂停时本轮构建、GPU夹具及其他测试均已退出，没有需要续等的测试进程。

## 已实现的主要内容（完整度仍以矩阵和证据为准）

- C++20/Qt6 Widgets独立工程、文档/事务/历史/内容身份、分页COW像素、原生v16存储和v1–15导入/v15导出、原子写入与跨目标路径写入票据。
- 有界后台调度、双代检查点、真实异常退出恢复、损坏回退、防重复领取、epoch与保存关闭保护。
- CPU合成/9混合/组/剪贴/蒙版、16调整/12滤镜参数模型（AI beauty执行仍未完成）、曲线数学、填充和10样式基础实现及参数界面。
- LittleCMS原生ICC、zlib PNG流式压缩；96MP保存/重开/导出全像素独立对照已通过其容量用例。
- 原生PSD raw/RLE/ZIP/预测通道、RGB和ICC CMYK输入、RGB输出、组/蒙版/剪贴、文字/填充/16调整/常用FX、导入转换说明与双预览；复杂FX全部保真/完整历史夹具和大容量PSD仍未验完。
- 9个MCP工具、Win32 ACL命名管道、去重/版本/回滚，真实原Node companion+SDK stdio链路已通过；主程序编辑核心不依赖Node。
- 整笔覆盖层画笔：一次opacity、蒙版橡皮涂白、分页选择约束、软硬圆预设与参数UI。旧笔触完整抗锯齿像素对照仍待补。
- 图层多选、分组/解组、子树复制/删除、排序/重设父级/拖放；共享仿射/链接蒙版/整组移动与锁定批次回滚。
- 文字token换行、段落缩进/间距/列表/方向/7对齐，PSD缓存首次编辑保留仿射位置；点击已有文字、拖出段落、完成/取消、Qt IME预编辑/提交事件用例。旋转输入框、真实Windows IME候选窗、平台字形/分数字号等仍待验。

## 最新有效证据

- 当前最近一次完整核心/UI检查：`windows-qt/validation/20261026-155744`。Core91 / GUI13，含init/cleanup与数据行，0失败/0跳过。**其后GPU模块和像素contentIdentity又发生改动，不能称此报告覆盖暂停时所有新代码。**
- 最新成功Release构建：`windows-qt/validation/gpu-build-4.log`；此构建未执行全部核心/UI测试。
- PSD30组：`windows-qt/validation/psd-20261026-155438`，包含uniform/affine文字原字号与矩阵检查。
- 兼容15旧版本：`windows-qt/validation/compat-20261026-155106`。
- 真实MCP9工具：`windows-qt/validation/automation-20261026-155106`。
- 压缩96MP容量：`windows-qt/validation/capacity-20261026-141537`。峰值1321033728字节；保存11199ms/重开含哈希15550ms/导出12647ms；单次容量数据，不是性能改善结论。
- 14个Canvas blur、另32个CSS样式/蒙版羽化参考通过原容差。小数阴影位移采用显式双线性alpha采样，普通高斯滤镜算法没有替换。
- 可读中文的代码界面截图：`windows-qt/validation/20261026-153502/native-ui.png`。离屏测试从Windows原字体文件加载中文字体；没有分发系统字体。

## 暂停前正在做：GPU（未完成，当前正确性失败）

新增：`src/render/gpu-compositor.h/.cpp`、`tests/gpu-probe.cpp`、`tests/gpu-fixture.cpp`（均相对windows-qt）。

- 本机Qt6.11.3 Windows OpenGL3.3上下文成功，Intel Graphics驱动32.0.101.8860，最大纹理16384。
- GPU模块在当前GL上下文拥有FBO/纹理；仅支持平面像素/缓存文字，无蒙版、组、滤镜、样式、CMYK等时才eligible；其他路径应走CPU。**尚未接入CanvasView，实际编辑器画布仍使用CPU。**
- 新增PagePool进程内唯一identity与TiledImage.contentIdentity（页身份哈希，不读取全部像素），用于GPU缓存避免内容和池地址复用错误。
- 缓存源纹理64MiB、进程合计估算128MiB，FBO另计入合计。估算不是驱动/OS显存上限。缓存COW更新/重复上传避免/clear计数测试已通过其用例，完整context丢失/多窗口/隐藏标签生命周期仍待验。
- 第一次2层soft-light超出RGB2，后将opacity量化到Qt对应256刻度；9种2层随机半透明混合现均通过alpha1/premult2，未放宽标准。
- **最新GPU证据 `windows-qt/validation/gpu-20261026-161547/report.json`：passed=false。12层随机半透明叠加alpha最大1、premult RGB最大10，超过2标准。必须修复，不能宣称GPU验收通过。**
- 同轮暖缓存测量：CPU P95约41.24ms，GPU合成P95约3.44ms，读回P95约1.94ms，40样本/8预热，1024x768/12层。因为12层正确性失败且未接入显示，这些数字**不能作为交付性能改善结论**。
- 已定位方向：Qt8位合成的中间整数截断、全源合成后再应用coverage与当前浮点shader的累积舍入差异，尤其soft-light。应基于像素诊断修正数学/量化顺序，再重跑9种与12层；不要单纯放宽容差。
- read-only研究：GitHub Qt v6.11.3 ref查询404，随后读取默认分支 `qt/qtbase/src/gui/painting/qcompositionfunctions.cpp`，blob SHA `24c563c37aa7d9c067dbdd7fcc3ae9f52062939e`。没有复制Qt函数进入项目，不能把该默认分支当本机版本的精确实现。工具会话store不是持久交接资源，必要时定向读取。
- GPU fixture固定容差在首次测试前即写入：alpha<=1，premult<=2。失败日志和图像均保留。

## 工具链与继续命令

Qt6.11.3 SDK位于 `windows-qt/.tools`，MSVC19.51/VS18，CMake4.4.3，静态LittleCMS2.19.1和zlib1.3.2已准备。依赖锁文件在third_party。

```powershell
# 工作目录必须为 E:\Compositor-qt
powershell -NoProfile -ExecutionPolicy Bypass -File windows-qt/scripts/validate.ps1
python windows-qt/scripts/verify-psd.py
python windows-qt/scripts/verify-automation.py
python windows-qt/scripts/verify-compat.py
```

GPU夹具需使用真实Windows平台，不能用offscreen插件证明GPU硬件：将该进程PATH前置 `.tools/bin`、QT_QPA_PLATFORM设为windows，再以Python subprocess运行 `windows-qt/build/Release/Release/gpu_fixture.exe <新证据目录>`，捕获stdout/stderr及report.json。测试只使用自身进程/合成数据，不注入全局鼠标。

## 其余明确未完成项

完整PSD复杂FX/历史夹具/边界与96MP交换；GPU正确性与画布接入/回退/上下文生命周期；现有AI进程与真实模型推理/beauty；完整选择/蒙版操作与扩展；裁剪、图像/画布大小、画板、标尺参考线吸附；完整形状/钢笔节点/重建连接/渐变色标；图层合并/栅格化；工作区预设/物理单位/最近文件/布局偏好/系统剪贴板拖入取色；异步滤镜/显示、样式全局边界与分块接缝；更完整schema/故障/生命周期；Debug与同口径旧新版性能；最终ZIP/Setup/许可证/隔离验收与开发交接。

这些仍是任务书必需项，未获用户授权缩减。暂停源于用户额度和明确要求，不是任务已完成或外部技术阻碍。
