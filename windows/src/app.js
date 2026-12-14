import {configurePixelPaging} from './pixel-page.mjs';
import {createRasterDisk} from './raster-disk.js';
import {desktop} from './platform/desktop-bootstrap.js';
import {createTransactionCoordinator} from './app/transaction-coordinator.mjs';
import {createAutomationService,planAutomationOperations,automationError} from './app/automation-service.mjs';
import {createPNGExportSink} from './platform/png-export-sink.mjs';
import {createPixelCanvas,clonePixelCanvas,bindRasterOwner,releaseRasterOwner,retainPixelCanvas,isPagedCanvas} from './raster-canvas.js';
import {importRasterPixels} from './raster-import.js';
import {drawRaster} from './raster-access.js';
import {serializeForSave} from './editor.js';
import {writeProjectContainer} from './persistence/project-transfer.js';
import {setupRecoveryUI} from './app/recovery-ui.js';
import {setupCheckpointRecovery} from './app/checkpoint-recovery.js';
import {documentSessionSnapshot} from './app/document-session.mjs';
import {setupGradientTool} from './gradient-tool.js';
import {createDocumentState} from './app/document-state.mjs';
import {createHistoryTransaction} from './app/history-transaction.mjs';
import {createDeferredTransaction} from './app/deferred-transaction.mjs';
import {createPixelEdit} from './app/pixel-edit.mjs';
import {canvasGradient} from './gradient-model.mjs';
import {setupEyedropper} from './eyedropper.js';
import {setupImageCorners} from './image-corners.js';
import {setupPen} from './pen.js';
import {applyDefaults,rememberDefaults,setupPropertyDefaults} from './property-defaults.js';
import {shapeKinds,shapeSettings,paintShape} from './shape-model.mjs';
import {setupShapes} from './shapes.js';
import {setupArtboards} from './artboards.js';
import {setupProperties} from './properties.js';
import {setupColorPicker} from './color-picker.js';
import {setupToolGroups} from './tool-groups.js';
import {setupImageSize} from './image-size.js';
import { affine, inverse } from './affine.mjs';
import { setupColors, rememberColor, lastTextColor } from './colors.js';
import { setupViewMotion } from './view-motion.js';
import { copySelectionLayer } from './selection-copy.js';
import { setupLayerMenu } from './layer-menu.js';
import {setupUIWorkspaces} from './ui-workspaces.js';
import { setupPanels } from './panels.js';
import { setupWorkspace } from './workspace.js';
import { setupPreferences } from './preferences.js';
import { initColorProfile } from './color-engine.mjs';
import { setupBlur } from './blur.js';
import {setupFilterEditor} from './filter-editor.js';
import {prepareFilterAssets,hasFilters,releaseFilterSource} from './filter-renderer.js';
import { setupSelections,selectionPath,selectionOutline } from './selections.js';
import { setupNumericScrubbing } from './numeric-scrubber.js';
import { setupBrushCursor } from './brush-cursor.js';
import { setupCutout } from './cutout.js';
import { setupRulers } from './rulers.js';
import { setupFillEditor } from './fill-editor.js';
import { setupFonts } from './fonts.js';
import { transformPoint, baseLayer, groupLayer, hitLayer, invalidatePixels, invalidateAppearance, pixelRevision, rasterLayer, textLayer, canvas, bounds, layerTransform, localPoint, renderInto, composite, serialize, deserialize, decodeImage, History, MAX_PIXELS } from './editor.js';
import {inheritHistoryPixels,captureHistoryPixels,drawHistoryPixels} from './history-pixels.js';
import {takeSurface,returnSurface} from './render-surfaces.js';
import { preparePsd } from './psd-export.js';
import { renderPreview,preparePreviewFilters,releasePreview } from './render-preview.js';
import { advancedCommand,advancedActions,pixelCount,grayColor,moveLayer,transformLayer,expandMask } from './advanced.js';
import { childrenOf, descendants, ancestors, panelLayers, canonicalize, moveToGroup, isLocked, isVisible } from './layer-tree.js';
import { setupShell, showPanel, colorSwatches, drawRulers } from './ui-shell.js';
import { setupNewDocument } from './new-document.js';
import { setupSnapping } from './snapping.js';
import { setupTransformControls } from './transform-controls.js';
import { setupTypeEditor, clearTextCache } from './type-editor.js';
import { setupLayerStyles } from './layer-styles.js';
import { hasEffects } from './effect-model.mjs';
import { expandRasterRect, rectangle, clipSelection, checkSize, resizeCanvasProject, cropProject, resizeImageProject, rasterize } from './operations.js';
const $ = id => document.getElementById(id);
const api = desktop;
if(api.capabilities.createRasterStore)configurePixelPaging(createRasterDisk(api));
let project, name = '未命名', tool = 'move', busy = false, space = false, gesture = null;
let documentState=createDocumentState();
let recoveryUI;
const transactions=createTransactionCoordinator({onRecovery:entry=>recoveryUI?.offer(entry)});
let zoom = 1, pan = { x: 0, y: 0 }, toastTimer;
let selection = null, cropRect = null, sizeMode = 'image', adjustment = null, adjustmentFrame = null;
let history = new History(),workspace,checkpointRecovery,path=null,sourcePath=null;
let editTarget = 'image'; const selectedIds = new Set();
let propertiesUI,shapes,imageCorners,artboardUI,imageSize,pen,eyedropper,gradientUI,colorTransaction=null;
let savedColors = null, selectionAnchor=null,viewMotion,layerMenu,panels,toolGroups,preferencesUI;
let typeEditor, transformUI, snapping, fonts, brushCursor, rulers,selections, numericTransaction=null, documentOpen=true, transformSelected=true;
const toolShortcuts={p:'penInterpolate',w:'objectSelect',v:'move',m:'select',c:'crop',g:'gradient',b:'brush',e:'eraser',t:'text',u:'rect',o:'ellipse',i:'eyedropper',h:'hand'};
let shortcutPress=null,pendingShortcutRestore=null;
const editSurface = () => editTarget === 'mask' && active().mask ? active().mask : active();
function setTarget(target) {
  if (target === 'mask' && active().mask) {
    if (!savedColors) { savedColors = [$('color').value, $('gradient-color').value]; $('color').value = '#000000'; $('gradient-color').value = '#ffffff'; }
    showPanel('mask');
  } else {
    target = 'image'; if (savedColors) { [$('color').value, $('gradient-color').value] = savedColors; savedColors = null; }
    if (active().type === 'text') showPanel('properties');
  }
  editTarget = target; colorSwatches();
}
function selectLayer(layer, target = 'image', multiple = false, range = false) {
  gradientUI?.beforeSelection();
  if(eyedropper?.sampling){eyedropper.cancel(true);if(document.querySelector('dialog[open]'))return;}
  if(pen&&!pen.beforeSelection(layer))return;
  transformSelected=true;
  if (typeEditor?.editing && !typeEditor.owns(layer)) typeEditor.finish();
  if(range){const rows=[...$('layer-list').querySelectorAll('.layer-row')].map(row=>row.dataset.id),from=rows.indexOf(rows.includes(selectionAnchor)?selectionAnchor:project.activeId),to=rows.indexOf(layer.id);if(!multiple)selectedIds.clear();if(from>=0&&to>=0)rows.slice(Math.min(from,to),Math.max(from,to)+1).forEach(id=>selectedIds.add(id));else selectedIds.add(layer.id);}
  else {if (!multiple) selectedIds.clear();if (multiple && selectedIds.has(layer.id) && selectedIds.size > 1) selectedIds.delete(layer.id); else selectedIds.add(layer.id);selectionAnchor=layer.id;}
  project.activeId = selectedIds.has(layer.id) ? layer.id : [...selectedIds].at(-1); setTarget(target); refresh(false); drawOverlay();
}
const viewport = $('viewport'), display = $('canvas'), overlay = $('overlay'),recentPreview=canvas(1,1);
const toolNames = { penInterpolate:'内插点曲线',penControl:'控制点曲线',move: '移动工具', select: '矩形选区工具',objectSelect:'对象选择工具',quickSelect:'快速选择工具',wand:'魔棒工具', crop: '裁剪工具', gradient: '渐变工具', brush: '画笔工具', eraser: '橡皮擦工具', text: '文字工具', artboard:'画板工具',triangle:'三角形工具',polygon:'多边形工具',line:'直线工具', rect: '矩形工具', ellipse: '椭圆工具', eyedropper: '吸管工具', hand: '抓手工具' };
const active = () => project.layers.find(layer => layer.id === project.activeId);
const clamp = (n, min, max) => Math.max(min, Math.min(max, n));
function setBusy(value) {
  busy = value; document.body.setAttribute('aria-busy', String(value));
  document.querySelectorAll('.topbar,.optionsbar,main,.floating-panel,#auxiliary-panel-dock').forEach(element => { element.inert = value; });
}
function toast(message) {
  $('toast').textContent = message; $('toast').hidden = false;
  clearTimeout(toastTimer); toastTimer = setTimeout(() => $('toast').hidden = true, 5500);
  $('status').textContent = message;
}
function syncDocumentStatus(){if(project){project._revision=documentState.revision;project._documentId=documentState.id;document.body.dataset.sourceBackend=project.layers.some(l=>isPagedCanvas(l.canvas)||isPagedCanvas(l.mask?.canvas))?'paged':'canvas';}updateTitle();api.setDirty(workspace?workspace.hasDirty():documentState.dirty);checkpointRecovery?.changed(documentState);}
function setDirty(value) { documentState.setDirty(value);syncDocumentStatus(); }
function updateTitle() {
  $('document-name').textContent = name; $('tab-name').textContent = name;
  $('dirty-dot').hidden = !documentState.dirty;
  document.title = (documentState.dirty ? '● ' : '') + name + ' — Compositor 中文版';
  workspace?.capture();workspace?.render();
}
function snapshot() {
  return documentState.rememberSnapshot(serialize(project,true));
}
function checkpoint() { if(colorTransaction){colorTransaction.edit.checkpoint();return;} if(numericTransaction){numericTransaction.edit.checkpoint();return;} history.push(snapshot()); }
function beginHistoryPreview(){
  const owner=documentState,ownerHistory=history,valid=()=>documentState===owner&&history===ownerHistory;
  const restore=async before=>{const restored=await deserialize(before);if(valid()){viewMotion?.release(project);project=restored;}else viewMotion?.release(restored);};
  const edit=createHistoryTransaction({capture:snapshot,history:ownerHistory,documentState:owner,valid,restore});
  return transactions.track(edit,{owner,before:edit.before,history:ownerHistory});
}
function beginDeferred(options){
  const owner=documentState,ownerHistory=history;
  return transactions.track(createDeferredTransaction({read:snapshot,commit:()=>changed(),...options,history:ownerHistory,valid:()=>documentState===owner&&history===ownerHistory&&(options.valid?.()??true),restoreState:before=>{if(owner.restoreSnapshot(before))syncDocumentStatus();}}),{owner,before:options.before,history:ownerHistory});
}
function beginPixelEdit({before=snapshot(),mask=editTarget==='mask',expand=mask,rasterRect}={}){
  const layer=active(),target=mask?layer.mask:layer;
  const owner=project._owner||project;
  return createPixelEdit({before,target,transaction:beginDeferred,invalidate:invalidateAppearance,retain:retainPixelCanvas,assigned:()=>bindRasterOwner(documentState,project,[selection?.canvas]),retire:surface=>releaseFilterSource(owner,surface),capture:surface=>captureHistoryPixels(surface,pixelRevision(surface)),valid:()=>project.layers.includes(layer)&&(mask?layer.mask:layer)===target&&!isLocked(project,layer),release:surface=>{releaseFilterSource(owner,surface);returnSurface(surface,project);},prepare:draft=>{
    if(expand)expandMask(project,{mask:draft},capacity);
    else if(rasterRect)expandRasterRect(draft,rasterRect,capacity);
    if(draft.canvas===target.canvas){const surface=clonePixelCanvas(target.canvas);try{inheritHistoryPixels(surface,target.canvas,pixelRevision(surface));draft.canvas=surface;}catch(error){returnSurface(surface,project);throw error;}}
    return draft;
  }});
}
function commitPixelEdit(draw,options={}){
  const edit=beginPixelEdit(options);
  try{const layer=editSurface(),ctx=layer.canvas.getContext('2d');ctx.save();try{draw(ctx,layer);}finally{ctx.restore();}invalidatePixels(layer,options.region?.(layer));return edit.finish(false,()=>changed(options.message));}
  catch(error){if(edit.status==='active')edit.finish(true);throw error;}
  finally{render();refresh();}
}
async function endHistoryPreview(transaction,cancel){
  if(!transaction)return {changed:false,restored:false};
  setBusy(true);try{const result=await transaction.edit.finish(cancel);syncDocumentStatus();if(result.restored||result.changed){render();refresh();}return result;}finally{setBusy(false);}
}
function changed(message) {
  if(!typeEditor?.editing&&!colorTransaction&&!numericTransaction)rememberDefaults(active());
  if (!selectedIds.has(project.activeId)) { selectedIds.clear(); selectedIds.add(project.activeId); }
  setDirty(true); render(); refresh(!numericTransaction); if (message) $('status').textContent = message;
}
function capacity() { /* Resource availability is checked by the allocating operation. */ }
function newProject(width, height, background, title, resolution = 72, register=true,colorMode='RGB',profile,artboard=false) {
  if(register)workspace?.beginNew();
  documentState=createDocumentState();
  documentOpen=true;document.body.classList.remove('no-document');
  const layer=artboard?{...groupLayer('画板 1'),artboard:{width,height,background}}:register?{...baseLayer('纯色背景','fill'),width,height,fill:{kind:'solid',color:background==='transparent'?'#ffffff':background,color2:'#ffffff',angle:0,scale:100,pattern:'checker',alpha:background==='transparent'?0:1},fillOpacity:1}:rasterLayer('背景',width,height,background);
  project = { width, height, resolution, colorSpace: 'sRGB',colorMode,...(profile?{colorProfile:profile}:{}), layers: [layer], activeId: layer.id };
  selection = cropRect = null; selectedIds.clear(); selectedIds.add(layer.id); setTarget('image');
  name = title || '未命名'; history=new History();path=sourcePath=null;transformSelected=true;api.commitDocument({documentId:documentState.id,kind:'activate',path:null});
  resizeCanvas(); setDirty(false); fit(); refresh();
  if(register)workspace?.add();
}
function resizeCanvas() {
  const ratio=Math.min(1,Math.sqrt(2*1024*1024/(project.width*project.height)));
  for (const c of [display, overlay]) { c.width = Math.max(1,Math.round(project.width*ratio)); c.height = Math.max(1,Math.round(project.height*ratio));c.style.width=project.width+'px';c.style.height=project.height+'px'; }
  $('canvas-wrap').style.width = project.width + 'px'; $('canvas-wrap').style.height = project.height + 'px';
  $('dimensions').textContent = project.width + ' × ' + project.height + ' px · ' + Math.round(project.resolution) + ' ppi · '+(project.colorMode||'RGB');
  $('tab-size').textContent = project.width + ' × ' + project.height;
}
function decorateView() {drawRulers(project,zoom,pan);rulers?.update();brushCursor?.update();drawOverlay();typeEditor?.update();artboardUI?.update();shapes?.update();imageCorners?.update();}
function applyView(interactive=false) {
  $('canvas-wrap').style.transform = 'translate(' + pan.x + 'px,' + pan.y + 'px) scale(' + zoom + ')';
  $('zoom-value').textContent = Math.round(zoom * 100) + '%';
  if(interactive&&viewMotion)viewMotion.move();else{viewMotion?.cancel();decorateView();render();}
}
function fit(interactive=false) {
  zoom = Math.max(.05, Math.min((viewport.clientWidth - 96) / project.width, (viewport.clientHeight - 112) / project.height, 1));
  pan = { x: (viewport.clientWidth - project.width * zoom) / 2, y: (viewport.clientHeight - project.height * zoom) / 2 };
  applyView(interactive);
}
function setZoom(value, center = { x: viewport.clientWidth / 2, y: viewport.clientHeight / 2 }, interactive=true) {
  const next = clamp(value, .05, 8), factor = next / zoom;
  if(Math.abs(next-zoom)<1e-12)return;
  pan = { x: center.x - (center.x - pan.x) * factor, y: center.y - (center.y - pan.y) * factor };
  zoom = next; applyView(interactive);
}
function render(override,matchDisplay=true) { const renderProject=override||project;if(!documentOpen||workspace?.isHome())return;eyedropper?.invalidate(renderProject);rulers?.update();const view={documentId:workspace?.current(),revision:documentState.revision,scale:zoom,pixelRatio:devicePixelRatio,pan,width:viewport.clientWidth,height:viewport.clientHeight,matchDisplay,editingId:typeEditor?.editing?active().id:undefined};if(viewMotion&&(renderProject.layers.some(hasFilters)||active()?.type==='adjustment'&&$('fill-dialog')?.open)){viewMotion.renderAsync(renderProject,view);drawOverlay();return;}const region=viewMotion?.renderDrag(renderProject,view)||renderPreview(display,renderProject,undefined,true,view);viewMotion?.rendered(project,region,override);drawOverlay();typeEditor?.update(); }
function drawOverlay() {
  const ctx = overlay.getContext('2d');ctx.setTransform(1,0,0,1,0,0);ctx.clearRect(0,0,overlay.width,overlay.height);ctx.scale(overlay.width/project.width,overlay.height/project.height);
  const layer = active();
  eyedropper?.update();transformUI?.update();shapes?.update();imageCorners?.update();artboardUI?.update();pen?.update();gradientUI?.update();
  if (gesture?.kind !== 'move') snapping?.clear();
  const rect = cropRect || selection;
  if (rect) {
    ctx.save();
    if (cropRect) { ctx.fillStyle = '#0008'; ctx.beginPath(); ctx.rect(0, 0, project.width, project.height); ctx.rect(rect.x, rect.y, rect.width, rect.height); ctx.fill('evenodd'); }
    ctx.lineWidth = 1 / zoom; ctx.strokeStyle = '#fff';if(rect.canvas&&!cropRect)ctx.stroke(selectionOutline(rect));else ctx.strokeRect(rect.x, rect.y, rect.width, rect.height);
    ctx.strokeStyle = '#10151f'; ctx.setLineDash([5 / zoom, 5 / zoom]);if(rect.canvas&&!cropRect)ctx.stroke(selectionOutline(rect));else ctx.strokeRect(rect.x, rect.y, rect.width, rect.height);
    ctx.restore();
  }
  $('apply-crop').disabled = !rect; $('deselect').disabled = !rect;
  $('selection-size').textContent = rect ? rect.width + ' × ' + rect.height : '';
}
function setTool(next) {
  gradientUI?.beforeTool();
  const sampling=eyedropper?.sampling;eyedropper?.beforeTool();if(sampling&&document.querySelector('dialog[open]'))return;
  if(pen&&!pen.beforeTool(next))return;
  if(next!==tool&&typeEditor?.editing)typeEditor.finish();
  if(!transactions.canLeave())return;
  if(next==='artboard'){const current=active(),board=current?.artboard?current:current&&ancestors(project,current).find(l=>l.artboard);if(board)selectLayer(board);}
  if(['move','text'].includes(next))transformSelected=true;
  if (next !== 'crop') cropRect = null;
  tool = next;toolGroups?.update(next);brushCursor?.update(); $('tool-name').textContent = toolNames[tool];
  selections?.update(tool);
  $('move-options').hidden = tool !== 'move'; $('text-options').hidden = tool !== 'text';
  $('type-options').hidden = tool !== 'text';
  if (tool === 'text' && active().type !== 'text') $('type-color').value = lastTextColor();
  const paint = ['brush', 'eraser', ...shapeKinds, 'gradient'].includes(tool);
  $('tool-color-label').hidden = !paint&&tool!=='eyedropper'; $('brush-size').closest('label').hidden = !['brush', 'eraser'].includes(tool);
  $('brush-hardness').closest('label').hidden = !['brush', 'eraser'].includes(tool); $('brush-opacity').closest('label').hidden = !paint;
  $('gradient-color-option').hidden = tool !== 'gradient';
  document.querySelectorAll('[data-tool]').forEach(button => { button.classList.toggle('selected', button.dataset.tool === tool); button.setAttribute('aria-pressed', String(button.dataset.tool === tool)); });
  viewport.style.cursor = ['move', 'hand', 'text','penInterpolate','penControl'].includes(tool) ? { move: 'default', hand: 'grab', text: 'text',penInterpolate:'default',penControl:'default' }[tool] : 'crosshair';
  $('property-hint').textContent = ['brush', 'eraser'].includes(tool) ? '在选中的可见像素图层上绘画。文字请新建图层后绘画。' : tool === 'move' ? '拖动图层移动；拖动手柄自由缩放；Shift 等比。Alt 拖动复制 / 手柄中心缩放；Ctrl 暂停吸附；Esc 取消。' : tool === 'text' ? '单击创建点文字，拖出框创建段落文字；单击已有文字继续编辑。Ctrl+Enter 完成，Esc 取消。' : '选择图层后，可在这里修改它的属性。';
  drawOverlay();
}
function releaseToolShortcut(force=false){
  if(!shortcutPress)return;const press=shortcutPress;shortcutPress=null;clearTimeout(press.timer);
  if((force||press.temporary)&&tool===press.target){if(gesture&&!force)pendingShortcutRestore={previous:press.previous,target:press.target};else setTool(press.previous);}
}
function completeToolShortcut(){
  if(!pendingShortcutRestore)return;const {previous,target}=pendingShortcutRestore;pendingShortcutRestore=null;if(tool===target)setTool(previous);
}
function setupMoveOptions(){
  const key='compositor.moveTool.v1';let saved={};try{saved=JSON.parse(localStorage.getItem(key))||{};}catch{}
  if(typeof saved.autoSelect==='boolean')$('auto-select').checked=saved.autoSelect;
  if(['layer','group'].includes(saved.mode))$('auto-select-mode').value=saved.mode;
  if(typeof saved.showTransform==='boolean')$('show-transform').checked=saved.showTransform;
  const persist=()=>{try{localStorage.setItem(key,JSON.stringify({autoSelect:$('auto-select').checked,mode:$('auto-select-mode').value,showTransform:$('show-transform').checked}));}catch{}};
  for(const id of ['auto-select','auto-select-mode','show-transform'])$(id).addEventListener('change',persist);
  return persist;
}
function icon(name) { const img = document.createElement('img'); img.src = 'icons/' + name + '.svg'; img.alt = ''; return img; }
function thumbnail(item, mask = false) {
  const source = mask ? item.mask : item;
  const thumb = source.canvas ? document.createElement('canvas') : document.createElement('div');
  thumb.className = 'thumb' + (mask ? ' mask-thumb' : item.type === 'text' ? ' text-thumb' : item.type === 'group' ? ' group-thumb' : '');
  thumb.dataset.target = mask ? 'mask' : 'image'; thumb.draggable = false;
  if (source.canvas) {
    thumb.width = 74; thumb.height = 60; const ctx = thumb.getContext('2d');
    const ratio = Math.min(74 / source.canvas.width, 60 / source.canvas.height), ox = (74 - source.canvas.width * ratio) / 2, oy = (60 - source.canvas.height * ratio) / 2;
    drawRaster(ctx,source.canvas, ox, oy, source.canvas.width * ratio, source.canvas.height * ratio);
    const data = ctx.getImageData(0, 0, 74, 60).data; let left = 74, top = 60, right = -1, bottom = -1;
    for (let y = 0; y < 60; y++) for (let x = 0; x < 74; x++) { const i = (y * 74 + x) * 4; if (data[i + 3] && (!mask || data[i] > 1)) { left = Math.min(left, x); top = Math.min(top, y); right = Math.max(right, x); bottom = Math.max(bottom, y); } }
    if (right >= left) {
      const sx = Math.max(0, (left - ox - 1) / ratio), sy = Math.max(0, (top - oy - 1) / ratio), sw = Math.min(source.canvas.width - sx, (right - left + 3) / ratio), sh = Math.min(source.canvas.height - sy, (bottom - top + 3) / ratio), scale = Math.min(70 / sw, 56 / sh);
      ctx.clearRect(0, 0, 74, 60); if (mask) { ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 74, 60); }
      drawRaster(ctx,source.canvas, sx, sy, sw, sh, (74 - sw * scale) / 2, (60 - sh * scale) / 2, sw * scale, sh * scale);
    }
  }
  else if (item.type === 'text') thumb.textContent = 'T'; else thumb.append(icon(item.collapsed ? 'folder' : 'folder-open'));
  if (mask && !source.enabled) thumb.classList.add('disabled');
  thumb.title = mask ? '编辑图层蒙版（Shift 单击停用 / 启用）' : '编辑图层图像';
  thumb.onclick = e => { e.stopPropagation(); if (busy) return; selectLayer(item, mask ? 'mask' : 'image', e.ctrlKey,!mask&&e.shiftKey); if (mask && e.shiftKey) command('toggleMask'); };
  if(!mask&&['fill','adjustment'].includes(item.type)){thumb.textContent=item.type==='fill'?'◩':'◐';thumb.style.background=item.fill?.color||'#555';thumb.ondblclick=e=>{e.stopPropagation();if(!busy)fillEditor.open(item);};}
  if (!mask && item.type === 'text') thumb.ondblclick = e => { e.stopPropagation(); if (!busy) typeEditor.begin(item); };
  return thumb;
}
function refresh(rebuild = true) {
  if(!documentOpen||workspace?.isHome())return;
  const layer = active(), target = editSurface(), locked = isLocked(project, layer);
  $('layer-count').textContent = project.layers.length + ' 个图层';
  $('undo').disabled = history.undoStack.length === 0; $('redo').disabled = history.redoStack.length === 0;
  $('layer-type').textContent = layer.type === 'text' ? '文字图层' : layer.type === 'group' ? '图层组' : layer.type==='fill'?'填充图层':layer.type==='adjustment'?'调整图层':'像素图层';
  $('layer-x').value = Math.round(target.x); $('layer-y').value = Math.round(target.y);
  $('layer-scale').value = Math.round(target.scale * 100);$('layer-scale-y').value=Math.round((target.scaleY??target.scale)*100); $('layer-rotation').value = Math.round(target.rotation);
  $('layer-opacity').value = Math.round(layer.opacity * 100); $('blend').value = layer.blend;
  $('blend').querySelector('[value="pass-through"]').disabled = layer.type !== 'group';
  $('text-properties').hidden = layer.type !== 'text' || editTarget === 'mask';
  $('edit-target-label').textContent = editTarget === 'mask' ? '正在编辑：图层蒙版' : '';
  for (const el of document.querySelectorAll('.properties input,.properties select,.properties textarea,#blend,#layer-opacity,#bold')) el.disabled = locked;
  if (['group','adjustment'].includes(layer.type) && editTarget !== 'mask') ['layer-x', 'layer-y', 'layer-scale', 'layer-scale-y','layer-rotation'].forEach(id => $(id).disabled = true);
  if (layer.type === 'text') { if (![...$('font').options].some(o => o.value === layer.font)) $('font').add(new Option(layer.font,layer.font)); $('font').value = layer.font; $('font-size').value = layer.fontSize; $('text-color').value = layer.color; $('bold').classList.toggle('active', layer.bold); $('text-leading').value = layer.lineHeight || 1.35; $('text-spacing').value = layer.letterSpacing || 0; }
  fonts?.update(); if(layer.type==='text'){ $('font-style').value=`${layer.bold?700:layer.fontWeight||400}:${!!layer.italic}`;$('italic').classList.toggle('active',!!layer.italic);$('underline').classList.toggle('active',!!layer.underline);document.querySelectorAll('[data-align]').forEach(b=>b.classList.toggle('active',b.dataset.align===(layer.align||'left')));}
  typeEditor?.update();propertiesUI?.update();shapes?.update();imageCorners?.update();artboardUI?.update();
  $('mask-empty').hidden = !!layer.mask; $('mask-controls').hidden = !layer.mask;
  $('mask-state').textContent = layer.mask ? (layer.mask.enabled ? '已启用' : '已停用') : '未添加';
  if (layer.mask) { $('mask-density').value = layer.mask.density * 100; $('mask-density-value').textContent = Math.round(layer.mask.density * 100) + '%'; $('mask-feather').value = layer.mask.feather; $('mask-toggle').textContent = layer.mask.enabled ? '停用' : '启用'; $('mask-link').textContent = layer.mask.linked ? '取消链接' : '链接'; $('mask-density').disabled = $('mask-feather').disabled = locked; }
  if (rebuild) {
    const list = $('layer-list'); list.replaceChildren();
    for (const { layer: item, depth } of panelLayers(project)) {
      if (!$('layer-search').value || item.name.toLowerCase().includes($('layer-search').value.toLowerCase())) {
        const row = document.createElement('div'); row.className = 'layer-row' + (item.clipping ? ' clipped' : ''); row.setAttribute('role', 'listitem'); row.dataset.id = item.id; row.draggable = true;
        const visible = document.createElement('button'); visible.append(icon(item.visible ? 'eye' : 'eye-off')); visible.title = item.visible ? '隐藏图层' : '显示图层'; visible.setAttribute('aria-label', visible.title);
        visible.onclick = e => { e.stopPropagation(); if (busy) return; checkpoint(); item.visible = !item.visible; changed(); };
        row.append(visible);
        const spacer = document.createElement('span'); spacer.style.width = depth * 11 + 'px'; spacer.style.flex = 'none'; row.append(spacer);
        if (item.type === 'group') { const toggle = document.createElement('button'); toggle.className = 'disclosure'; toggle.append(icon(item.collapsed ? 'chevron-right' : 'chevron-down')); toggle.setAttribute('aria-label', item.collapsed ? '展开图层组' : '折叠图层组'); toggle.onclick = e => { e.stopPropagation(); if (busy) return; checkpoint(); item.collapsed = !item.collapsed; changed(); }; row.append(toggle); }
        row.append(thumbnail(item));
        if (item.mask) {
          const link = document.createElement('button'); link.className = 'mask-link'; link.append(icon(item.mask.linked ? 'link' : 'link-off')); link.title = item.mask.linked ? '取消链接蒙版' : '链接蒙版'; link.onclick = e => { e.stopPropagation(); selectLayer(item, 'mask'); command('linkMask'); }; row.append(link, thumbnail(item, true));
        }
        const info = document.createElement('div'); info.className = 'layer-name'; const title = document.createElement('span'); title.textContent = item.name; title.title = item.name;
        title.ondblclick = e => {
          e.stopPropagation(); if (busy || isLocked(project, item)) return;
          const input = document.createElement('input'); input.className = 'rename-input'; input.maxLength = 200; input.value = item.name; title.replaceWith(input); input.focus(); input.select(); let finished = false;
          const finish = commit => { if (finished) return; finished = true; if (commit && input.value.trim() && input.value.trim() !== item.name) { checkpoint(); item.name = input.value.trim(); changed(); } else refresh(); };
          input.onblur = () => finish(true); input.onkeydown = event => { if (event.key === 'Enter') finish(true); if (event.key === 'Escape') finish(false); }; input.onclick = event => event.stopPropagation();
        }; info.append(title); row.append(info);
        if (hasEffects(item)) { const fx = document.createElement('button'); fx.className = 'fx-badge'; fx.textContent = 'fx'; fx.setAttribute('aria-label',item.name+'的图层样式'); fx.onclick = e => { e.stopPropagation(); selectLayer(item); command('layerStyles'); }; row.append(fx); }
        const lock = document.createElement('button'); lock.append(icon(item.locked ? 'lock' : 'lock-open')); lock.title = item.locked ? '解锁图层' : '锁定图层'; lock.setAttribute('aria-label', lock.title); lock.onclick = e => { e.stopPropagation(); if (busy) return; checkpoint(); item.locked = !item.locked; changed(); }; row.append(lock);
        row.onclick = e => { if (!busy) selectLayer(item, 'image', e.ctrlKey,e.shiftKey); }; row.tabIndex = 0; row.onkeydown = e => { if (e.key === 'Enter') selectLayer(item, 'image', e.ctrlKey,e.shiftKey); };
        row.oncontextmenu=e=>layerMenu.open(item,e);
        row.ondragstart = e => { if (busy || isLocked(project, item)) { e.preventDefault(); return; } e.dataTransfer.setData('application/x-compositor-layer', item.id); e.dataTransfer.effectAllowed = 'move'; };
        row.ondragover = e => { if (e.dataTransfer.types.includes('application/x-compositor-layer')) { e.preventDefault(); row.classList.add('dragover'); } }; row.ondragleave = () => row.classList.remove('dragover');
        row.ondrop = e => {
          const id = e.dataTransfer.getData('application/x-compositor-layer'); if (!id) return; e.preventDefault(); e.stopPropagation(); row.classList.remove('dragover'); if (busy) return;
          try { const moving = project.layers.find(l => l.id === id); if (!moving || moving === item) return; if (isLocked(project, moving) || isLocked(project, item)) throw new Error('请先解锁图层。');
            const destination = item.type === 'group' ? item.id : item.parentId || null;
            if (moving.type === 'group' && [moving, ...descendants(project, moving.id)].some(l => l.id === destination)) throw new Error('不能将组移入自身或子组。');
            checkpoint(); moveToGroup(project, moving, destination);
            if (item.type !== 'group') { project.layers.splice(project.layers.indexOf(moving), 1); project.layers.splice(project.layers.indexOf(item) + 1, 0, moving); }
            else item.collapsed = false; canonicalize(project); project.activeId = moving.id; setTarget('image'); changed('已移动图层');
          } catch (error) { toast(error.message); }
        }; list.append(row);
      }
    }
  }
  document.querySelectorAll('.layer-row').forEach(row => { row.classList.toggle('active', row.dataset.id === layer.id); row.classList.toggle('selected', selectedIds.size > 1 && selectedIds.has(row.dataset.id)); row.querySelectorAll('[data-target]').forEach(t => t.classList.toggle('target', row.dataset.id === layer.id && t.dataset.target === editTarget)); });
}
async function result(promise) { const response = await promise; if (!response.ok) throw new Error(response.error); return response.value; }
async function save(saveAs = false) {
  const savedState=documentState,token=savedState.beginSave();
  try {
  let output;
  if(api.capabilities.beginProjectSave){const session=await result(api.beginProjectSave({saveAs,documentId:savedState.id}));if(!session)return false;output=session.legacy?await result(api.saveProject(await serializeForSave(project),saveAs)):await writeProjectContainer(api,project,{session,valid:()=>documentState===savedState&&savedState.revision===token.revision,progress:value=>{$('status').textContent='正在保存项目 '+Math.round(value)+'%';}});}
  else output=await result(api.saveProject(await serializeForSave(project),saveAs));
  if (!output) return false;
  if(savedState!==documentState||!savedState.completeSave(token))return false;
  name = output.name;path=output.path;let recoveryError;try{await checkpointRecovery?.saved(savedState);}catch(error){recoveryError=error;}updateTitle();api.setDirty(workspace?workspace.hasDirty():documentState.dirty);workspace?.remember(path);toast(recoveryError?'项目已保存，恢复副本清理未完成：'+recoveryError.message:'项目已保存：'+output.path); return true;
  } finally { savedState.cancelSave(token); }
}
async function mayReplace() {
  if (!documentState.dirty) return true;
  const dialog = $('confirm-dialog'); dialog.returnValue = 'cancel'; dialog.showModal();
  const choice = await new Promise(resolve => dialog.addEventListener('close', () => resolve(dialog.returnValue), { once: true }));
  return choice === 'discard' || (choice === 'save' && await save());
}
async function importImages(images) {
  if (!images.length) return;
  const incoming = [];
  try{
  for (const image of images) {
    const current=active(),board=current.artboard?current:ancestors(project,current).find(l=>l.artboard),area=board?{x:board.x,y:board.y,...board.artboard}:{x:0,y:0,width:project.width,height:project.height};
    const pixels=await importRasterPixels(image.url||image.data,decodeImage,{fit:area,pixelCount:image.pixelCount}),width=pixels.width,height=pixels.height;
    const layer = applyDefaults({...baseLayer(image.name.slice(0,200)),canvas:pixels});
    layer.x=area.x+Math.round((area.width-width)/2);layer.y=area.y+Math.round((area.height-height)/2);layer.parentId=current.type==='group'?current.id:current.parentId||board?.id||null;
    incoming.push(layer);
  }
  checkpoint(); project.layers.push(...incoming);canonicalize(project); project.activeId = incoming.at(-1).id;
  $('canvas-tip').hidden = true; setTool('move'); changed('已导入 ' + incoming.length + ' 张图片');
  }catch(error){for(const layer of incoming)if(!project.layers.includes(layer))returnSurface(layer.canvas,project);throw error;}
  finally{await Promise.all(images.filter(image=>image.token).map(image=>api.releaseImportedImage(image.token)));}
}
async function travel(undo) {
  const source = undo ? history.undoStack : history.redoStack, destination = undo ? history.redoStack : history.undoStack;
  if (!source.length) return;
  const targetSnapshot=source.at(-1),restored = await deserialize(targetSnapshot);
  const resized = restored.width !== project.width || restored.height !== project.height;
  destination.push(snapshot()); source.pop();viewMotion?.release(project);project = restored;history.trim(); selectedIds.clear(); selectedIds.add(project.activeId); setTarget('image'); selection = cropRect = null; resizeCanvas(); if (resized) fit(); changed(undo ? '已撤销' : '已重做');
  if(documentState.restoreSnapshot(targetSnapshot))syncDocumentStatus();
}
function editable() {
  if(!documentOpen)return false; if (isLocked(project, active())) { toast('当前图层已锁定，请先解锁。'); return false; } return true; }
