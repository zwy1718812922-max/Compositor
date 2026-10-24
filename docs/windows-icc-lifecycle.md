# ICC 文档归属与释放

后续补测修复了同步/异步重建及并发owner绑定竞态，并更正测试profile曾进入旧安装的记录，见[ICC竞态修复](windows-icc-races.md)。以下为本批当时记录。

日期：2026-10-24，Windows 架构审查后续修复。

ICC 配置按内容共享转换句柄，文档通过 initColorProfile/colorProfile 的 owner 参数持有引用；最后一个 owner 释放时销毁两个转换并移除缓存。打开文档、缩略图、主线程渲染和 Worker 均接入，releasePreview 的文档级释放调用释放接口，单个导出块/预览目标释放不影响文档。

尚无文档归属的新建配置、拾色器等临时调用最多保留 4 个闲置配置。外部持有的旧 profile 对象在句柄已释放时可以安全重建转换，颜色计算语义不变。异步初始化按 owner 槽位验证归属，关闭或切换配置后迟到结果不会重新绑定；失败清理和重试沿用上一轮修复。

colorProfileStats 记录配置、owner、转换句柄、闲置和 pending 数量。这些不是 WASM 堆容量或进程内存指标；释放转换不承诺 WASM 内存立即归还操作系统。活跃文档需要的配置可超过闲置上限，外部仍持有的 profile 对象也可以继续持有 ICC 字节。

验证：共享双文档、最后引用释放、旧引用重建、20 个配置的闲置上限、加载中关闭以及失败重试均通过。148 模型、14 滤镜/GPU交互通过；双宿主各81场景/27PNG严格保持原路径哈希。上一轮两个缓存缺陷及并发初始化的双宿主回归通过。

证据：windows/validation/architecture-upgrade/icc-lifecycle-20261024。check.cjs 是可重跑的生命周期专项；review-check.cjs 验证审查发现的缓存缺陷。正式安装记录由该目录 install-record.txt 指向。

版本0.10.0/v15，正式宿主继续为WinForms/WebView2。P3剩余颜色/边缘/硬件验收及P0/P4–P6规划保留。

正式安装已更新，退出0，241个ZIP运行文件与安装目录哈希一致。旧安装及旧包已备份，配置/外置AI保留。安装记录install-20261024-010922/installed-package.json。

安装核验发现测试工具传入相对folder导致profile写入开发构建目录，初次ZIP混入测试文件（安装器未复制这些文件）。删除操作被工具策略拒绝后，采用保留数据的归档移动，将该目录移至本批misplaced-test-profiles；validation-host现在将folder规范为绝对路径。重新打包、241文件哈希及相对folder启动复验通过，构建目录无测试profile。运行资源源码/构建/安装的7个哈希见runtime-hashes.json。
