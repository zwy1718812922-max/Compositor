> 历史记录：0.12.1 已被用户否定。最新运行入口、修复与证据见 [UI-REFERENCE-FIX.md](UI-REFERENCE-FIX.md)。后续禁止重复生成 ZIP/Setup。

# 0.12.1 原生界面还原记录

当前状态：2026-10-28 已按用户重新指定的第一版 Word 完成圆角与图标实现。最新记录见 [UI-ROUNDED-IMPLEMENTATION.md](UI-ROUNDED-IMPLEMENTATION.md)；本文保留前期还原过程。独立包核验结果以包旁 artifact-verification.json 为准，不代表用户已验收设计。

## 最新依据

先按旧 Windows 0.11 的入口、顺序与实际运行模块还原，再采用用户本轮提供的 Photoshop 拾色器、紧凑按钮和右侧图标边栏参考。参考图保存在 validation/ui-user-references-20261027；不是生图产物。原生实现全部为 Qt Widgets / C++。

## 面板与窗口清单

| 入口 | 实现 / 对照重点 | 检查入口 |
| --- | --- | --- |
| 工作区与左工具列 | 旧菜单/工具顺序、18 px 图标、26 px 按钮、34 px 顶部选项行；右侧三层面板 | familiarWorkspaceKeepsLayerActionsAndLegacyShortcuts |
| 属性 | 身份、可折叠变换、W/X 与 H/Y、比例/翻转/旋转、形状、图片圆角、字符与段落；高级字段折叠 | compactInspectorTransactionsAndAutoSelect / shapeInspectorIndependentCornersAndNoPaint |
| 文字工具栏 | 字体、字号、粗体、颜色、对齐；编辑时才显示取消/完成 | restoredInspectorAndDialogsVisualReview / fractionalTextInspectorAndInlineEditing |
| 曲线属性 | 原版内联重建/连接、预览/应用/取消、参数改变失效、单步撤销 | curveConnectPreviewCancelAndApply / curveRebuildPreviewApplyAndUndo |
| 蒙版与图层 | 密度/羽化/动作、真实缩略图、点击图层或蒙版；有界可见缩略图任务 | restoredInspectorAndDialogsVisualReview |
| 右侧图标边栏 | 历史、属性、信息、画笔、蒙版、字符、段落、调整、色板；收起/展开 | 本轮新增，待实际布局检查 |
| 新建 | 顶部分类、预设卡片、右详细信息、方向/画板、创建/关闭 | newDocumentPhysicalUnitsPresetAndArtboard |
| 拾色器 | 按用户参考的 535×371 紧凑面板；H/S/B、RGB、Lab 通道、Web 颜色、色板、画布/屏幕取色 | restoredInspectorAndDialogsVisualReview / nativeColorPickerSamplingCancelAndSwatches |
| 导出 | 先格式/范围/质量，再保存位置，PNG/JPEG/PSD 共用已有原生后端 | jpegExportDialogQualityCancellationAndPersistence |
| PSD 导入报告 | 保留可编辑图层 / 仅合成预览 / 取消 | 源定位 main-window.cpp 的 psd-warning-dialog |
| 图像/画布大小 | 旧 image-size.js 运行布局：左预览、右参数、底部取消/应用 | cropAndPhysicalCanvasSizeDialogs |
| 图层样式 | 左列表按旧顺序，中参数/预设，右确认/复位/预览；全部十效果共享参数控件 | styleFieldsDefaultsNestedColorAndCancel |
| 填充/渐变/图案 | 色标与当前节点、位置/透明度/删除、角度/长度/预设；嵌套颜色事务 | editFill / 既有填充 UI 用例 |
| 调整 | 普通调整与参数层共用模型；即时预览、取消与一次撤销 | quick-adjust-dialog.cpp / filter-dialog.cpp |
| 滤镜栈 | 左列表及添加/排序，中央预览，右参数/预设；曲线/LUT 保留实际编辑器 | filter-stack-dialog.cpp / 实际截图 |
| 曲线坐标 | 数值输入、Enter/确认与 Esc/取消；重建连接改回内联属性 | curve-operation-dialog.cpp |
| 主体 AI | 左原图/结果预览，右输出/模型/设备/边缘，底部停止/取消/应用 | ai-dialog.cpp；仅查看界面，未重装或推理 |
| 美颜 / AI 组件 | 保留人脸/区域/参数与已有运算链；统一紧凑外观与按钮 | beauty-dialog.cpp / ai-setup-dialog |
| 首选项 / 帮助 | 界面画布、性能最近项目分组；保存/取消/恢复默认与开始创作 | preferencesPersistInIsolatedProfile / help-dialog |
| 小型提示 | 重命名、组目标、预设名称、关闭未保存、替换、恢复、错误提示采用共用原生样式 | PromptStyleFilter；保留默认按钮/拒绝语义 |
| 文件选择 | Windows 原生选择器，保留系统导航/过滤器/覆盖确认 | QFileDialog 入口；不仿绘资源管理器 |

## 当前证据

- ui-restoration-20261027-232437：真实窗口、JPEG 导出参数/取消/质量字节、样式所有参数/嵌套颜色、生命周期；6 passed / 0 failed（含初始化清理）。
- ui-compact-20261027-233239：用户参考拾色器/紧凑布局、AI 窗口、曲线/LUT、圆角真实像素、数字拖调提交/取消撤销、移动自动选择、曲线连接重建、颜色采样；7 passed / 0 failed（含初始化清理）。
- 新增右侧边栏后还需最终编译、定向交互和截图检查。未重跑 Core 全套、96MP、性能、AI 模型安装和推理。

## 明确的产品差异

- 用户参考图含 Photoshop 专有面板入口。此版边栏连接 Compositor 实际提供的面板，蒙版入口不会假装成尚不存在的仿制源功能。
- 拾色器保留额外的画布/屏幕取色小按钮，关闭窗口或 Esc 取消；CMYK 数值使用当前 ICC，可能与参考图的其他色彩配置不同。
- 新增原生高级能力收在折叠区域；系统文件选择保持 Windows 原生。
- 本机验证不代表真实混合多屏/HDR或所有硬件；不宣称用户已经认可操作习惯。

## 保护范围

实现只在 E:/Compositor-qt / codex/qt-native-migration。原 E:/Compositor、固定回退标签、原安装、用户项目和 AI 安装不改。无提交、推送和正式安装。
