# Qt 来源、源码对应与分发材料

2026-10-27 核对。实际 SDK 为官方在线仓库 Qt 6.11.3，四个归档固定在 `third_party/qt-sdk-lock.json`；仅新补中文翻译，原三个 SDK 归档身份未变。

对应源码为官方 `6.11.3/submodules` 归档，URL、大小、SHA256、归档 tag、SDK 声明的 tag 及逐文件审计在 `third_party/qt-corresponding-source-lock.json`。完整归档保留在私有 `.tools/license-sources`，最终分发需要携带相应归档和本说明，不只留下网页链接。

第一次直接比 tag 失败：QtBase 官方归档 `.tag` 为 `138f955f0b5e50e4a6c2ee1e78a2279db52ae9e3`，SDK 构建 SBOM 声明 `b21f6a785516e898388cda2fe5d3e7dacd6d4b7d`；官方 Git 服务器不能获取后者。失败日志 `qt-license-source-prepare.log`、`qt-exact-license-source-prepare.log` 均保留，不能宣称 tag 相同。

随后对照 SDK **source SPDX 的全部逐文件 SHA1** 核验真实内容：

| 模块 | 原字节相同 | 仅 Windows CRLF/LF 不同 | 其他内容差异 |
| --- | ---: | ---: | --- |
| QtBase | 6966 | 15532 | 仅 `.tag` 构建标记 |
| QtSvg | 78 | 550 | 仅 `.tag` 构建标记 |
| QtImageFormats | 139 | 413 | 无 |

上述三个模块中，代码、构建文件和许可文本均有对应校验；归档省略的 45 个文件全部是 `.gitignore` 或 `.gitattributes`，完整名单在锁文件中。脚本只允许明确的行尾转换、`.tag` 和这两种 Git 元数据例外，其他源码差异或缺失立即失败，不以版本号代替内容核对。审计日志 `qt-source-file-identity-prepare.log`，最早 QtBase 诊断 `qt-source-identity-inspect.json`。

QtTranslations SDK 未提供 source SPDX，不能声称该模块完成逐源码文件校验；保留官方版本归档及自身 SHA256。其 SDK SBOM 中 Translations 的开源选项为 BSD-3-Clause。只计划分发 `qtbase_zh_CN.qm`，不分发其余工具或浏览器翻译。

Qt 运行 DLL/插件继续动态链接。分发材料应包括许可原文、使用告知、对应源码、替换兼容 Qt DLL 的说明与构建信息；用户修改/重新链接 Qt 的权利按原许可保留。依据：[Qt 官方 LGPL 义务说明](https://www.qt.io/development/open-source-lgpl-obligations)。应用自身保留原 MIT 许可，实际模块和第三方子组件分别按原许可登记，不能把 Qt 整体称为 MIT。

`licenses/Qt/<module>/LICENSES` 是归档内原文，未经改写；SDK 的运行/源码 SPDX 与构建配置会随分发材料附带。Qt 内置第三方代码的作者、路径和许可见对应 SPDX，不能只用顶层 Qt 许可代替。
