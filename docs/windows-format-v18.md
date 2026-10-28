# Windows 原生项目格式 v18

C++/Qt 0.14.0 默认写入 `.ccompx` v18，继续读取 v16、v17 容器和 v1–v15 JSON。macOS `.comp` 与 `ProjectManifest.current` 不变。

## 容器和资源

沿用 [v17](windows-format-v17.md) 的资产索引、SHA256、边界/不重叠检查与 48 字节页尾。头为 `CCOMP18\n`，尾标记 `CCEND18\n`，项目 `version=18`。资产 PNG/blob 布局、每资产 512 MiB 与清单 32 MiB 上限不变。旧版程序不能打开 v18。

`Layer.attachments` 继续以名称→资产 SHA256 引用去重的 blob；`pattern/<id>` 存 PNG 预览，`psdPattern/<id>` 存原始 Patt 记录。智能对象仍用 `smartSource`。v18 每图层最多 128 个附件，兼容多重描边和多个图案。大附件仍共享映射文件的拥有者，最后引用释放后解除映射和删除临时文件。

## 智能对象几何

`smartObject.quad` 保存非仿射四边形；可选 `affineQuad` 独立保存 PSD Trnf，防止非仿射导出覆盖原矩阵。`descriptor` 继续保留原始 warp/quiltWarp、bounds、阶数、分割线和网格。

描述符新增可往返的 `_type="ObAr"` 对象，带 `_classID`、`_name`、`items`；每项有 type、units 和双精度 values。最多 64 个分量、每分量 65536 个数，解码时校验有限值与边界。v18 智能对象元数据上限 1 MiB。它是数据，不执行脚本。

源内容回写会按单片 Bézier 或非等距 quilt 分片重建缓存，并保留原网格坐标、外层变换、蒙版和样式；换入不同尺寸内容采用源 UV 映射，不把旧控制点强行改成新像素坐标。二至四阶网格、透视外框与圆柱预设有对应重绘路径。自适应细分有数量上限，三角形按输出瓦片分桶，曲面使用 2×2 采样。支持取消。

## 多重样式

既有 `styles.<kind>` 主对象保留，新增可选 `additional` 数组，最多九个额外实例；不允许嵌套 additional。数组顺序从顶到底，绘制时从底到顶合成。每项独立启用、参数、原始 `_psd` 和 `_baseline`；导出只覆盖与 baseline 相比发生变化的字段，保留未改的高级定义。`psdEffects` 元数据上限在 v18 为 1 MiB。

新增参数包括 fxContour（2–256 个归一化节点）、noise、range、soften、gradientScale、offsetX/Y、patternId、patternScale、patternAngle、phaseX/Y、strokeFill、bevelStyle、highlightBlend、shadowBlend。逐实例执行范围/颜色/渐变校验。图案解码限制单边 8192、16 MP，按内容摘要缓存，工作线程的解码缓存最多 64 MiB。

v18 的二进制资源、多重样式和高级参数不静默写入 v15。旧格式另存会明确拒绝并要求 `.ccompx`，原文档仍可编辑。读取旧项目时保留原数据，升级后保存为新容器。

格式能保留某个 Photoshop 描述符，不等于本机渲染已完整实现该描述符；实际支持范围与像素差异见交付说明。
