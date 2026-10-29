# 原生 Qt 重构：Git 基线与安全回退

日期：2026-10-26。本文只规定重构隔离和恢复，不授权开始产品重构或重新安装软件。

## 1. 固定回退点

| 项目 | 值 |
| --- | --- |
| 原工作区 | `E:\Compositor` |
| 原开发分支 | `codex/windows-advanced` |
| 原 HEAD | `9b43e80a86fdf04572baceae18e71b95204e3b6e` |
| 本地快照分支 | `codex/backup/pre-qt-20261026-043159` |
| 固定快照标签 | `pre-qt-20261026-043159` |
| 预建重构分支 | `codex/qt-native-migration` |
| 重构工作区（开始实施时创建） | `E:\Compositor-qt` |
| 仓库外备份 | `E:\Compositor-backups\pre-qt-20261026-043159` |

快照包含原先 27 个已修改文件、23 个未跟踪文件，以及本次 Git 安全说明。它是对未提交成果建立的**本地备份提交**，不意味着这些历史功能已在本轮重新测试。旧分支、HEAD、原暂存区和原有业务文件保持原状；没有推送远端。

快照使用独立临时 index 构造，不把用户当前未提交成果擅自整理为旧开发分支上的常规提交。不要移动或删除上述快照分支/标签，不在快照分支开发。实际提交 ID、原状态、验证结果以备份目录的 `snapshot-state.json`、`initial-state.json`、`verification.json` 为准。

## 2. 备份组成与边界

- `repository.bundle`：含快照、分支和标签的可独立恢复 Git 对象包，不依赖原仓库对象目录。
- `source-before-safety-docs.zip`：本轮安全文档改动前的源码、未跟踪文件及被忽略的 `DEVELOPMENT_CONTEXT.md`，保存原始字节。
- `source-baseline.zip`：包含本次安全说明的完整源码基线及交接文档；Git 会规范化换行，因此原始字节以此归档为准。
- `supplemental.zip`：当前两套 Node 依赖、LCMS vendor、`lite-unpacked`、0.11.0 发行包，以及完整的 P6 和最新安装命名验证目录。
- `*.manifest.json`：归档内每个文件的路径、大小和 SHA256；`SHA256SUMS.txt` 校验主要归档及验证报告。
- `working-tree.patch`、`staged.patch`、`original-git-*`：保留原始差异和 Git 元数据用于核查；不要直接覆盖一个正在使用的 `.git/index`。
- `restore-drill`：从 bundle 独立克隆并叠加源码归档的恢复演练目录；它是验证产物，不是重构工作区。

未复制全部旧版发行包、全部历史验证目录、无关截图、临时测试结果、仓库外用户项目、真实用户 profile、外置 AI 和正式安装目录。这些原件不修改；不能把此备份称为整台电脑或全部工作目录的镜像。当前可运行版本的发行包已单独保存，避免只剩源码而无法恢复旧程序。

备份与项目同在 E 盘，能防误修改、重构失败和原仓库损坏，**不能防 E 盘损坏或整盘丢失**。需要灾备时，将整个备份目录复制到另一块磁盘；不得未经授权上传 GitHub 或云端。

## 3. 开始重构时必须使用独立工作区

先检查固定标签、备份清单和 `verification.json` 中的实际结果，再创建工作区。下面路径已存在时先检查归属，不覆盖、不删除、不重复创建：

```powershell
git -C E:\Compositor show --no-patch pre-qt-20261026-043159
git -C E:\Compositor worktree add E:\Compositor-qt codex/qt-native-migration
Copy-Item -LiteralPath E:\Compositor\DEVELOPMENT_CONTEXT.md -Destination E:\Compositor-qt\DEVELOPMENT_CONTEXT.md
Set-Location E:\Compositor-qt
git status --short --branch
```

