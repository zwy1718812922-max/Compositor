"""Inventory the known Windows command surface, without importing application code."""
from pathlib import Path
import hashlib
import json
import re
from html.parser import HTMLParser

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'windows-qt/docs'


class Controls(HTMLParser):
    def __init__(self):
        super().__init__(); self.controls = []

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag in ['input', 'select', 'button', 'textarea']:
            key = attrs.get('data-command') or attrs.get('data-tool') or attrs.get('id')
            if key:
                self.controls.append({'tag': tag, 'key': key, 'label': attrs.get('aria-label') or attrs.get('title') or key,
                                      'source': 'windows/src/index.html'})


def main():
    shell = (ROOT / 'windows/src/ui-shell.js').read_text(encoding='utf-8')
    menu = shell[:shell.index('export function')]
    commands = []
    for label, command in re.findall(r"\[\s*'([^']+)'\s*,\s*'([^']+)'", menu):
        commands.append({'id': command, 'label': label, 'source': 'windows/src/ui-shell.js'})
    parser = Controls(); parser.feed((ROOT / 'windows/src/index.html').read_text(encoding='utf-8'))
    inventory = {'commands': commands, 'controls': parser.controls, 'sources': {}}
    for name in ['ui-shell.js','index.html','tool-groups.js','persistence/project-schema.mjs','effect-model.mjs','filter-model.mjs','fill-model.mjs','shape-model.mjs','curve-model.mjs']:
        inventory['sources']['windows/src/'+name] = hashlib.sha256((ROOT / 'windows/src' / name).read_bytes()).hexdigest()
    (OUT / 'baseline-inventory.json').write_text(json.dumps(inventory,ensure_ascii=False,indent=2),encoding='utf-8')
    target = OUT / 'feature-matrix.md'
    if target.exists():
        print('Inventory refreshed; existing feature status preserved.'); return
    domains = {
        'F01': ['新建预设/物理单位/DPI','最近项目','多文档/保存路径/关闭保护','工具默认值/面板布局'],
        'F02': ['图层种类/排序/重命名/复制','多选/分组/解组','锁定/显隐/混合/填充透明度','合并/栅格化/剪贴链/穿透'],
        'F03': ['平移缩放/取色坐标','完整二维变换/整体多选','吸附/标尺/参考线','裁剪/图像大小/画布大小/画板'],
        'F04': ['矩形/主体/快速选择真实入口','选区组合/全选/取消','填充/清除/剪贴板','选区约束变换像素编辑'],
        'F05': ['添加/删除/应用/反相','浓度/羽化/启停/链接','黑白绘画/蒙版扩展/外部默认色','组蒙版/独立变换'],
        'F06': ['大小/硬度/不透明度/预设','软硬圆笔/橡皮/快捷键','跨页单笔历史/取消/失焦','像素/选区/蒙版/变换图层'],
        'F07': ['点文字/段落/中文输入','字体/样式/字符间距','段落对齐/列表/方向/缩进','PSD 简单编辑/复杂文字缓存'],
        'F08': ['五类基础形状/圆角/独立顶点','描边位置/端点/拐角/虚线','控制点/内插点/阶数/周期曲线','节点编辑/形状填充/保存重开'],
        'F09': ['纯色/渐变/图案填充','渐变类型/色标/透明度/反转','多处拾色/嵌套取消','全部调整层种类/可编辑参数'],
        'F10': ['斜面浮雕','描边/内阴影/内发光','光泽/外发光/投影','颜色/渐变/图案叠加/边界'],
        'F11': ['高斯/方框/表面/动感/径向/平均','USM/高反差/中值','曲线/LUT/全部图像调整','AI 滤镜/栈/强度/预览取消/保存'],
        'F12': ['RGB/ICC CMYK 语义','ICC 归属/显示/输出','premultiplied/透明边缘/精确取色','系统取色/文档颜色缓存生命周期'],
        'F13': ['v16 校验/资产/原子替换','v1–v15 逐版/另存保留原件','PNG/JPEG 元数据/画板输出','PSD 图层/蒙版/FX/文字/形状/ICC'],
        'F14': ['事务/无变化/失败回滚','历史/保存点/并发保存 token','异步取消/迟到/关闭/切换','多图层原子批次/忙碌保护'],
        'F15': ['瓦片/COW/分页/资源准入','96MP 高熵完整链路','独立多大源/长期生命周期','双代恢复/日志/归属/真实崩溃'],
        'F16': ['文件对话框/拖入/剪贴板','字体/取色/原有 AI 进程','九工具 MCP/Revision/去重/事务','opt-in/ACL/token/消息边界'],
        'F17': ['Debug/Release 可复现构建','核心/UI/独立对照/故障测试','ZIP/Setup/依赖/许可证/SHA','隔离包运行/性能对比/交接'],
    }
    lines = ['# 原生迁移功能矩阵','','状态只认本轮实际证据；任一域未覆盖完即未完整交付。','',
             '| ID | 子能力 | 旧依据 | 原生入口/验收 | 状态 | 证据/限制 |','| --- | --- | --- | --- | --- | --- |']
    for domain, items in domains.items():
        for index, label in enumerate(items,1):
            lines.append(f'| {domain}.{index:02} | {label} | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | not_started | 尚未全项验证 |')
    lines += ['','## 全部现有菜单入口','','以下逐命令登记，不以 F01–F17 总表代替入口验收。','','| 命令 | 界面名称 | 旧来源 | 状态 | 原生证据 |','| --- | --- | --- | --- | --- |']
    seen = set()
    for item in commands:
        if item['id'] in seen: continue
        seen.add(item['id']); lines.append(f"| `{item['id']}` | {item['label']} | {item['source']} | not_started | 未验证 |")
    lines += ['','## 属性控件入口','','全部控件 ID、提示、输入类型见 `baseline-inventory.json`；菜单、控件、工具组和持久化模型需要联合核对。未进入菜单的可用能力仍属必需项。','',
              '初次核心/UI测试只证明相应用例；不把整个功能域提前标记 verified。']
    target.write_text('\n'.join(lines)+'\n',encoding='utf-8')
    print(json.dumps({'commands':len(seen),'controls':len(parser.controls),'domains':len(domains)}))


if __name__ == '__main__':
    main()
