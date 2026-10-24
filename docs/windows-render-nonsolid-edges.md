# 非纯色填充旋转与分块边界验收

后续：本矩阵中单块范围内的小块PNG差异已归零，见[有界PNG修复](windows-png-single-tile.md)。下文保留修改前基线，GPU/patch及更大文档的差异仍待后续。

日期：2026-10-24。对应架构规划7.2坐标/边界不变量及P3参考矩阵。本轮补充验证和基线，未修改产品运行代码，正式安装保持上一轮版本。

## 覆盖范围

新增windows/scripts/verify-nonsolid-edges.cjs。WebView2和Electron各96场景：5类渐变、棋盘/圆点/条纹3类图案，普通小数位置与旋转27度/斜切13度/水平翻转，关闭或启用羽化蒙版+投影，缩放0.5/1/1.25。文档137×101，填充63×41；每宿主32个1:1场景分别生成17×13小块和整幅PNG，共64次导出。

调用真实主线程Canvas、Worker和WebGL2；记录实际backend。局部patch为11,7起点的37×29设备像素块。1:1检查保守renderBounds外的非透明像素；不把该检查单独当作内部缺像素的独立证明。

## 结果

两宿主结果相同：

| 对照 | 结果 |
| --- | --- |
| Worker / 主线程 | 96场景逐字节一致 |
| 整幅PNG / 主线程 | 32场景逐字节一致 |
| renderBounds外非透明像素 | 32场景均为0 |
| 局部patch / 整幅裁取 | 最大alpha差1，预乘颜色差1.482353/255 |
| 小块PNG / 整幅PNG | 20/32哈希相同，12/32存在差异；最大alpha差1，预乘颜色差1.482353/255 |
| GPU / Canvas | 全部实际WebGL2，无回退；最大alpha差1、预乘颜色差2.294118/255 |
| 资源/页面错误 | 受管释放字节0、页面错误0 |

小块PNG差异集中于线性/径向渐变和部分旋转渐变/图案。本轮保留全部结果，没有修改算法或把差异记为0，也未证实其全部原因；进一步定位仍属P3待办。该范围未出现比上述差异更大的分块损失，不代表任意图像、滤镜、硬件或大文档均无接缝。

## 回归入口

证据：windows/validation/architecture-upgrade/nonsolid-edges-20261024。native/electron-initial.json保存首轮观察，*-reference.json冻结完整场景指标和CPU/PNG哈希。脚本--reference逐字段严格比较，未用统一容差放宽旧结果；此外强制Worker一致、整幅PNG一致、边界外像素0及资源/页面错误0。GPU及patch差异通过完整基线约束，不能仅凭命令退出0声称它们零差异。

示例（windows目录）：

```powershell
node scripts/verify-nonsolid-edges.cjs --reference validation/architecture-upgrade/nonsolid-edges-20261024/native-reference.json
node scripts/verify-nonsolid-edges.cjs --electron --reference validation/architecture-upgrade/nonsolid-edges-20261024/electron-reference.json
```

本轮仅测试代码/文档变更，未重复运行未受影响的模型与交互套件，未重新构建安装。当前正式版仍是ICC竞态修复批次0.10.0/v15、WinForms/WebView2。P3尚有上述小差异定位、复杂组/ICC/color-dodge与更多缓存/硬件边界；P0剩余基准及P4–P6继续保留。