function pixelEditable() {
  if (!editable()) return false;
  if (!isVisible(project, active())) { toast('请先显示当前图层。'); return false; }
  if (editTarget !== 'mask' && active().type !== 'raster') { toast('此操作用于像素图层，请从“图层”菜单栅格化文字，或新建像素图层。'); return false; }
  return true;
}
function replaceSize(next, message) {
  checkpoint();viewMotion?.release(project); project = next; selection = cropRect = null; resizeCanvas(); fit(); changed(message);
}
function replacementCapacity(removed, width, height) {
  const pixels = project.layers.filter(l => !removed.includes(l)).reduce((n, l) => n + pixelCount(l), width * height);
}
function openSize(mode) { if(imageSize)return imageSize.open(mode);
  sizeMode = mode;
  $('size-title').textContent = mode === 'image' ? '图像大小' : '画布大小';
  $('size-description').textContent = mode === 'image' ? '按比例重采样所有像素图层，文字保持可编辑。单独修改分辨率不会改变像素尺寸。' : '根据锚点扩展或裁切画布，图层内容保留，新增区域透明。';
  $('size-width').value = project.width; $('size-height').value = project.height; $('size-resolution').value = project.resolution;
  $('size-resolution-label').hidden = mode !== 'image'; $('size-resolution').disabled = mode !== 'image';
  $('size-anchor-option').hidden = mode !== 'canvas'; $('size-anchor').value = '0.5,0.5'; $('size-error').hidden = true; $('size-dialog').showModal();
}
const adjustmentKeys = ['brightness', 'contrast', 'saturation', 'hue', 'grayscale', 'invert', 'blur'];
function adjustmentSettings() { return Object.fromEntries(adjustmentKeys.map(k => [k, Number($('adjust-' + k).value)])); }
function pixelEditRegion(layer,region=selection){if(!region)return undefined;const x=region.x||0,y=region.y||0,width=region.width??region.canvas?.width,height=region.height??region.canvas?.height;if(!width||!height)return undefined;const points=[[x,y],[x+width,y],[x,y+height],[x+width,y+height]].map(([x,y])=>localPoint(layer,{x,y})),left=Math.floor(Math.min(...points.map(p=>p.x))),top=Math.floor(Math.min(...points.map(p=>p.y)));return{x:left,y:top,width:Math.ceil(Math.max(...points.map(p=>p.x)))-left,height:Math.ceil(Math.max(...points.map(p=>p.y)))-top};}
function previewAdjustment() {
  if (!adjustment) return Promise.resolve(false);const s=adjustment,settings=adjustmentSettings(),key=JSON.stringify(settings);if(s.key===key&&s.pending)return s.pending;s.key=key;const serial=++s.serial;
  adjustmentKeys.forEach(k => $('adjust-' + k).nextElementSibling.textContent = $('adjust-' + k).value + (k === 'hue' ? '°' : k === 'blur' ? ' px' : '%'));
  const valid=()=>adjustment===s&&project===s.project&&s.serial===serial&&JSON.stringify(adjustmentSettings())===key,apply=$('adjust-form').querySelector('button[type=submit]');apply.disabled=true;$('adjust-dialog').setAttribute('aria-busy','true');
  s.pending=viewMotion.adjustRaster(s.project,s.layer,s.original,s.selection,settings,valid).then(result=>{if(!result)return false;try{if(!valid())return false;const output=s.output||(s.output=createPixelCanvas(s.original.width,s.original.height)),ctx=output.getContext('2d');ctx.clearRect(0,0,output.width,output.height);ctx.drawImage(result.bitmap,0,0);s.layer.canvas=output;invalidatePixels(s.layer);render();return true;}finally{result.bitmap.close();}}).catch(error=>{if(valid())toast('调整预览生成失败：'+error.message);return false;}).finally(()=>{if(valid()){apply.disabled=false;$('adjust-dialog').setAttribute('aria-busy','false');}});return s.pending;
}
function openAdjustment() {
  if (editTarget === 'mask') { toast('蒙版请使用反相、浓度和羽化控件。'); return; }
  if (!pixelEditable()) return;
  const layer = active(); adjustment = { layer, original: layer.canvas, data: layer.data,bounds:layer._bounds,project,selection,serial:0 };
  $('adjust-form').reset(); previewAdjustment(); $('adjust-dialog').showModal();
}
async function mergeLayers(visible) {
  const current = active(), siblings = childrenOf(project, current.parentId), index = siblings.indexOf(current);
  if (!visible && !index) { toast('下方没有可合并的图层。'); return; }
  const roots = visible ? childrenOf(project).filter(l => l.visible) : siblings.slice(index - 1, index + 1);
  const removed = roots.flatMap(l => [...(l.type === 'group' ? descendants(project, l.id) : []), l]);
  if (roots.length < 2) { toast('至少需要两个可见的同级图层。'); return; }
  if (removed.some(l => isLocked(project, l)) || roots.some(l => !l.visible)) { toast('请先显示并解锁要合并的图层。'); return; }
  if (!visible && (roots.some(l => l.blend !== 'source-over' || l.clipping) || siblings[index + 1]?.clipping)) { toast('向下合并需要正常混合模式且未参与剪贴的图层；其他情况请合并可见图层。'); return; }
  const keptHidden = visible ? removed.filter(l => !isVisible(project, l)) : [];
  const discarded = removed.filter(l => !keptHidden.includes(l)); replacementCapacity(discarded, project.width, project.height);
  const layer = rasterLayer(visible ? '合并可见图层' : current.name, project.width, project.height);
  const renderLayers = removed.map(l => roots.includes(l) ? { ...l, parentId: null } : l);
  renderInto(layer.canvas, { ...project, layers: renderLayers }); checkpoint();
  if (visible) {
    keptHidden.forEach(l => { if (discarded.some(d => d.id === l.parentId)) { l.parentId = null; l.visible = false; } });
    project.layers = [...project.layers.filter(l => !discarded.includes(l)), layer];
  } else {
    const position = project.layers.indexOf(roots[0]); layer.parentId = current.parentId || null;
    project.layers = project.layers.filter(l => !removed.includes(l)); project.layers.splice(position, 0, layer);
  }
  canonicalize(project); project.activeId = layer.id; setTarget('image'); changed('已合并画布范围内的图层，可撤销恢复');
}
async function command(action,file=null) {
  if (action === 'selectAll' && document.activeElement?.matches('input,textarea')) { document.activeElement.select(); return; }
  if (typeEditor?.editing && ['undo','redo'].includes(action) && document.activeElement?.matches('input,textarea')) { document.execCommand(action); return; }
  if(['closeDocument','close'].includes(action)&&!busy&&!document.querySelector('dialog[open]')){
    if(gesture)finishGesture({type:'pointercancel',pointerId:gesture.pointerId});
    gradientUI?.cancel();if(pen?.drawing||pen?.dragging)pen.cancel();
    await numericScrubber.cancel();if(typeEditor?.editing)typeEditor.finish(false);
    try{await transactions.cancelAll(documentState);}catch(error){toast(error.message);return;}
  }
  if (busy || gesture || document.querySelector('dialog[open]')) return;
  if(eyedropper?.sampling){eyedropper.cancel(true);if(document.querySelector('dialog[open]'))return;}
  if(gradientUI?.beforeCommand(action))return;
  if(pen?.beforeCommand(action))return;
  if((!documentOpen||workspace?.isHome())&&!['new','open','close','help','resetPanels','preferences'].includes(action)&&!action.startsWith('panel'))return;
  if (typeEditor?.editing) typeEditor.finish();
  if(!transactions.canLeave()){recoveryUI?.show();return;}
  // Commit a pending text change before a menu accelerator operates on it.
  if (document.activeElement?.matches('input,textarea,select')) document.activeElement.blur();
  setBusy(true);
  document.body.dataset.commandSerial = String(Number(document.body.dataset.commandSerial || 0) + 1);
  try {
    if(documentOpen&&project.layers.some(l=>l.filters?.some(f=>f.kind==='beauty')))await prepareFilterAssets(project);
    if(action==='duplicate'&&selection){const layer=copySelectionLayer(project,active(),selection);capacity(layer.canvas.width,layer.canvas.height);checkpoint();project.layers.splice(project.layers.indexOf(active())+1,0,layer);canonicalize(project);project.activeId=layer.id;selectedIds.clear();selectedIds.add(layer.id);selection=null;setTarget('image');changed('已将选区内的内容复制为新图层');return;}
    if(action==='editText'){if(active().type==='text')typeEditor.begin(active());return;}
    if(action==='resetPanels'){panels.reset();return;}
    if(action==='preferences'){preferencesUI.open();return;}
    const hadBoards=project.layers.some(l=>l.artboard);if(advancedActions.includes(action)){const edit=beginHistoryPreview(),selectedBefore=[...selectedIds],targetBefore=editTarget;let completing=false;try{advancedCommand(action,{project,checkpoint:()=>edit.checkpoint(),changed,toast,capacity,selected:selectedIds,target:editTarget,setTarget,selection});if(hadBoards&&['deleteLayer','duplicate'].includes(action)){artboardUI.normalize();resizeCanvas();refresh();render();}completing=true;await edit.finish();}catch(error){if(!completing){await edit.finish(true);selectedIds.clear();selectedBefore.forEach(id=>selectedIds.add(id));setTarget(targetBefore);syncDocumentStatus();resizeCanvas();render();refresh();}throw error;}return;}
    if (action.startsWith('panel')) { panels.show(action.slice(5).toLowerCase()); return; }
    if (action === 'toggleSnap') { snapping.toggle(); return; }
    if(rulers?.command(action))return;
    if(action==='createFill'){fillEditor.menu();return;}
    if (action === 'textTool') { setTool('text'); return; }
    if (action === 'freeTransform') { transformSelected=true;setTool('move'); $('show-transform').checked = true;persistMoveOptions();drawOverlay(); toast('拖动手柄自由缩放；Shift 等比 · Alt 中心变换 · Esc 取消'); return; }
    if (action === 'new') { newDocument.open(); }
    else if (action === 'open') {
      const opened = await result(api.openProject(file)); if (!opened) return;
      const already=workspace.findPath(opened.path);if(already){workspace.activate(already.id,true);toast('项目已在标签页中打开');return;}
      if (opened.requiresConversion) {
        const dialog = $('psd-warning-dialog'); $('psd-warning-text').textContent = opened.warnings.join('\n'); dialog.querySelector('[data-psd-choice="flatten"]').disabled = !opened.preview; dialog.returnValue = 'cancel'; dialog.showModal();
        const choice = await new Promise(resolve => dialog.addEventListener('close', () => resolve(dialog.returnValue), { once: true })); if (choice === 'cancel') return; if (choice === 'flatten') opened.project = opened.preview;
      }
      let loaded;try{if(opened.project.colorMode==='CMYK')await initColorProfile(opened.project.colorProfile.data,opened.project);loaded=await deserialize(opened.project);}catch(error){if(opened.storage)await api.releaseProjectSource(opened.storage.id);throw error;}workspace.beginNew();documentState=createDocumentState(opened.source==='psd');documentState.storage=opened.storage||null;documentOpen=true;document.body.classList.remove('no-document');project = loaded; name = opened.name; selection = cropRect = null;path=opened.source==='psd'?null:opened.path;sourcePath=opened.path;history=new History();transformSelected=true;
      selectedIds.clear(); selectedIds.add(project.activeId); setTarget('image');
      api.commitDocument({documentId:documentState.id,kind:'activate',path});resizeCanvas();fit();refresh();workspace.add();setDirty(documentState.dirty);await viewMotion.prepare(project);viewMotion.draw();workspace.remember(opened.path);$('canvas-tip').hidden = true;toast(opened.source === 'psd' ? 'PSD 已打开' + (opened.warnings.length ? '：' + opened.warnings.join('；') : '') : '项目已打开');
    } else if (action === 'save' || action === 'saveAs') await save(action === 'saveAs');
    else if (action === 'import') await importImages(await result(api.importImages()));
    else if (action === 'export') {const boards=project.layers.filter(l=>l.artboard);$('export-scope-label').hidden=!boards.length;$('export-artboard').replaceChildren(...boards.map(l=>new Option(l.name,l.id)));const owner=active().artboard?active():ancestors(project,active()).find(l=>l.artboard);if(owner)$('export-artboard').value=owner.id;$('export-dialog').showModal();}
    else if (action === 'help') $('help-dialog').showModal();
    else if (action === 'imageSize' || action === 'canvasSize') openSize(action === 'imageSize' ? 'image' : 'canvas');
    else if(action==='removeBackground'||action==='selectSubject')cutout.open({mode:action==='selectSubject'?'selection':'mask'});
    else if (action === 'adjust') openAdjustment();
    else if(action.startsWith('blur:'))blur.open(action.slice(5));
    else if(action==='filterStack'||action.startsWith('filter:'))await filterEditor.open(action==='filterStack'?undefined:action.slice(7));
    else if (action === 'layerStyles') {if(active().type==='adjustment')toast('调整图层请先向下合并，再添加 FX。');else layerStyles.open();}
    else if (action === 'clearStyles') { if (!editable()) return; checkpoint(); delete active().styles; delete active().psdEffects; active().stylesModified = true; changed('已清除图层样式'); }
    else if (action === 'selectAll') { selection = { x: 0, y: 0, width: project.width, height: project.height }; cropRect = null; drawOverlay(); }
    else if (action === 'deselect') { selection = cropRect = null; drawOverlay(); }
    else if (action === 'cropSelection') {
      const rect = cropRect || selection;
      if (!rect) { toast('请用裁剪或矩形选区工具拖出范围。'); return; }
      replaceSize(cropProject(project, rect), '已裁剪画布，画布外的图层像素保留');
    } else if (action === 'fillSelection' || action === 'clearSelection') {
      if (!pixelEditable()) return;
      const rect=selection?{x:selection.x||0,y:selection.y||0,width:selection.width??selection.canvas?.width,height:selection.height??selection.canvas?.height}:{x:0,y:0,width:project.width,height:project.height};
      commitPixelEdit((ctx,layer)=>{clipSelection(ctx,layer,selection);
      if (action === 'clearSelection' && editTarget !== 'mask') ctx.clearRect(0, 0, layer.canvas.width, layer.canvas.height);
      else { ctx.globalAlpha = Number($('brush-opacity').value) / 100; ctx.fillStyle = editTarget === 'mask' ? action === 'clearSelection' ? '#000000' : grayColor($('color').value) : $('color').value; ctx.fillRect(0, 0, layer.canvas.width, layer.canvas.height); }
      },{rasterRect:editTarget!=='mask'&&action==='fillSelection'?rect:undefined,region:pixelEditRegion,message:action==='clearSelection'?'已清除像素':'已使用前景色填充'});
    } else if (action === 'mergeDown' || action === 'mergeVisible') await mergeLayers(action === 'mergeVisible');
    else if (action === 'rasterize') {
      if (!editable() || !['text','fill','shape'].includes(active().type)) return;
      const old = active(), next = rasterize(old); replacementCapacity([old], next.canvas.width, next.canvas.height);
      checkpoint(); project.layers[project.layers.indexOf(old)] = next; changed('文字已栅格化，撤销可恢复可编辑文字');
    } else if (action === 'copyMerged') {
      const rect = selection || { x: 0, y: 0, width: project.width, height: project.height };
      const copy = canvas(rect.width, rect.height); const ctx=copy.getContext('2d');ctx.drawImage(composite(project), -rect.x, -rect.y);if(selection?.canvas){ctx.globalCompositeOperation='destination-in';ctx.drawImage(selection.canvas,0,0);}
      await result(api.copyImage(copy.toDataURL('image/png'))); toast('已将可见画面复制到 Windows 剪贴板');
    } else if (action === 'pasteImage') {
      const data = await result(api.pasteImage()); if (!data) { toast('剪贴板中没有图片。'); return; }
      await importImages([{ name: '剪贴板图片', data }]);
    } else if (action === 'undo' || action === 'redo') await travel(action === 'undo');
    else if (action === 'fit') fit(true);
    else if (action === 'actual') setZoom(1);
    else if (action === 'closeDocument') { if(await mayReplace()){await checkpointRecovery?.closed(documentState);documentState.setDirty(false);workspace.remove();setDirty(documentOpen?documentState.dirty:false);} }
    else if (action === 'close') {
      const original=workspace.current(),pending=[];
      for(const doc of [...workspace.documents]){
        workspace.activate(doc.id,true);
        if(!await mayReplace()){if(original)workspace.activate(original,true);return;}
        pending.push(documentState);
      }
      // A later Cancel must leave discarded-but-open documents recoverable.
      for(const owner of pending)await checkpointRecovery?.closed(owner);
      api.setDirty(false);api.close();
    }
    else if (action === 'addLayer') {
      capacity(project.width, project.height); checkpoint();
      const layer = applyDefaults(rasterLayer('图层 ' + (project.layers.length + 1), project.width, project.height));
      layer.parentId=active().type==='group'?active().id:active().parentId||null;project.layers.push(layer);canonicalize(project);project.activeId=layer.id;setTarget('image');changed('已新建透明图层');
    }
  } catch (error) { toast(error.message || '操作失败，请重试。'); }
  finally { setBusy(false);if(action==='editText'&&typeEditor.editing)$('inline-text').focus(); }
}
api.onCommand(command);
document.querySelectorAll('[data-command]').forEach(button => button.onclick = () => command(button.dataset.command));
document.querySelectorAll('[data-tool]').forEach(button => button.onclick = () => { if (documentOpen&&!workspace?.isHome()&&!busy && !gesture) setTool(pen?.resolveTool(button.dataset.tool)??button.dataset.tool); });
document.querySelectorAll('[data-dismiss]').forEach(button => button.onclick = () => button.closest('dialog').close());
document.querySelectorAll('[data-choice]').forEach(button => button.onclick = () => $('confirm-dialog').close(button.dataset.choice));
let newProfile;
$('new-color-mode').addEventListener('change',()=>{newProfile=undefined;});
const newDocument = setupNewDocument(async settings => {
  let profile;
  if(settings.colorMode==='CMYK'){const data=newProfile||await result(api.colorProfile('system'));const p=await initColorProfile(data);profile={name:p.name,data};}
  newProject(settings.width, settings.height, settings.background, settings.title, settings.resolution,true,settings.colorMode,profile,settings.artboard);
  $('canvas-tip').hidden = false;
});
$('new-profile-import').onclick=async()=>{try{const data=await result(api.colorProfile('custom'));if(data){const profile=await initColorProfile(data);newProfile=data;$('new-color-profile').replaceChildren(new Option(profile.name,profile.name));}}catch(e){toast(e.message);}};
for (const id of ['size-width', 'size-height']) $(id).addEventListener('input', () => {
  if (sizeMode !== 'image') return;
  const value = Number($(id).value);
  const other = id === 'size-width' ? 'size-height' : 'size-width';
  $(other).value = value > 0 ? Math.max(1, Math.round(value * (id === 'size-width' ? project.height / project.width : project.width / project.height))) : '';
});
$('size-form').onsubmit = event => {
  event.preventDefault(); if (busy) return; setBusy(true);
  try {
    const width = Number($('size-width').value), height = Number($('size-height').value);
    const [x, y] = $('size-anchor').value.split(',').map(Number);
    const next = sizeMode === 'image' ? resizeImageProject(project, width, height, Number($('size-resolution').value)) : resizeCanvasProject(project, width, height, { x, y });
    replaceSize(next, sizeMode === 'image' ? '已修改图像大小和分辨率' : '已修改画布大小'); $('size-dialog').close();
  } catch (error) { $('size-error').textContent = error.message; $('size-error').hidden = false; }
  finally { setBusy(false); }
};
adjustmentKeys.forEach(k => $('adjust-' + k).addEventListener('input', () => {
  cancelAnimationFrame(adjustmentFrame); adjustmentFrame = requestAnimationFrame(previewAdjustment);
}));
$('adjust-reset').onclick = () => { $('adjust-form').reset(); previewAdjustment(); };
$('adjust-dialog').addEventListener('close', () => {
  cancelAnimationFrame(adjustmentFrame);
  $('adjust-dialog').setAttribute('aria-busy','false');
  if (adjustment) { const s=adjustment;adjustment=null;s.serial++;viewMotion.cancelRaster(s.project);s.layer.canvas=s.original;s.layer.data=s.data;s.layer._bounds=s.bounds;invalidateAppearance(s.layer);if(s.output)s.output.width=s.output.height=1;render(); }
});
$('adjust-form').onsubmit = async event => {
  event.preventDefault(); if (!adjustment) return;
  cancelAnimationFrame(adjustmentFrame);const s=adjustment;if(!await previewAdjustment()||adjustment!==s)return;
  const { layer, original, data,output } = s;
  layer.canvas = original; layer.data = data;layer._bounds=s.bounds;checkpoint();layer.canvas=output;inheritHistoryPixels(output,original);invalidatePixels(layer,pixelEditRegion(layer,s.selection));
  adjustment = null; $('adjust-dialog').close(); changed('已应用图像调整');
};
let pngExportTask;
$('export-dialog').addEventListener('close',()=>pngExportTask?.cancel());
$('export-form').onsubmit = async event => {
  event.preventDefault(); if (busy) return; setBusy(true);
  try {
    const format = $('export-format').value;
    let saved;const scope=$('export-scope-label').hidden?'document':$('export-scope').value,boards=project.layers.filter(l=>l.artboard),selected=boards.find(l=>l.id===$('export-artboard').value),outputProject=scope==='current'&&selected?artboardUI.exportProject(selected):project;
    let exportCancelled=false;pngExportTask={cancel(){exportCancelled=true;if(pngExportTask.project)viewMotion.cancelExport(pngExportTask.project);}};
    const streamPNG=async(p,batchId,label)=>{if(exportCancelled)throw new Error('导出已取消');const response=await api.beginPNGExport({width:p.width,height:p.height,batchId,name:label});if(!response.ok)throw new Error(response.error);if(!response.value)return null;const sink=createPNGExportSink(api,response.value);pngExportTask.project=p;try{const rendered=await viewMotion.exportPNG(p,{sink,resolution:project.resolution,progress:value=>$('status').textContent='正在导出 PNG：'+Math.round(value)+'%'},()=>!exportCancelled);if(!rendered?.streamed||exportCancelled)throw new Error('导出已取消');return await sink.close();}catch(error){await sink.abort().catch(()=>{});throw error;}};
    if(format==='png'&&api.capabilities.beginPNGExport){
      try{if(scope==='all'){const batch=await api.beginPNGExportBatch();if(!batch.ok)throw new Error(batch.error);if(!batch.value)return;const files=[];try{for(const board of boards){const p=artboardUI.exportProject(board);try{files.push(await streamPNG(p,batch.value.batchId,board.name));}finally{viewMotion.release(p);}}saved=files;}finally{await api.endPNGExportBatch(batch.value);}}
      else saved=await streamPNG(outputProject);
      if(saved){$('export-dialog').close();toast(Array.isArray(saved)?'已导出 '+saved.length+' 个画板':'图片已导出：'+saved);}return;
      }finally{if(outputProject!==project)viewMotion.release(outputProject);}
    }
    const fullData=async p=>{await prepareFilterAssets(p);return composite(p,'#ffffff').toDataURL('image/'+format,Number($('export-quality').value)/100);};
    const pngData=async p=>{const rendered=await viewMotion.exportPNG(p);if(!rendered?.blob)throw new Error('导出已取消');return new Promise((resolve,reject)=>{const reader=new FileReader();reader.onload=()=>resolve(reader.result);reader.onerror=()=>reject(reader.error);reader.readAsDataURL(rendered.blob);});};
    if(scope==='all'&&format!=='psd'){const items=[];for(const board of boards){const p=artboardUI.exportProject(board);let data;try{data=format==='png'?await pngData(p):await fullData(p);}finally{viewMotion.release(p);}items.push({name:board.name,data});await new Promise(r=>setTimeout(r,0));}saved=await result(api.exportArtboards(items,format,project.resolution));}
    else if (format === 'psd') {try{await prepareFilterAssets(outputProject);saved=await result(api.exportPsd(preparePsd(outputProject)));}finally{if(outputProject!==project)viewMotion.release(outputProject);}}
    else { try{const data=format==='png'?await pngData(outputProject):await fullData(outputProject);saved=await result(api.exportImage(data,format,project.resolution));}finally{if(outputProject!==project)viewMotion.release(outputProject);} }
    if (saved) { $('export-dialog').close(); toast(Array.isArray(saved)?'已导出 '+saved.length+' 个画板':'图片已导出：'+saved); }
  } catch (error) { toast(error.message); }
  finally { pngExportTask=null;setBusy(false); }
};
function updateProperty(id, key, convert = x => x) {
  $(id).addEventListener('change', () => {
    if (!documentOpen || isLocked(project, active()) || busy) { refresh(); return; }
    const value = convert($(id).value);
    const geometry = ['x', 'y', 'scale','scaleY', 'rotation'].includes(key), target = geometry ? editSurface() : active();
    if (geometry && active().type === 'group' && !active().artboard && editTarget !== 'mask') { refresh(); return; }
    if (value === undefined || value === target[key]) { refresh(); return; }
    try { if(target.artboard&&['x','y'].includes(key)){artboardUI.position(target,{[key]:value});return;} if (!typeEditor.owns(target)) checkpoint(); if(key==='font')delete target.psdFont; if (target.type === 'text' && ['font','fontSize','color','lineHeight','letterSpacing'].includes(key)) clearTextCache(target); if(target.artboard&&geometry){if(['x','y'].includes(key))artboardUI.position(target,{[key]:value});}else if (target === active() && geometry) transformLayer(target, { [key]: value }); else { target[key] = value; if (target === active().mask) invalidateAppearance(target); } changed(); }
    catch (error) { refresh(); toast(error.message); }
  });
}
const numeric = (min, max, divisor = 1) => value => value !== '' && Number.isFinite(Number(value)) ? clamp(Number(value), min, max) / divisor : undefined;
updateProperty('layer-x', 'x', numeric(-100000, 100000));
updateProperty('layer-y', 'y', numeric(-100000, 100000));
updateProperty('layer-scale-y','scaleY',numeric(1,10000,100));
updateProperty('layer-scale', 'scale', numeric(1, 10000, 100));
updateProperty('layer-rotation', 'rotation', numeric(-36000, 36000));
updateProperty('layer-opacity', 'opacity', numeric(0, 100, 100));
updateProperty('blend', 'blend');
updateProperty('font', 'font'); updateProperty('font-size', 'fontSize', numeric(1, 1000));
updateProperty('text-color', 'color');
updateProperty('text-leading','lineHeight',numeric(.5,5)); updateProperty('text-spacing','letterSpacing',numeric(-100,1000));
$('bold').onclick = () => { if (active().type !== 'text' || isLocked(project, active()) || busy) return; if (!typeEditor.owns(active())) checkpoint(); clearTextCache(active()); active().bold = !active().bold;active().fontWeight=active().bold?700:400; changed(); };
$('brush-opacity').oninput = () => $('brush-opacity-value').textContent = $('brush-opacity').value + '%';
$('zoom-in').onclick = () => setZoom(zoom * 1.25); $('zoom-out').onclick = () => setZoom(zoom / 1.25);
let zoomStep=5;try{const saved=Number(localStorage.getItem('compositor.zoomStep'));if(Number.isInteger(saved)&&saved>=1&&saved<=20)zoomStep=saved;}catch{}
function updateZoomStep(){ $('zoom-step').value=zoomStep;$('zoom-step-value').textContent=zoomStep+'%';$('zoom-step').setAttribute('aria-valuetext','每格 '+zoomStep+'%'); }
$('zoom-step').oninput=()=>{zoomStep=Number($('zoom-step').value);updateZoomStep();try{localStorage.setItem('compositor.zoomStep',String(zoomStep));}catch{}};
updateZoomStep();
const zoomStepVisibility=event=>{$('zoom-step-control').hidden=!event.altKey;};
window.addEventListener('keydown',zoomStepVisibility,true);window.addEventListener('keyup',zoomStepVisibility,true);window.addEventListener('pointermove',zoomStepVisibility,true);
window.addEventListener('blur',()=>{$('zoom-step-control').hidden=true;});
document.addEventListener('visibilitychange',()=>{if(document.hidden)$('zoom-step-control').hidden=true;});
viewport.addEventListener('wheel', event => {
  if(!documentOpen||workspace?.isHome()||busy)return;event.preventDefault();if(gesture)return;
  const factor=event.deltaMode===1?16:event.deltaMode===2?viewport.clientHeight:1,dx=event.deltaX*factor,dy=event.deltaY*factor;
  if(event.altKey){const rect=viewport.getBoundingClientRect();setZoom(zoom*Math.pow(1+zoomStep/100,-dy/120),{x:event.clientX-rect.left,y:event.clientY-rect.top},true);}
  else{pan={x:pan.x-(event.shiftKey?dy:dx),y:pan.y-(event.shiftKey?dx:dy)};applyView(true);}
}, { passive: false });
function point(event) {
  const rect = viewport.getBoundingClientRect();
  return { x: Math.round((event.clientX - rect.left - pan.x) / zoom * 1e6)/1e6, y: Math.round((event.clientY - rect.top - pan.y) / zoom * 1e6)/1e6 };
}
function paintStroke(g, p) {
  const current = p, previous = g.last || current;
  const ctx = g.stroke.getContext('2d');
  ctx.save();try{const origin=localPoint(g.layer,{x:0,y:0}); ctx.transform(...inverse(affine(g.layer)),origin.x,origin.y); ctx.strokeStyle = g.color; ctx.fillStyle = g.color; ctx.lineWidth = g.size;
  ctx.lineCap = 'round'; ctx.lineJoin = 'round';
  ctx.beginPath(); ctx.moveTo(previous.x, previous.y); ctx.lineTo(current.x, current.y); ctx.stroke();
  ctx.beginPath(); ctx.arc(current.x, current.y, ctx.lineWidth / 2, 0, Math.PI * 2); ctx.fill();}finally{ctx.restore();}
  const target = g.layer.canvas.getContext('2d');
  drawHistoryPixels(g.layer.canvas,g.edit.baseline);
  target.save();try{clipSelection(target, g.layer, selection); target.globalCompositeOperation = g.kind === 'eraser' && !g.mask ? 'destination-out' : 'source-over'; target.globalAlpha = g.opacity;
  target.filter = `blur(${g.size / g.layer.scale * .15 * (1 - g.hardness / 100)}px)`; target.drawImage(g.stroke, 0, 0);}finally{target.restore();}
  const radius=g.size/2,blurPadding=g.size/g.layer.scale*.45*(1-g.hardness/100),left=Math.min(previous.x,current.x)-radius,top=Math.min(previous.y,current.y)-radius,right=Math.max(previous.x,current.x)+radius,bottom=Math.max(previous.y,current.y)+radius,corners=[[left,top],[right,top],[left,bottom],[right,bottom]].map(([x,y])=>localPoint(g.layer,{x,y})),x=Math.floor(Math.min(...corners.map(p=>p.x))-blurPadding-2),y=Math.floor(Math.min(...corners.map(p=>p.y))-blurPadding-2);
  invalidatePixels(g.layer,{x,y,width:Math.ceil(Math.max(...corners.map(p=>p.x))+blurPadding+2)-x,height:Math.ceil(Math.max(...corners.map(p=>p.y))+blurPadding+2)-y}); g.last = current; render();
}
viewport.addEventListener('pointerdown', event => {
  if (!documentOpen || busy || gesture || (event.button !== 0 && event.button !== 1)) return;
  if (typeEditor.editing) typeEditor.finish();
  viewport.focus(); const p = point(event);
  if (tool === 'hand' || space || event.button === 1) {
    viewport.style.cursor='grabbing';brushCursor?.update();
    gesture = { kind: 'pan', startX: event.clientX, startY: event.clientY, pan: { ...pan } };
  } else if(tool==='artboard'){const board=artboardUI.at(p);if(board){if(isLocked(project,board)||descendants(project,board.id).some(l=>isLocked(project,l))){toast('请先解锁画板及内容。');return;}selectLayer(board);gesture=artboardUI.createGesture(board,'move',event.altKey,p);}else gesture={kind:'artboardCreate',start:p,end:p};
  } else {
    if (p.x < 0 || p.y < 0 || p.x >= project.width || p.y >= project.height) {transformSelected=false;drawOverlay();return;}
    transformSelected=true;
    if (tool === 'move' && $('auto-select').checked) {
      let found = hitLayer(project, p);
      if (found && $('auto-select-mode').value === 'group') found = ancestors(project, found).at(-1) || found;
      if (found && !selectedIds.has(found.id) && !ancestors(project,found).some(a=>selectedIds.has(a.id))) selectLayer(found);
    }
    const layer = active();
    if (tool === 'text') {
      const found = [...project.layers].reverse().find(l => { if (l.type !== 'text' || !isVisible(project,l)) return false; const q = localPoint(l,p), b = bounds(l); return q.x>=0 && q.y>=0 && q.x<=b.width && q.y<=b.height; });
      if (found && !event.altKey) { typeEditor.begin(found); return; }
      gesture = {kind:'textCreate',start:p,end:p};
    }
    else if(['quickSelect','wand'].includes(tool)){gesture=selections.begin(p,event,tool);if(tool==='wand'&&gesture){const g=gesture;gesture=null;selections.finish(g);return;}}
    else if (tool === 'select' || tool === 'crop'||tool==='objectSelect') {
      gesture = { kind: tool, start: p, end: p,oldSelection:selection,mode:selections.mode(event) };
    } else if ([...shapeKinds, 'gradient'].includes(tool)) {
      try { if (editTarget !== 'mask') capacity(tool==='gradient'?project.width:0,tool==='gradient'?project.height:0); else if (!pixelEditable()) return; } catch (error) { toast(error.message); return; }
      gesture = { kind: tool, start: p, end: p,pointerId:event.pointerId, color: editTarget === 'mask' ? grayColor($('color').value) : $('color').value, endColor: editTarget === 'mask' ? grayColor($('gradient-color').value) : $('gradient-color').value, mask: editTarget === 'mask', opacity: Number($('brush-opacity').value) / 100 };
    } else {
      if (!editable()) return;
      if (!isVisible(project, layer)) { toast('请先显示当前图层。'); return; }
      if (tool === 'move') { try { gesture = snapping.begin(layer,p,editTarget === 'mask' && !layer.mask.linked&&!event.altKey,event.altKey); } catch(error) {toast(error.message);return;} }
      else if (tool === 'brush' || tool === 'eraser') {
        if (!pixelEditable()) return;
        try{const edit=beginPixelEdit(),surface=editSurface();gesture={kind:tool,layer:surface,mask:editTarget==='mask',edit,pointerId:event.pointerId,color:editTarget==='mask'?tool==='eraser'?'#ffffff':grayColor($('color').value):$('color').value,hardness:Number($('brush-hardness').value),opacity:Number($('brush-opacity').value)/100,size:clamp(Number($('brush-size').value)||20,1,500)};gesture.stroke=createPixelCanvas(surface.canvas.width,surface.canvas.height);paintStroke(gesture,p);}catch(error){if(gesture?.edit)finishGesture({type:'pointercancel',pointerId:event.pointerId});toast(error.message);return;}
      }
    }
  }
  if (gesture) { viewport.setPointerCapture(event.pointerId); $('canvas-tip').hidden = true;if(['move','artboardTransform'].includes(gesture.kind)){viewMotion?.beginDrag(gesture);drawOverlay();} }
});
function shapePath(ctx, g) {
  const x = Math.min(g.start.x, g.end.x), y = Math.min(g.start.y, g.end.y);
  const w = Math.abs(g.start.x - g.end.x), h = Math.abs(g.start.y - g.end.y);
  ctx.beginPath();
ctx.save();ctx.translate(x,y);ctx.globalAlpha=g.opacity;paintShape(ctx,shapeSettings(g.kind,w||1,h||1,g.color));ctx.restore();
}
function gradientPath(ctx, g) {
  const gradient = ctx.createLinearGradient(g.start.x, g.start.y, g.end.x, g.end.y);
  gradient.addColorStop(0, g.color); gradient.addColorStop(1, g.endColor);
  ctx.fillStyle = gradient; ctx.globalAlpha = g.opacity; ctx.fillRect(0, 0, project.width, project.height); ctx.globalAlpha = 1;
}
viewport.addEventListener('pointermove', event => {
  if (!gesture) return;
  const g = gesture, p = point(event);
  if (g.kind === 'pan') { pan = { x: g.pan.x + event.clientX - g.startX, y: g.pan.y + event.clientY - g.startY }; applyView(true); }
  else if(g.kind==='shapeRadius')shapes.move(g,p);
  else if(g.kind==='imageRadius')imageCorners.move(g,p,event.altKey);
  else if(g.kind==='artboardTransform')artboardUI.move(g,p,event.shiftKey);
  else if(g.kind==='artboardCreate'){g.end=p;drawOverlay();artboardUI.preview(rectangle(g.start,g.end));}
  else if (g.kind === 'transform') { try { transformUI.move(g,p,event.shiftKey); } catch (error) { toast(error.message); } }
  else if(g.kind==='pixelSelect')selections.move(g,p);
  else if (g.kind === 'move') {
    try { snapping.move(g,p,event.ctrlKey); } catch(error) {toast(error.message);}
  } else if (['brush', 'eraser'].includes(g.kind)) {try{paintStroke(g,p);}catch(error){finishGesture({type:'pointercancel',pointerId:event.pointerId});toast(error.message);}}
  else {
    g.end = { x: clamp(p.x, 0, project.width), y: clamp(p.y, 0, project.height) };
  if (g.kind === 'textCreate') { drawOverlay(); const rect = rectangle(g.start,g.end), ctx = overlay.getContext('2d'); ctx.strokeStyle = '#6eacff'; ctx.lineWidth = 1/zoom; ctx.strokeRect(rect.x,rect.y,rect.width,rect.height); }
    else if (g.kind === 'select' || g.kind === 'crop'||g.kind==='objectSelect') {
      const rect = rectangle(g.start, g.end);
      if (g.kind === 'crop') cropRect = rect; else { selection = rect; cropRect = null; }
      drawOverlay();
    } else {
      drawOverlay(); const ctx = overlay.getContext('2d'); ctx.save();
      clipSelection(ctx, { x: 0, y: 0, rotation: 0, scale: 1 }, selection);
      if (g.kind === 'gradient') gradientPath(ctx, g); else shapePath(ctx, g); ctx.restore();
    }
  }
});
function finishGesture(event) {
  if (!gesture) return;
  const g = gesture; gesture = null;
  if (event && viewport.hasPointerCapture(event.pointerId)) viewport.releasePointerCapture(event.pointerId);
  if(g.mask&&shapeKinds.includes(g.kind)){const valid=g.kind==='line'?Math.hypot(g.end.x-g.start.x,g.end.y-g.start.y)>=1:Math.abs(g.end.x-g.start.x)>=1&&Math.abs(g.end.y-g.start.y)>=1;if(event?.type!=='pointercancel'&&valid)try{commitPixelEdit((ctx,layer)=>{clipSelection(ctx,layer,selection);const origin=localPoint(layer,{x:0,y:0});ctx.transform(...inverse(affine(layer)),origin.x,origin.y);shapePath(ctx,g);},{mask:true,message:'已更新蒙版形状'});}catch(error){toast(error.message);}drawOverlay();return;}
  if(['brush','eraser'].includes(g.kind)){try{g.edit.finish(event?.type==='pointercancel',()=>changed(g.mask?'已绘制蒙版':g.kind==='eraser'?'已擦除像素':'已绘制笔画'));}catch(error){toast(error.message);}finally{if(g.stroke)returnSurface(g.stroke,project);render();refresh();}return;}
if(g.kind==='imageRadius'){imageCorners.finish(g,event?.type==='pointercancel');return;}
if(g.kind==='shapeRadius'){shapes.finish(g,event?.type==='pointercancel');return;}
  if(g.kind==='artboardTransform'){artboardUI.finish(g,event?.type==='pointercancel');return;}
  if(g.kind==='artboardCreate'){const r=rectangle(g.start,g.end);if(event?.type!=='pointercancel'&&r.width>1&&r.height>1)try{artboardUI.add(r);}catch(e){toast(e.message);}drawOverlay();return;}
  if(shapeKinds.includes(g.kind)&&!g.mask){if(event?.type!=='pointercancel'&&Math.hypot(g.end.x-g.start.x,g.end.y-g.start.y)>1)shapes.create(g);else drawOverlay();return;}
  if(g.kind==='move'&&g.committed&&!g.maskOnly&&g.originals.some(i=>i.layer.artboard)&&event?.type!=='pointercancel')try{artboardUI.normalize();}catch(e){snapping.cancel(g);toast(e.message);return;}
  if(g.kind==='move'&&g.committed&&!g.maskOnly&&event?.type!=='pointercancel')for(const l of project.layers.filter(l=>selectedIds.has(l.id)&&!ancestors(project,l).some(a=>selectedIds.has(a.id))))try{artboardUI.adopt(l,point(event));}catch(e){toast(e.message);}
  if (g.kind === 'textCreate') { const rect = rectangle(g.start,g.end), paragraph = rect.width*zoom>5 && rect.height*zoom>5; try { typeEditor.create(paragraph ? rect : {...rect,x:g.start.x,y:g.start.y},paragraph); $('canvas-tip').hidden = true; } catch (error) { toast(error.message); } }
  else if(g.kind==='pixelSelect')selections.finish(g);
  else if(g.kind==='objectSelect'){selection=g.oldSelection;const rect=rectangle(g.start,g.end);if(rect.width>1&&rect.height>1){const found=hitLayer(project,{x:rect.x+rect.width/2,y:rect.y+rect.height/2});if(found?.type==='raster')selectLayer(found);const l=active(),points=[[rect.x,rect.y],[rect.x+rect.width,rect.y],[rect.x,rect.y+rect.height],[rect.x+rect.width,rect.y+rect.height]].map(([x,y])=>localPoint(l,{x,y})),x=Math.max(0,Math.floor(Math.min(...points.map(p=>p.x)))),y=Math.max(0,Math.floor(Math.min(...points.map(p=>p.y))));if(l.canvas)cutout.open({mode:'selection',selectionMode:g.mode,region:{x,y,width:Math.min(l.canvas.width-x,Math.ceil(Math.max(...points.map(p=>p.x)))-x),height:Math.min(l.canvas.height-y,Math.ceil(Math.max(...points.map(p=>p.y)))-y)},autoRun:true});}drawOverlay();}
  else if (['transform','move'].includes(g.kind)) {try{(g.kind === 'move' ? snapping : transformUI).finish(g,event?.type==='pointercancel');}catch(error){toast(error.message);}}
  else if (g.kind === 'select' || g.kind === 'crop'||g.kind==='objectSelect') {
    const rect = rectangle(g.start, g.end);
    if (g.kind === 'crop') cropRect = rect.width && rect.height ? rect : null;
    else { selection = rect.width && rect.height ? rect : null; cropRect = null; }
    drawOverlay(); $('status').textContent = g.kind === 'crop' ? 'Enter 或上方“裁剪”应用，Esc 取消' : '选区已建立，绘画、填充和调整将限制在选区内';
  } else if ([...shapeKinds, 'gradient'].includes(g.kind)) {
    if (g.kind === 'gradient' ? Math.hypot(g.start.x - g.end.x, g.start.y - g.end.y) >= 1 : Math.abs(g.start.x - g.end.x) >= 1 && Math.abs(g.start.y - g.end.y) >= 1) {
      checkpoint(); try { if (g.mask) expandMask(project, active(), capacity); } catch (error) { toast(error.message); return; }
      const layer = g.mask ? editSurface() : rasterLayer({ rect: '矩形', ellipse: '椭圆', gradient: '渐变' }[g.kind], project.width, project.height);
      const ctx = layer.canvas.getContext('2d'); ctx.save(); clipSelection(ctx, layer, selection);
      if (g.mask) { const origin = localPoint(layer, { x: 0, y: 0 }); ctx.transform(...inverse(affine(layer)), origin.x, origin.y); }
      if (g.kind === 'gradient') gradientPath(ctx, g); else shapePath(ctx, g); ctx.restore();
      if (!g.mask) {layer.parentId=artboardUI.parentAt(g.start); project.layers.push(layer); canonicalize(project); project.activeId = layer.id; setTarget('image'); } else invalidatePixels(layer); changed(g.mask ? '已更新蒙版' : '已创建' + layer.name + '图层');
    } else drawOverlay();
  } else if (g.kind !== 'pan' && (g.kind !== 'move' || g.committed)) changed();
  if(g.kind==='pan'){viewport.style.cursor=space?'grab':tool==='hand'?'grab':tool==='text'?'text':'default';brushCursor?.update();}
  if(g.kind==='pan'||viewport.dataset.viewUpdating==='true')applyView(true);
}
viewport.addEventListener('pointerup', finishGesture); viewport.addEventListener('pointercancel', finishGesture);
function cancellablePixelGesture(g){return g&&(['brush','eraser'].includes(g.kind)||g.mask&&shapeKinds.includes(g.kind));}
viewport.addEventListener('lostpointercapture',event=>{if(cancellablePixelGesture(gesture)&&gesture.pointerId===event.pointerId)finishGesture({type:'pointercancel',pointerId:event.pointerId});});
viewport.addEventListener('pointerup', completeToolShortcut);viewport.addEventListener('pointercancel', completeToolShortcut);
window.addEventListener('blur', () => { space = false; finishGesture(cancellablePixelGesture(gesture)?{type:'pointercancel',pointerId:gesture.pointerId}:undefined);releaseToolShortcut(true);completeToolShortcut();viewport.style.cursor=tool==='hand'?'grab':tool==='text'?'text':'default';brushCursor?.update(); });
window.addEventListener('keydown', event => {
  if(cancellablePixelGesture(gesture)&&event.key==='Escape'){event.preventDefault();finishGesture({type:'pointercancel',pointerId:gesture.pointerId});return;}
  if (['transform','move','shapeRadius','imageRadius','artboardTransform','artboardCreate'].includes(gesture?.kind) && event.key === 'Escape') { event.preventDefault(); const g = gesture; gesture = null; if(g.kind==='imageRadius')imageCorners.finish(g,true);else if(g.kind==='shapeRadius')shapes.finish(g,true);else if(g.kind==='artboardTransform')artboardUI.finish(g,true);else if(g.kind==='artboardCreate')drawOverlay();else (g.kind === 'move' ? snapping : transformUI).cancel(g); return; }
  if(event.defaultPrevented)return;
  if(event.ctrlKey&&!event.isComposing){const input=event.target.matches('input,textarea,select'),letter=event.key.toLowerCase();if(input&&['a','c','x','v','z','y'].includes(letter)&&!event.shiftKey)return;const key=(event.shiftKey?'shift+':'')+(event.altKey?'alt+':'')+letter,commands={n:'new',w:'closeDocument',r:'toggleRulers',';':'toggleGuides',o:'open',i:'import',s:'save','shift+s':'saveAs','shift+e':'export',z:'undo','shift+z':'redo',y:'redo',j:'duplicate',g:'group','shift+g':'ungroup','alt+g':'clipping',t:'freeTransform',e:'mergeDown','shift+m':'mergeVisible',a:'selectAll',d:'deselect','0':'fit','1':'actual','shift+c':'copyMerged','shift+v':'pasteImage','shift+n':'addLayer',k:'preferences'};if(commands[key]){event.preventDefault();command(commands[key]);return;}}
  if(!event.defaultPrevented&&event.ctrlKey&&event.key.toLowerCase()==='w'){event.preventDefault();command('closeDocument');return;}
  if(!documentOpen||workspace?.isHome())return;
  if (event.isComposing || event.target.matches('input,textarea,select') || event.target.closest('[role=menu]') || document.querySelector('dialog[open]')) return;
  if (event.code === 'Space') { event.preventDefault();space=true;viewport.style.cursor=gesture?.kind==='pan'?'grabbing':'grab';brushCursor?.update();return; }
  if(event.shiftKey&&event.key==='F5'){event.preventDefault();command('fillSelection');return;}
  if (event.ctrlKey || event.metaKey || event.altKey || busy || gesture) return;
  if(['brush','eraser'].includes(tool)&&(event.code==='BracketLeft'||event.code==='BracketRight'||['[',']','【','】'].includes(event.key))){event.preventDefault();const input=$('brush-size'),old=Number(input.value),step=old<10?1:old<100?5:old<200?10:25,direction=event.code==='BracketLeft'||['[','【'].includes(event.key)?-1:1;input.value=clamp(old+step*direction,1,500);input.dispatchEvent(new Event('input',{bubbles:true}));brushCursor.update();return;}
  const requested=!event.shiftKey&&toolShortcuts[event.key.toLowerCase()],shortcut=pen?.resolveTool(requested)??requested;
  if(shortcut){event.preventDefault();if(event.repeat)return;if(shortcutPress)releaseToolShortcut();if(shortcut!==tool){const press={code:event.code,previous:tool,target:shortcut,temporary:false,timer:null};shortcutPress=press;setTool(shortcut);press.timer=setTimeout(()=>{if(shortcutPress===press)press.temporary=true;},250);}return;}
  if (event.key.toLowerCase() === 'x') $('swap-colors').click();
  if (event.key.toLowerCase() === 'd') { $('color').value = '#000000'; $('gradient-color').value = '#ffffff';$('gradient-color').dispatchEvent(new Event('input',{bubbles:true}));$('color').dispatchEvent(new Event('input',{bubbles:true})); colorSwatches(); }
  if (event.key === 'Escape') command('deselect');
  if (event.key === 'Enter' && cropRect) command('cropSelection');
  if (event.key === 'Delete') command(selection ? 'clearSelection' : 'deleteLayer');
  if (['ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight'].includes(event.key)) {
    event.preventDefault(); if (!editable()) return;
    checkpoint(); const step = event.shiftKey ? 10 : 1;
    try { moveLayer(project, active(), event.key === 'ArrowLeft' ? -step : event.key === 'ArrowRight' ? step : 0, event.key === 'ArrowUp' ? -step : event.key === 'ArrowDown' ? step : 0, editTarget === 'mask' && !active().mask.linked); changed(); } catch (error) { toast(error.message); }
  }
});
window.addEventListener('keyup', event => {if(shortcutPress?.code===event.code){releaseToolShortcut();return;}if(event.code==='Space'){space=false;viewport.style.cursor=gesture?.kind==='pan'?'grabbing':tool==='hand'?'grab':tool==='text'?'text':['move','penInterpolate','penControl'].includes(tool)?'default':'crosshair';brushCursor?.update();} });
viewport.addEventListener('dblclick',event=>{if(!documentOpen||busy||space||tool!=='move'||gesture)return;const p=point(event),hit=hitLayer(project,p),found=hit?.type==='text'?hit:project.layers.slice().reverse().find(l=>l.type==='text'&&isVisible(project,l)&&project.layers.indexOf(l)>project.layers.indexOf(hit)&&(()=>{const q=localPoint(l,p),b=bounds(l);return q.x>=0&&q.y>=0&&q.x<=b.width&&q.y<=b.height;})());if(found&&!isLocked(project,found)){event.preventDefault();typeEditor.begin(found);}});
document.addEventListener('dragover', event => event.preventDefault());
document.addEventListener('drop', event => event.preventDefault());
viewport.addEventListener('dragover', event => { event.preventDefault(); viewport.classList.add('dragover'); });
viewport.addEventListener('dragleave', () => viewport.classList.remove('dragover'));
viewport.addEventListener('drop', async event => {
  event.preventDefault(); viewport.classList.remove('dragover'); if (busy || gesture) return; setBusy(true);
  try {
    const files = [...event.dataTransfer.files];
    if (files.some(file => !/^image\/(png|jpeg|webp|bmp)$/.test(file.type))) throw new Error('拖入功能支持 PNG、JPEG、WebP 和 BMP 图片；项目请使用“打开项目”。');
    const images = [];
    for (const file of files) {
      const data = await new Promise((resolve, reject) => { const reader = new FileReader(); reader.onload = () => resolve(reader.result); reader.onerror = reject; reader.readAsDataURL(file); });
      images.push({ name: file.name, data });
    }
    if(!documentOpen||workspace?.isHome()){const image=await decodeImage(images[0].data);newProject(image.width,image.height,'transparent',images[0].name.replace(/\.[^.]+$/,''));}await importImages(images);
  } catch (error) { toast(error.message); } finally { setBusy(false); }
});
document.querySelectorAll('[data-psd-choice]').forEach(b => b.onclick = () => $('psd-warning-dialog').close(b.dataset.psdChoice));
setupColors(()=>editTarget==='mask');
setupShell(command, setTool, refresh);
selections=setupSelections({project:()=>project,active,display:()=>composite(project),selection:()=>selection,set:value=>{selection=value;cropRect=null;bindRasterOwner(documentState,project,[selection?.canvas]);drawOverlay();},tool:setTool,command,busy:value=>{setBusy(value);if(value)document.querySelector('.optionsbar').inert=false;},toast});
const cutout=setupCutout({beginDeferred,project:()=>project,active,api,command,snapshot,get history(){return history;},capacity,changed,render,putSelection:(mask,layer,kind)=>selections.fromMask(mask,layer,kind),target:setTarget,toast,locked:l=>isLocked(project,l),parentAt:p=>artboardUI.parentAt(p)});
viewMotion=setupViewMotion({display,viewport,status:toast,project:()=>project,gesture:()=>gesture,decorate:decorateView,render:()=>render(undefined,true),view:()=>({documentId:workspace?.current(),revision:documentState.revision,scale:zoom,pixelRatio:devicePixelRatio,pan:{...pan},width:viewport.clientWidth,height:viewport.clientHeight}),editingId:()=>typeEditor?.editing?active().id:undefined});
layerMenu=setupLayerMenu({select:l=>{if(!selectedIds.has(l.id))selectLayer(l);else{project.activeId=l.id;setTarget('image');refresh(false);drawOverlay();}},command,busy:()=>busy||!!gesture,focus:()=>viewport.focus()});
panels=setupPanels();
viewport.addEventListener('contextmenu',event=>{if(event.defaultPrevented||!documentOpen||workspace?.isHome()||event.target.closest('#inline-text'))return;const found=hitLayer(project,point(event));if(found)layerMenu.open(found,event);else event.preventDefault();});
const fillEditor=setupFillEditor({beginDeferred,project:()=>project,active,selection:()=>selection,api,snapshot,get history(){return history;},capacity,render,refresh,changed,toast});
const layerStyles = setupLayerStyles({beginDeferred,project:()=>project,active,snapshot,get history(){return history;},changed,render,refresh,renderLayer:(layer,settings)=>render({...project,layers:project.layers.map(l=>l===layer?{...l,...settings}:l)}),toast,locked:l=>isLocked(project,l)});
const blur=setupBlur({active,capacity,selection:()=>selection,snapshot,history:()=>history,render,changed,toast,locked:l=>isLocked(project,l)});
const filterEditor=setupFilterEditor({beginDeferred,api,active,project:()=>project,snapshot,history:()=>history,changed,toast,locked:l=>isLocked(project,l)});
typeEditor = setupTypeEditor({beginDeferred,active,project:()=>project,point,snapshot,get history(){return history;},dirty:()=>documentState.dirty,setDirty,changed,render,refresh,checkpoint,capacity,select:selectLayer,tool:setTool,status:v=>$('status').textContent=v,focus:()=>viewport.focus(),locked:l=>isLocked(project,l),parentAt:p=>artboardUI.parentAt(p)});
transformUI = setupTransformControls({beginDeferred,changed,active,project:()=>project,snapshot,get history(){return history;},dirty:()=>documentState.dirty,setDirty,render,refresh,point,target:()=>editTarget,selected:()=>selectedIds,view:()=>({pan,zoom}),busy:()=>busy||!!gesture,show:()=>documentOpen&&transformSelected&&$('show-transform').checked && ['move','text'].includes(tool) && !active().artboard&&!typeEditor.editing&&!pen?.editing&&!document.querySelector('dialog[open]'),status:v=>$('status').textContent=v,begin:(event,g)=>{gesture=g;viewMotion?.beginDrag(g);viewport.setPointerCapture(event.pointerId);viewport.focus();}});
rulers=setupRulers({project:()=>project,open:()=>documentOpen,view:()=>({pan,zoom}),snapshot,get history(){return history;},checkpoint,changed,draw:()=>drawRulers(project,zoom,pan),busy:()=>busy||!!gesture,status:v=>$('status').textContent=v});
snapping = setupSnapping({beginDeferred,changed,captureLayout:()=>artboardUI.captureLayout(),project:()=>project,selected:()=>selectedIds,snapshot,get history(){return history;},capacity,dirty:()=>documentState.dirty,setDirty,render,refresh,view:()=>({pan,zoom}),status:v=>$('status').textContent=v});
$('show-transform').onchange = ()=>{if($('show-transform').checked)transformSelected=true;drawOverlay();};
document.addEventListener('pointerdown',event=>{if(!documentOpen||busy||gesture||event.target.closest('.layer-row,#transform-controls,#show-transform,dialog'))return;const rect=$('canvas-wrap').getBoundingClientRect();if(event.clientX<rect.left||event.clientX>rect.right||event.clientY<rect.top||event.clientY>rect.bottom){transformSelected=false;drawOverlay();}}); $('text-options').onclick = () => showPanel('properties');
for (const [id, key, divide] of [['mask-density', 'density', 100], ['mask-feather', 'feather', 1]]) $(id).addEventListener('change', () => {
  if (busy || !active().mask || !editable()) return; const value = Number($(id).value) / divide; if (!Number.isFinite(value)) return; checkpoint(); active().mask[key] = clamp(value, 0, key === 'density' ? 1 : 100); invalidateAppearance(active().mask); changed();
});
$('export-scope').onchange=()=>{$('export-artboard').hidden=$('export-scope').value!=='current';};
$('export-format').onchange = () => { $('export-quality').closest('label').hidden = $('export-format').value !== 'jpeg';const psd=$('export-format').value==='psd';$('export-scope').querySelector('[value=all]').disabled=psd;if(psd&&$('export-scope').value==='all')$('export-scope').value='document';$('export-scope').onchange(); }; $('export-format').onchange();
new ResizeObserver(() => { if (project) drawRulers(project, zoom, pan); }).observe(viewport);
brushCursor=setupBrushCursor({tool:()=>tool,zoom:()=>zoom,busy:()=>busy,open:()=>documentOpen,space:()=>space});
fonts=setupFonts(api,refresh,toast);
const numericScrubber=setupNumericScrubbing({busy:()=>busy||!!gesture,begin:input=>{if(!documentOpen||input.closest('dialog')||input.id==='zoom-step')return null;numericTransaction={shapeDefaults:shapes?.captureDefaults(),curveDefaults:pen?.captureDefaults(),gradientDefaults:gradientUI?.captureDefaults(),artboardDefaults:artboardUI?.captureDefaults(),edit:beginHistoryPreview()};return numericTransaction;},end:async(cancel,transaction)=>{numericTransaction=null;try{const result=await endHistoryPreview(transaction,cancel);if(transaction){shapes?.endDefaults(cancel||result.restored,transaction.shapeDefaults);pen?.endDefaults(cancel||result.restored,transaction.curveDefaults);gradientUI?.endDefaults(cancel||result.restored,transaction.gradientDefaults);artboardUI?.endDefaults(cancel||result.restored,transaction.artboardDefaults);if(!cancel&&result.changed&&!typeEditor.editing){rememberDefaults(active());shapes?.remember();}}return !!transaction||result.restored||result.changed;}catch(error){if(transaction){shapes?.endDefaults(true,transaction.shapeDefaults);pen?.endDefaults(true,transaction.curveDefaults);gradientUI?.endDefaults(true,transaction.gradientDefaults);artboardUI?.endDefaults(true,transaction.artboardDefaults);}toast(error.message);return true;}}});
$('font-style').onchange=()=>{if(!documentOpen||active().type!=='text'||isLocked(project,active()))return;if(!typeEditor.owns(active()))checkpoint();clearTextCache(active());const [weight,italic]=$('font-style').value.split(':');Object.assign(active(),{fontWeight:Number(weight),bold:Number(weight)>=700,italic:italic==='true'});changed();};
for(const [id,key] of [['italic','italic'],['underline','underline']])$(id).onclick=()=>{if(!documentOpen||active().type!=='text'||isLocked(project,active()))return;if(!typeEditor.owns(active()))checkpoint();clearTextCache(active());active()[key]=!active()[key];changed();};
document.querySelectorAll('[data-align]').forEach(b=>b.onclick=()=>{if(!documentOpen||active().type!=='text'||isLocked(project,active()))return;if(!typeEditor.owns(active()))checkpoint();clearTextCache(active());active().align=b.dataset.align;changed();});
const interactionState={beginDeferred,selected:()=>selectedIds,dragging:()=>gesture?.kind==='artboardTransform',active,project:()=>project,point,snapshot,history:()=>history,dirty:()=>documentState.dirty,setDirty,render,refresh,checkpoint,capacity,changed,select:selectLayer,busy:()=>busy||!!gesture,tool:()=>tool,view:()=>({pan,zoom}),open:()=>documentOpen&&!workspace?.isHome(),command,toast,begin:(event,g)=>{gesture=g;if(g.originals)viewMotion?.beginDrag(g);viewport.setPointerCapture(event.pointerId);viewport.focus();}};
artboardUI=setupArtboards({...interactionState,transaction:()=>!!numericTransaction||!!colorTransaction,resizeCanvas,shiftView:(x,y)=>{pan={x:pan.x+x*zoom,y:pan.y+y*zoom};$('canvas-wrap').style.transform='translate('+pan.x+'px,'+pan.y+'px) scale('+zoom+')';}});
shapes=setupShapes({...interactionState,selected:()=>selectedIds,setTool,transaction:()=>!!numericTransaction||!!colorTransaction,parentAt:p=>artboardUI.parentAt(p),show:()=>documentOpen&&transformSelected&&!typeEditor.editing&&!document.querySelector('dialog[open]')});
imageCorners=setupImageCorners({...interactionState,selected:()=>selectedIds,target:()=>editTarget,status:v=>$('status').textContent=v,show:()=>documentOpen&&!workspace?.isHome()&&!typeEditor.editing&&!document.querySelector('dialog[open]')});
gradientUI=setupGradientTool({...interactionState,transaction:()=>!!numericTransaction||!!colorTransaction,target:()=>editTarget,space:()=>space,sampling:()=>eyedropper?.picking,selection:()=>selection,parentAt:p=>artboardUI.parentAt(p),status:v=>$('status').textContent=v,pixelEditable,
  previewMask:(g,opacity)=>{drawOverlay();const ctx=overlay.getContext('2d');ctx.save();clipSelection(ctx,{x:0,y:0,scale:1,rotation:0},selection);ctx.fillStyle=canvasGradient(ctx,g,{gray:true});ctx.globalAlpha=opacity;ctx.fillRect(0,0,project.width,project.height);ctx.restore();},
  commitMask:(g,opacity,before)=>{const edit=beginPixelEdit({before,mask:true});try{const layer=editSurface(),ctx=layer.canvas.getContext('2d');ctx.save();try{clipSelection(ctx,layer,selection);const origin=localPoint(layer,{x:0,y:0});ctx.transform(...inverse(affine(layer)),origin.x,origin.y);ctx.fillStyle=canvasGradient(ctx,g,{gray:true});ctx.globalAlpha=opacity;ctx.fillRect(0,0,project.width,project.height);}finally{ctx.restore();}invalidatePixels(layer);return edit.finish(false,()=>changed('已更新蒙版渐变'));}catch(error){if(edit.status==='active')edit.finish(true);throw error;}}
});
pen=setupPen({...interactionState,transaction:()=>!!numericTransaction||!!colorTransaction,sampling:()=>eyedropper?.picking||gradientUI?.dragging,selected:()=>selectedIds,setTool,parentAt:p=>artboardUI.parentAt(p),target:()=>editTarget,space:()=>space,status:v=>$('status').textContent=v});
propertiesUI=setupProperties({...interactionState,selected:()=>selectedIds,targetMode:()=>editTarget,center:transformPoint,target:editSurface,typeEditor:()=>typeEditor,artboards:()=>artboardUI});
setupUIWorkspaces({panels,api,toast});
imageSize=setupImageSize({project:()=>project,busy:()=>busy,setBusy,replace:replaceSize});
toolGroups=setupToolGroups({canUse:()=>documentOpen&&!workspace?.isHome()&&!busy&&!gesture&&!document.querySelector('dialog[open]'),setTool,tool:()=>tool});
eyedropper=setupEyedropper({project:()=>project,display:()=>display,active,point,target:()=>editTarget,tool:()=>tool,busy:()=>busy||!!gesture||gradientUI?.dragging,open:()=>documentOpen&&!workspace?.isHome(),space:()=>space,status:v=>$('status').textContent=v,toast,colors:()=>[$('color').value,$('gradient-color').value],apply:(hex,background)=>{const input=$(background?'gradient-color':'color');const value=editTarget==='mask'?grayColor(hex):hex;if(input.value===value)return;input.value=value;input.dispatchEvent(new Event('input',{bubbles:true}));input.dispatchEvent(new Event('change',{bubbles:true}));colorSwatches();},restore:colors=>{for(const [i,id] of ['color','gradient-color'].entries()){const input=$(id);input.value=colors[i];input.dispatchEvent(new Event('input',{bubbles:true}));input.dispatchEvent(new Event('change',{bubbles:true}));}colorSwatches();}});
setupColorPicker({project:()=>project,api,toast,
  begin:input=>{if(!documentOpen||input.closest('dialog')||typeEditor.editing)return null;colorTransaction={shapeDefaults:shapes?.captureDefaults(),edit:beginHistoryPreview(),curve:pen?.beginColor(input)};return colorTransaction;},
  end:async(cancel,transaction)=>{colorTransaction=null;try{const result=await endHistoryPreview(transaction,cancel);if(transaction)shapes?.endDefaults(cancel||result.restored,transaction.shapeDefaults);if(!cancel&&result.changed&&!typeEditor.editing){rememberDefaults(active());shapes?.remember();}}finally{pen?.endColor(cancel,transaction?.curve);}},
  addSwatch:color=>{const button=document.createElement('button');button.className='swatch';button.title='自定义 '+color;button.setAttribute('aria-label',button.title);button.style.background=color;button.onclick=()=>{$('color').value=color;$('color').dispatchEvent(new Event('input',{bubbles:true}));};$('swatch-grid').append(button);},
  sample:callback=>eyedropper.begin(callback)
});

