import {validateImageCorners} from '../image-corner-model.mjs';
import {PROJECT_FORMAT as FORMAT,supportsProjectVersion} from '../persistence/project-format.mjs';
import { validateStyles } from '../effect-model.mjs';
import {decompose} from '../affine.mjs';
import { validateFill,validateAdjustment } from '../fill-model.mjs';
import {validateShape} from '../shape-model.mjs';
import {curveSegments} from '../curve-model.mjs';
import {validateArtboard} from '../artboard-model.mjs';
import {assetReference} from './container-format.mjs';
import {validateFilters} from '../filter-model.mjs';
// Validation reads only binary headers; full PNG/ICC decoding belongs to codecs.
function base64Header(data){const value=atob(data.slice(0,172));return {bytes:Uint8Array.from(value,c=>c.charCodeAt(0)),length:Math.floor(data.length*3/4)-(data.endsWith('==')?2:data.endsWith('=')?1:0)};}
const uint32=(header,offset)=>new DataView(header.bytes.buffer).getUint32(offset);
const ascii=(header,start,end)=>String.fromCharCode(...header.bytes.subarray(start,end));
export const MAX_BYTES = Infinity;
const blends = ['source-over', 'multiply', 'screen', 'overlay', 'darken', 'lighten', 'difference', 'soft-light', 'hard-light'];
function number(value, min, max) { return Number.isFinite(value) && value >= min && value <= max; }
export function pngPixels(data, limit = 16384) {
  if (typeof data !== 'string' || data.length > MAX_BYTES * 1.4 || !/^data:image\/png;base64,[A-Za-z0-9+/]+={0,2}$/.test(data)) throw new Error('图层或蒙版图片必须是 PNG。');
  const b = base64Header(data.slice(22));
  if (b.length < 24 || [...b.bytes.subarray(0,8)].map(v=>v.toString(16).padStart(2,'0')).join('') !== '89504e470d0a1a0a') throw new Error('PNG 图片损坏。');
  const w = uint32(b,16), h = uint32(b,20);
  if (!w || !h || w > limit || h > limit || w * h > 16384 * 16384) throw new Error('图层或蒙版图片尺寸超过限制。');
  return w * h;
}
export function validateProject(p, allowPixels = false) {
  if (!p || p.format !== FORMAT || !supportsProjectVersion(p.version)) throw new Error('不支持的项目格式或版本。请打开 .ccompx 或 .ccomp 项目。');
  const limit = p.version === 1 ? 4096 : 16384;
  if (![p.width, p.height].every(n => Number.isInteger(n) && number(n, 1, limit)) || p.width * p.height > 16384 * 16384) throw new Error('画布尺寸超过此项目版本的限制。');
  if (p.version >= 2 && (!number(p.resolution, 1, 9600) || p.colorSpace !== 'sRGB')) throw new Error('分辨率或颜色空间无效。');
  if(p.version<6&&(p.colorMode||p.colorProfile))throw new Error('CMYK 工作模式需要 v6。');
  if(p.version>=6){if(!['RGB','CMYK'].includes(p.colorMode))throw new Error('颜色模式无效。');if(p.colorMode==='CMYK'){const profile=p.colorProfile;if(!profile||typeof profile.name!=='string'||profile.name.length>200||typeof profile.data!=='string'||profile.data.length>6*1024*1024||!/^[A-Za-z0-9+/]+={0,2}$/.test(profile.data))throw new Error('CMYK 配置文件无效。');const b=base64Header(profile.data);if(b.length<128||b.length>4*1024*1024||ascii(b,36,40)!=='acsp'||ascii(b,16,20)!=='CMYK')throw new Error('需要 CMYK ICC 配置文件。');}}
  if (!Array.isArray(p.layers) || p.layers.length < 1) throw new Error('项目至少需要一个图层。');
  const ids = new Set();
  let pixels = 0;
  const bitmapPixels = item => {
    if(item.asset){if(p.version<16)throw new Error('二进制资产需要v16项目。');return assetReference(item.asset);}
    if (!allowPixels || !item.pixels) return pngPixels(item.data, limit);
    const {width,height,data}=item.pixels;
    if(![width,height].every(n=>Number.isInteger(n)&&number(n,1,limit))||width*height>64*1024*1024||!(data instanceof Uint8Array||data instanceof Uint8ClampedArray)||data.byteLength!==width*height*4)throw new Error('PSD 像素数据无效。');
    return width*height;
  };
  for (const l of p.layers) {
    if (!l || typeof l.id !== 'string' || !l.id.length || l.id.length > 200 || ids.has(l.id)) throw new Error('图层标识无效或重复。');
    ids.add(l.id);if(l.asset&&l.type!=='raster'&&!l.textRasterCache)throw new Error('此图层类型不支持像素资产。');
    if (typeof l.name !== 'string' || l.name.length > 200 || !(p.version >= 3 ? (p.version>=5?(p.version>=7?['raster','text','group','fill','adjustment','shape']:['raster','text','group','fill','adjustment']):['raster','text','group']) : ['raster', 'text']).includes(l.type)) throw new Error('图层信息无效。');
    if (!number(l.x, -100000, 100000) || !number(l.y, -100000, 100000) || !number(l.rotation, -36000, 36000) || !number(l.scale, 0.01, 100) || !number(l.opacity, 0, 1) || !(blends.includes(l.blend) || l.type === 'group' && l.blend === 'pass-through') || typeof l.visible !== 'boolean' || typeof l.locked !== 'boolean') throw new Error('图层属性无效。');
    if (p.version < 3 && (l.mask || l.parentId || l.clipping)) throw new Error('蒙版、图层组和剪贴蒙版需要 v3 项目格式。');
    if (l.clipping !== undefined && typeof l.clipping !== 'boolean') throw new Error('剪贴蒙版标志无效。');
    if (l.parentId !== undefined && l.parentId !== null && typeof l.parentId !== 'string') throw new Error('图层组引用无效。');
    if (p.version < 4 && (l.styles || l.fillOpacity !== undefined || l.textMode || l.textRasterCache)) throw new Error('图层样式和段落文字需要 v4 项目格式。');
    if(p.version<14&&(l.fill?.gradient!==undefined||l.styles&&Object.values(l.styles).some(e=>e?.gradient!==undefined)))throw new Error('多色可编辑渐变需要 v14。');
    const modernGradient=g=>g&&(!['linear','radial'].includes(g.type)||g.reverse!==undefined||g.useOpacity!==undefined);
    if(p.version<15&&(l.shape&&(l.shape.paint!==undefined||l.shape.strokeAlign!==undefined||l.shape.lineJoin!==undefined)||modernGradient(l.fill?.gradient)||Object.values(l.styles||{}).some(e=>modernGradient(e?.gradient))))throw new Error('形状填充与扩展渐变需要 v15。');
    if(l.shape?.paint?.data)pngPixels(l.shape.paint.data,512);
    if (l.styles) validateStyles(l.styles);
    if(l.cornerRadii!==undefined&&(p.version<11||l.type!=='raster'))throw new Error('图片圆角需要 v11 像素图层。');
    if(l.filters!==undefined){if(p.version<9||l.type!=='raster')throw new Error('可编辑滤镜需要 v9 像素图层。');validateFilters(l.filters);if(p.version<10&&l.filters.some(f=>f.kind==='beauty'))throw new Error('美颜滤镜需要 v10 项目。');}
    if (l.stylesEnabled !== undefined && typeof l.stylesEnabled !== 'boolean' || l.fillOpacity !== undefined && !number(l.fillOpacity, 0, 1)) throw new Error('图层样式或填充不透明度无效。');
    for (const key of ['textRasterCache','stylesModified']) if (l[key] !== undefined && typeof l[key] !== 'boolean') throw new Error('文字缓存或样式修改标志无效。');
    if (l.psdEffects && JSON.stringify(l.psdEffects).length > 65536) throw new Error('PSD 样式元数据过大。');
    for(const t of [l,l.mask].filter(Boolean)){for(const key of ['flipX','flipY'])if(t[key]!==undefined&&(typeof t[key]!=='boolean'||p.version<7&&t[key]))throw new Error('翻转属性需要 v7。');if(t.scaleY!==undefined&&!number(t.scaleY,.01,100)||t.skew!==undefined&&!number(t.skew,-100,100))throw new Error('二维变换属性无效。');if(p.version<5&&(t.scaleY!==undefined||t.skew!==undefined))throw new Error('二维变换需要 v5。');}
    if(l.artboard){if(p.version<7||l.type!=='group'||l.parentId)throw new Error('画板需要 v7 根级图层组。');validateArtboard(l.artboard);}
    if(l.type==='shape'){validateShape(l.shape);if(p.version<13&&(l.shape.dashMetric!==undefined||l.shape.bezierChain!==undefined||l.shape.kind!=='path'&&['dashLength','dashGap','lineCap'].some(k=>l.shape[k]!==undefined)))throw new Error('独立虚线间距与连接曲线需要 v13。');if(l.shape.kind==='path'){if(p.version<12)throw new Error('可编辑曲线路径需要 v12。');for(const segment of curveSegments(l.shape))if(segment.some(p=>!Number.isFinite(p.x)||!Number.isFinite(p.y)))throw new Error('曲线几何无效。');}if(l.shape.vertexRadii&&p.version<8)throw new Error('顶点圆角需要 v8。');}
    else if(l.type==='fill'){validateFill(l);if(l.fill.alpha!==undefined&&(p.version<7||!number(l.fill.alpha,0,1)))throw new Error('填充透明度需要 v7。');if(p.version<7)pixels+=l.width*l.height;if(l.fill.data)pixels+=pngPixels(l.fill.data,512);}
    else if(l.type==='adjustment'){validateAdjustment(l);if(p.version<9&&(l.adjustment.values.points||l.adjustment.values.lut))throw new Error('多点曲线和导入 LUT 需要 v9。');}
    else if (l.type === 'raster') {
      pixels += bitmapPixels(l);
      if(l.cornerRadii!==undefined){const image=l.asset||(allowPixels&&l.pixels?l.pixels:null),bytes=image?null:base64Header(l.data.slice(22));validateImageCorners(l.cornerRadii,image?image.width:uint32(bytes,16),image?image.height:uint32(bytes,20));}
    } else if (l.type === 'text') {
      if (typeof l.text !== 'string' || l.text.length > 10000 || typeof l.font !== 'string' || l.font.length > 200 || !number(l.fontSize, 1, 1000) || !/^#[\da-f]{6}$/i.test(l.color) || typeof l.bold !== 'boolean') throw new Error('文字图层信息无效。');
      if(l.paragraph){if(p.version<7)throw new Error('段落属性需要 v7。');for(const key of ['leftIndent','rightIndent','firstIndent','spaceBefore','spaceAfter'])if(l.paragraph[key]!==undefined&&!number(l.paragraph[key],key==='firstIndent'?-1000:0,10000))throw new Error('段落间距无效。');if(l.paragraph.list&&!['none','bullet','number'].includes(l.paragraph.list)||l.paragraph.direction&&!['ltr','rtl'].includes(l.paragraph.direction))throw new Error('段落属性无效。');}
      if(l.strike!==undefined&&(p.version<7||typeof l.strike!=='boolean'))throw new Error('删除线属性无效。');
      if(l.fontWeight!==undefined&&!number(l.fontWeight,100,900)||['italic','underline'].some(k=>l[k]!==undefined&&typeof l[k]!=='boolean'))throw new Error('字体样式无效。');
      if(l.textGeometry){const m=l.textGeometry.matrix;if(!Array.isArray(m)||m.length!==6||!m.every(n=>number(n,-100000,100000)))throw new Error('PSD 文字矩阵无效。');decompose(m.slice(0,4));}
      if (l.textMode !== undefined && !['point', 'paragraph'].includes(l.textMode) || l.align !== undefined && !['left','center','right',...(p.version>=8?['justify-left','justify-center','justify-right','justify-all']:[])].includes(l.align) || l.lineHeight !== undefined && !number(l.lineHeight, .5, 5) || l.letterSpacing !== undefined && !number(l.letterSpacing, -100, 1000)) throw new Error('文字排版属性无效。');
      if (l.textMode === 'paragraph' && (!number(l.boxWidth, 1, 16384) || !number(l.boxHeight, 1, 16384))) throw new Error('段落文字框尺寸无效。');
      if (l.textRasterCache) pixels += bitmapPixels(l);
      if(l.cornerRadii!==undefined){const image=l.asset||(allowPixels&&l.pixels?l.pixels:null),bytes=image?null:base64Header(l.data.slice(22));validateImageCorners(l.cornerRadii,image?image.width:uint32(bytes,16),image?image.height:uint32(bytes,20));}
    } else if (l.data !== undefined || !l.artboard&&(l.x !== 0 || l.y !== 0) || l.scale !== 1 || l.rotation !== 0 || typeof l.collapsed !== 'boolean') throw new Error('图层组的变换或折叠状态无效。');
    if (l.mask) {
      const m = l.mask;
      if (!number(m.x, -100000, 100000) || !number(m.y, -100000, 100000) || !number(m.scale, .01, 100) || !number(m.rotation, -36000, 36000) || !number(m.defaultColor, 0, 255) || !number(m.density, 0, 1) || !number(m.feather, 0, 100) || typeof m.enabled !== 'boolean' || typeof m.linked !== 'boolean') throw new Error('蒙版属性无效。');
      pixels += bitmapPixels(m);
    }
  }
  if(p.guides!==undefined&&(!Array.isArray(p.guides)||p.guides.length>200||p.guides.some(g=>!g||typeof g.id!=='string'||!['x','y'].includes(g.axis)||!number(g.position,-100000,100000))))throw new Error('参考线无效。');
  if(p.ruler&&(!['px','in','cm','mm','pt'].includes(p.ruler.unit)||!p.ruler.origin||!number(p.ruler.origin.x,-100000,100000)||!number(p.ruler.origin.y,-100000,100000)||['visible','guidesVisible','locked'].some(k=>typeof p.ruler[k]!=='boolean')))throw new Error('标尺属性无效。');
  const byId = new Map(p.layers.map(l => [l.id, l]));
  for (const l of p.layers) {
    const chain = new Set([l.id]); let parent = l.parentId;
    while (parent) {
      const group = byId.get(parent);
      if (!group || group.type !== 'group' || chain.has(parent) || chain.size > (l.type === 'group' ? 9 : 10)) throw new Error('图层组层级无效、循环引用或超过 10 层。');
      chain.add(parent); parent = group.parentId;
    }
  }
  if (!ids.has(p.activeId)) throw new Error('当前图层不存在。');
  return p;
}
