# P3 第三批：共享颜色策略与参考矩阵

日期：2026-10-23。对应升级规划第 7 节、第 11 节 P3。应用继续为 0.10.0，Windows `.ccomp` 继续写 v15；没有新增保存字段、依赖或显示布局变更。

## 实现

`windows/src/render-color-policy.mjs` 统一 RenderRequest、Canvas 执行器、GPU 能力判断及表面缓存的颜色意图：

- 编辑源为 RGBA8/sRGB 代理，混合使用 sRGB 编码值，保持现有计算语义。
- Canvas/纹理内部使用预乘 alpha；ImageData 与 ICC 接口使用非预乘颜色，alpha 不参与 ICC 转换。
- CMYK 校样在合成后执行 sRGB → CMYK → sRGB，沿用 LittleCMS 相对比色及黑点补偿；继续回退 Canvas。
- 请求不包含 ICC 字节。诊断区分 applied、disabled、profile-missing、profile-not-ready、not-applicable，避免把未初始化 profile 的原始代理输出误记为已校样。

Worker 现在遵循 `view.proof`，主线程明确传入的 proof 参数仍优先；后台 DTO 补传工作空间。修复前，关闭校样仍返回校样图像，本轮两种 CMYK 场景分别有最大预乘差 92.635/255、36/255。修复后，关闭校样的 Worker 输出与同一场景 RGB 代理的 Worker 输出逐字节一致。复杂组与主线程之间原有的取整差异另行记录，不混入校样开关的判定。

PNG 导出的滤镜准备阶段补传请求后端，强制 Canvas 导出不再先用 auto 准备滤镜。本机矩阵的 PNG 像素哈希保持不变。

平均滤镜会填满整个源矩形，暴露 Canvas 与 OffscreenCanvas 在小数裁剪边缘的不同覆盖规则。末级平均滤镜改用源坐标裁取 tile 后绘制；其他滤镜保持原裁剪路径。0.5、1.25 缩放的 CPU/GPU 输出现在与**修改前已有的 Worker 参考哈希**一致，1 倍及 PNG 结果保持不变，没有放宽像素门槛。

## 固定输入及验证

证据目录：`windows/validation/architecture-upgrade/p3-color-20261023-212459`；入口为 `latest-p3-color.txt`。脚本 `verify-render-color.cjs` 保存修改前/后逐路径像素哈希、预乘/alpha 差异、超阈值数量和差异图。

本机 Windows 10.0.26200、Intel Core Ultra 7 270K Plus、约 32 GiB RAM；实际 GPU 为 Intel Graphics / ANGLE D3D11，并非软件渲染。原生 WebView2 与 Electron 各运行 27 场景 × 3 缩放，共 **81 项/宿主**：11 混合模式、11 非 AI 滤镜、滤镜链、嵌套组/剪贴/蒙版/FX、带画板元数据的背景组及简单/复杂 CMYK。

真实 profile 为系统 `RSWOP.icm`，名称 `Agfa : Swop Standard`，218103 字节，SHA256 `48d1cfdccf06dabfecf0c2b535eacd8a5f49560f0182691cdd713b6389a30510`。证据保存本机 profile 副本以固定输入，不将它加入发布包。

| 项目 | 两宿主各自结果 |
| --- | --- |
| 原有路径稳定性 | 除两项平均滤镜 CPU/GPU 修复，81 项原 CPU/GPU/Worker 哈希及 27 项 PNG 哈希全部保持原结果 |
| 主线程/Worker | 69/81 逐字节相同；其余 12 项的完整差异指标与修改前一致 |
| 平均滤镜小数边缘 | 原最大 alpha 差 50、预乘差 24.902；修复后三种缩放 CPU/GPU/Worker 差均为 0 |
| PNG/全幅 | 23/27 逐字节相同；其余 4 项保留原差异，最大预乘差 2.867、alpha 差 0 |
| 独立 ICC 色块 | 含不透明、半透明及透明样本，与直接 LittleCMS 转换并写回的参考逐字节一致；正确报告 applied / CMYK_PROOF |
| 关闭校样 | 两种 CMYK 的 Worker 结果与 RGB 代理 Worker 哈希相同，策略与诊断均为 disabled |
| 资源/错误 | 新矩阵结束受管字节 0、GPU textureBytes 0，页面错误 0 |

**138 项模型通过**。GPU/滤镜 Playwright 共 14 项：首次 13 项通过，一项旧测试把保存版本固定为 v11；改为引用已有 CURRENT_PROJECT_VERSION 后，该项及其参数/撤销/保存重开断言全部通过。初始失败报告保留，未改变保存格式。双宿主原缓存失效、GPU 执行故障、上下文丢失/恢复、Worker 及脏区专项再次通过；输出通过 `--folder` 写入本轮，未覆盖前批证据。

## 仍未通过阶段出口的事项

本批没有宣布 P3 完成，也没有把“原结果保持不变”等同于所有后端完全一致：

1. 高频透明输入叠加半透明填充时，小数尺寸最右下角的 GPU/Canvas **既有** alpha 最大差 44、预乘最大差 31.929；color-dodge 回退后的重复 Canvas 绘制也有该角落的既有差异。差异图定位到角落，尚未确定完整成因，应先补独立覆盖参考并修复/限定能力。
2. 嵌套组/剪贴/FX 的 Worker 既有预乘差最大 1.2；CMYK 透明输入最大 2.667。直接从已量化代理再次校样的复杂参考还受表面重建/取整影响，不能以 RGB 色块通过替代该路径验收。
3. 画板不透明度/裁切的独立参考、更多缓存参数边界、HDR/多显示器/其他 GPU 尚未覆盖。此处带画板元数据的背景组场景不能证明全部画板裁切语义正确。
4. P0 Worker/导出/进程峰值基准及 P4–P6 保持原规划，未提高尺寸上限，也没有全应用性能收益声明。

下一批优先处理上述小数边缘与组合/画板参考，再判断 P3 出口；暂不把 P4 调度/输出迁移混入本批。

正式轻量版已更新，安装退出 0，237 个 ZIP 运行文件与安装目录 SHA256 全部一致；旧安装及旧包已备份，用户配置和外置 AI 未写入，正式程序保持关闭。完整记录为本轮证据目录下 `install-20261023-213906/installed-package.json`。
