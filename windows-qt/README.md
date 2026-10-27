# Compositor 原生 Qt 迁移

工作区 `E:\Compositor-qt`，分支 `codex/qt-native-migration`。目标为独立 C++20 / Qt Widgets 编辑器；当前在持续实施中，尚未完整迁移，不作为最终发行。

旧版工作区和正式安装均保留。回退见 `../docs/native-qt-rollback.md`；任务范围见 `../NATIVE_CPP_QT_MIGRATION.md`。

## 开发

在 PowerShell 的 `E:\Compositor-qt`：

```powershell
python windows-qt/scripts/prepare-qt.py
python windows-qt/scripts/prepare-native-deps.py
python windows-qt/scripts/prepare-skia.py
powershell -NoProfile -ExecutionPolicy Bypass -File windows-qt/scripts/build.ps1 -Configuration Release -Test
powershell -NoProfile -ExecutionPolicy Bypass -File windows-qt/scripts/validate.ps1
```

SDK 已存在时无需重新下载；准确版本和归档 SHA 位于 `third_party/qt-sdk-lock.json`。MSVC、CMake 复用当前安装。私有 Qt 不修改系统设置。

滤镜瓦片的图像采样和边缘绘制使用固定版本的原生 Skia C 接口，锁定位于 `third_party/skia-native-lock.json`。准备脚本只提取 Win64 原生 DLL 和对应头文件，不安装 .NET；滤镜算法、文档与界面仍由 C++/Qt 持有。许可和完整第三方声明位于 `licenses/Skia/`。

运行开发版时将 `windows-qt/.tools/bin` 临时加入当前进程 PATH，然后启动 `windows-qt/build/Release/Release/Compositor 中文版.exe`。Qt Test 使用软件事件和隔离 offscreen 平台，不控制全局鼠标。

`docs/feature-matrix.md` 记录完整范围；`docs/migration-progress.md` 记录继续入口；验证原始文件写入 `validation/<run>/`。没有本轮证据的能力不能计为完成。
