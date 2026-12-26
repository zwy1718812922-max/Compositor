# 参与 Prism Photo Studio 开发

Windows 原生版的代码在 `windows-qt/`。提交前请说明复现步骤、预期结果、实际结果、操作系统和显示缩放。请使用脱敏样例。工程、日志和屏幕截图可能包含姓名、绝对路径、提示词或素材，上传前请检查。

## 本地构建与测试

在仓库根目录使用带 MSVC 和 Windows SDK 的 PowerShell。按 [Windows 原生版文档](windows-qt/docs/native-user-guide.md) 准备环境。

```powershell
python windows-qt/scripts/prepare-ci.py
./windows-qt/scripts/build.ps1 -Configuration Release
$env:Path = "$PWD/windows-qt/.tools/bin;" + $env:Path
./windows-qt/build/Release/Release/gui_tests.exe studioRoundtrip studioWorkspace
```

- 修改编辑命令时，请同时覆盖撤销、锁定图层和取消操作。添加工程字段时，请记录版本判定与旧版行为，补上保存后重新打开的测试。
- 修改渲染时，请对比 CPU 与 GPU 输出，并记录原始尺寸、窗口大小、缩放、缓存状态和测量口径。单次输入处理时间不能代表呈现帧率。
- 印前用例可将 `PRISM_TEST_ICC` 指向具名 CMYK 印厂配置。CI 使用固定摘要的测试配置和锁定版本的 pdfnative 独立检查单页与多页 PDF/X-4 结构。印刷交付仍需遵循印厂预检要求。
- 默认测试应可离线运行。真实素材、私钥、云服务凭据、构建缓存和安装目录请勿提交。
- Windows 原生 CI 在测试和隔离运行验证通过后，为 Qt 开发分支、默认分支推送和手动运行生成未签名安装候选包。在 GitHub 托管的临时环境中校验 ZIP、安装器、覆盖安装、运行和卸载。发布前仍须核对许可证及版本号。CI 不自动发布 Release。
