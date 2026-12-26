# Prism Photo Studio · Compositor

**Windows x64 中文图像编辑器**，适合修图、分层合成和海报排版。可以打开 PSD 继续编辑，把图层、蒙版和文字保存在本地工程中，再按交付需要导出图片或 PSD。

[**下载安装包 · 0.27.1**](https://github.com/zwy1718812922-max/Compositor/releases/download/windows-v0.27.1/PrismPhotoStudio-0.27.1-x64-Native-Setup.exe)　·　[更新说明与校验文件](https://github.com/zwy1718812922-max/Compositor/releases/tag/windows-v0.27.1)　·　[使用指南](https://github.com/zwy1718812922-max/Compositor/blob/windows-v0.27.1/windows-qt/docs/native-user-guide.md)　·　[报告问题](https://github.com/zwy1718812922-max/Compositor/issues)

Prism Photo Studio is a native Windows image editor based on [Compositor](https://github.com/robbietilton/Compositor). Built with C++20 and Qt 6, it supports layered editing, masks, painting and PSD import/export. The Windows app includes Simplified Chinese and English interface options.

## 0.27.1 新增功能

在「文件 → 制作与交付」中打开工作区、文字排版、共享画板、印刷预检、矢量工具和自动化。按 **Ctrl+Shift+P** 搜索命令。[操作指南](https://github.com/zwy1718812922-max/Compositor/blob/windows-v0.27.1/windows-qt/docs/native-user-guide.md) 介绍了快捷键和交付流程。

- 大图优先显示当前视口，复用本地解码缓存。缩放、平移和切换图层时优先更新画布。
- 路径文字、混排转轮廓、可再次编辑的局部液化和软滤镜蒙版。支持常见 PSD 实色矢量复合路径及 SVG 线性渐变。
- 展板可共享页眉、页脚和背景，印前按成品裁切线检查安全区，选用印厂 CMYK ICC 输出多页 PDF。发送印厂前请按其标准预检。
- 新增本地自学习放大、主体分割与贴图，支持任务历史、对比和独立结果层。外部服务需要自行配置并逐次确认。
- 新功能按需写入 [v22](https://github.com/zwy1718812922-max/Compositor/blob/windows-v0.27.1/docs/windows-format-v22.md) 或 [v23](https://github.com/zwy1718812922-max/Compositor/blob/windows-v0.27.1/docs/windows-format-v23.md)，升级前请保留原件。Windows 包未签名，可对照发行页的 SHA256SUMS.txt 校验。

## 开始使用

1. 关闭正在运行的 Prism Photo Studio，运行上方安装包。已有原生版可安装到原目录。日常编辑无需安装 Qt、Node.js 或 Electron。
2. 打开图片或 PSD。按住空格拖动画布，使用 <kbd>Alt</kbd> + 滚轮缩放，按 <kbd>Ctrl</kbd> + <kbd>T</kbd> 变换图层。
3. 先另存为 `.ccompx`，保留可编辑的原稿。导出 PSD 前查看兼容性提示，部分效果或图层需要合并。

## 编辑功能

| 工作场景 | 可用工具 |
| --- | --- |
| 抠图与合成 | 选区、图层蒙版、混合模式、图层组、边缘调整 |
| 照片处理 | 曲线、色彩分级、白平衡、可编辑滤镜、修复工具 |
| 设计与排版 | 中文段落文字、文字变形、钢笔曲线、矢量形状、画板和参考线 |
| 大图编辑 | 分块处理、优先显示当前视口、后台准备缩略图、按需释放缓存 |

**查看缓存**　打开「文件 → 内存、显存与磁盘缓存」，查看编辑器管理的像素分页、OpenGL 纹理和临时磁盘用量。释放内存可能增加磁盘占用。清理闲置缓存会保留当前编辑、撤销记录和恢复副本。

**工程兼容性**　普通工程使用 [v19](https://github.com/zwy1718812922-max/Compositor/blob/windows-v0.27.1/docs/windows-format-v19.md)。命名选区的 PNG 经 Base64 编码后合计超过 8 MiB 时使用 [v20](https://github.com/zwy1718812922-max/Compositor/blob/windows-v0.27.1/docs/windows-format-v20.md)，需要 0.18.33 或更新版本。升级前请备份重要工程。

## 源码与贡献

Windows 原生版在 [codex/qt-native-migration](https://github.com/zwy1718812922-max/Compositor/tree/codex/qt-native-migration/windows-qt) 分支持续开发。[本次发行源码](https://github.com/zwy1718812922-max/Compositor/tree/windows-v0.27.1/windows-qt) 与安装包对应。

```sh
git clone --branch codex/qt-native-migration https://github.com/zwy1718812922-max/Compositor.git
cd Compositor
```

- [构建与测试](https://github.com/zwy1718812922-max/Compositor/blob/windows-v0.27.1/windows-qt/README.md) · [Qt 原生 CI](https://github.com/zwy1718812922-max/Compositor/actions/workflows/windows-native.yml?query=branch%3Acodex%2Fqt-native-migration) · [工程格式](https://github.com/zwy1718812922-max/Compositor/blob/windows-v0.27.1/docs/windows-format-v23.md)
- 提交问题时请附上应用版本、Windows 版本、复现步骤和预期结果。遇到大图卡顿时，请补充画布尺寸、图层数和具体操作。请勿上传含隐私的原稿或密钥。
- 项目沿用上游 [MIT 许可证](LICENSE)，保留原作者版权声明。第三方组件见[许可清单](https://github.com/zwy1718812922-max/Compositor/blob/windows-v0.27.1/windows-qt/licenses/THIRD_PARTY_NOTICES.md)。

## 其他版本

[旧版 Windows 客户端](windows/README.zh-CN.md) 使用 WebView2 或 Electron。原版 macOS 的下载和构建方式见下方上游说明。

<details>
<summary>原版 Compositor · macOS 安装、功能与构建说明</summary>

以下为上游项目的介绍与安装信息；链接指向原作者发布的 macOS 版本。

Adobe Photoshop costs too much and tools like GIMP don’t feel familiar enough for me to stay in flow. That’s why I built Compositor.

The goal was to create a full-featured image editor that is completely free and open source. I used to use Photoshop for compositing and post-processing, so Compositor is built around that workflow - with the tools needed to create a pixel-perfect final image.

Because it’s open source, you can download the Xcode project and add, remove, or modify any feature to fit your workflow.

## Installation

### Download
Get Compositor from [robbietilton.com/compositor](https://robbietilton.com/compositor), or download the latest release directly from [GitHub Releases](https://github.com/robbietilton/Compositor/releases/latest).

### Homebrew

```sh
brew install --cask robbietilton-compositor
```

## Features

### Layers
- Layers and folders, with opacity and Photoshop's full set of blend modes in its order — a folder's opacity dims everything inside it
- Layer masks: paint, fill, invert, blur and feather them anywhere on the canvas, past the layer's own pixels; link or unlink them to transform a mask on its own
- Clipping masks and folder masks
- Adjustment layers: Hue/Saturation, Levels, Curves, Exposure, Gradient Map, Grain, Black & White, Color Balance, Invert, Gaussian Blur, Motion Blur and Noise
- Layer effects: Stroke, Drop Shadow, Color Overlay, Inner Shadow, Outer Glow and Inner Glow, rendered on the GPU and editable at any time
- Merge Down, Merge Layers and Merge Group (⌘E)
- Duplicate, rename inline, reorder and nest by drag and drop; Option-drag to duplicate; a right-click menu in the Layers panel
- Copy and paste whole layers and folders (⌘C/⌘V with no selection), within a project or between projects, or drag them between projects

### Transform
- Non-destructive move, scale, rotate and flip — images keep their full resolution however small you make them
- Free distort (⌘-drag a handle), with Shift to lock to an axis
- Transform several layers, or a whole folder, together
- Snapping to canvas and layer edges and centers, with guides
- Exact values for position, size, scale and angle, stepped with the arrow keys
- Flip Layer and Flip Canvas, horizontal and vertical

### Selections
- Rectangle and Ellipse Marquee, Freehand and Polygonal Lasso, and the Magic tool — Wand selects by color, Object traces whatever you click (Tab switches)
- Select Subject, and Expand, Contract and Feather on any selection
- Add to and subtract from selections, move the outline, or move and duplicate the pixels inside
- Load a layer's pixels or a mask as a selection
- Content-Aware Fill, which can also extend an image past its edges

### Painting and retouching
- Brush with size, hardness, opacity and smoothing, in Paint or Erase mode (B and E), and Shift for straight lines
- Spot Healing Brush (content-aware)
- Clone Stamp, aligned or not, sampling one layer or all of them
- Blur tool, on pixels or masks
- Gradient tool and Shape tool (rectangles, rounded rectangles, ellipses and lines), which stay editable rather than being rasterized
- Type tool (T): inline multiline editing in draggable, resizable paragraph boxes; font, size, color, alignment and spacing in the tool header; transform text and use it as a clipping mask
- Eyedropper and a full color picker

### Adjustments and filters
- Camera Raw filter: light, color, curves, color mixer, color grading, detail, optics and geometry, in a panel beside the canvas
- Levels (with Auto), Curves, Hue/Saturation, Exposure, Gradient Map, Grain, Black & White, Color Balance and Invert
- Gaussian Blur and Motion Blur that spread past a layer's edges
- Add Noise, Vignette, Bloom / Glow, Dither, Scanlines, Tonal Contrast, Lens Correction and Remove Background
- Live previews, limited to the selection when there is one
- Last Filter (⌃⌘F) runs the last filter again with the same settings

### Canvas and files
- Multiple projects in tabs
- Search Commands (⌘F): find every menu command and tool by name, as in Raycast or Obsidian, and run it with Return
- Toggle Fullscreen (F): the canvas alone on black over the whole screen, with every panel put away; F or Esc brings them back
- Rulers (⌘R), guides dragged from them, a layout grid with adjustable spacing and subdivisions, and Snap To for guides, grid, layers and document bounds
- Crop with snapping, ratios including 3:4 and 9:16, and Option for symmetric cropping; with a selection, the crop starts at it
- Canvas Size, Image Size and Trim
- A Navigator minimap in the canvas's corner from 300% zoom: the whole document in small with a box around the view; click or drag to move there (View › Navigator)
- Sharp high-quality downsampling when zoomed out, and a pixel grid when zoomed in
- Import JPEG, PNG, HEIC, TIFF, SVG, camera RAW (with a develop step first) and Photoshop PSD and PSB (8-bit RGB; not CMYK). Photoshop folders, masks, blend modes, fill rectangles/ellipses, and simple horizontal text stay editable; other vectors and vertical text become pixels. A conversion report is shown before anything is applied.
- Large documents: the memory budget scales with your Mac, and a Photoshop file too big to open has its layers cropped to the canvas instead
- Export PNG (⇧⌘E), Export JPEG (⇧⌥⌘S), and Export As (⇧⌥⌘W) for PNG, JPEG or a one-page PDF at the print size, scaled if you like, with a live preview, JPEG quality and file size; Copy Merged
- Keep working while a project saves
- Photoshop-style keyboard shortcuts throughout, remappable in Edit > Keyboard Shortcuts
- Drag a number's label to scrub its value, as in Photoshop
- Automatic updates, signed and notarized

### Works with AI agents
- AI agents and scripts can build and edit projects directly: a `.comp` is a folder of PNG layers and a manifest, and an open project updates live as it's written. See [Writing Compositor projects](docs/writing-comp-files.md)

## Requirements

- macOS 26.0 or later on a Mac with Apple silicon
- Xcode 26 or later (to build from source)

## Translations

Compositor is English only for now, and translation pull requests aren't being accepted. It's maintained by one person, every new string would need translating from then on, and translations in languages I don't read can't be reviewed. I'll revisit this once the app settles; until then, please don't open localization PRs.

## Building

Open `Compositor.xcodeproj` and run the **Compositor** scheme.

## Releasing

`scripts/release.sh` builds a Release version, signs it with Developer ID, notarizes and staples it, and packages it into `dist/Compositor-<version>.dmg`.

It needs, all kept outside this repository:

- a **Developer ID Application** certificate in the login keychain
- notarization credentials saved with `xcrun notarytool store-credentials "compositor-notary" …`
- [`create-dmg`](https://github.com/create-dmg/create-dmg) (`brew install create-dmg`)

## License

MIT — see [LICENSE](LICENSE).

中文许可说明见 [开源许可说明](docs/license.zh-CN.md)。原项目版权声明保留；Windows 移植及后续修改同样采用 MIT 许可证，第三方组件遵循各自许可证。

</details>
