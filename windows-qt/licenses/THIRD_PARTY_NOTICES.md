# Compositor 中文版：第三方软件声明

本应用自身源码采用 MIT 许可，见 `Compositor-MIT.txt`。

| 组件 | 本次用法 | 许可材料 |
| --- | --- | --- |
| Qt 6.11.3 Core / Gui / Widgets / Network / OpenGL / OpenGLWidgets / Svg，以及实际分发的 Qt 插件 | 动态链接；采用各模块提供的 LGPLv3 开源选项 | `Qt/<module>/LICENSES`、随包 SPDX 和对应源码 |
| Qt 6.11.3 中文翻译 | `qtbase_zh_CN.qm`，BSD-3-Clause 开源选项 | `Qt/qttranslations/LICENSES` 与对应源码 |
| Little CMS 2.19.1 | 静态链接，颜色管理 | `LCMS2-MIT.txt` |
| zlib 1.3.2 | 静态链接，PNG/分页压缩 | `zlib.txt` |
| libjpeg-turbo 3.2.0（Qt SDK 内置版本） | 静态链接，流式 JPEG 编码 | `libjpeg-turbo/` 的 BSD、IJG、zlib 原文及来源摘要 |
| Microsoft Visual C++ 14.51.36231 x64 Runtime | 程序目录中的原版 release DLL，不运行系统安装器 | `MSVC/` 原许可、来源及逐文件哈希 |
| ag-psd 31.0.3 | PSD 语义/枚举定义的移植与参考，不含 Node 运行依赖 | `ag-psd.txt` |

Qt 内置的 JPEG、PNG、WebP、TIFF、字体/压缩等第三方组件按各自许可使用；完整作者与文件归属记录见随包官方 SPDX 和 Qt 源码。构建工具中的 GPL 许可不能直接推断为本应用运行模块的许可；实际分发清单需要分别核对。

用户可以替换兼容的 Qt 动态库，按原许可修改和重新链接 Qt。相关源码、构建及安装说明见随包源码材料；本程序不增加限制上述权利的条款。依据：[Qt 官方 LGPL 说明](https://www.qt.io/development/open-source-lgpl-obligations)。

可选 AI 运行时/模型和 MCP companion 的依赖分别由其组件清单及原许可管理。主编辑程序不需要 WebView2、Electron 或 Node。最终包还须附实际 Microsoft 运行时的对应分发材料；本文件不是当前版本已经完成打包的证明。
# Native Skia raster image blitting

SkiaSharp.NativeAssets.Win32 4.153.1 supplies `libSkiaSharp.dll` (native x64 C/C++ only). The pinned package SHA256 and matching mono/skia commit are recorded in `third_party/skia-native-lock.json`. Compositor uses the C ABI for bounded filter tile sampling and antialiased clipping. No managed SkiaSharp assemblies, CLR, browser runtime or web editor is included.

See `Skia/SkiaSharp-MIT.txt`, `Skia/Skia-BSD.txt` and the complete `Skia/THIRD-PARTY-NOTICES.txt` for upstream copyright and dependency notices.



原生界面复用旧版Tabler SVG图标，MIT，Copyright (c) 2020-2026 Paweł Kuna；完整许可见Tabler-Icons-MIT.txt。SVG由Qt原生渲染，未引入浏览器。


## Qt Advanced Docking System 4.4.1

Copyright Uwe Kindler and contributors. Used as the replaceable shared library `qtadvanceddocking-qt6.dll`, LGPL-2.1-or-later. Full license: `Qt-Advanced-Docking-System-LGPL-2.1.txt`. Upstream: https://github.com/githubuser0xFFFF/Qt-Advanced-Docking-System, pinned commit `258340842056271ec207f9b112ac5efc45d9b5f5`.

This local delivery includes the corresponding library source and build files in `E:/Compositor-qt/windows-qt/third_party/qtads` (kept once, not copied into every preview). `UPSTREAM.txt` records the local modifications. The DLL can be replaced by an interface-compatible rebuild; no restriction on modification or reverse engineering for debugging library modifications is added. This source directory and license must accompany any future external distribution.
