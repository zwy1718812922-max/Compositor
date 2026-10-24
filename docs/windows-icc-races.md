# ICC 并发加载与同步重建竞态修复

2026-10-24，接续ICC生命周期工作。正式宿主WinForms/WebView2，版本0.10.0/v15。

补测复现上一轮遗漏的两个竞态：

1. engine已准备时，异步initColorProfile尚未恢复，同步colorProfile可先创建同内容配置；旧loadProfile随后再次创建并覆盖缓存，两个owner中仅一个出现在缓存统计中。
2. 多个配置并行完成后，先恢复的调用会回收其他尚未绑定owner的结果。原bind直接给已销毁条目增加引用，12个并发文档仅登记5个、10个有效转换，其他归属与句柄状态不一致。

修复：异步加载跨过engine等待后重新查询内容缓存；绑定owner前校验返回结果的句柄是否存活，被回收的结果复用当前条目或安全重建，并向调用方返回实际绑定的配置对象。保留owner槽位检查，关闭期间迟到结果不重新绑定。

真实LCMS复现记录：mixed.sameProfile false→true，owners 1→2；并行场景owners 5→12、transforms 10→24；关闭所有owner后配置与转换均为0。证据位于windows/validation/architecture-upgrade/icc-races-20261024，before-color-engine.mjs及baseline.json保留修改前结果。

新增tests/color-profile-lifecycle.test.cjs进入常规模型测试。测试替换LCMS边界，独立登记真实创建/删除调用并断言转换句柄存活、只能删除一次；不依赖生产统计作为唯一判断。真实LCMS专项补充实际配置与WASM验证，两者互补。

P3其余颜色/非纯色边缘/硬件验收和P0/P4–P6继续保留。转换释放仍不表示WASM堆立即归还操作系统。

最终验证：150模型、14交互、原生命周期专项以及双宿主各81场景/27PNG严格哈希对照全部通过。源码/构建/安装哈希一致，正式安装241运行文件与ZIP一致；旧安装/包备份，配置/AI保留，程序关闭。记录install-20261024-012142/installed-package.json。

更正上一轮记录：旧安装也遗留了validation测试profile，不只是ZIP混入。首次备份使用Windows PowerShell时遇到该目录的长路径复制错误，尚未安装；之后将其保留移至本批installed-test-profile-archive，再使用PowerShell7成功完成备份/安装。当前安装和构建已无validation目录。失败备份目录install-20261024-012116保留供核查。
