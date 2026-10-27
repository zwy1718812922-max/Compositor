# Compositor 中文版 0.12.0：独立 C++/Qt 本地交付

2026-10-27，Asia/Shanghai。任务书范围内的原生迁移、本机验证和本地打包已完成。未安装到正式目录，没有提交、推送或覆盖用户项目。

## 交付文件

- 便携包：[Compositor-ZH-0.12.0-x64-Native.zip](E:/Compositor-qt/windows-qt/dist/candidate-20261027-215028/Compositor-ZH-0.12.0-x64-Native.zip)
- 安装器：[Compositor-ZH-0.12.0-x64-Native-Setup.exe](E:/Compositor-qt/windows-qt/dist/candidate-20261027-215028/Compositor-ZH-0.12.0-x64-Native-Setup.exe)
- [SHA256清单](E:/Compositor-qt/windows-qt/dist/candidate-20261027-215028/SHA256SUMS.txt)
- [已解包程序](<E:/Compositor-qt/windows-qt/dist/candidate-20261027-215028/Compositor-Native/Compositor 中文版.exe>)；保留整个目录，不能仅复制EXE。
- 原生工程：E:/Compositor-qt/windows-qt，C++20/Qt6.11.3/CMake，版本0.12.0；源码与Qt对应源码、依赖锁和许可随包。

目录名称candidate为本地构建的历史命名；最终状态以本报告和final-acceptance.json为准。ZIP内部交接文件记录的是打包输入时点，包旁本报告及工作区DEVELOPMENT_CONTEXT.md为最终状态，不要把其中历史“待打包”当成现在仍未完成。

## 实际验收证据

功能矩阵F01–F17、现有菜单及补充子能力均已按实际证据更新为verified。见[功能矩阵](E:/Compositor-qt/windows-qt/docs/feature-matrix.md)、[核心/UI证据映射](E:/Compositor-qt/windows-qt/docs/evidence-map-20261027.json)。没有以空实现、禁用入口或丢失编辑性代替迁移；画笔升级与Krita移植按任务书暂缓，现有笔刷/橡皮能力已迁移。

- 当前实现Release和Debug主程序实际构建退出0；[构建与150个源码摘要](E:/Compositor-qt/windows-qt/validation/final-build-20261027.json)。包内EXE与Release相同，内嵌源码归档150文件与构建源码逐项相同。
- 最终包[隔离报告](E:/Compositor-qt/windows-qt/validation/package-20261027-215238/summary.json)：4209文件/35个x64 PE及ZIP/Setup逐项核验；安装器只解包，未执行。裁剪PATH后实际启动原生Qt、旧项目另存/重开/渲染、包内九工具MCP及拒绝未授权请求通过。
- 运行中实际加载Qt Widgets/qwindows和原生Skia DLL，未加载WebView2/Electron/WebEngine/CEF或CLR。Skia使用原生C ABI，不需要.NET运行时。核心不依赖Node/Python；可选MCP和既有AI外置进程保持任务书允许的独立边界。
- Core190532共1406用例中1405通过；唯一过时AI PID路径用例随后修正，并修复真实Windows临时占用清理问题，191052关键取消/发布回滚5用例及GUI118全部通过。保留原失败，不宣称原全量命令退出0。
- 最后颜色/UI改动做直接受影响验证：212408真实Windows GUI9、213617真实屏幕取色/最近项目GUI5、214048剩余菜单GUI3、214941最后颜色/默认值GUI9均通过。Core212027颜色数学/取样3通过。214857真实颜色取消问题已修正：初始颜色入口复制，预览与确认颜色修订分离，实际取消后绘制的新形状保留原默认填充。
- 原生与旧软件的滤镜/美颜/仿射、样式、渐变、文字、ICC、PNG/JPEG/PSD及旧v1–v15/v16交叉证据按矩阵记录；未放宽原像素容差。复杂PSD保留现有交换语义/文字缓存，不能理解为任意PSD都完全可编辑或支持CMYK PSD写出。
- 真实96MP高熵、39个独立4096²源、蒙版/滤镜/调整/PSD、撤销取消、故障恢复和长生命周期已经验证。512MiB受管任务预算/192MiB页驻留目标/2GiB分页配额不等于OS全进程内存上限。
- 外置AI以私有目录实际准备/转换4模型、CPU分割/人脸/美颜、Intel AI Boost NPU分割验证通过；未改正式外置AI。

没有例行重复完整Debug/Core/GUI和全部96MP压力测试。最后新增颜色入口、UI预览和默认值行为均定向检查；文件/导出/既有滤镜算法未改，[影响分析](E:/Compositor-qt/windows-qt/validation/final-impact-20261027.json)记录复用边界。

## 同口径性能

实际旧WebView2与Qt在相同输入/800×600视口/1倍/中心6000,4000测量，3对文件样本在事先协议中声明，全部raw和失败诊断保留。中位耗时如下：

| 操作 | 旧版 | 原生版 |
| --- | ---: | ---: |
| 96MP导入 | 52.707秒 | 8.904秒 |
| 96MP保存 | 49.068秒 | 11.472秒 |
| 96MP PNG导出 | 81.816秒 | 12.435秒 |

文件样本P95为null，不用3次样本伪造P95。startup114541的7对和interactive124718的4类30交互另有原始记录；已测项目没有未解决的关键回归。文件类[正式报告](E:/Compositor-qt/windows-qt/validation/ui-performance-20261027-192648/summary.json)与[独立输出核验](E:/Compositor-qt/windows-qt/validation/ui-performance-20261027-192648/independent-outputs.json)：全部12工程/12PNG、1152000000像素通过。性能样本不是全部来自最终EXE；最后颜色UI改动不改文件管线，按影响复用，不声称所有场景普遍更快或固定百分比的内存下降。

## 环境边界和保护

本机Windows Qt在DPR1和1.5有实际窗口、变换光标、中文preedit/commit、取消/保存等记录；原生屏幕取色实际采样自造已知色块且确认返回相同RGB，未移动全局鼠标。未覆盖真实OS候选窗、混合多屏、HDR、其他GPU/驱动或所有外部字体，不声称这些环境通过。

[最终保护核验](E:/Compositor-qt/windows-qt/validation/final-source-protection-20261027.json)：旧工作区818个基线文件逐项SHA256相同，固定标签pre-qt-20261026-043159及备份分支不变。原工作区E:/Compositor、正式0.11.0安装和用户项目保留，可继续使用旧版。新分支codex/qt-native-migration仍未提交；最终源码另做仓库外归档，不移动固定回退点。

复现构建/验证/打包入口仍为windows-qt/scripts/build.ps1、validate.ps1、package.py、verify-package.py；不要为阅读报告重复安装依赖。实际功能与格式边界见包内native-user-guide.md、项目格式文档、第三方许可与MCP手册。


最终仓库外源码备份：E:/Compositor-backups/native-progress-20261027-215651，480文件，归档SHA256 a4e895016045b90b5ded16606ff188d23a76cfe645074c479eef515549a4ade0；归档内容逐项验证通过。此后仅补记该备份指针，未改实现或发行包字节。
