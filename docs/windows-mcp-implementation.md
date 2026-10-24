# Windows MCP 第一版实施记录

日期：2026-10-24。用户目标：让 AI 操作软件，并提供给 AI 阅读的 Markdown 文件。

## 交付范围

- 9 个 MCP 工具：list_documents / get_document / get_layers / get_preview / activate_document / create_document / apply_operations / undo / redo。
- apply_operations 提供现有图层基础属性与文字属性更新、根级文字创建、根级五类形状创建，每批最多 50 项。
- [AI 操作手册](compositor-mcp-ai-guide.md) 同时注册为 `compositor://guide`，包含连接步骤、参数、错误、版本与重试规则、可执行示例和未开放能力。
- 独立 Node.js MCP companion，官方 SDK 1.32.2 v1 维护线与 Zod 4.3.6 精确锁定；不重装应用依赖、不把现代 .NET SDK 嵌入 Framework 宿主。
- 启动器只启动开发宿主并打印连接配置；没有修改实际 AI 客户端设置。尚未进行特定品牌 AI 客户端的人工验收，不宣称已经接入用户当前聊天工具。

## 实现边界

链路为 stdio MCP → 本机命名管道 → 宿主反向请求 → DesktopPort 可选订阅 → AutomationService → app.js 的现有命令/事务适配器。

命名管道协议版本为 1，4 字节小端长度前缀后接 UTF-8 JSON，一连接一请求。请求上限 128 KiB、响应上限 8 MiB，携带随机管道名和 256 位令牌；原生宿主另设置当前用户 ACL 并拒绝网络身份。两宿主默认关闭接口，只有显式设置启用环境变量才监听。无 HTTP 服务、任意脚本执行、任意文件读写入口。

编辑使用真实文档会话 ID、预期 revision、operationId 去重、活动文档与锁定检查。忙碌/输入/对话框/待恢复事务会拒绝请求；整批预校验并复用 history transaction，中途失败恢复内容、历史、脏标记及选择状态；无变化不增加历史。最近 128 个成功写入支持原参数重放。连接中断或 MCP 取消等待均不能当作操作已回滚；手册明确要求读回或保留原 operationId 重试。

预览使用当前显示渲染链路，准备滤镜后生成完整画布缩略图，边长最多 1024；目标画布释放走 target-only release，不释放文档仍使用的 ICC/GPU/滤镜资源。预览不是原尺寸导出。

保留 WinForms/WebView2 正式宿主、Electron 兼容宿主、0.10.0 产品版本、`.ccomp` v15。此为新增独立专项，P0/P1/P2 已完成和 P3–P6 尚未收口的阶段状态不变。

## 验证与证据

证据目录：`windows/validation/mcp-first-20261024`。两个宿主均由正式 MCP SDK Client 经 stdio 调用实际服务进程，再经命名管道进入软件，未绕过产品编辑入口。

覆盖：9 工具发现、AI 手册资源、新建文档、PNG 预览、文字/形状创建、一次撤销整批、重做、现有属性编辑、重复请求去重、旧版本拒绝、整批校验、中途链接蒙版变换失败的真实回滚、隐藏文档拒绝、对话框和输入保护、人工修改后版本冲突、无变化不增历史、普通 UI 保存、错误令牌与未知方法拒绝。结果见 native-result.json / electron-result.json；预览 PNG 与实际 UI 保存文件均留存。

常规模型 155 项及 MCP 专项 6 项通过。新增依赖 npm audit 无已知漏洞。开发构建成功，source-hashes.json 记录接口源哈希并核对三项前端源/开发构建一致。

首次扩大 UI 回归为 22/24，发现旧交互测试的属性面板定位过时：属性/蒙版已移到辅助面板，文字快速操作默认折叠。面板源码和 index.html 与 P0 快照哈希一致。保留原失败 trace 与修改前测试于 old-ui-selector-failures，调整测试为实际打开快速操作/变换分组和定位辅助面板；未修改产品面板行为。

最终 interaction / filters / gpu-tiles 三套共 24 项交互回归串行全部通过（32.4 秒），原有 UI 行为、滤镜与 GPU 路径通过本轮覆盖。没有重跑 P0 全量性能基准或宣称新增性能结论。

## 未开放能力

MCP 保存/导出、打开磁盘项目、导入图片、删除和重排、组/画板几何编辑、蒙版/滤镜/画笔、长任务调度和真实计算取消后续实施。相关能力仍可用软件原有 UI 操作。SDK v2/2026 协议、特定 AI 客户端配置、免 Node 打包分发和界面内启用开关尚未交付。

本轮更新源码、测试、文档与开发构建；未打安装包或安装，未更改用户正式安装目录、正式用户配置或 AI 目录，未提交/推送。

## 后续明确授权安装（2026-10-24）

用户随后明确要求“安装一下”，已执行安装。旧安装和旧包备份后安装器退出0，ZIP与正式安装243运行文件SHA256一致；在已安装EXE上使用隔离配置完整复验9工具MCP链路通过。证据：windows/validation/mcp-first-20261024/install-20261024-035245（installed-package.json、installed-mcp/native-result.json）。保留正式用户配置与外置AI，未终止用户进程。仍0.10.0/v15及WebView2。

启动器增加 --executable 用于已安装原生宿主，AI手册已补命令。companion仍位于本项目 windows/mcp，使用现有Node运行；未包含独立Node发行、未修改AI客户端配置，普通快捷方式不自动开启MCP。
