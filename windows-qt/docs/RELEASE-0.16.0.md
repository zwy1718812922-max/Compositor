# 0.16.0：画笔库与画笔工作室

日期：2026-10-29（Asia/Shanghai）。基线：1020803 / 0.15.10。项目格式仍为 18。

## 交付

- 26 支内置画笔，分类／搜索／收藏／最近使用／复制／重命名／恢复默认／删除自定义副本。
- 中文画笔工作室：基础、笔迹与稳定、笔尖、颗粒与散布、压力响应、喷枪六组参数，以及独立试画区。
- 真实 libmypaint 输入动态、流量累积与整笔不透明度、压力大小／流量／不透明度、最小直径和压力曲线。
- 1～1000 像素笔刷、缩放相关轮廓、选区与图层变换适配、蒙版和橡皮、一笔一次撤销及 Esc 回滚。
- 按笔刷保存设置，跨进程重启和新建文档继承；保留现有工作区与面板恢复能力。
- 使用许可明确的 ISC/MIT/BSD 代码和 CC0 笔刷数据；Windows 构建使用已固定的本地源码，无需配置时下载。

## 验证

证据目录：windows-qt/validation/brush-0.16.0/。

- brush_tests：8 个主要用例通过，QtTest 合计 10 passed / 0 failed；辅助子进程入口在主套件中跳过，实际由重启用例分别启动写入、读取进程验证。
- 26 支笔刷预览均有可见像素且哈希不同；参数序列化回读一致。
- 流量叠加与整笔覆盖上限、压力大小、压力流量与压力不透明度差异通过。
- Qt 数位笔事件、喷枪按住累积／松手停止、平滑收笔位置、选区／非等比变换／蒙版／橡皮通过。
- 一笔一次撤销、撤销重做像素恢复、Esc 回滚，以及实际画布显示颜色通过。
- 独立进程重启恢复当前笔刷、73 像素大小、31% 流量；新建文档保持一致。
- 16000×12000 画布、1000 像素柔边笔刷、24 次输入：最终专项记录 164ms，分页驻留 23,068,672 字节。这是引擎输入处理总耗时，不是帧率或所有复杂 PSD 的性能保证。
- 原有 core_tests 的 brushStrokeOpacityMaskAndLargeSelection、selectionReferenceAndSparseCombinations、transactionIdentityAndSave 通过。
- panel_workspace_tests 的 editingRequirements、restartPersistence 通过，包含独立进程面板状态恢复。
- 原运行目录最终 EXE：启动首页、打开测试画布、真实画笔单击修改并撤销，通过 --benchmark-plan 验证，runtime-verified/result.json passed=true。

首轮专项发现单击未产生落点，已改为保持原坐标生成初始原生落点；第二轮及最终验证通过。
实际截图检查修复了设置页白色背景，并压缩画笔面板筛选和管理区，适配既有窄停靠区。
既有 QFont::setPointSize(-1) 警告仍存在，本轮没有扩展修改全局字体初始化。

## 运行与回退

运行目录：E:/Compositor-qt/windows-qt/run/Compositor-Native。
EXE SHA256：3f52c7d918d746bb8b7b847332002e66142aaa38ac14bff3c7e2aaf07ad26109。
旧版备份：E:/Compositor-backups/native-0.16.0-20261029，含 0.15.10 EXE 和 rollback.json。
未创建 ZIP/安装包，未覆盖正式安装、用户 PSD 或用户项目。

完整使用说明见 BRUSH-STUDIO.md。真实数位板硬件手感尚未验证；不宣称与 Procreate 全功能或其笔刷格式兼容。
