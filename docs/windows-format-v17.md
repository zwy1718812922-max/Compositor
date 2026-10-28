# Windows v17：内嵌智能对象与文字混合

原生 C++/Qt 0.13.0 默认保存 `.ccompx` v17；继续读取 v16 容器和 v1–v15 JSON。macOS `.comp` 和 `ProjectManifest.current` 不变，因为它们不使用 Windows 的格式。

## 容器

沿用 v16 的布局、48 字节页尾、SHA256 校验和不重叠资产索引。头为 `CCOMP17\n`，尾标记为 `CCEND17\n`，项目 `version=17`。PNG 资产继续包含 width/height；任意二进制资产使用 `kind="blob"`、id（内容 SHA256）、offset、length。两种资产都校验摘要及边界，像素引用在解码时校验 PNG 和引用尺寸。相同内容去重。

图层 `attachments` 是名称到资产 SHA256 的映射；`smartSource` 存放原始内嵌源文件。它不存放绝对路径，不执行文件或从外部读取链接。读取后保存在独立 Layer 附件中，撤销/重做与快照一起共享。4 MiB 以上的源保存到应用自行创建的临时文件并映射读取，随快照释放，不设置新的图层内存门槛；原容器每个资产 512 MiB 的格式限制不变。撤销历史的独立源数据软预算为 512 MiB；超过预算时淘汰最旧记录，保留最近一次撤销。PNG 继续使用分页像素池。

`smartObject` 包含 id、name、原始 PSD descriptor、version 和四个相对缓存像素原点的 quad 坐标。画布使用缓存像素；编辑内容独立打开内嵌 PSD 或图片，保存时生成更新的内嵌 PSD 并重建关联实例的缓存，保留外层变换、蒙版、样式。透视四边形支持回写；复杂变形有明确拒绝信息，保持父文档不变。缺失源保持缓存，可以替换内容。

PSD 交换读写 SoLd/SoLE 与 lnk2/lnk3/lnkD，导出更新四边形并写入内嵌源。PNG/JPEG/TIFF/WebP 源可打开，嵌套 PSD 受当前 PSD 解码范围约束。链接型或其他外部格式不会自动访问原文件；不支持的格式可替换内容或显式栅格化。

## 文字

可选 `textBlendGamma` 为 0–10；0 或缺省沿用常规混合。导入 PSD 文字默认 1.45，使用 sRGB → 线性 → Gamma 工作空间进行独立文字混合。当前独立混合应用于无样式、无剪贴的普通文字层；复杂组合保留后备路径。

可选 `textOptions`：eastAsianSpacing（standard/proportional/half）、kerning、ligatures、contextual、digits（latin/arabic/extended）。OpenType 功能由字体实际支持情况决定。数字显示替换不改原始字符串或 UTF-16 索引。文字绘制、光标、点击位置和选区共用行片段布局。

PSD 支持普通段落缩进、段前段后、字距、行距与七种对齐的可编辑导出；语言或列表排版在 PSD 中导出为独立缓存像素，原生项目保留参数。不同字体引擎重排仍可能不同。不得将本格式描述为完整 Photoshop 引擎。

## 旧格式

v16 及旧程序不能打开 v17。显式保存 `.ccomp` 仍写 v15；存在智能对象、文字混合或语言选项等新语义时拒绝有损保存，提示使用 `.ccompx`。用户可自行选择栅格化后另存，程序不静默丢失源内容。不覆盖输入 PSD。
