# Prism Photo Studio 0.27.1 · Windows x64

[制作与交付工具](docs/native-user-guide.md)支持路径文字、多画板、印前检查、矢量编辑与批量设计。工程按需采用 [v22](../docs/windows-format-v22.md) 或 [v23](../docs/windows-format-v23.md)，请保留旧版可打开的备份。

Windows x64 原生编辑器，使用 C++20 和 Qt Widgets。参考[用户指南](docs/native-user-guide.md)和[第三方声明](licenses/THIRD_PARTY_NOTICES.md)。

## 构建与启动

在 Windows 上安装 Visual Studio 2026 的 C++ 桌面开发工具、支持该生成器的 CMake 和 Python 3.14。确保 PowerShell 可运行 `python`、`cmake` 和 `tar`。在仓库根目录运行以下命令。

```powershell
python windows-qt/scripts/prepare-qt-locked.py
python windows-qt/scripts/prepare-native-deps.py
python windows-qt/scripts/prepare-skia.py
powershell -NoProfile -ExecutionPolicy Bypass -File windows-qt/scripts/build.ps1 -Configuration Release
$env:Path = "$PWD/windows-qt/.tools/bin;$env:Path"
& ./windows-qt/build/Release/Release/PrismPhotoStudio.exe
```

首次准备依赖需要联网。Qt SDK 的版本和 SHA-256 见 [qt-sdk-lock.json](third_party/qt-sdk-lock.json)。脚本将 SDK 放在项目内的 `.tools` 目录。运行测试时，可选择指定测试程序。

```powershell
python windows-qt/scripts/verify-native-suite.py --suite core_tests
```

滤镜瓦片的图像采样和边缘绘制使用固定版本的原生 Skia C 接口，锁定位于 `third_party/skia-native-lock.json`。准备脚本只提取 Win64 原生 DLL 和对应头文件，不安装 .NET；滤镜算法、文档与界面仍由 C++/Qt 持有。许可和完整第三方声明位于 `licenses/Skia/`。
