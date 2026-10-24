# PNG 非纯色绘制入口补齐

2026-10-24，按规划P3继续。仅源码、测试、文档及开发构建更新；未打包安装，安装仍须用户明确指定。

上一批固定渲染网格仅按fill图层识别渐变/图案，遗漏shape.paint以及图层样式的gradientOverlay/patternOverlay。本批将判断提取到png-render-grid.mjs的needsStablePNGGrid，供导出统一使用。stylesEnabled=false或叠加未启用时不触发样式分支；普通纯色形状仍走原分块路径。

137×101与1157×193两档文档，分别覆盖线性/菱形形状渐变、形状棋盘、渐变叠加和图案叠加；每档每类以512×64、97×31、211×113三组参数导出。双宿主修改前各6/10场景参数相关，修改后0/10；默认参数输出严格保持修改前哈希。已有一致的4项亦保持一致，并非所有覆盖项原来都有缺陷。

新增1项常规模型测试覆盖各入口及禁用条件，共153模型通过；14滤镜/GPU交互、原12场景固定网格双宿主回归通过。原verify-png-grid脚本增加--folder和--reference-folder以分离新输出与历史参考，避免覆盖旧证据。

双宿主各81场景/27PNG累计旧矩阵亦严格保持原哈希；源码/开发构建哈希一致，正式安装tiled-export.js仍与上次安装记录一致，见本批evidence.json。

证据：windows/validation/architecture-upgrade/png-paints-20261024。before-tiled-export.js与before-png-render-grid.mjs保留原实现，双宿主baseline/final JSON保留每种参数的PNG哈希，prior-grid保存前轮回归结果。依旧只保留最近一个渲染块；<=512的单块合成及较大文档512×64网格的成本/边界沿用windows-png-render-grid.md，不声称进程内存硬限制或全部硬件一致。

P3其余颜色/局部预览/GPU量化及更多组合/硬件验收、P0剩余基准与P4–P6仍保留。版本0.10.0/v15，正式宿主WinForms/WebView2。