recoveryUI=setupRecoveryUI({valid:owner=>owner===documentState,refresh:()=>{syncDocumentStatus();render();refresh();},toast});
workspace=setupWorkspace({api,capture:()=>{bindRasterOwner(documentState,project,[selection?.canvas]);return documentSessionSnapshot({documentState,project,name,dirty:documentState.dirty,path,sourcePath,history,zoom,pan:{...pan},selection,cropRect,editTarget,selected:[...selectedIds],transformSelected,tool,savedColors,transactions});},
  canSwitch:()=>transactions.canLeave()&&!busy&&!gesture&&!eyedropper?.sampling&&!gradientUI?.dragging&&!pen?.drawing&&!pen?.dragging&&!document.querySelector('dialog[open]')&&!typeEditor.editing,
  restore:doc=>{setTarget('image');({documentState,project,name,path,sourcePath,history,zoom,pan,selection,cropRect,transformSelected}=doc);documentOpen=true;document.body.classList.remove('no-document');selectedIds.clear();doc.selected.forEach(id=>selectedIds.add(id));savedColors=doc.savedColors||null;if(doc.editTarget==='mask'){ $('color').value='#000000';$('gradient-color').value='#ffffff'; }setTarget(doc.editTarget);setTool(doc.tool||'move');api.commitDocument({documentId:documentState.id,kind:'activate',path});resizeCanvas();applyView();render();refresh();updateTitle();api.setDirty(workspace.hasDirty());},
  empty:()=>{documentState=createDocumentState();documentOpen=false;selection=cropRect=null;history=new History();const placeholder=rasterLayer('',1,1);project={width:1,height:1,resolution:72,colorMode:'RGB',layers:[placeholder],activeId:placeholder.id};viewMotion.cancel();for(const target of [display,overlay])target.width=target.height=1;selectedIds.clear();api.commitDocument({documentId:documentState.id,kind:'activate',path:null});document.body.classList.add('no-document');$('layer-list').replaceChildren();$('layer-count').textContent='0 个图层';$('dimensions').textContent='';snapping.clear();brushCursor.update();},
  close:id=>{if(workspace.activate(id))command('closeDocument');},open:file=>command('open',file),
  thumbnail:p=>viewMotion.thumbnail(p),release:(p,h)=>{viewMotion.release(p);h?.dispose(true);},releaseSession:owner=>{releaseRasterOwner(owner);if(owner.storage)api.releaseProjectSource(owner.storage.id);}
});
checkpointRecovery=setupCheckpointRecovery({api,toast,
  idle:()=>!busy&&!gesture&&!numericTransaction&&!colorTransaction&&transactions.canLeave()&&!eyedropper?.sampling&&!gradientUI?.dragging&&!pen?.drawing&&!pen?.dragging&&!typeEditor.editing&&!document.querySelector('dialog[open]'),
  capture:owner=>{workspace.capture();return workspace.documents.find(doc=>doc.documentState===owner);},
  async restore(candidate){let opened,adopted=false;setBusy(true);try{opened=await result(api.openRecovery({id:candidate.id}));if(opened.project.colorMode==='CMYK')await initColorProfile(opened.project.colorProfile.data,opened.project);const restored=await deserialize(opened.project);workspace.beginNew();documentState=createDocumentState(true);documentState.storage=opened.storage;documentState.recoveryOrigin={id:opened.recoveryId,claim:opened.recoveryClaim};documentState.recoverySourcePath=opened.sourcePath;project=restored;name=String(opened.name||'恢复副本').slice(0,190)+'（已恢复）';path=sourcePath=null;history=new History();selection=cropRect=null;documentOpen=true;transformSelected=true;document.body.classList.remove('no-document');selectedIds.clear();selectedIds.add(project.activeId);setTarget('image');api.commitDocument({documentId:documentState.id,kind:'activate',path:null});resizeCanvas();fit();refresh();workspace.add();adopted=true;setDirty(true);$('canvas-tip').hidden=true;toast(opened.recoveryFallback?'已恢复上一份完整副本，请检查最近修改并另存。':'已恢复为未保存副本，请另存项目。');}catch(error){if(opened&&!adopted){if(opened.storage)await api.releaseProjectSource(opened.storage.id);await api.releaseRecoveryClaim({id:opened.recoveryId,claim:opened.recoveryClaim});}throw error;}finally{setBusy(false);}}
});
checkpointRecovery.refresh().catch(error=>toast('无法读取恢复副本：'+error.message));
window.addEventListener('pagehide',()=>checkpointRecovery.dispose(),{once:true});
preferencesUI=setupPreferences({refreshRecents:()=>workspace.drawRecents(),trimHistory:()=>{history.trim();for(const doc of workspace.documents)doc.history?.trim();},toast});
setupPropertyDefaults();
const persistMoveOptions=setupMoveOptions();
newProject(1280, 800, 'transparent', '未命名',72,false);documentOpen=false;viewMotion.cancel();viewMotion.release(project);document.body.classList.add('no-document');workspace.showHome();
setTool('move');
setBusy(false);
new ResizeObserver(() => { if (project && !gesture) applyView(true); }).observe(viewport);
const automation=createAutomationService({
  documents:()=>{workspace.capture();return workspace.documents;},current:()=>workspace.isHome()?null:workspace.current(),
  busy:()=>busy||!!gesture||!!numericTransaction||!!colorTransaction||!transactions.canLeave()||eyedropper?.sampling||gradientUI?.dragging||pen?.drawing||pen?.dragging||typeEditor.editing||!!document.querySelector('dialog[open]')||document.activeElement?.matches('input,textarea,select,[contenteditable=true]'),
  isLocked:(layer,p=project)=>isLocked(p,layer),activate:id=>workspace.activate(id),
  createDocument:args=>{checkSize(args.width,args.height);newProject(args.width,args.height,args.background,args.name);setDirty(true);},
  async apply(operations){
    const plan=planAutomationOperations(operations,project,{isLocked});
    if(project.layers.length+plan.filter(op=>op.type!=='update_layer').length>5000)throw automationError('LIMIT_EXCEEDED','自动化文档最多 5000 个图层。');
    if(plan.every(op=>op.type==='update_layer'&&Object.entries(op.properties).every(([key,value])=>project.layers.find(l=>l.id===op.layerId)[key]===value)))return {changed:false,createdLayerIds:[]};
    const edit=beginHistoryPreview(),createdLayerIds=[],beforeSelected=[...selectedIds],beforeTarget=editTarget;let finished=false;setBusy(true);
    try{
      edit.checkpoint();
      for(const op of plan){
        if(op.type==='update_layer'){
          const layer=project.layers.find(l=>l.id===op.layerId),{x,y,scale,scaleY,rotation,...values}=op.properties,geometry=Object.fromEntries(Object.entries({x,y,scale,scaleY,rotation}).filter(([,v])=>v!==undefined));
          if(Object.keys(geometry).length)transformLayer(layer,geometry);
          if(layer.type==='text'){clearTextCache(layer);if(values.font!==undefined)delete layer.psdFont;if(values.bold!==undefined)layer.fontWeight=values.bold?700:400;}
          Object.assign(layer,values);invalidateAppearance(layer);
        }else{
          const layer=op.type==='create_text'?textLayer(op.properties.text,0,0,'#ffffff'):{...baseLayer('形状','shape'),shape:shapeSettings(op.kind,op.width,op.height,op.color)};
          const {x,y,scale,scaleY,rotation,...values}=op.properties;Object.assign(layer,values);if(layer.type==='text'&&values.bold!==undefined)layer.fontWeight=values.bold?700:400;
          transformLayer(layer,Object.fromEntries(Object.entries({x,y,scale,scaleY,rotation}).filter(([,v])=>v!==undefined)));
          layer.parentId=null;project.layers.push(layer);createdLayerIds.push(layer.id);project.activeId=layer.id;
        }
      }
      canonicalize(project);selectedIds.clear();selectedIds.add(project.activeId);setTarget('image');changed('AI 已更新图层');
      finished=true;const result=await edit.finish();return {changed:result.changed,createdLayerIds};
    }catch(error){if(!finished){try{await edit.finish(true);selectedIds.clear();beforeSelected.forEach(id=>selectedIds.add(id));setTarget(beforeTarget);syncDocumentStatus();render();refresh();}catch{throw automationError('RECOVERY_REQUIRED','自动化回滚未完成，请在软件中恢复事务。');}}throw error;}
    finally{setBusy(false);}
  },
  async travel(undo){setBusy(true);try{await travel(undo);}finally{setBusy(false);}},
  async preview(maxEdge){
    const owner=project,target=canvas(1,1),output=canvas(Math.max(1,Math.round(owner.width*Math.min(1,maxEdge/Math.max(owner.width,owner.height)))),Math.max(1,Math.round(owner.height*Math.min(1,maxEdge/Math.max(owner.width,owner.height)))));setBusy(true);
    try{const view={scale:Math.min(1,maxEdge/Math.max(owner.width,owner.height)),matchDisplay:false};await prepareFilterAssets(owner);await preparePreviewFilters(owner,view);renderPreview(target,owner,undefined,true,view);output.getContext('2d').drawImage(target,0,0,output.width,output.height);return {mimeType:'image/png',data:output.toDataURL('image/png').split(',')[1],width:output.width,height:output.height};}
    finally{releasePreview(owner,target);target.width=target.height=output.width=output.height=1;setBusy(false);}
  }
});
const stopAutomation=api.onAutomation?.(async request=>{const result=await automation.invoke(request.method,request.args);api.automationReply?.({id:request.id,...result});});
window.addEventListener('pagehide',()=>{stopAutomation?.();automation.dispose();},{once:true});
requestAnimationFrame(() => requestAnimationFrame(() => { $('startup-screen').hidden = true; api.rendererReady?.(); }));
