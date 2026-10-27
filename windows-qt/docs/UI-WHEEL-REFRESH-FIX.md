# 0.12.4 滚轮画面停止刷新修复

0.12.3 用户反馈滚动、缩放卡死。复现结果是事件已更新镜头，但实际画布没有重绘。CanvasSurface 是完全覆盖 CanvasView 的不透明子控件，因此 CanvasView 上的 QWidget::update() 被裁掉，父 paintEvent 没有机会转发更新。

CanvasView 现在将无参数 update() 请求直接送到 CanvasSurface；没有该子控件时保持 QWidget 路径。现有滚轮、编辑、预览回调及选区覆盖层的 CanvasView 更新入口均覆盖。没有改变布局、GPU 合成、项目格式或滚轮语义。排查时考虑过同步合成开销，但本次证据确认的直接缺陷是更新请求丢失，没有扩展为异步渲染架构改造。

验证目录：windows-qt/validation/wheel-fix-20261028。

- before/natural-frames.txt：修复前 48 次事件后绘制次数 2 → 2，自然绘制断言失败。before/wheel.json 的低耗时来自没有绘制，不是性能成绩。
- after-1/results.txt、after-1.5/results.txt：连续 48 次事件逐次检查自然绘制，2 → 50；普通滚动不改变比例，Alt 缩放保持锚点，文档元数据不变。没有用截图或同步 repaint 强制触发这一检查。
- 2400×1800 三层图片样本：100% 总时间 428.34 ms，P95 16.22 ms；150% 总时间 423.54 ms，P95 17.02 ms。样本未写入磁盘，没有大型新夹具。这不代表所有用户项目的帧率。
- 两档缩放下窗口拉伸、变换文字输入/事务均通过。GPU 专项 gpu-results.txt 八个画面与 CPU 最大通道差均为 0。

版本 0.12.4；固定运行入口 windows-qt/run/Compositor-Native/启动界面.cmd，回退源文件快照 E:/Compositor-backups/wheel-fix-20261028-032925。没有 ZIP/Setup、正式目录安装、用户项目修改或 Git 提交推送。
