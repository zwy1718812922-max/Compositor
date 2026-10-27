# 0.12.3 窗口拉伸性能修复（2026-10-28）

用户确认卡顿来自刚交付的 0.12.2。本记录替代此前对其拉伸体验的完成判断，不代表用户已验收 0.12.3。布局、按钮位置、普通滚轮上下移动和 Alt + 滚轮缩放保持不变。

## 原因与实现

0.12.2 的 CanvasSurface 使用 QOpenGLWidget，即使内容由 CPU 绘制，也让顶层窗口使用 OpenGL 合成。延迟画布尺寸变化和隐藏画布没有解除这一影响。[Qt 官方说明](https://doc.qt.io/qt-6/qopenglwidget.html#alternatives)描述了顶层窗口的这种行为。

CanvasSurface 改为普通 QWidget。GPU 图层合成保留，通过独立 QOffscreenSurface / QOpenGLContext 完成，结果读回缓存，只在内容、镜头或预览等状态失效时重算。顶层窗口和面板恢复 RasterSurface。连续拉伸时立即更新控件边界、复用已完成画面，在 60 ms 尺寸变化间隔结束后补绘新范围；编辑、缩放和预览完成仍立即使缓存失效。代价是 GPU 内容变化时需要读回结果；本轮没有重测全部大型工程或所有绘画负载。

测量器同步改为观察实际 QWidget 绘制完成计数和已显示文档版本，不再依赖 QOpenGLWidget 的 frameSwapped。

## 必要验证与证据

目录：windows-qt/validation/resize-isolation-20261028。

相同机器、初始编辑器、60 次先缩后放的 Qt 窗口尺寸变更，每次处理事件并刷新 UpdateRequest：

| 系统缩放 | 版本 | 总处理时间 | 单次中位数 | 单次 P95 |
| --- | --- | --- | --- | --- |
| 100% | 0.12.2 | 2539.80 ms | 17.63 ms | 48.36 ms |
| 100% | 0.12.3 | 681.15 ms | 11.05 ms | 14.87 ms |
| 150% | 0.12.2 | 8054.04 ms | 33.60 ms | 590.25 ms |
| 150% | 0.12.3 | 861.66 ms | 15.04 ms | 16.96 ms |

before-1、before-1.5、after-1、after-1.5 的 native-resize.json 保存原始逐次数据。窗口表面类型从 OpenGLSurface(1) 变为 RasterSurface(0)。这测量的是程序驱动的尺寸变更及绘制处理，不是鼠标拖拽帧率承诺，也不代表所有项目表现。

100% 和 150% 各运行四个直接相关 GUI 用例：窗口拉伸、参考布局/滚轮/尺寸、浮动画布/快捷键/资源释放、变换文字/输入法/编辑事务，均通过。参考布局用例在 150% 有超出当前屏幕可用高度的 setGeometry 警告；独立计时用例使用屏幕内尺寸，不使用该布局用例计时。

GPU 专项 hardwarePresentationFallbackAndOwnership 通过：实际 GPU 路径、CPU 回退、编辑/撤销、隐藏/显示、重挂载、多实例和最终资源释放，八个显示状态与 CPU 对照的最大通道差均为 0。证据 gpu/results.txt。没有运行全量测试或生成大型夹具。

## 交付与回退

版本 0.12.3，只通过 scripts/deploy-preview.py 更新 windows-qt/run/Compositor-Native，入口 启动界面.cmd。运行清单 run/preview-manifest.json 记录当前可执行文件 SHA256。不创建 ZIP/Setup，不安装到正式目录，不改用户项目，不提交或推送。

修改前普通文件快照：E:/Compositor-backups/resize-fix-20261028-031528，manifest.json 记录原始文件 SHA256。新增本记录无对应旧文件；其他受改文件可以从快照逐文件恢复再重编译。原生源码仍未跟踪，不得用 git reset/clean 代替此回退。

交付后在移除 SDK / Qt 工具链 PATH 的环境验证诊断版本为 0.12.3、中文 Qt 翻译可用，并通过隔离 startup 计划验证新的绘制完成观察器。证据 deployed-diagnostics.json、startup-deployed/result.json；该启动步骤耗时仅是就绪绘制等待，不是完整冷启动时间。构建与部署 exe SHA256 一致：6a27445772d0e18a4e0904ebcc7b5f2f357fa6fe09820a93c8b8f3e02eb29730。
