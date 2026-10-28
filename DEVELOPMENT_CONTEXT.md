# 当前状态：原生 C++/Qt 0.13.0（2026-10-28）

实现目录 E:/Compositor-qt，分支 codex/qt-native-migration。E:/Compositor 原工作树及正式安装目录不动。
用户最新授权：补齐需求报告的问题，重点真实 PSD 颜色及高级分层编辑，更新原运行目录并提交 Git；不推送，不生成压缩包，不覆盖用户项目，不逐阶段询问，非必要测试不做。
AGENTS.md 中 Swift/macOS 说明适用于原项目；Windows 原生容器单独版本化，macOS ProjectManifest.current 不变。

## 本轮结果

- 版本 0.13.0；同一运行目录 windows-qt/run/Compositor-Native，入口 Compositor 中文版.lnk 或 启动界面.cmd。
- 修正 PSD FX 尺寸/距离二次缩放及文字 Gamma 混合。实际 3508×4961 PSD 全幅逐像素 RGB 平均差 0.043956/255，最大4；源文件哈希未变。
- 该样本36对象/32像素/21内嵌智能对象/9文字/4组；智能对象可打开源标签、编辑回写关联实例、替换、独立复制、撤销及原生/PSD往返。9个文字字体解析正确，首次编辑基线误差0。
- 修正字体族/字重、文字框/变换单位；绘制/光标/命中共用布局；普通段落七种对齐、缩进/行距/字距可编辑PSD导出。东亚/中东参数实际生效。
- 统一整数、小数及数值校验输入框拖动；修正缩略图刷新重入崩溃、隐藏面板销毁回调。
- GPU补充亮度/曲线/色相、单层原比例高斯/方框模糊及普通缩放；复杂/不精确条件回退CPU。
- 完整U²-Net在Intel AI Boost NPU实际执行，无CPU回退；完整FP32美颜双人脸/保存重开/取消通过。复用已有AI组件，无安装/下载。
- 原生保存升级v17；读v16及旧v1–v15。内嵌源以blob去重、哈希校验；大源由应用临时映射文件共享，撤销保留源；旧格式有损保存明确拒绝。

## 交付和证据

- 完整记录：windows-qt/docs/RELEASE-0.13.0.md；用法 PSD-ADVANCED-EDITING.md；报告映射 REQUIREMENTS-FIX-STATUS.md。
- 当前格式 docs/windows-format-v17.md。不要把旧Windows v16或macOS文档当成最新原生格式。
- windows-qt/validation/psd-completion：core-final 22 passed、gui-final 6 passed、gpu-final-1 6 passed、gpu-final-1.5 5 passed、beauty-final 3 passed（均含初始化/清理），final-review.json和npu-summary.json。
- 已用交付EXE在无SDK PATH/插件环境诊断版本0.13.0，并真实打开PSD、等待画布/后台任务完成：deployed-diagnostics.json、deployed-real-psd.json。
- 交付/构建EXE SHA256 d20fc90918f90b76ec54501dc40cd13095d88ac68b0175e7040c2f1d10503a6c。
- 实际Qt界面截图 real-psd-workspace.png、smart-object-content-editor.png、native-beauty-dialog.png；总览 outputs/requirements-completion-20261028/index.html。不是设计生成图。
- 回退源码点 efe1c1e，初始原生跟踪点855931e；本轮最终提交见git log。旧EXE/配置的最小备份 E:/Compositor-backups/native-0.13.0-20261028（rollback.json）。不要自动reset/clean或回退用户文档。
- outputs/既有报告/设计文件未纳入本轮提交；validation/run/SDK保持忽略。不声称工作树无未跟踪文件。

## 保持的产品决策

视觉依据 outputs/ui-review-20261027/Compositor全套UI设计审核稿.docx 第一版，中灰紧凑布局、全部控件圆角、小图标自行绘制。保留按钮位置和操作习惯，不复用Adobe图标。
普通滚轮上下滚动，Alt+滚轮缩放（兼容Windows将Alt滚轮转为横轴）；窗口拉伸使用缓存显示，不恢复QOpenGLWidget顶层链。
图片圆角悬停手柄、曲线鼠标实时预览保留；右窄边栏独立向左展开，点击其他位置不收起，可再次点击/收起按钮关闭。面板停靠、浮动、拖放组合、尺寸调节、命名工作区与导入导出保留。
后续只用 scripts/deploy-preview.py 原位更新；不要运行package.py例行制造ZIP/Setup，不自动终止有未保存内容的用户进程。使用已有工具链，不重复安装依赖。
画笔升级/Krita移植仍按迁移任务书暂缓。

## 明确的兼容边界

不能声称整份报告或完整Photoshop语义全部验收：PSD解码仍是v1、8位RGB/sRGB或带ICC的CMYK、单边16384、文件≤2GiB；16/32位、PSB、非sRGB RGB需转换。
复杂变形智能对象、全部外链格式、混合文字样式、部分高级调整、外部图案/同类多重FX仍有缓存/导出/预览限制，详见RELEASE。语言/列表PSD导出可能缓存为像素；原生仍保留参数。
GPU复杂分组/蒙版/样式、CMYK等走CPU；没有宣称所有滤镜GPU化。样本误差/速度不能当作所有工程保证。
新对象位置尺寸依本次绘制手势；不把旧OPEN02记忆坐标硬套到新对象。不得将这些边界偷偷标为已实现。

## 后续入口

现有源码已构建、针对性检查并原位部署；后续依据用户具体反馈继续，不重复全库分析或容量测试。
历史记录完整保留在 windows-qt/docs/DEVELOPMENT-HISTORY-BEFORE-0.13.0.md；其中暂停实现、未跟踪源码、不提交和旧版打包要求已被最新授权覆盖。
