# 30 轮真实原生文档生命周期验收口径

冻结于首次测量之前，2026-10-27。本检查是资源与正确性验证，不代替 performance-protocol.md 的旧新版公平性能。

- 固定 1920×1080、8 个独立 RGB24 高熵像素源。生成器使用 xorshift32，初始种子 0x6d2b79f5+i×317；第 0、2、4、6 层有不同灰度蒙版，density .75、feather 0。不是同源重复引用。
- 独立准备进程写入输入工程、8 个源及 4 个蒙版的原始 RGBA SHA256、完整输入 SHA256，退出后再测量。原样旧 v16 reader 与 pngjs 在测量前校验资产和全部解码像素；固定文件不能在轮次间改变。
- 本机 Windows Qt 平台、Release、DPR1、1440×920 窗口。GUI 串行，独立 profile、临时目录、自造文件，使用 Qt 控件和定向事件，不发送全局鼠标。
- 30 轮分别实际打开固定工程、核对全部源/蒙版、绘制一笔、单次 undo/redo、真实“另存为”文件对话框、等待持久化和任务完成、全新资源池重开并核对全部源/蒙版，再关闭文档。
- 每轮均要求任务和预留归零、文档所有权结束、全局页面/驻留/分页物理磁盘/待删页/GPU 跟踪资源归零，恢复目录只保留当前会话锁。输入工程 SHA 始终不变，所有另存文件保留并逐个独立校验。
- 记录各环节原始时间、工作集/私有提交、进程句柄/GDI/USER、托管页面和 GPU 字节。OS 分配器、字体与驱动缓存可能保留内存；不要求 OS 工作集每轮完全回到启动值。
- 保留全部 30 点并分别报告后 25 轮趋势、前后五轮中位数和范围，不删异常点，不把资源计数归零等同于所有潜在泄漏已排除。发现持续增长先定位原因，不能事后改为跳过轮次。
- 任一轮失败、超时或文件/像素不符即失败，保留原始记录。QTest init/cleanup 不计作循环次数。独立 Node 只用于验证，不是产品编辑运行链。


额外堆诊断（初始30轮完成后为解释OS小量增长而补采，不替换原始轮次或性能阈值）：Windows HeapSummary 的 allocated/committed/reserved 分别记为原始字段，全部堆失败数也记录；定义见[微软 HeapSummary](https://learn.microsoft.com/en-us/windows/win32/api/heapapi/nf-heapapi-heapsummary)与[HEAP_SUMMARY](https://learn.microsoft.com/en-us/windows/win32/api/heapapi/ns-heapapi-heap_summary)。后续采样日志改NDJSON逐条落盘，最终采样结束才汇集完整数组，同时记录全部QWidget/顶层Widget计数。诊断不能证明未跟踪的所有资源绝无泄漏。
