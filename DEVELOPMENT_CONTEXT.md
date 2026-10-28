# 当前状态：原生 C++/Qt 0.14.0（2026-10-28）

实现目录 E:/Compositor-qt，分支 codex/qt-native-migration。E:/Compositor 原工作树、用户原项目及正式安装目录不动。
用户最新授权：继续补齐，重点复杂变形智能对象和高级图层效果；完成后更新原运行目录并提交 Git，不推送，不生成压缩包，不逐阶段询问，非必要测试不做。
AGENTS.md 的 Swift/macOS 部分适用于原项目；Windows 原生容器单独版本化，macOS ProjectManifest.current 不变。

## 本轮交付

- 0.14.0，固定运行目录 windows-qt/run/Compositor-Native，入口 Compositor 中文版.lnk / 启动界面.cmd，沿用 PreviewProfile。
- 智能对象新增 ObAr 描述符交换；自定义 Bézier 包络、二至四阶曲面、非等距 quilt 分割网格以及圆柱预设可回写内容。保留原网格、仿射/非仿射框、变换、蒙版、样式和关联源；新内容尺寸用UV映射，不改坏原控制点。
- 细分与三角形数量有界，三角形按瓦片分桶，曲面2×2采样，支持取消。复杂内容仍后台运行，不恢复顶层QOpenGLWidget。
- 8位PSB读取补充64位区段/大块和RLE行表；内嵌PSB尾部冗余字节单独容错，普通打开EOF检查保留。输出仅PSD v1。
- 投影、内阴影、颜色叠加、渐变叠加和描边支持最多十个同类实例、独立启用/增删/排序；对话框一次确定/一次撤销，取消恢复。修改单项只覆盖导入基线中的变化字段，不清掉其他高级定义。
- 内嵌图案RGB/灰度/索引色八位通道解码、载入图片、预览、原生资源保存及Patt导出；图案叠加、描边与斜面纹理使用真实图案。本机样式预设随附图案，原2MiB库限制明确提示；项目不受此预设大小限制。
- 新增轮廓、杂色、范围、渐变缩放/偏移、斜面软化、内外斜面/浮雕、渐变/图案描边与26种效果混合。图层本体混合范围保留。导入描边覆盖偏差修正。
- 原生格式v18；继续读v16/v17容器和旧v1–v15；旧版程序不能读v18。新样式/资源拒绝有损另存旧.ccomp。

## 证据与结果

详见 windows-qt/docs/RELEASE-0.14.0.md、PSD-ADVANCED-EDITING.md、REQUIREMENTS-FIX-STATUS.md、docs/windows-format-v18.md。
windows-qt/validation/advanced-psd：focused-final 7 passed、ui-accept-undo-final 3 passed、core-final 21 passed（均含初始化/清理，core含数据行）。没有全量/容量/AI回归或新依赖。
real-review.json：原用户3508×4961 PSD，全幅RGB MAE 0.043956314/255、最大4；源SHA256 b05e847e91443d767630588e78bb1303e62bc3a6f92fba1a09d1065dd1cd6ef7未变。36对象/32像素/21智能对象/9文字/4组，源编辑和撤销重做、蒙版及原生/PSD往返通过。
公开双描边PSD：RGB平均差从12.570313降到0.002604，最大从128降到1；公开智能对象与圆柱原始缓存打开平均差0。圆柱同源重绘平均差约1.115855，边缘仍有差异，不能称为重绘像素完全相同。含噪点渐变样本仍约18，未标为颜色通过。
真实截图 actual-multi-effects-dialog.png、actual-cylinder-content-updated.png、actual-upstream-smart-workspace.png；总览 outputs/advanced-psd-20261028/index.html。是实际Qt窗口，非生图。
最终交付EXE独立诊断与真实PSD打开见 deployed-diagnostics.json、deployed-real-result.json；最终摘要见交付说明及run/preview-manifest.json。
源码回退点beccfc4；旧EXE/配置最小备份 E:/Compositor-backups/native-0.14.0-20261028。最终提交见git log，不推送。outputs既有报告未跟踪，validation/run/SDK仍忽略，不自动清理或reset。

## 持续产品约定

视觉依据 outputs/ui-review-20261027/Compositor全套UI设计审核稿.docx 第一版；中灰、紧凑、全控件圆角、重绘小图标，保留按钮位置/快捷键/操作习惯。不复用Adobe图标，不擅自改布局。
普通滚轮上下滚动，Alt+滚轮缩放（含Windows横轴变换）；窗口拉伸缓存显示。图片圆角悬停手柄、曲线实时预览保留。
窄边栏在画布与右栏之间、独立向左展开，点击其他位置不收起；再次点图标/收起按钮关闭。停靠、浮动、拖放组合、分隔调宽、布局/工作区保存与导入导出保留。
仅用 scripts/deploy-preview.py 原位更新；禁止例行package.py制造ZIP/Setup、复制多套运行目录、覆盖正式安装或用户工程、自动终止未保存的用户进程。使用已有工具链，不重复安装。
画笔升级/Krita移植仍按迁移任务书暂缓。既有0.13.0文字/光标/数值拖动/GPU与AI结果保留，历史证据 psd-completion。

## 不能夸大为已完成的边界

没有网格的其他特殊预设、操控变形/液化/智能滤镜、全部外链格式、16/32位图像仍未完整支持。不支持的回写保留父文档并报错。PSD/PSB仍单边16384、文件≤2GiB；非sRGB RGB需转换，CMYK文档需ICC。
噪点渐变、CMYK/Lab图案、所有斜面技术/光泽轮廓、跨图层高级混合及非隔离样式合成仍有限制。当前样式是隔离表面合成，保存描述符不等于预览完整。混合文字样式和部分语言/列表PSD输出保留此前缓存边界。
GPU复杂组/蒙版/样式/CMYK等走CPU；没有声称全部滤镜GPU化。新对象位置尺寸依本次绘制手势，不把旧OPEN02记忆坐标套到新对象。
不能声称整份原需求或全部Photoshop兼容已经完成；以实际证据与交付说明为准。

## 继续入口

先看0.14.0交付说明中的支持范围和真实误差，再按用户具体反馈处理；不要重扫全库、重复既有研究或容量测试。
更早历史在 windows-qt/docs/DEVELOPMENT-HISTORY-BEFORE-0.13.0.md 与git历史；其中暂停实现、不提交、未跟踪源码和旧打包要求已被最新授权覆盖。
