import {baseLayer,canvas,localPoint,transformPoint} from './editor.js';
import {isLocked,isVisible,canonicalize} from './layer-tree.js';
import {applyMaskDefaults} from './property-defaults.js';
import {gradientEditor} from './gradient-editor.js';
import {isGradientLayer,fillGradient,setFillGradient,gradientPreset,readGradientDefaults,rememberGradientDefaults,validateGradient,canvasGradient,gradientTypes} from './gradient-model.mjs';

export function setupGradientTool(state){
 const $=id=>document.getElementById(id),viewport=$('viewport'),options=document.createElement('div');options.id='gradient-options';options.hidden=true;
 options.innerHTML='<select id="gradient-type" aria-label="渐变类型"><option value="linear">线性</option><option value="radial">径向</option><option value="angle">角度</option><option value="reflected">对称</option><option value="diamond">菱形</option></select><select id="gradient-preset" aria-label="渐变预设"><option value="">常用预设…</option><option value="foreground-background">前景色到背景色</option><option value="foreground-transparent">前景色到透明</option><option value="black-white">黑白</option></select><button id="gradient-edit" title="编辑渐变"><canvas id="gradient-swatch" width="100" height="20"></canvas><span>编辑渐变…</span></button><span id="gradient-type-buttons"></span><label><input id="gradient-reverse" type="checkbox">反向</label><label><input id="gradient-transparency" type="checkbox" checked>透明度</label><label>不透明度 <input id="gradient-opacity" type="number" min="0" max="100" step="0.1" value="100"> %</label><button id="gradient-new">新建渐变</button>';$('tool-color-label').before(options);
 for(const [type,label]of Object.entries(gradientTypes)){const b=document.createElement('button');b.type='button';b.dataset.gradientType=type;b.title=label;b.setAttribute('aria-label',label+'渐变');const c=document.createElement('canvas');c.width=24;c.height=20;const ctx=c.getContext('2d');ctx.fillStyle=canvasGradient(ctx,{...gradientPreset('black-white',undefined,undefined,type),start:{x:12,y:10},end:{x:24,y:10}});ctx.fillRect(0,0,24,20);b.append(c);b.onclick=()=>{const value=settings();value.gradient.type=type;apply(value.gradient,value.opacity);};$('gradient-type-buttons').append(b);}
 const dialog=document.createElement('dialog');dialog.id='gradient-dialog';dialog.setAttribute('aria-label','编辑渐变');dialog.innerHTML='<form><h2>编辑渐变</h2><div id="gradient-editor-host"></div><footer><button type="button" id="gradient-cancel">取消</button><button type="submit" class="primary">确定</button></footer></form>';document.body.append(dialog);
 const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');svg.classList.add('gradient-handles');viewport.append(svg);
 let defaults=readGradientDefaults(localStorage,$('color').value,$('gradient-color').value),forceNew=false,selectedId='',selectedProject=null,drag=null,session=null,widget=null,frame=null,queued=null,pendingDefaults=false;
 function available(){return state.open()&&state.tool()==='gradient'&&!state.busy()&&!state.space()&&!state.sampling()&&!document.querySelector('dialog[open]');}
 function currentLayer(){const layer=state.active();return !forceNew&&state.target()!=='mask'&&isGradientLayer(layer)?layer:null;}
 function settings(){const layer=currentLayer();if(layer)return{gradient:fillGradient(layer),opacity:layer.opacity};if(!state.transaction?.())defaults=readGradientDefaults(localStorage,$('color').value,$('gradient-color').value);return structuredClone(defaults);}
 function persist(g,opacity){if(state.transaction?.())pendingDefaults=true;else rememberGradientDefaults(localStorage,g,opacity);defaults={gradient:{type:g.type,stops:structuredClone(g.stops),reverse:!!g.reverse,useOpacity:g.useOpacity!==false},opacity};}
 function screen(point){const view=state.view();return{x:view.pan.x+point.x*view.zoom,y:view.pan.y+point.y*view.zoom};}
 function geometry(){const layer=drag?.kind==='image'?drag.layer:currentLayer(),g=drag?.kind==='mask'?(drag.current||drag.gradient):layer?(drag?.created&&!drag.added?drag.gradient:fillGradient(layer)):null;if(!g)return null;return{start:screen(layer?transformPoint(layer,g.start):g.start),end:screen(layer?transformPoint(layer,g.end):g.end),g};}
 function draw(){
  svg.replaceChildren();svg.hidden=!state.open()||state.tool()!=='gradient'||!!document.querySelector('dialog[open]')||state.sampling();svg.style.display=svg.hidden?'none':'block';if(svg.hidden)return;const points=geometry();if(!points)return;
  const add=(tag,attrs)=>{const element=document.createElementNS(svg.namespaceURI,tag);for(const [k,v]of Object.entries(attrs))element.setAttribute(k,v);svg.append(element);};
  for(const [stroke,width]of [['#151515',4],['#eee',2]])add('line',{x1:points.start.x,y1:points.start.y,x2:points.end.x,y2:points.end.y,stroke,'stroke-width':width});
  for(const [i,p]of [points.start,points.end].entries())add('circle',{cx:p.x,cy:p.y,r:6,fill:points.g.stops[i?points.g.stops.length-1:0].color,stroke:'#54b7ff','stroke-width':2});
 }
 function update(){
  const id=state.active()?.id;if(selectedId!==id||selectedProject!==state.project()){selectedId=id;selectedProject=state.project();forceNew=false;}
  options.hidden=!state.open()||state.tool()!=='gradient';const value=settings(),locked=!!currentLayer()&&isLocked(state.project(),currentLayer());
  $('gradient-type').value=value.gradient.type;if(document.activeElement!==$('gradient-opacity'))$('gradient-opacity').value=Math.round(value.opacity*1000)/10;$('gradient-new').setAttribute('aria-pressed',String(forceNew));
  for(const id of ['gradient-type','gradient-preset','gradient-edit','gradient-opacity'])$(id).disabled=locked||!!drag;
  $('gradient-reverse').checked=!!value.gradient.reverse;$('gradient-transparency').checked=value.gradient.useOpacity!==false;
  for(const b of $('gradient-type-buttons').children){b.setAttribute('aria-pressed',String(b.dataset.gradientType===value.gradient.type));b.disabled=locked||!!drag;}
  for(const id of ['gradient-reverse','gradient-transparency'])$(id).disabled=locked||!!drag;
  const ctx=$('gradient-swatch').getContext('2d');ctx.clearRect(0,0,100,20);ctx.fillStyle=canvasGradient(ctx,{...value.gradient,type:'linear',start:{x:0,y:0},end:{x:100,y:0}});ctx.fillRect(0,0,100,20);
  draw();
 }
 for(const [id,key]of [['gradient-reverse','reverse'],['gradient-transparency','useOpacity']])$(id).onchange=()=>{const value=settings();value.gradient[key]=$(id).checked;apply(value.gradient,value.opacity);};
 function apply(gradient,opacity){
  if(drag||!state.open())return;const layer=currentLayer();if(layer&&isLocked(state.project(),layer)){state.toast('请先解锁图层。');return;}
  if(layer){validateGradient(gradient,true);const next=setFillGradient(layer.fill,gradient);if(JSON.stringify(next)!==JSON.stringify(layer.fill)||opacity!==layer.opacity){state.checkpoint();layer.fill=next;layer.opacity=opacity;delete layer._fill;state.changed('已更新可编辑渐变');}}
  persist(gradient,opacity);update();
 }
 $('gradient-type').onchange=()=>{const value=settings();value.gradient.type=$('gradient-type').value;apply(value.gradient,value.opacity);};
 $('gradient-preset').onchange=()=>{if(!$('gradient-preset').value)return;const value=settings();value.gradient.stops=gradientPreset($('gradient-preset').value,$('color').value,$('gradient-color').value,value.gradient.type).stops;$('gradient-preset').value='';apply(value.gradient,value.opacity);};
 $('gradient-opacity').onchange=()=>{if($('gradient-opacity').value===''||!$('gradient-opacity').checkValidity()){update();return;}apply(settings().gradient,Number($('gradient-opacity').value)/100);};
 $('gradient-new').onclick=()=>{cancel();forceNew=true;state.status('在画布拖动，创建新的可编辑渐变图层');update();};
 $('gradient-edit').onclick=()=>{
  if(drag||session)return;const value=settings(),layer=currentLayer();if(layer&&isLocked(state.project(),layer))return;
  session={layer,original:layer?structuredClone(layer.fill):null,before:layer?state.snapshot():null,gradient:structuredClone(value.gradient),initialGradient:structuredClone(value.gradient),opacity:value.opacity};
  if(layer){const current=session;current.edit=state.beginDeferred({before:current.before,read:()=>JSON.stringify(layer.fill),valid:()=>state.project().layers.includes(layer)&&!isLocked(state.project(),layer),restore:()=>{layer.fill=current.original;delete layer._fill;}});}
  widget=gradientEditor($('gradient-editor-host'),value.gradient,g=>{if(!session)return;session.gradient=g;if(layer){layer.fill=setFillGradient(layer.fill,g);delete layer._fill;state.render();}});dialog.returnValue='cancel';dialog.showModal();update();
 };
 function closeEditor(commit){if(!session)return;const old=session;session=null;widget?.destroy();widget=null;try{const result=old.edit?.finish(!commit,()=>state.changed('已更新渐变颜色节点'));if(commit&&result?.status!=='invalid'&&JSON.stringify(old.gradient)!==JSON.stringify(old.initialGradient))persist(old.gradient,old.opacity);}catch(error){state.toast(error.message);}dialog.close(commit?'apply':'cancel');state.render();state.refresh();update();}
 dialog.querySelector('form').onsubmit=event=>{event.preventDefault();closeEditor(true);};$('gradient-cancel').onclick=()=>closeEditor(false);dialog.addEventListener('cancel',event=>{event.preventDefault();closeEditor(false);});dialog.addEventListener('close',()=>{if(session)closeEditor(dialog.returnValue==='apply');});
 function hit(point){const g=geometry();if(!g)return null;const p=screen(point),dist=q=>Math.hypot(p.x-q.x,p.y-q.y);if(dist(g.start)<=10)return'start';if(dist(g.end)<=10)return'end';const dx=g.end.x-g.start.x,dy=g.end.y-g.start.y,t=Math.max(0,Math.min(1,((p.x-g.start.x)*dx+(p.y-g.start.y)*dy)/(dx*dx+dy*dy||1)));return dist({x:g.start.x+dx*t,y:g.start.y+dy*t})<=6?'translate':null;}
 function selectionMask(project){const selection=state.selection();if(!selection)return null;const width=selection.canvas?.width||selection.width,height=selection.canvas?.height||selection.height,bitmap=canvas(width,height),ctx=bitmap.getContext('2d');if(selection.canvas)ctx.drawImage(selection.canvas,0,0);else{ctx.fillStyle='white';ctx.fillRect(0,0,width,height);}const mask={canvas:bitmap,x:selection.x||0,y:selection.y||0,scale:1,rotation:0,enabled:true,linked:true,defaultColor:0,density:1,feather:0};applyMaskDefaults(mask);return mask;}
 document.addEventListener('pointerdown',event=>{
  if(!available()||event.button!==0||!viewport.contains(event.target))return;const p=state.point(event),mode=state.target()==='mask'?'mask':'image',existing=currentLayer(),handle=existing?hit(p):null,project=state.project();if(!handle&&(p.x<0||p.y<0||p.x>=project.width||p.y>=project.height))return;
  if(mode==='mask'&&!state.pixelEditable())return;if(existing&&(!isVisible(project,existing)||isLocked(project,existing))){state.toast('请先显示并解锁渐变图层。');return;}
  event.preventDefault();event.stopImmediatePropagation();viewport.focus();const value=settings(),before=state.snapshot();
  if(mode==='mask')drag={kind:mode,project,gradient:{...value.gradient,start:{...p},end:{...p}},opacity:value.opacity,start:p,pointerId:event.pointerId,before,moved:false};
  else{const layer=existing||{...baseLayer('渐变','fill'),width:project.width,height:project.height,opacity:value.opacity,parentId:state.parentAt(p),fill:{kind:'gradient',color:value.gradient.stops[0].color,color2:value.gradient.stops.at(-1).color,angle:0,scale:100,pattern:'checker'}},original=existing?structuredClone(layer.fill):null,g=existing?fillGradient(layer):{...value.gradient,start:{...p},end:{...p}};if(isLocked(project,layer)){state.toast('请先解锁目标画板或图层组。');return;}const layers=[...project.layers],activeId=project.activeId,selected=[...state.selected()],d=drag={kind:mode,project,layer,original,gradient:g,opacity:value.opacity,start:p,pointerId:event.pointerId,before,created:!existing,added:false,handle:handle||'redraw',moved:false};d.edit=state.beginDeferred({before,read:()=>JSON.stringify(d.added||existing?layer.fill:null),valid:()=>state.project()===project&&!isLocked(project,layer),restore:()=>{project.layers=[...layers];project.activeId=activeId;state.selected().clear();selected.forEach(id=>state.selected().add(id));if(original){layer.fill=original;delete layer._fill;}}});}
  viewport.setPointerCapture(event.pointerId);update();
 },true);
 function move(event){
  if(!drag)return;const d=drag,p=state.point(event);if(!d.moved&&Math.hypot(p.x-d.start.x,p.y-d.start.y)*state.view().zoom<3)return;
  let g=structuredClone(d.gradient);
  if(d.kind==='mask'){g.start={...d.start};g.end=p;}
  else if(d.handle==='translate'){const a=localPoint(d.layer,d.start),b=localPoint(d.layer,p);for(const key of ['start','end'])g[key]={x:g[key].x+b.x-a.x,y:g[key].y+b.y-a.y};}
  else if(d.handle==='start'||d.handle==='end'){const a=localPoint(d.layer,d.start),b=localPoint(d.layer,p);g[d.handle]={x:g[d.handle].x+b.x-a.x,y:g[d.handle].y+b.y-a.y};}
  else{g.start=localPoint(d.layer,d.start);g.end=localPoint(d.layer,p);}
  if(event.shiftKey&&d.handle!=='translate'){const key=d.handle==='start'?'start':'end',other=key==='start'?'end':'start',a=d.kind==='mask'?g[other]:transformPoint(d.layer,g[other]),b=d.kind==='mask'?g[key]:transformPoint(d.layer,g[key]),angle=Math.round(Math.atan2(b.y-a.y,b.x-a.x)/(Math.PI/12))*Math.PI/12,length=Math.hypot(b.x-a.x,b.y-a.y),snapped={x:a.x+Math.cos(angle)*length,y:a.y+Math.sin(angle)*length};g[key]=d.kind==='mask'?snapped:localPoint(d.layer,snapped);}
  d.current=g;try{validateGradient(g,true);}catch{return;}d.moved=true;
  if(d.kind==='mask'){d.current=g;state.previewMask(g,d.opacity);draw();}
  else{if(d.created&&!d.added){const mask=selectionMask(d.project);if(mask)d.layer.mask=mask;d.project.layers.push(d.layer);canonicalize(d.project);d.added=true;}d.layer.fill=!d.created&&JSON.stringify(g)===JSON.stringify(d.gradient)?structuredClone(d.original):setFillGradient(d.layer.fill,g);delete d.layer._fill;state.render();}
 }
 document.addEventListener('pointermove',event=>{if(!drag)return;event.preventDefault();event.stopImmediatePropagation();queued=event;if(frame===null)frame=requestAnimationFrame(()=>{frame=null;const next=queued;queued=null;if(next)move(next);});},true);
 function cancel(){
  cancelAnimationFrame(frame);frame=null;queued=null;if(!drag)return;const d=drag;drag=null;try{d.edit?.finish(true);}catch(error){state.toast(error.message);}
  if(viewport.hasPointerCapture(d.pointerId))viewport.releasePointerCapture(d.pointerId);state.render();state.refresh();update();
 }
 function finish(event){
  if(!drag||event.pointerId!==drag.pointerId)return;event.preventDefault();event.stopImmediatePropagation();if(event.type==='pointercancel'){cancel();return;}cancelAnimationFrame(frame);frame=null;if(queued)move(queued);queued=null;const d=drag;
  if(!d.moved||!d.current||Math.hypot(d.current.end.x-d.current.start.x,d.current.end.y-d.current.start.y)<.001){cancel();return;}drag=null;if(viewport.hasPointerCapture(d.pointerId))viewport.releasePointerCapture(d.pointerId);
  try{if(d.kind==='mask'){const result=state.commitMask(d.current,d.opacity,d.before);if(result.changed)persist(d.current,d.opacity);}else{const result=d.edit.finish(false,()=>{if(d.created)d.project.activeId=d.layer.id;state.changed(d.created?'已创建可编辑渐变图层':'已调整渐变控制点');});if(result.changed&&d.created){forceNew=false;state.select(d.layer);persist(d.layer.fill.gradient,d.layer.opacity);}}}catch(error){state.toast(error.message);}state.render();state.refresh();update();
 }
 document.addEventListener('pointerup',finish,true);document.addEventListener('pointercancel',finish,true);viewport.addEventListener('lostpointercapture',()=>{if(drag)cancel();});
 document.addEventListener('keydown',event=>{if(!drag)return;if(event.key==='Escape'){event.preventDefault();event.stopImmediatePropagation();cancel();}else if(event.code==='Space')cancel();else if(event.key==='Enter'){finish({type:'pointerup',pointerId:drag.pointerId,preventDefault(){event.preventDefault();},stopImmediatePropagation(){event.stopImmediatePropagation();}});}else if(!event.ctrlKey&&!event.metaKey){event.preventDefault();event.stopImmediatePropagation();}},true);window.addEventListener('blur',()=>{if(drag)cancel();});
 return{update,cancel,captureDefaults(){pendingDefaults=false;return readGradientDefaults(localStorage,$('color').value,$('gradient-color').value);},endDefaults(cancel,before){if(!before)return;if(cancel)defaults=before;else if(pendingDefaults&&JSON.stringify(defaults)!==JSON.stringify(before))rememberGradientDefaults(localStorage,defaults.gradient,defaults.opacity);pendingDefaults=false;update();},get dragging(){return!!drag;},beforeTool(){cancel();},beforeSelection(){cancel();},beforeCommand(action){const interrupted=!!drag;cancel();return interrupted&&['undo','redo'].includes(action);}};
}
