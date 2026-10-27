# 0.12.5 Windows Alt + 滚轮修复

前次验证直接构造 angleDelta(0,120)，没有覆盖 Windows 实际输入。Windows SendInput 按住左 Alt 并发送垂直滚轮后，Qt 实际交付 AltModifier 和 angleDelta(120,0)，因此只读 y 的实现得到零增量。

本次只修改 CanvasView::wheelEvent：Alt 缩放分支优先读取 y，y 为零时读取 x。角度和像素增量均兼容。普通滚轮滚动、缩放锚点、UI 布局、GPU 和缓存实现保持不变。

## 必要验证

证据目录 windows-qt/validation/alt-wheel-fix-20261028：

- before-native.txt：真实 Windows 输入路径复现失败，比例不变。
- after-native-1.txt、after-native-1.5.txt：100% / 150% 下，Alt 正反向滚轮放大/缩小、松开后的普通滚动均通过；实际放大从 52.6563% 到 60.5547%。随后 48 次连续事件逐次重绘也通过。
- 原生输入测试仅显式设置 COMPOSITOR_NATIVE_INPUT_TEST=1 才执行。运行于独立临时配置窗口，不触碰用户工程，结束恢复光标与前台窗口，释放自身注入的按键。

## 运行

使用 windows-qt/run/Compositor-Native/启动界面.cmd。交付版本 0.12.5。更新时旧进程仍在运行，旧 exe 已重命名为 Compositor.previous.exe，未终止进程或丢弃未保存内容；请保存工作并关闭旧窗口，再启动新版。仅保留这一个旧 exe，不增加完整运行目录或 ZIP/Setup。

源码回退快照 E:/Compositor-backups/alt-wheel-fix-20261028-033806。未提交推送、未安装到正式目录、未修改用户项目。
