import {showPanel} from './ui-shell.js';
import {normalizeLayout} from './ui-layout-model.mjs';
import {snapPanelEdges} from './panel-snap-model.mjs';
import {panelDropTarget,fitPanelRect} from './panel-docking-model.mjs';
const key='compositor.panels.v1',auxiliaryPanels=['properties','mask'],groupPanels=['properties','mask','swatches','brush'];
export function setupPanels(){
 const dock=document.querySelector('main>aside'),inspector=dock.querySelector('.inspector'),rail=document.querySelector('.panel-rail'),entries=new Map(),floating=new Map();
 let drag,saved={},activePanel='properties',collapsed=false,applying=false,lastStored='',sidebarOrder=['swatches','brush'],sidebarGroup=false,sidebarActive='swatches';
 let preferred={width:'',inspector:'',brush:'',auxiliaryWidth:'280px'},inspectorSplitter,brushSplitter;
 try{saved=JSON.parse(localStorage.getItem(key))||{};}catch{}
 for(const [name,label,element] of [['swatches','色板',document.getElementById('swatches-panel')],['properties','属性',document.getElementById('properties-panel')],['mask','蒙版',document.getElementById('mask-panel')],['brush','画笔',dock.querySelector('.brush-panel')],['layers','图层',dock.querySelector('.layers-panel')],['canvas','画布',document.querySelector('.workspace')]]){
  const marker=document.createComment('panel '+name);element.before(marker);entries.set(name,{name,label,element,marker});
 }
 dock.before(rail);rail.classList.add('auxiliary-panel-rail');
 const sidebarAnchor=document.createComment('sidebar panels');inspector.before(sidebarAnchor);
 const sidebarTabs=inspector.querySelector('.panel-tabs'),brushTab=document.createElement('button');brushTab.dataset.sidebarTab='brush';brushTab.textContent='画笔';brushTab.hidden=true;sidebarTabs.querySelector('[data-panel=swatches]').after(brushTab);brushTab.onclick=()=>showSidebar('brush');
 const auxiliary=document.createElement('section');auxiliary.id='auxiliary-panel-dock';auxiliary.setAttribute('aria-label','辅助面板');auxiliary.style.width='280px';
 const tabs=document.createElement('div');tabs.className='panel-tabs';
 for(const name of auxiliaryPanels){tabs.append(inspector.querySelector('[data-panel='+name+']'));const entry=entries.get(name);auxiliary.append(entry.marker,entry.element);}
 const spacer=document.createElement('span');spacer.className='spacer';tabs.append(spacer);
 const collapseButton=document.createElement('button');collapseButton.id='inspector-collapse';collapseButton.setAttribute('aria-label','收起辅助面板');collapseButton.textContent='»';collapseButton.onclick=()=>setCollapsed(true);tabs.append(collapseButton);auxiliary.prepend(tabs);
 const auxiliaryResize=document.createElement('div');auxiliaryResize.id='auxiliary-dock-resize';auxiliaryResize.setAttribute('role','separator');auxiliaryResize.setAttribute('aria-label','调整辅助面板宽度');auxiliary.append(auxiliaryResize);document.body.append(auxiliary);
 function positionAuxiliary(){const r=rail.getBoundingClientRect(),main=document.querySelector('main').getBoundingClientRect(),width=Math.max(1,Math.min(parseFloat(preferred.auxiliaryWidth)||280,Math.max(1,r.left-54)));auxiliary.style.width=width+'px';auxiliary.style.left=Math.max(0,r.left-width)+'px';auxiliary.style.top=main.top+26+'px';const footer=document.querySelector('main footer')?.getBoundingClientRect();auxiliary.style.height=Math.max(150,(footer?.top||main.bottom)-main.top-34)+'px';}
 function fitDock(){dock.style.width=preferred.width?Math.max(235,Math.min(innerWidth*.5,parseFloat(preferred.width)))+'px':'';inspector.style.height=preferred.inspector?Math.max(110,Math.min(Math.max(110,innerHeight-260),parseFloat(preferred.inspector)))+'px':'';entries.get('brush').element.style.height=preferred.brush?Math.max(110,Math.min(Math.max(110,innerHeight-260),parseFloat(preferred.brush)))+'px':'';positionAuxiliary();}
 function renderSidebar(){
  const brush=entries.get('brush').element,grouped=sidebarGroup&&!floating.has('brush')&&!floating.has('swatches');inspector.classList.toggle('sidebar-tab-group',grouped);brushTab.hidden=!grouped;
  let previous=sidebarAnchor;for(const name of sidebarOrder){const element=name==='swatches'?inspector:brush;if(name==='brush'&&(floating.has(name)||grouped))continue;previous.after(element);previous=element;const splitter=name==='swatches'?inspectorSplitter:brushSplitter;if(splitter){previous.after(splitter);previous=splitter;splitter.hidden=false;}}
  if(grouped){inspector.append(brush);brushSplitter.hidden=true;brush.hidden=sidebarActive!=='brush';entries.get('swatches').element.hidden=sidebarActive!=='swatches';}
  else{if(!floating.has('brush'))brush.hidden=false;if(!floating.has('swatches'))entries.get('swatches').element.hidden=false;if(brushSplitter)brushSplitter.hidden=floating.has('brush');}
  sidebarTabs.querySelector('[data-panel=swatches]').classList.toggle('active',!grouped||sidebarActive==='swatches');brushTab.classList.toggle('active',grouped&&sidebarActive==='brush');positionAuxiliary();
  if(grouped)sidebarTabs.setAttribute('role','tablist');else sidebarTabs.removeAttribute('role');for(const button of [sidebarTabs.querySelector('[data-panel=swatches]'),brushTab]){if(grouped){button.setAttribute('role','tab');button.setAttribute('aria-selected',String(button===brushTab?sidebarActive==='brush':sidebarActive==='swatches'));}else{button.removeAttribute('role');button.removeAttribute('aria-selected');}}
 }
 function showSidebar(name){sidebarActive=name;renderSidebar();store();}
 function setCollapsed(value){collapsed=value;auxiliary.hidden=collapsed||floating.has(activePanel);collapseButton.setAttribute('aria-expanded',String(!auxiliary.hidden));for(const button of rail.querySelectorAll('[data-panel]'))if(auxiliaryPanels.includes(button.dataset.panel))button.classList.toggle('active',!auxiliary.hidden&&button.dataset.panel===activePanel);positionAuxiliary();store();}
 function capture(){
  const layout={...preferred,active:activePanel,collapsed,sidebarOrder:sidebarOrder.slice(),sidebarGroup,sidebarActive,details:{},floating:{},floatingGroups:[]};
  for(const [name,box] of floating)layout.floating[name]={...box.requestedRect};
  for(const box of boxes())if(box.panelNames.length>1)layout.floatingGroups.push({panels:box.panelNames.slice(),active:box.activePanel});
  for(const [name,entry] of entries)layout.details[name]=[...entry.element.querySelectorAll('details')].map(d=>d.open);return layout;
 }
 function store(){if(applying||drag)return;const layout=capture(),json=JSON.stringify(layout);if(json===lastStored)return;try{localStorage.setItem(key,json);lastStored=json;}catch{}document.dispatchEvent(new CustomEvent('compositor:panel-layout-change',{detail:layout}));}
 function boxes(){return [...new Set(floating.values())];}
 function raise(box){const others=boxes().filter(other=>other!==box).sort((a,b)=>Number(a.style.zIndex)-Number(b.style.zIndex));others.forEach((other,index)=>other.style.zIndex=40+index);box.style.zIndex=40+others.length;}
 function fitFloating(box){const rect=fitPanelRect(box.requestedRect,{width:innerWidth,height:innerHeight});Object.assign(box.style,{left:rect.x+'px',top:rect.y+'px',width:rect.width+'px',height:rect.height+'px'});}
 function constrain(box,x,y){const rect=fitPanelRect({x,y,width:parseFloat(box.style.width),height:parseFloat(box.style.height)},{width:innerWidth,height:innerHeight});box.requestedRect.x=rect.x;box.requestedRect.y=rect.y;fitFloating(box);}
 function activateFloating(box,name){if(!box.panelNames.includes(name))return;box.activePanel=name;for(const panel of box.panelNames)entries.get(panel).element.hidden=panel!==name;box.querySelectorAll('[data-floating-tab]').forEach(button=>{const active=button.dataset.floatingTab===name;button.classList.toggle('active',active);button.setAttribute('aria-selected',String(active));});box.querySelector('.floating-dock-button').setAttribute('aria-label','停靠'+entries.get(name).label+'面板');}
 function renderFloatingTabs(box){
  box.dataset.floatingPanel=box.panelNames[0];box.dataset.floatingPanels=box.panelNames.join(' ');box.setAttribute('aria-label',box.panelNames.map(name=>entries.get(name).label).join(' / ')+'浮动面板');
  const list=box.querySelector('.floating-tab-list');list.replaceChildren();for(const name of box.panelNames){const button=document.createElement('button');button.type='button';button.dataset.floatingTab=name;button.textContent=entries.get(name).label;button.setAttribute('role','tab');button.title='拖动此标签可分离面板；Ctrl 暂停吸附；Esc 取消';button.onclick=()=>{activateFloating(box,name);store();};list.append(button);}
  box.querySelector('.floating-dock-button').title=box.panelNames.length>1?'各面板返回原位':'停靠回原位';activateFloating(box,box.panelNames.includes(box.activePanel)?box.activePanel:box.panelNames[0]);
 }
 function removeFloating(name){const box=floating.get(name);if(!box)return;floating.delete(name);box.panelNames=box.panelNames.filter(panel=>panel!==name);if(box.panelNames.length)renderFloatingTabs(box);else box.remove();}
 function dockPanel(name){const box=floating.get(name);if(!box)return;const entry=entries.get(name);entry.marker.after(entry.element);removeFloating(name);entry.element.classList.remove('floating-content');entry.element.hidden=false;renderSidebar();if(['swatches',...auxiliaryPanels].includes(name))showPanel(name);if(name==='canvas')document.body.classList.remove('canvas-floating');store();}
 function mergeFloating(source,target){const names=source.panelNames.slice(),active=source.activePanel;for(const name of names){removeFloating(name);target.append(entries.get(name).element);target.panelNames.push(name);floating.set(name,target);}target.activePanel=active;renderFloatingTabs(target);raise(target);renderSidebar();store();}
 function undock(name,x,y,width,height){
  if(floating.has(name))return floating.get(name);const e=entries.get(name),box=document.createElement('section');if(e.element.parentElement===dock)e.dockedHeight=e.element.getBoundingClientRect().height;box.className='floating-panel';box.panelNames=[name];box.activePanel=name;
  const header=document.createElement('header');header.className='floating-title';header.innerHTML='<span class="panel-grip" aria-hidden="true">⠿</span><span class="floating-tab-list" role="tablist" aria-label="浮动面板标签"></span><span class="spacer"></span><button class="floating-dock-button" title="停靠回边栏">▣</button>';header.querySelector('.floating-dock-button').onclick=()=>returnPanels(box);
  if(name==='canvas')header.querySelector('.floating-dock-button').title='停靠回工作区';
  const resize=document.createElement('button');resize.className='panel-resize';resize.title='拖动调整面板大小';resize.setAttribute('aria-label','调整'+e.label+'面板大小');
  box.append(header,e.element,resize);e.element.hidden=false;e.element.classList.add('floating-content');box.requestedRect={x,y,width:Math.max(230,width||(name==='canvas'?720:300)),height:Math.max(150,height||(name==='canvas'?560:name==='layers'?430:360))};document.body.append(box);floating.set(name,box);renderFloatingTabs(box);raise(box);fitFloating(box);renderSidebar();
  if(name==='canvas')document.body.classList.add('canvas-floating');if(auxiliaryPanels.includes(name)&&name===activePanel)setCollapsed(true);
  header.onpointerdown=event=>{if(event.button||event.target.closest('.floating-dock-button'))return;const tab=event.target.closest('[data-floating-tab]'),before=capture();if(tab)activateFloating(box,tab.dataset.floatingTab);event.preventDefault();drag={kind:tab&&box.panelNames.length>1?'floatTab':'move',name:tab?.dataset.floatingTab,box,before,startX:event.clientX,startY:event.clientY,x:parseFloat(box.style.left),y:parseFloat(box.style.top)};header.setPointerCapture(event.pointerId);};
  resize.onpointerdown=event=>{if(event.button)return;event.preventDefault();drag={kind:'resize',box,before:capture(),startX:event.clientX,startY:event.clientY,width:box.offsetWidth,height:box.offsetHeight};resize.setPointerCapture(event.pointerId);};
  resize.onkeydown=event=>{if(!['ArrowLeft','ArrowRight','ArrowUp','ArrowDown'].includes(event.key))return;event.preventDefault();box.requestedRect.width=Math.max(230,Math.min(innerWidth-20,box.offsetWidth+(event.key==='ArrowRight'?10:event.key==='ArrowLeft'?-10:0)));box.requestedRect.height=Math.max(150,Math.min(innerHeight-55,box.offsetHeight+(event.key==='ArrowDown'?10:event.key==='ArrowUp'?-10:0)));fitFloating(box);store();};
  box.addEventListener('pointerdown',()=>raise(box));return box;
 }
 function prepareDrag(handle,name){
  const resolve=event=>typeof name==='function'?name(event):name;handle.title='拖动浮出面板，双击切换停靠';
  handle.addEventListener('pointerdown',event=>{if(event.button||event.target.closest('input,select,#inspector-collapse'))return;event.target.closest('button')?.focus({preventScroll:true});event.preventDefault();drag={kind:'detach',name:resolve(event),handle,before:capture(),startX:event.clientX,startY:event.clientY};handle.setPointerCapture(event.pointerId);});
  handle.addEventListener('dblclick',event=>{if(event.target.closest('#inspector-collapse'))return;const panel=resolve(event);if(floating.has(panel))dockPanel(panel);else{const r=handle.getBoundingClientRect();undock(panel,r.left-320,r.top);store();}});
 }
 prepareDrag(tabs,event=>event.target.closest('[data-panel]')?.dataset.panel||activePanel);prepareDrag(sidebarTabs,event=>event.target.closest('[data-sidebar-tab]')?.dataset.sidebarTab||'swatches');
 sidebarTabs.addEventListener('keydown',event=>{if(!sidebarGroup||!['ArrowLeft','ArrowRight','Home','End'].includes(event.key)||!event.target.matches('button'))return;event.preventDefault();const name=event.key==='Home'?'swatches':event.key==='End'?'brush':sidebarActive==='swatches'?'brush':'swatches';showSidebar(name);(name==='brush'?brushTab:sidebarTabs.querySelector('[data-panel=swatches]')).focus();});
 for(const name of ['brush','layers'])prepareDrag(entries.get(name).element.querySelector('.panel-tabs'),name);
 const canvasGrip=document.createElement('button');canvasGrip.id='canvas-panel-handle';canvasGrip.textContent='⠿';canvasGrip.setAttribute('aria-label','拖动画布窗口');entries.get('canvas').element.querySelector('.canvas-tab').prepend(canvasGrip);prepareDrag(canvasGrip,'canvas');
 for(const button of rail.querySelectorAll('[data-panel]'))button.onclick=()=>{const name=button.dataset.panel;if(auxiliaryPanels.includes(name)&&!floating.has(name)&&activePanel===name&&!collapsed)setCollapsed(true);else showPanel(name);};
 const preview=document.createElement('div');preview.id='panel-snap-preview';preview.hidden=true;const previewLabel=document.createElement('span');previewLabel.className='panel-snap-label';preview.append(previewLabel);document.body.append(preview);
 const guides=document.createElement('div');guides.id='panel-snap-guides';document.body.append(guides);
 function clearPreview(){preview.hidden=true;delete preview.dataset.kind;guides.replaceChildren();}
 function candidate(event,box){
  const sidebar=dock.getBoundingClientRect(),colors=inspector.getBoundingClientRect(),brush=entries.get('brush'),brushRect=brush.element.getBoundingClientRect();
  const slots=[{name:'swatches',floating:floating.has('swatches'),rect:colors,header:sidebarTabs.getBoundingClientRect()},{name:'brush',floating:floating.has('brush'),rect:floating.has('brush')?{x:sidebar.x,y:sidebarOrder[0]==='brush'?colors.y:colors.bottom+4,width:sidebar.width,height:brush.dockedHeight||parseFloat(preferred.brush)||180}:brushRect,header:brush.element.querySelector('.panel-tabs').getBoundingClientRect()}];
  const targets=boxes().filter(other=>other!==box&&other.panelNames.every(name=>groupPanels.includes(name))).sort((a,b)=>Number(b.style.zIndex)-Number(a.style.zIndex));
  const next=panelDropTarget({point:{x:event.clientX,y:event.clientY},names:box.panelNames,ctrlKey:event.ctrlKey,rail:rail.getBoundingClientRect(),auxiliary:auxiliary.hidden?null:tabs.getBoundingClientRect(),sidebar,slots,floatingTargets:targets.map((target,id)=>({id,rect:target.querySelector('.floating-title').getBoundingClientRect()}))});
  if(next?.kind==='tabs')next.target=targets[next.target];if(next?.kind==='rail'){positionAuxiliary();next.rect={x:parseFloat(auxiliary.style.left),y:parseFloat(auxiliary.style.top),width:parseFloat(auxiliary.style.width),height:parseFloat(auxiliary.style.height)};}return next;
 }
 function dockingPreview(event,box){const next=candidate(event,box);preview.hidden=!next;if(next){preview.dataset.kind=next.kind;previewLabel.textContent=next.label;Object.assign(preview.style,{left:next.rect.x+'px',top:next.rect.y+'px',width:next.rect.width+'px',height:next.rect.height+'px'});}else delete preview.dataset.kind;return next;}
 function moveFloating(event,d,dx,dy){
  if(!d.moved&&Math.hypot(dx,dy)<=6)return;d.moved=true;
  const raw={x:d.x+dx,y:d.y+dy,width:parseFloat(d.box.style.width),height:parseFloat(d.box.style.height)},aligned=event.ctrlKey?{...raw,guides:[]}:snapPanelEdges(raw,boxes().filter(box=>box!==d.box).map(box=>({x:parseFloat(box.style.left),y:parseFloat(box.style.top),width:parseFloat(box.style.width),height:parseFloat(box.style.height)})),{width:innerWidth,height:innerHeight});
  constrain(d.box,aligned.x,aligned.y);d.candidate=dockingPreview(event,d.box);guides.replaceChildren();if(!d.candidate)for(const line of aligned.guides){const guide=document.createElement('div');guide.className='panel-snap-guide '+line.axis;guide.style[line.axis==='x'?'left':'top']=line.value+'px';guides.append(guide);}
 }
 const widthHandle=document.createElement('div');widthHandle.id='panel-dock-resize';widthHandle.setAttribute('role','separator');widthHandle.setAttribute('aria-label','调整面板区域宽度');dock.prepend(widthHandle);
 widthHandle.onpointerdown=event=>{if(event.button)return;event.preventDefault();drag={kind:'dockWidth',before:capture(),startX:event.clientX,width:dock.offsetWidth};widthHandle.setPointerCapture(event.pointerId);};
 auxiliaryResize.onpointerdown=event=>{if(event.button)return;event.preventDefault();drag={kind:'auxiliaryWidth',before:capture(),startX:event.clientX,width:parseFloat(auxiliary.style.width)};auxiliaryResize.setPointerCapture(event.pointerId);};
 for(const [name,element] of [['inspector',inspector],['brush',entries.get('brush').element]]){const splitter=document.createElement('div');if(name==='inspector')inspectorSplitter=splitter;else brushSplitter=splitter;splitter.className='panel-splitter';splitter.setAttribute('role','separator');splitter.setAttribute('aria-label','调整'+(name==='brush'?'画笔':'色板')+'面板高度');element.after(splitter);splitter.onpointerdown=event=>{if(event.button)return;event.preventDefault();drag={kind:'dockHeight',name,element,before:capture(),startY:event.clientY,height:element.offsetHeight};splitter.setPointerCapture(event.pointerId);};}
 document.addEventListener('pointermove',event=>{if(!drag)return;const d=drag,dx=event.clientX-d.startX,dy=event.clientY-d.startY;
  if(['detach','floatTab'].includes(d.kind)&&Math.hypot(dx,dy)>6){let width,height;if(d.kind==='floatTab'){width=parseFloat(d.box.style.width);height=parseFloat(d.box.style.height);removeFloating(d.name);}const box=undock(d.name,event.clientX-100,event.clientY-12,width,height);drag={kind:'move',moved:true,box,before:d.before,startX:event.clientX,startY:event.clientY,x:parseFloat(box.style.left),y:parseFloat(box.style.top)};box.querySelector('.floating-title').setPointerCapture(event.pointerId);moveFloating(event,drag,0,0);}
  else if(d.kind==='move')moveFloating(event,d,dx,dy);
  else if(d.kind==='resize'){d.box.requestedRect.width=Math.max(230,Math.min(innerWidth-20,d.width+dx));d.box.requestedRect.height=Math.max(150,Math.min(innerHeight-55,d.height+dy));fitFloating(d.box);}
  else if(d.kind==='dockWidth'){preferred.width=Math.max(235,Math.min(innerWidth*.5,d.width-dx))+'px';fitDock();}
  else if(d.kind==='auxiliaryWidth'){preferred.auxiliaryWidth=Math.max(230,Math.min(innerWidth*.5,d.width-dx))+'px';positionAuxiliary();}
  else if(d.kind==='dockHeight'){preferred[d.name]=Math.max(110,Math.min(Math.max(110,innerHeight-260),d.height+dy))+'px';fitDock();}
 });
 function cancelDrag(){if(!drag)return;const before=drag.before;drag=null;clearPreview();if(before)apply(before);}
 function transaction(action){const previous=applying;applying=true;try{action();}finally{applying=previous;}store();}
 function returnPanels(box){transaction(()=>{const active=box.activePanel;for(const panel of box.panelNames.slice())dockPanel(panel);if(['swatches',...auxiliaryPanels].includes(active))showPanel(active);else if(active==='brush')showSidebar(active);});}
 function commitDrop(target,box){if(!target)return;if(target.kind==='rail'){const active=box.activePanel;for(const name of box.panelNames.slice())dockPanel(name);showPanel(active);}else if(target.kind==='home')dockPanel(target.name);else if(target.kind==='tabs')mergeFloating(box,target.target);else if(target.kind==='sidebarTabs'){const active=box.activePanel;sidebarGroup=true;for(const name of box.panelNames.slice())dockPanel(name);sidebarActive=active;renderSidebar();}else if(target.kind==='sidebarOrder'){sidebarGroup=false;sidebarOrder=target.order.slice();dockPanel(target.name);renderSidebar();}}
 const end=event=>{if(!drag)return;if(event.type==='pointercancel'){cancelDrag();return;}const d=drag,target=d.kind==='move'&&d.moved?candidate(event,d.box):null;drag=null;clearPreview();transaction(()=>commitDrop(target,d.box));};document.addEventListener('pointerup',end);document.addEventListener('pointercancel',end);
 window.addEventListener('blur',cancelDrag);
 let contextMenu;
 function closeContext(){contextMenu?.remove();contextMenu=null;}
 document.addEventListener('contextmenu',event=>{
  const header=event.target.closest('.floating-title,.inspector>.panel-tabs,.brush-panel>.panel-tabs');if(!header)return;event.preventDefault();closeContext();const box=header.closest('.floating-panel');contextMenu=document.createElement('div');contextMenu.id='panel-layout-menu';contextMenu.setAttribute('role','menu');contextMenu.setAttribute('aria-label','面板布局');
  function item(label,action){const button=document.createElement('button');button.type='button';button.textContent=label;button.setAttribute('role','menuitem');button.onclick=()=>{closeContext();transaction(action);};contextMenu.append(button);}
  if(box)item('各面板返回原位',()=>returnPanels(box));
  if(!box||box.panelNames.some(name=>['swatches','brush'].includes(name))){
   item('色板 / 画笔合并为标签',()=>{sidebarGroup=true;for(const name of ['swatches','brush'])dockPanel(name);renderSidebar();});
   for(const first of ['swatches','brush'])item(first==='swatches'?'色板在上，画笔在下':'画笔在上，色板在下',()=>{sidebarGroup=false;sidebarOrder=[first,first==='swatches'?'brush':'swatches'];for(const name of sidebarOrder)dockPanel(name);renderSidebar();});
  }
  document.body.append(contextMenu);contextMenu.style.left=Math.max(0,Math.min(event.clientX,innerWidth-contextMenu.offsetWidth-4))+'px';contextMenu.style.top=Math.max(0,Math.min(event.clientY,innerHeight-contextMenu.offsetHeight-4))+'px';contextMenu.querySelector('button')?.focus();
 });
 document.addEventListener('pointerdown',event=>{if(!event.target.closest('#panel-layout-menu'))closeContext();});
 document.addEventListener('keydown',event=>{if(!contextMenu)return;const items=[...contextMenu.querySelectorAll('button')],index=items.indexOf(document.activeElement);if(event.key==='Escape'||event.key==='Tab'){if(event.key==='Escape'){event.preventDefault();event.stopPropagation();}closeContext();}else if(['ArrowUp','ArrowDown','Home','End'].includes(event.key)){event.preventDefault();items[event.key==='Home'?0:event.key==='End'?items.length-1:(index+(event.key==='ArrowDown'?1:-1)+items.length)%items.length]?.focus();}});
 document.addEventListener('keydown',event=>{if(!drag)return;if(event.key==='Escape'){event.preventDefault();event.stopImmediatePropagation();cancelDrag();}else if(event.key==='Control')clearPreview();},true);
 document.addEventListener('compositor:show-panel',event=>{const box=floating.get(event.detail);if(box){box.hidden=false;activateFloating(box,event.detail);raise(box);}else if(auxiliaryPanels.includes(event.detail)){activePanel=event.detail;setCollapsed(false);}else if(['swatches','brush'].includes(event.detail))showSidebar(event.detail);store();});
 document.addEventListener('toggle',event=>{if(event.target.matches?.('details')&&[...entries.values()].some(e=>e.element.contains(event.target)))store();},true);
 new ResizeObserver(positionAuxiliary).observe(dock);
 window.addEventListener('resize',()=>{for(const box of boxes())fitFloating(box);fitDock();});
 function apply(value){const layout=normalizeLayout(value);drag=null;clearPreview();closeContext();applying=true;try{
  for(const name of [...floating.keys()])dockPanel(name);preferred={width:layout.width,inspector:layout.inspector,brush:layout.brush,auxiliaryWidth:layout.auxiliaryWidth||'280px'};sidebarOrder=layout.sidebarOrder.slice();sidebarGroup=layout.sidebarGroup;sidebarActive=layout.sidebarActive;renderSidebar();fitDock();activePanel=auxiliaryPanels.includes(layout.active)?layout.active:'properties';
  for(const [name,p] of Object.entries(layout.floating))undock(name,p.x,p.y,p.width,p.height);for(const group of layout.floatingGroups){const target=floating.get(group.panels[0]);for(const name of group.panels.slice(1))mergeFloating(floating.get(name),target);activateFloating(target,group.active);}showPanel('swatches');showPanel(activePanel);setCollapsed(layout.collapsed||floating.has(activePanel));for(const group of layout.floatingGroups)activateFloating(floating.get(group.panels[0]),group.active);sidebarActive=layout.sidebarActive;renderSidebar();restoreDetails(layout.details);
 }finally{applying=false;}store();}
 function restoreDetails(details){for(const [name,states] of Object.entries(details||{})){const element=entries.get(name)?.element;if(element)element.querySelectorAll('details').forEach((d,i)=>{if(typeof states[i]==='boolean')d.open=states[i];});}}
 try{apply(saved);}catch{apply({});}
 function reset(){apply({active:'properties'});}
 function show(name){if(['swatches',...auxiliaryPanels].includes(name))showPanel(name);else if(floating.has(name)){const box=floating.get(name);box.hidden=false;activateFloating(box,name);raise(box);store();}else if(name==='brush'&&sidebarGroup)showSidebar(name);else entries.get(name)?.element.scrollIntoView({block:'nearest'});}
 return{reset,undock,dock:dockPanel,show,capture,apply,restoreDetails:()=>restoreDetails(saved.details)};
}
