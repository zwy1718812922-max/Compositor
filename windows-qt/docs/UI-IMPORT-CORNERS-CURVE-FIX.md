# 0.12.6 交互修复

## PSD 导入

导入过程只显示进度条；进度来自读取资源、读取图层、逐层解码、校验合成数据和完成等实际阶段，没有按计时器伪造进度。取消/关闭进度窗口会取消任务。完成后默认保留导入图层，不再显示转换报告、素材对比或逐项素材提示。格式损坏、源 CMYK ICC 缺失仍按错误/必要输入处理。导入不改写源 PSD。

## 原图标

复用 windows/assets/icon.ico 的原始图标，嵌入应用 EXE 的 Windows 资源和 Qt 资源，同时设置窗口图标。固定运行目录提供 Compositor 中文版.lnk，指向当前 EXE 和独立 PreviewProfile；保留旧 CMD 入口。不安装桌面或开始菜单快捷方式。

## 图片圆角手柄

选中单个像素图片并显示变换控件时，图内四个圆点为圆角手柄，外侧方块仍为尺寸变换。拖动圆点实时调整圆角，属性值同步；属性面板的链接开关决定四角联动或单角修改。支持旋转/缩放坐标映射、撤销和 Esc 取消，保留原始像素及已有 cornerRadii 数据结构。

## 曲线实时预览

控制点和内插点模式在落下第一个点后，移动鼠标即可预览到下一点的曲线；预览点是空心圆。点击才固定节点，Enter 只提交固定节点，Esc 取消；续画已有曲线时使用其图层变换坐标。吸附与近首点闭合预览沿用点击逻辑，离开画布清除悬停预览。

## 验证与交付

windows-qt/validation/import-icon-radius-20261028/final-1、final-1.5 的 results.txt 为最终证据。100%/150% 下均为 5 passed，0 failed（含初始化和清理）。覆盖：含不支持混合标识的 PSD 不再弹报告、保留图层与源文件字节；进度单调达到 100；原窗口图标可解码；手柄拖动/联动/单角/撤销/取消/实际圆角像素；两种曲线预览、旋转续画、没有提交临时点。曲线测试从 Qt QWindow 发送无按键鼠标事件，验证自然绘制次数和预览图像变化，未将不稳定的系统前台光标试验当作最终通过证据。

实际截图：psd-progress.png、image-radius-handles.png、curve-hover-penControl.png、curve-hover-penInterpolate.png。EXE 资源图标组为 1。没有全量测试或大型磁盘夹具。

固定运行目录 windows-qt/run/Compositor-Native，版本 0.12.6。入口 Compositor 中文版.lnk 或 启动界面.cmd。没有压缩包、正式安装覆盖或用户项目覆盖，无提交推送。

修改前源文件快照：E:/Compositor-backups/import-icon-radius-20261028-034727。
