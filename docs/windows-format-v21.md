# Windows 原生工程格式 v21

工程包含混合文字或链接对象时启用此扩展，其他工程继续使用 v19 或 v20。v21 使用 CCOMP21 和 CCEND21 标记，均以 LF 结尾。清单的 project.version 为 21。容器索引、校验和、资源大小限制继承 [v19](windows-format-v19.md)。若 selectionAssets 为 true，命名选区按 [v20](windows-format-v20.md) 的资源引用方式解码，否则保留内联 PNG。

- 文字图层 textRuns 为有序、不重叠的样式数组，最多 512 项。start 为从零开始的 UTF-16 偏移，length 为正整数。可覆盖 font、psdFont、fontSize、fontWeight、bold、italic、underline、strike、color。未覆盖区间沿用图层属性。
- 像素图层 smartObject.linkedFile 保存原素材的绝对路径。smartSource 仍包含最后一次成功替换的内嵌内容。只在用户确认更新链接后读取源文件。路径可能包含用户名和客户名称。
- 不支持导出为旧版 .ccomp。0.18.34 正式版不能打开 v21。
