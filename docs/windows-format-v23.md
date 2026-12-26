# Windows 原生工程 v23

Prism Photo Studio 0.27.0 使用 `CCOMP23\n`、`CCEND23\n` 和清单版本 23。容器结构、路径编码、索引、摘要和命名选区沿用 [v22](windows-format-v22.md)。以下数据会触发 v23，未用到它们的工程按内容选择 v19～v22。旧版程序不能打开 v23。保留原工程，使用新功能后请另存为 .ccompx。

- 画板的 `sharedBackground` 标记背景联动。共享页眉和页脚使用 `masterRole`（header 或 footer），`pageTemplate` 存储含可选页码标记 `{n}` 的原文，`text` 存储当前页文字。
- 图片框的 `frameSource` 附件保留内嵌原图。重新取景时读取原图，交付工程时注意附件也会随文件分发。
- 像素层的 `filterAlpha` 为 true 时，同名附件保存图层局部坐标的灰度 PNG。0 表示不应用滤镜，255 表示完整应用，其他值用于混合。旧的硬边路径仍可读取。
- 局部液化的 `liquifySelection` 附件保存选区 PNG，配合原始图像、变形网格和已应用像素摘要恢复编辑状态。
- `shape.meshColors` 按行存储 2×2 至 8×8 的方形网格颜色。可选的 `meshX`、`meshY` 为从 0 到 1 严格递增的列、行位置，省略时均分。
- `shape.coloredPaths` 由带 `path` 和 `color` 的对象组成，用于保留文字转轮廓时的分段颜色。

视口和解码缓存独立于工程，可删除重建。历史版本如需回退，先另存工程并核对旧客户端可读性。