执行迁移任务书时，源码和构建输出的工作区根目录改为 `E:\Compositor-qt`，新原生工程为 `E:\Compositor-qt\windows-qt`。任务书中的 `E:\Compositor` 表示旧版基线来源，不再表示允许修改旧版工作区。读取旧验证证据可用原路径；不要把新证据覆盖到旧目录。

当前仅创建重构分支，不自动创建上述工作区或开展迁移。工作区创建后，共享的是 Git 对象数据库，文件和 index 分离。不要使用 junction/symlink 把旧构建输出、依赖或数据目录作为新工作区可写目录；需要时按清单复制所需依赖，无需例行重新安装。

重构中的每个稳定阶段保留实际测试和变更记录。普通阶段提交/推送仍遵循届时用户授权；本次建立回退快照不等于授权以后自动推送或随意提交其他成果。

## 4. 重构失败时怎么恢复

### 情况 A：仅新工作区失败

停止使用新工作区，在 `E:\Compositor` 继续旧版开发或使用现有正式安装。旧工作区业务文件未参与重构，不需要执行 `reset --hard` 或 `git clean`。保留失败现场以便诊断，不先删除新分支或新工作区。

### 情况 B：需要重新得到干净的源码基线

在一个不存在的新目录恢复，保留现有所有工作区：

```powershell
git clone --branch codex/backup/pre-qt-20261026-043159 E:\Compositor-backups\pre-qt-20261026-043159\repository.bundle E:\Compositor-restored
git -C E:\Compositor-restored rev-parse HEAD
git -C E:\Compositor-restored status --short
```

此命令从独立 bundle 恢复；即使原 `.git` 不再可用也不依赖它。核对 HEAD 与 `snapshot-state.json` 的 `snapshot_commit`。克隆后位于备份分支，仅用于恢复核验；需要继续开发时创建新的 `codex/` 分支。

需要原始换行字节和交接文档时，将 `source-baseline.zip` 解压到**刚创建的恢复目录**并按 manifest 逐文件校验。需要依赖、可运行旧包或验证证据时，再从 `supplemental.zip` 提取相应目录并校验。长路径验证文件应使用支持 Windows 长路径的工具；本次备份脚本使用长路径 API。

如果目的是精确恢复本轮操作前“未提交工作树”，在新目录克隆 bundle，检出原 HEAD `9b43e80a86fdf04572baceae18e71b95204e3b6e`，再叠加 `source-before-safety-docs.zip`。这样原 27 个修改和 23 个未跟踪文件会重新出现；不要把 snapshot 提交冒充原始 HEAD。

### 情况 C：用户之后已安装新版，需要恢复旧程序

Git 回退只恢复源码，不自动回退已安装程序、配置或用户项目。0.11.0 旧包及原 SHA256 清单在 `supplemental.zip` 的 `windows/dist/` 下。

只有用户明确要求恢复安装后，才检查程序关闭状态、备份用户配置，再使用已核验的旧安装器。不要因为恢复源码就自动运行安装器；不要用旧程序覆盖新格式项目。此次操作没有修改正式安装、用户项目或用户配置。

## 5. 验证与日后维护

实际完成证据为备份目录的 `verification.json`。本次要求：

1. bundle 通过 Git 校验，能独立克隆且克隆对象检查通过。
2. 恢复的提交和 tree 与快照一致，源码归档逐文件 SHA256 一致。
3. 叠加原始字节归档后，恢复目录 Git 状态仍干净（忽略的交接文档除外）。
4. 补充归档每个文件 SHA256 通过；4 个 0.11.0 发行文件与原发行校验清单一致。
5. 原工作区分支、HEAD、index 和业务源码保持不变，仅新增/更新安全文档。

这些检查验证回退材料的完整性和可恢复性，不是重新执行旧产品的全部功能测试。

若开始重构前又修改了旧版业务源码，先建立一个新的命名快照及仓库外备份；不能静默移动这个固定标签。不要执行 `git clean -fdx`，它会连同被忽略的交接、依赖、发行包和证据一起删除。
