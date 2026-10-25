import {bindHistoryResources,releaseHistoryResources} from './raster-resources.js';
import {createRenderPlan} from './render-plan.mjs';
import {createPixelCanvas,decorateRasterCanvas,isPagedCanvas,disposePixelCanvas} from './raster-canvas.js';
import {drawRaster} from './raster-access.js';
export {createPixelCanvas as pixelCanvas} from './raster-canvas.js';
import {createRenderBounds} from './render-bounds.mjs';
import {renderCacheContext} from './render-cache-context.mjs';
import {renderColorPolicy,proofStatus} from './render-color-policy.mjs';
import {hasImageCorners} from './image-corner-model.mjs';
import {persistentMetadata} from './persistence/project-dto.mjs';
import {importRasterPixels} from './raster-import.js';
import {drawRoundedImage} from './rounded-image-renderer.js';
import {compactFilters} from './beauty-assets.mjs';
import { affine, inverse, multiply, vector, decompose } from './affine.mjs';
import {getPreferences} from './preferences-store.mjs';
import {memoryBudget} from './memory-budget.mjs';
import {PROJECT_FORMAT,CURRENT_PROJECT_VERSION,MAX_DOCUMENT_PIXELS} from './persistence/project-format.mjs';
import {captureHistoryPixels,restoreHistoryPixels,historyBytes,markHistoryPixels,disposeHistorySnapshots} from './history-pixels.js';
import {takeSurface,returnSurface} from './render-surfaces.js';
import {tryGPU} from './gpu-renderer.js';
import { colorProfile,proofPixels,releaseColorProfile } from './color-engine.mjs';
import { childrenOf, ancestors, descendants, isVisible } from './layer-tree.js';
import { paintFill, applyAdjustment } from './fill-renderer.js';
import { applyEffects } from './effects.js';
import { hasEffects,effectPadding } from './effect-model.mjs';
import { paintShape,normalizeShapeTransform,shapePadding } from './shape-model.mjs';
import {prepareShapePattern} from './shape-paint.mjs';
import { layoutText,paintTextLine } from './text-layout.js';
import {drawFiltered,hasFilters,prepareFilterAssets,releaseFilters} from './filter-renderer.js';
import {filterPadding} from './filter-model.mjs';
export const MAX_PIXELS = MAX_DOCUMENT_PIXELS;
const revisions = new WeakMap();
const surfaceIds=new WeakMap();let surfaceSerial=0;
const surfaceId=bitmap=>bitmap?(surfaceIds.get(bitmap)||(()=>{const id=++surfaceSerial;surfaceIds.set(bitmap,id);return id;})()):0;
export const pixelRevision = bitmap => Math.max(revisions.get(bitmap)||0,isPagedCanvas(bitmap)?bitmap.revision:0);
export function canvas(width, height) {
  const result = typeof document==='undefined' ? new OffscreenCanvas(width,height) : document.createElement('canvas');
  result.width = width; result.height = height;
  return decorateRasterCanvas(result);
}
export function baseLayer(name, type = 'raster') {
  return { id: crypto.randomUUID(), name, type, x: 0, y: 0, scale: 1, rotation: 0, opacity: 1, blend: 'source-over', visible: true, locked: false };
}
export function rasterLayer(name, width, height, background) {
  const layer = { ...baseLayer(name), canvas: createPixelCanvas(width, height) };
  if (background && background !== 'transparent') {
    const ctx = layer.canvas.getContext('2d');
    ctx.fillStyle = background; ctx.fillRect(0, 0, width, height);
  }
  return layer;
}
export function textLayer(text, x, y, color) {
  return { ...baseLayer('文字', 'text'), text, x, y, color, font: 'Microsoft YaHei', fontSize: 64, bold: false };
}
export function groupLayer(name) { return { ...baseLayer(name, 'group'), blend: 'pass-through', collapsed: false, parentId: null }; }
export function invalidateAppearance(target){const surface=target._surface;if(surface){memoryBudget.delete(surface);queueMicrotask(()=>{surface.canvas.width=surface.canvas.height=1;});}delete target._surface;}
export function invalidatePixels(target,region) { if(target.canvas){revisions.set(target.canvas,pixelRevision(target.canvas)+1);markHistoryPixels(target.canvas,region);}invalidateAppearance(target);delete target.data;delete target._bounds; }
export const renderBounds=createRenderBounds({bounds,transformPoint,hasFilters});
function intersects(a,b){return a.x<b.x+b.width&&b.x<a.x+a.width&&a.y<b.y+b.height&&b.y<a.y+a.height;}
export function pixelRegion(surface,project){
 const ox=surface._originX||0,oy=surface._originY||0,r=project._renderRegion;
 const x=Math.max(ox,r?.x??ox),y=Math.max(oy,r?.y??oy),right=Math.min(ox+surface.width,r? r.x+r.width:ox+surface.width),bottom=Math.min(oy+surface.height,r?r.y+r.height:oy+surface.height);
 return{x,y,width:Math.max(0,right-x),height:Math.max(0,bottom-y),localX:x-ox,localY:y-oy};
}
export function transformPoint(layer, p) {
  const v = vector(affine(layer),p); return {x:layer.x+v.x,y:layer.y+v.y};
}
export function updateLinkedMask(layer, previous) {
  if (!layer.mask?.linked) return;
  const mask = layer.mask, pos = transformPoint(layer, localPoint(previous, mask));
  mask.x = pos.x; mask.y = pos.y; Object.assign(mask,decompose(multiply(multiply(affine(layer),inverse(affine(previous))),affine(mask))));if(mask._surface)memoryBudget.delete(mask._surface); delete mask._surface;
}
export function textFont(layer) {
  return (layer.italic ? 'italic ' : '') + (layer.bold ? '700 ' : (layer.fontWeight || 400) + ' ') + layer.fontSize + 'px "' + layer.font.replace(/["\\]/g, '') + '", "Microsoft YaHei", sans-serif';
}
export function textLines(layer) {
  const ctx = canvas(1, 1).getContext('2d'); ctx.font = textFont(layer); ctx.letterSpacing = (layer.letterSpacing || 0) + 'px';
  if (layer.textMode !== 'paragraph') return layer.text.split('\n');
  const lines = [];
  for (const paragraph of layer.text.split('\n')) {
    let line = '';
    for (const character of Array.from(paragraph)) { if (line && ctx.measureText(line + character).width > layer.boxWidth) { lines.push(line); line = ''; } line += character; }
    lines.push(line);
  }
  return lines;
}
export function bounds(layer) {
  if(layer.artboard)return {width:layer.artboard.width,height:layer.artboard.height};
  if(layer.type==='shape')return {width:layer.shape.width,height:layer.shape.height};
  if(layer.type==='fill')return {width:layer.width,height:layer.height};
  if(layer.type==='adjustment')return {width:1,height:1};
  if (layer.type === 'group') return { width: 1, height: 1 };
  if (layer.canvas) return { width: layer.canvas.width, height: layer.canvas.height };
  const ctx = canvas(1, 1).getContext('2d');
  ctx.font = textFont(layer);
  ctx.letterSpacing = (layer.letterSpacing || 0) + 'px';
  const lines = textLines(layer);
  return { width: layer.textMode === 'paragraph' ? layer.boxWidth : Math.max(12, ...layoutText(ctx,layer).lines.map(line => ctx.measureText(line.text).width+line.x)), height: layer.textMode === 'paragraph' ? layer.boxHeight : layoutText(ctx,layer).height };
}
export function visualBounds(layer) {
  if (!layer.canvas) return { x:0,y:0,...bounds(layer) };
  if(isPagedCanvas(layer.canvas))return layer.canvas.sparseBounds()||{x:0,y:0,width:0,height:0};
  if (layer._bounds) return layer._bounds;
  const w = layer.canvas.width,h = layer.canvas.height,data = layer.canvas.getContext('2d').getImageData(0,0,w,h).data;
  let left=w,top=h,right=-1,bottom=-1;
  for (let y=0;y<h;y++) for (let x=0;x<w;x++) if (data[(y*w+x)*4+3]) { left=Math.min(left,x);top=Math.min(top,y);right=Math.max(right,x);bottom=Math.max(bottom,y); }
  layer._bounds = right<left ? {x:0,y:0,width:w,height:h,empty:true} : {x:left,y:top,width:right-left+1,height:bottom-top+1}; return layer._bounds;
}
export function layerTransform(ctx, layer) {
  ctx.transform(...affine(layer),layer.x,layer.y);
}
export function localPoint(layer, point) {
  return vector(inverse(affine(layer)),{x:point.x-layer.x,y:point.y-layer.y});
}
export function drawLayer(ctx, layer,owner=layer.canvas) {
  if (!layer.visible || layer.opacity === 0) return;
  ctx.save();
  ctx.globalAlpha = layer.opacity;
  ctx.globalCompositeOperation = layer.blend;
  layerTransform(ctx, layer);
  if(layer.type==='adjustment'){ctx.restore();return;}
  if(layer.type==='fill')paintFill(ctx,layer,owner);
  else if(layer.type==='shape')paintShape(ctx,layer.shape);
  else if (layer.type === 'raster' || layer.textRasterCache && layer.canvas) {const revision=pixelRevision(layer.canvas);if(hasImageCorners(layer))drawRoundedImage(ctx,layer,owner,revision,(target,factor)=>{if(hasFilters(layer))drawFiltered(target,{...layer,scale:1/factor,scaleY:1/factor,rotation:0,skew:0,_filterRevision:revision},owner);else drawRaster(target,layer.canvas,0,0);});else if(hasFilters(layer))drawFiltered(ctx,{...layer,_filterRevision:revision},owner);else drawRaster(ctx,layer.canvas,0,0);}
  else {
    ctx.font = textFont(layer); ctx.textBaseline = 'top'; ctx.fillStyle = layer.color;
    ctx.letterSpacing = (layer.letterSpacing || 0) + 'px';
    const size = bounds(layer);
    if (layer.textMode === 'paragraph') { ctx.beginPath(); ctx.rect(0, 0, size.width, size.height); ctx.clip(); }
    ctx.direction=layer.paragraph?.direction||'ltr';
    layoutText(ctx,layer).lines.forEach(line=>paintTextLine(ctx,layer,line,size));
  }
  ctx.restore();
}
export function maskSurface(project, mask,region) {
  const x=region?.x||0,y=region?.y||0,width=region?.width||project.width,height=region?.height||project.height;
  const key = [width,height,x,y, mask.x, mask.y, mask.scale, mask.scaleY, mask.skew, mask.rotation,mask.flipX,mask.flipY, mask.defaultColor, mask.density, mask.feather,pixelRevision(mask.canvas)].join(',');
  if (mask._surface?.key === key && mask._surface.bitmap === mask.canvas){memoryBudget.touch(mask._surface);return mask._surface.canvas;}
  invalidateAppearance(mask);
  let pixels = canvas(width,height), ctx = pixels.getContext('2d');
  const gray = Math.round(mask.defaultColor ?? 255);
  ctx.fillStyle = `rgb(${gray},${gray},${gray})`; ctx.fillRect(0, 0, pixels.width, pixels.height);
  ctx.save();ctx.translate(-x,-y); layerTransform(ctx, mask); ctx.drawImage(mask.canvas, 0, 0); ctx.restore();
  if (mask.feather > 0) {
    const blurred = canvas(width,height), b = blurred.getContext('2d');
    b.fillStyle = `rgb(${gray},${gray},${gray})`; b.fillRect(0, 0, blurred.width, blurred.height); b.filter = `blur(${mask.feather}px)`; b.drawImage(pixels, 0, 0); returnSurface(pixels,project._owner||project);pixels = blurred; ctx = b;
  }
  const image = ctx.getImageData(0, 0, pixels.width, pixels.height), density = mask.density ?? 1;
  for (let i = 0; i < image.data.length; i += 4) {
    const value = image.data[i] * .2126 + image.data[i + 1] * .7152 + image.data[i + 2] * .0722;
    image.data[i + 3] = Math.round(255 * (1 - density) + value * density);
    image.data[i] = image.data[i + 1] = image.data[i + 2] = 255;
  }
  ctx.putImageData(image, 0, 0);pixels._originX=x;pixels._originY=y;const entry={key,bitmap:mask.canvas,canvas:pixels};mask._surface=entry;memoryBudget.set(entry,width*height*4,()=>{if(mask._surface===entry)invalidateAppearance(mask);},project._owner||project);return pixels;
}
export function maskPixels(project,mask,r){const pad=Math.ceil((mask.feather||0)*3),region={x:r.x-pad,y:r.y-pad,width:r.width+pad*2,height:r.height+pad*2};if(region.width>16384||region.height>16384)return maskSurface(project,mask).getContext('2d').getImageData(r.x,r.y,r.width,r.height).data;return maskSurface(project,mask,region).getContext('2d').getImageData(pad,pad,r.width,r.height).data;}
export function layerSurface(project, layer, includeMask = true) {
  const cache=project._renderCache,gradientFill=!!layer.fill?.gradient,cropGradient=gradientFill&&!hasEffects(layer);
  // Clipped fills must cover their own bounds, including when an enclosing group
  // is larger than the current tile. A tile-sized surface can lose their color.
  const clippedFill=layer.type==='fill'&&layer.clipping&&!hasEffects(layer);
  let box=cache&&(!layer.styles?.patternOverlay?.enabled&&(project._sampleRegion||gradientFill||layer.type!=='fill'||clippedFill))?renderBounds(layer,project):null;
  const filtered=hasFilters(layer)||hasImageCorners(layer)||layer.type==='group'&&descendants(project,layer.id).some(l=>hasFilters(l)||hasImageCorners(l));
  if(box&&(filtered||project._sampleRegion||cropGradient)&&(!project._sampleRegion||!hasEffects(layer))){const r=project._renderRegion||{x:0,y:0,width:project.width,height:project.height},pad=effectPadding(layer)+2,x=Math.max(box.x,r.x-pad),y=Math.max(box.y,r.y-pad),right=Math.min(box.x+box.width,r.x+r.width+pad),bottom=Math.min(box.y+box.height,r.y+r.height+pad);box={x,y,width:Math.max(1,right-x),height:Math.max(1,bottom-y)};}
  const local=box&&box.width>0&&box.height>0&&box.width<=16384&&box.height<=16384&&box.width*box.height<=32*1024*1024;
  const originX=local?box.x:0,originY=local?box.y:0,rx=local?(layer.type==='group'?originX:layer.x):0,ry=local?(layer.type==='group'?originY:layer.y):0;
  const content=item=>({...Object.fromEntries(Object.entries(item).filter(([k])=>!['canvas','mask','data'].includes(k)&&!k.startsWith('_'))),x:item.x-originX,y:item.y-originY,bitmap:surfaceId(item.canvas),revision:pixelRevision(item.canvas),pattern:surfaceId(item._pattern),mask:item.mask?content(item.mask):undefined});
  const children=cache&&layer.type==='group'?descendants(project,layer.id):undefined,members=children?.map(content);
  if(members&&children.some(l=>l.stylesEnabled!==false&&l.styles?.patternOverlay?.enabled))members.push({patternOrigin:[originX,originY]});
  const key=cache?JSON.stringify([project._renderContextKey||renderCacheContext(project),includeMask,local?0:layer.x,local?0:layer.y,layer.scale,layer.scaleY,layer.skew,layer.rotation,layer.flipX,layer.flipY,layer.type,layer.width,layer.height,layer.text,layer.font,layer.fontSize,layer.fontWeight,layer.bold,layer.italic,layer.underline,layer.color,layer.align,layer.letterSpacing,layer.lineHeight,layer.textMode,layer.boxWidth,layer.boxHeight,layer.paragraph,layer.strike,layer.shape,layer.artboard,layer.textRasterCache,layer.fill,layer.fillOpacity,layer.stylesEnabled,layer.styles,layer.cornerRadii,compactFilters(layer.filters),(filtered||project._sampleRegion||cropGradient)&&[box?.width,box?.height,originX-layer.x,originY-layer.y],layer.mask&&[layer.mask.x-rx,layer.mask.y-ry,layer.mask.scale,layer.mask.scaleY,layer.mask.skew,layer.mask.rotation,layer.mask.flipX,layer.mask.flipY,layer.mask.enabled,layer.mask.density,layer.mask.feather,layer.mask.defaultColor,pixelRevision(layer.mask.canvas)],pixelRevision(layer.canvas),!!local,local?null:[project.width,project.height],members]):null;
  const entry=key&&cache.get(layer.id);
  const dx=layer.type==='group'?originX-(entry?.originX||0):layer.x-(entry?.x||0),dy=layer.type==='group'?originY-(entry?.originY||0):layer.y-(entry?.y||0);
  if(entry?.key===key&&entry.bitmap===layer.canvas&&entry.mask===layer.mask?.canvas&&(!local||Math.abs(dx-Math.round(dx))<1e-6&&Math.abs(dy-Math.round(dy))<1e-6)){entry.surface._originX=entry.originX+(local?Math.round(dx):0);entry.surface._originY=entry.originY+(local?Math.round(dy):0);return entry.surface;}
  const result = canvas(local?box.width:project.width,local?box.height:project.height), ctx = result.getContext('2d');
  result._originX=originX;result._originY=originY;
  ctx.translate(-originX,-originY);
  if (layer.type === 'group') { const content={...project,_renderRegion:project._sampleRegion&&!hasEffects(layer)?project._renderRegion:undefined};if(layer.artboard)renderArtboard(ctx,content,layer);else renderSiblings(ctx,content,layer.id); }
  else drawLayer(ctx, { ...layer, opacity: 1, blend: 'source-over', visible: true },project._owner||project);
  if (includeMask && layer.mask?.enabled) { ctx.globalCompositeOperation = 'destination-in'; ctx.drawImage(maskSurface(project, layer.mask,local?box:undefined),originX,originY); }
  let region;
  if (!project._renderCache && layer.type !== 'group' && (hasEffects(layer) || (layer.fillOpacity ?? 1) !== 1)) { const rawBounds=visualBounds(layer),sp=layer.type==='shape'?shapePadding(layer.shape):0,b={x:rawBounds.x-sp,y:rawBounds.y-sp,width:rawBounds.width+2*sp,height:rawBounds.height+2*sp}, points=[[b.x,b.y],[b.x+b.width,b.y],[b.x,b.y+b.height],[b.x+b.width,b.y+b.height]].map(([x,y])=>transformPoint(layer,{x,y})); const margin=layer.type==='text'&&!layer.textRasterCache ? layer.fontSize*Math.max(layer.scale,layer.scaleY??layer.scale) : 2; region={x:Math.min(...points.map(p=>p.x))-margin,y:Math.min(...points.map(p=>p.y))-margin,right:Math.max(...points.map(p=>p.x))+margin,bottom:Math.max(...points.map(p=>p.y))+margin}; }
  const output=applyEffects(result, layer,region);
  output._originX=originX;output._originY=originY;
  if(key)cache.put(layer.id,{key,bitmap:layer.canvas,mask:layer.mask?.canvas,surface:output,x:layer.x,y:layer.y,originX,originY});
  return output;
}
function blendColor(b, s, mode) {
  if (mode === 'multiply') return b * s;
  if (mode === 'screen') return b + s - b * s;
  if (mode === 'overlay') return b <= .5 ? 2 * b * s : 1 - 2 * (1 - b) * (1 - s);
  if (mode === 'hard-light') return s <= .5 ? 2 * b * s : 1 - 2 * (1 - b) * (1 - s);
  if (mode === 'soft-light') return s <= .5 ? b - (1 - 2 * s) * b * (1 - b) : b + (2 * s - 1) * ((b <= .25 ? ((16 * b - 12) * b + 4) * b : Math.sqrt(b)) - b);
  if (mode === 'darken') return Math.min(b, s);
  if (mode === 'lighten') return Math.max(b, s);
  if (mode === 'difference') return Math.abs(b - s);
  return s;
}
function clipBlend(target, source, opacity, blend,project) {
  const area=pixelRegion(target,project),sx=source._originX||0,sy=source._originY||0,x=Math.max(area.x,sx),y=Math.max(area.y,sy),r={x,y,width:Math.min(area.x+area.width,sx+source.width)-x,height:Math.min(area.y+area.height,sy+source.height)-y,localX:x-(target._originX||0),localY:y-(target._originY||0)};if(r.width<=0||r.height<=0)return;
  const ctx = target.getContext('2d'), a = ctx.getImageData(r.localX,r.localY,r.width,r.height), b = source.getContext('2d').getImageData(r.x-(source._originX||0),r.y-(source._originY||0),r.width,r.height);
  for (let i = 0; i < a.data.length; i += 4) {
    if (!a.data[i + 3] || !b.data[i + 3]) continue;
    const alpha = b.data[i + 3] / 255 * opacity;
    for (let c = 0; c < 3; c++) a.data[i + c] = Math.round((1 - alpha) * a.data[i + c] + alpha * 255 * blendColor(a.data[i + c] / 255, b.data[i + c] / 255, blend));
  }
  ctx.putImageData(a,r.localX,r.localY);
}
function renderArtboard(ctx,project,layer) {
  const a=layer.artboard;if(![layer.x,layer.y,a.width,a.height].every(Number.isInteger)){renderBackdrop(ctx,project,{...layer,opacity:1,mask:undefined});return;}
  ctx.save();ctx.beginPath();ctx.rect(layer.x,layer.y,a.width,a.height);ctx.clip();
  if(a.background!=='transparent'){ctx.fillStyle=a.background;ctx.fillRect(layer.x,layer.y,a.width,a.height);}
  // Pixel readback/writeback ignores Canvas clipping; carry the integer board intersection explicitly.
  const r=project._renderRegion,x=Math.max(layer.x,r?.x??layer.x),y=Math.max(layer.y,r?.y??layer.y),right=Math.min(layer.x+a.width,r?r.x+r.width:layer.x+a.width),bottom=Math.min(layer.y+a.height,r?r.y+r.height:layer.y+a.height);
  try{if(right>x&&bottom>y)renderSiblings(ctx,{...project,_renderRegion:{x,y,width:right-x,height:bottom-y}},layer.id);}finally{ctx.restore();}
}
function renderBackdrop(ctx,project,layer){
 const surface=takeSurface(ctx.canvas.width,ctx.canvas.height),g=surface.getContext('2d'),ox=ctx.canvas._originX||0,oy=ctx.canvas._originY||0;surface._originX=ox;surface._originY=oy;g.translate(-ox,-oy);g.drawImage(ctx.canvas,ox,oy);
 try{
 if(layer.artboard){const a=layer.artboard;if(a.background!=='transparent'){g.fillStyle=a.background;const x=Math.floor(layer.x),y=Math.floor(layer.y);g.fillRect(x,y,Math.ceil(layer.x+a.width)-x,Math.ceil(layer.y+a.height)-y);}}
 renderSiblings(g,project,layer.id);
 const r=pixelRegion(ctx.canvas,project);if(!r.width||!r.height)return;
 const before=ctx.getImageData(r.localX,r.localY,r.width,r.height),after=g.getImageData(r.x-ox,r.y-oy,r.width,r.height),mask=layer.mask?.enabled?maskPixels(project,layer.mask,r):null;
 for(let n=0;n<before.data.length;n+=4){
  let coverage=1;if(layer.artboard){const x=r.x+n/4%r.width,y=r.y+Math.floor(n/4/r.width),a=layer.artboard;coverage=Math.max(0,Math.min(x+1,layer.x+a.width)-Math.max(x,layer.x))*Math.max(0,Math.min(y+1,layer.y+a.height)-Math.max(y,layer.y));if(!coverage)continue;}
  const weight=layer.opacity*(mask?mask[n+3]/255:1)*coverage,a=before.data[n+3]/255,b=after.data[n+3]/255,alpha=a*(1-weight)+b*weight;
  for(let c=0;c<3;c++)before.data[n+c]=alpha?(before.data[n+c]*a*(1-weight)+after.data[n+c]*b*weight)/alpha:0;
  before.data[n+3]=alpha*255;
 }
 ctx.putImageData(before,r.localX,r.localY);
 }finally{returnSurface(surface,project._owner||project);}
}
function renderSiblings(ctx, project, parentId = null) {
  const plan=project._renderPlan||createRenderPlan(project);
  for (const {layer:l,clipped,mode} of plan.siblings(parentId)) {
    if(l.type==='adjustment'){if(l.visible&&l.opacity)applyAdjustment(ctx,project,l);continue;}
    if (!l.visible || l.opacity === 0) continue;
    if(project._renderRegion&&!intersects(renderBounds(l,project),project._renderRegion))continue;
    if (mode==='passthrough'||mode==='artboard') { if(l.artboard)renderArtboard(ctx,project,l);else renderSiblings(ctx, project, l.id); continue; }
    if (mode==='backdrop') {
      renderBackdrop(ctx,project,l);continue;
    }
    if (mode==='direct') { drawLayer(ctx, l,project._owner||project); continue; }
    let pixels = layerSurface(project, l);
    const copied=clipped.length&&project._renderCache;
    if(copied){const copy=takeSurface(pixels.width,pixels.height);copy.getContext('2d').drawImage(pixels,0,0);copy._originX=pixels._originX;copy._originY=pixels._originY;pixels=copy;}
    for (const upper of clipped) if (upper.visible && upper.opacity) {if(upper.type==='adjustment')applyAdjustment(pixels.getContext('2d'),project,upper);else clipBlend(pixels, layerSurface(project, upper), upper.opacity, upper.blend,project);}
    ctx.save(); ctx.globalAlpha = l.opacity; ctx.globalCompositeOperation = l.blend === 'pass-through' ? 'source-over' : l.blend; ctx.drawImage(pixels,pixels._originX||0,pixels._originY||0); ctx.restore();
    if(copied)returnSurface(pixels,project._owner||project);
  }
}
export function composite(project, background, proof=true) {
  const result = canvas(project.width, project.height);
  renderInto(result, project, background,proof);
  return result;
}
export function renderInto(target, project, background,proof=true) {
  project={...project,_owner:project._owner||project,_renderPlan:project._renderPlan?.layers===project.layers?project._renderPlan:createRenderPlan(project),_renderContextKey:project._renderContextKey||renderCacheContext(project,{proof})};
  const policy=renderColorPolicy(project,{proof}),profile=policy.iccProof?colorProfile(project.colorProfile?.data,project._owner):null;
  if(!policy.iccProof)releaseColorProfile(project._owner);target.dataset??={};target.dataset.proofStatus=proofStatus(policy,!!profile);
  if(tryGPU(target,project,background,proof,{surface:layerSurface,revision:pixelRevision,effects:hasEffects}))return;
  if(target.dataset)target.dataset.backend='canvas2d';
  const ctx = target.getContext('2d');
  ctx.imageSmoothingQuality='low';
  ctx.save();ctx.setTransform(1,0,0,1,0,0);const ox=target._originX||0,oy=target._originY||0;ctx.translate(-ox,-oy);if(project._renderRegion){const r=project._renderRegion;ctx.beginPath();ctx.rect(r.x,r.y,r.width,r.height);ctx.clip();}
  ctx.clearRect(ox,oy,target.width,target.height);
  if (background) { ctx.fillStyle = background; ctx.fillRect(ox,oy,target.width,target.height); }
  renderSiblings(ctx, project);
  if(policy.iccProof){const r=pixelRegion(target,project);if(profile&&r.width&&r.height)ctx.putImageData(proofPixels(ctx.getImageData(r.localX,r.localY,r.width,r.height),profile),r.localX,r.localY);}
  ctx.restore();
}
export function hitLayer(project, point) {
  const pixel = canvas(1, 1), ctx = pixel.getContext('2d');
  const masks=new Map();
  const maskAlpha = mask => {
    if(masks.has(mask))return masks.get(mask);
    let value;
    if(mask.feather>0)value=maskSurface(project,mask).getContext('2d').getImageData(Math.floor(point.x),Math.floor(point.y),1,1).data[3]/255;
    else {
      const c=canvas(1,1),m=c.getContext('2d'),gray=Math.round(mask.defaultColor??255);m.fillStyle=`rgb(${gray},${gray},${gray})`;m.fillRect(0,0,1,1);
      m.translate(-Math.floor(point.x),-Math.floor(point.y));layerTransform(m,mask);m.drawImage(mask.canvas,0,0);const rgba=m.getImageData(0,0,1,1).data,density=mask.density??1;
      value=Math.round(255*(1-density)+(rgba[0]*.2126+rgba[1]*.7152+rgba[2]*.0722)*density)/255;
    }
    masks.set(mask,value);return value;
  };
  const alpha = l => {
    ctx.clearRect(0, 0, 1, 1); ctx.save(); ctx.translate(-Math.floor(point.x), -Math.floor(point.y)); drawLayer(ctx, { ...l, filters:l.filters?.filter(f=>f.kind!=='beauty'),blend: 'source-over' },project); ctx.restore();
    let value = ctx.getImageData(0, 0, 1, 1).data[3];
    if (l.mask?.enabled) value *= maskAlpha(l.mask);
    return value;
  };
  for (const l of [...project.layers].reverse()) {
    if (l.type === 'group' || !isVisible(project, l) || !alpha(l)) continue;
    if(ancestors(project,l).some(a=>a.artboard&&(point.x<a.x||point.y<a.y||point.x>a.x+a.artboard.width||point.y>a.y+a.artboard.height)))continue;
    const parents = ancestors(project, l);
    if (parents.some(p => !p.opacity || p.mask?.enabled && !maskAlpha(p.mask))) continue;
    if (l.clipping) { const siblings = childrenOf(project, l.parentId), base = siblings.slice(0, siblings.indexOf(l)).reverse().find(p => !p.clipping); if (!base || base.type === 'group' || !base.visible || !alpha(base)) continue; }
    return l;
  }
  return project.layers.slice().reverse().find(l=>l.artboard&&isVisible(project,l)&&l.opacity>0&&point.x>=l.x&&point.y>=l.y&&point.x<l.x+l.artboard.width&&point.y<l.y+l.artboard.height)||null;
}
export function serialize(project, forHistory = false,encodedPixels=new Map(),pixelFields) {
  const bitmapFields = item => {
    if(pixelFields)return pixelFields(item);
    if(!forHistory)return {data:encodedPixels.get(item.canvas)||(item.data?.startsWith('data:image/png;base64,')?item.data:item.canvas.toDataURL('image/png'))};
    return {_tiles:captureHistoryPixels(item.canvas,pixelRevision(item.canvas)),...(item._bounds?{_bounds:{...item._bounds}}:{})};
  };
  return {
    format: PROJECT_FORMAT, version: CURRENT_PROJECT_VERSION,colorMode:project.colorMode||'RGB',...(project.colorProfile?{colorProfile:structuredClone(project.colorProfile)}:{}), guides:(project.guides || []).map(g=>({...g})), ruler:structuredClone(project.ruler || {unit:'px',origin:{x:0,y:0},visible:true,guidesVisible:true,locked:false}), width: project.width, height: project.height, resolution: project.resolution ?? 72, colorSpace: 'sRGB', activeId: project.activeId,
    layers: project.layers.map(layer => {
      const { canvas: pixels, mask, data, asset, _bitmap,_tiles, _surface, _bounds, _fill, _pattern, ...metadata } = layer;
      const settings=forHistory?structuredClone(metadata):persistentMetadata(metadata),output=pixels?{...settings,...bitmapFields(layer)}:settings;
      if (mask) { const { canvas: bitmap, data, asset, _bitmap,_tiles, _surface, _bounds, ...settings } = mask; output.mask = { ...(forHistory?settings:persistentMetadata(settings)), ...bitmapFields(mask) }; }
      return output;
    })
  };
}
export async function decodeImage(data) {
  const image = new Image();
  if(data.startsWith('https://compositor-import.local/')||data.startsWith('compositor-image:')||data.startsWith('compositor-project:'))image.crossOrigin='anonymous';
  image.src = data;
  await image.decode().catch(() => { throw new Error('图片无法读取，可能已损坏或格式不受支持。'); });
  if (!image.naturalWidth || !image.naturalHeight || image.naturalWidth > 16384 || image.naturalHeight > 16384 || image.naturalWidth * image.naturalHeight > MAX_PIXELS) throw new Error('图片超过当前绘图引擎的单边尺寸范围。');
  return image;
}
export async function serializeForSave(project){const encoded=new Map();for(const layer of project.layers)for(const item of [layer,layer.mask])if(item?.canvas&&isPagedCanvas(item.canvas)&&!encoded.has(item.canvas)){const source=item.canvas,revision=pixelRevision(source),data=(item.data?.startsWith('data:image/png;base64,')?item.data:null)||await source.toDataURLAsync();if(item.canvas!==source||pixelRevision(source)!==revision)throw new Error('保存时源像素已改变，请重试。');item.data=data;encoded.set(source,data);}return {...serialize(project,false,encoded),version:15};}
export function releaseRasterPixels(project){const seen=new Set();for(const layer of project.layers)for(const item of [layer,layer.mask])if(item?.canvas&&isPagedCanvas(item.canvas)&&!seen.has(item.canvas)){seen.add(item.canvas);disposePixelCanvas(item.canvas);}}
async function restoreLayerPixels(item){
 const {pixels:raw,_bitmap,_tiles}=item;let pixels;
 if(!raw&&!_tiles&&!_bitmap)return importRasterPixels(item.data,decodeImage,{pixelCount:item.asset?item.asset.width*item.asset.height:undefined});
 try{const image=raw||_tiles||_bitmap,width=image.width,height=image.height;pixels=createPixelCanvas(width,height);if(_tiles)restoreHistoryPixels(pixels,_tiles);else if(raw)pixels.getContext('2d').putImageData(new ImageData(raw.data,raw.width,raw.height),0,0);else pixels.getContext('2d').drawImage(image,0,0);return pixels;}
 catch(error){if(pixels)disposePixelCanvas(pixels);throw error;}
}
export async function deserialize(data) {
  // The main process validates the format, metadata, limits, and PNG headers.
  const layers = [];
  try{for (const layer of data.layers) {
      if (layer.type !== 'raster' && !layer.textRasterCache) layers.push({ ...layer });
    else {
      const {pixels:raw,_bitmap,_tiles,...metadata}=layer;
      const pixels=await restoreLayerPixels(layer);
      const restored={ ...metadata, canvas: pixels };if(raw?.bounds)restored._bounds=raw.bounds;layers.push(restored);
    }
    normalizeShapeTransform(layers.at(-1));
    if(layer.shape?.paint?.data)await prepareShapePattern(layer.shape.paint);
    if(layer.fill?.data)layers.at(-1)._pattern=await decodeImage(layer.fill.data);
    if (layer.mask) {
      const {pixels:raw,_bitmap,_tiles,...metadata}=layer.mask,pixels=await restoreLayerPixels(layer.mask);
      layers.at(-1).mask = { ...metadata, canvas: pixels };
    }
  }}catch(error){for(const layer of layers)for(const item of [layer,layer.mask])if(item?.canvas)disposePixelCanvas(item.canvas);throw error;}
  const project={ width: data.width, height: data.height, resolution: data.resolution ?? 72, colorSpace: 'sRGB',colorMode:data.colorMode||'RGB',colorProfile:data.colorProfile, activeId: data.activeId, guides:data.guides || [], ruler:data.ruler || {unit:'px',origin:{x:0,y:0},visible:true,guidesVisible:true,locked:false}, layers };
  try{if(layers.some(l=>l.filters?.some(f=>f.kind==='beauty')))await prepareFilterAssets(project);return project;}catch(error){releaseFilters(project);releaseRasterPixels(project);throw error;}
}
export class History {
  constructor() { this.reset(); }
  reset() { memoryBudget.batch(()=>{releaseHistoryResources(this);memoryBudget.delete(this);this.bytes=0;this.undoStack = []; this.redoStack = [];}); }
  dispose(closing=false){const snapshots=closing?[...this.undoStack,...this.redoStack]:[];this.reset();if(closing)disposeHistorySnapshots(snapshots);}
  push(snapshot) {
    this.undoStack.push(snapshot); this.redoStack = [];
    this.trim();
  }
  trim() {
    const size=()=>historyBytes([...this.undoStack,...this.redoStack]);
    while (this.undoStack.length > getPreferences().historySteps || (this.undoStack.length > 1 && size() > 192 * 1024 * 1024)) this.undoStack.shift();
    memoryBudget.batch(()=>{const info=bindHistoryResources(this,[...this.undoStack,...this.redoStack]);this.bytes=info.bytes;memoryBudget.set(this,info.legacyBytes,()=>this.evict(),this,'history',{keepZero:true});});
  }
  evict(){const size=()=>historyBytes([...this.undoStack,...this.redoStack]);while((this.undoStack.length>1||this.redoStack.length)&&memoryBudget.stats().bytes+(memoryBudget.stats().reservedBytes||0)>memoryBudget.limit){if(this.redoStack.length)this.redoStack.shift();else this.undoStack.shift();bindHistoryResources(this,[...this.undoStack,...this.redoStack]);}const info=bindHistoryResources(this,[...this.undoStack,...this.redoStack]);this.bytes=info.bytes;memoryBudget.set(this,info.legacyBytes,()=>this.evict(),this,'history',{keepZero:true});return false;}
}
