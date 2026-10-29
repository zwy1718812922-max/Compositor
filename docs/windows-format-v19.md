# Windows 原生项目格式 v19

C++/Qt 0.18.0 默认写入 `.ccompx` v19，继续读取 v16/v17/v18 容器和 v1–v15 JSON。macOS `.comp` 与 ProjectManifest.current 保持不变。

沿用 v18 的资源索引、SHA256、边界检查和48字节页尾。头为 `CCOMP19\n`，尾标记 `CCEND19\n`，清单中项目 `version=19`。其他资源结构和容量上限保持。

## 调色曲线插值

调整图层 `adjustment.values` 和曲线滤镜 `filters[].values` 可保存 `interpolation`：`smooth` 为保形三次 Hermite 插值，`linear` 为分段线性。字段缺失时沿用旧线性行为。`points` 仍按 RGB/red/green/blue 保存2–32个控制点，输入严格递增、端点为0和255。

平滑曲线逐控制点通过，一阶导数连续；局部极值及平坦区的切线为零，减少过冲。编辑器与渲染器使用同一采样器；RGB总曲线与各通道曲线顺序保持，渲染每次预计算256级映射。

旧项目读取不自动改变原控制点或补写smooth；在UI中编辑控制点或应用预设才启用平滑。新建曲线默认平滑。参数在正常编辑/撤销事务中保存。

含smooth曲线的项目不允许另存旧版JSON `.ccomp`，明确提示使用 `.ccompx`，避免旧程序静默渲染成折线。v18及更旧程序不能读取v19容器。PSD使用其自身曲线描述，本轮不保证Photoshop与保形插值逐像素一致。
