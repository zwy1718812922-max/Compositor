import {gradientEditor} from './gradient-editor.js';
import {fillGradient,setFillGradient,readGradientDefaults,rememberGradientDefaults} from './gradient-model.mjs';
import {applyDefaults,applyMaskDefaults} from './property-defaults.js';
import { baseLayer, canvas, decodeImage, invalidatePixels } from './editor.js';
import { canonicalize, isLocked } from './layer-tree.js';
import { fillNames, adjustments, defaults } from './fill-model.mjs';
import { lastColor } from './colors.js';
import {curveEditor} from './curve-editor.js';
import {parseCube} from './filter-color.mjs';
export function setupFillEditor(state) {
 const dialog=document.createElement('dialog');dialog.id='fill-dialog';dialog.className='editor-dialog';dialog.setAttribute('aria-label','填充和调整图层');
 dialog.innerHTML='<form><h2 id="fill-title"></h2><div id="fill-fields"></div><p class="dialog-note">实时预览 · 左右拖动数字或参数名称可调节</p><footer><button type="button" id="fill-cancel">取消</button><button type="submit" class="primary">确定</button></footer></form>';document.body.append(dialog);let session,popup,gradientWidget;
 function closePopup(){popup?.remove();popup=null;}
 function menu() {
  closePopup();popup=document.createElement('div');popup.className='app-menu fill-menu';popup.setAttribute('role','menu');const anchor=document.getElementById('create-fill').getBoundingClientRect();
  for(const [kind,label] of [...Object.entries(fillNames),['separator',''],...Object.entries(adjustments).map(([k,v])=>[k,v[0]])]) {
   if(kind==='separator'){popup.append(document.createElement('hr'));continue;}
   const b=document.createElement('button');b.setAttribute('role','menuitem');b.textContent=label+'…';b.dataset.fill=kind;b.onclick=()=>{closePopup();open(kind);};popup.append(b);
  }
  document.body.append(popup);popup.style.left=Math.max(5,anchor.right-185)+'px';popup.style.bottom=(innerHeight-anchor.top+4)+'px';popup.style.maxHeight=(innerHeight-80)+'px';popup.style.overflowY='auto';popup.querySelector('button').focus();
 }
 function open(kindOrLayer) {
  const project=state.project(),existing=typeof kindOrLayer==='object'?kindOrLayer:null;if(existing&&isLocked(project,existing)){state.toast('请先解锁图层。');return;}
  const kind=existing?(existing.fill?.kind||existing.adjustment.kind):kindOrLayer,isFill=Object.hasOwn(fillNames,kind);
  const before=state.snapshot(),activeId=project.activeId;
  let layer=existing;
  if(!layer){state.capacity();layer={...baseLayer((fillNames[kind]||adjustments[kind][0])+' 1',isFill?'fill':'adjustment'),parentId:state.active().type==='group'?state.active().id:state.active().parentId||null};
   if(isFill)Object.assign(layer,{width:project.width,height:project.height,fill:{kind,color:lastColor(),color2:'#ffffff',angle:0,scale:100,pattern:'checker'}});
   else layer.adjustment={kind,values:{...defaults(kind),color:kind==='gradientMap'?'#000000':'#ec8d32',color2:'#ffffff',range:'neutrals'}};
   applyDefaults(layer);if(isFill)layer.fill.color=lastColor();
   if(kind==='gradient'){const saved=readGradientDefaults(localStorage,lastColor(),document.getElementById('gradient-color').value),start={x:saved.gradient.type==='radial'?project.width/2:0,y:project.height/2};layer.fill=setFillGradient({...layer.fill,alpha:1},{...saved.gradient,start,end:{x:project.width,y:project.height/2}});layer.opacity=saved.opacity;}
   const selection=state.selection();if(selection){state.capacity(project.width,project.height);const bitmap=canvas(project.width,project.height),ctx=bitmap.getContext('2d');ctx.fillStyle='black';ctx.fillRect(0,0,bitmap.width,bitmap.height);ctx.fillStyle='white';if(selection.canvas)ctx.drawImage(selection.canvas,selection.x,selection.y);else ctx.fillRect(selection.x,selection.y,selection.width,selection.height);layer.mask={canvas:bitmap,x:0,y:0,scale:1,rotation:0,enabled:true,linked:true,defaultColor:0,density:1,feather:0};applyMaskDefaults(layer.mask);}
   const index=project.layers.indexOf(state.active());project.layers.splice(index+1,0,layer);canonicalize(project);
  }
  session={layer,existing,before,activeId,original:existing?structuredClone(isFill?layer.fill:layer.adjustment):null,pattern:layer._pattern,committed:false};project.activeId=layer.id;
  const fields=dialog.querySelector('#fill-fields');fields.replaceChildren();dialog.querySelector('#fill-title').textContent=fillNames[kind]||adjustments[kind][0];const values=isFill?layer.fill:layer.adjustment.values;
  if(kind==='curves'&&!values.points)values.points={rgb:Array.from({length:17},(_,i)=>{const input=Math.round(i/16*255),x=input/255,output=Math.max(0,Math.min(255,255*(x+(values.amount||0)/100*(3*x*x-2*x*x*x-x))));return[input,output];})};
  const field=(key,label,type,min,max,step)=>{if(kind==='curves'&&key==='amount')return;const l=document.createElement('label');l.textContent=label;const input=document.createElement('input');input.id='fill-'+key;input.type=type;input.value=values[key];if(min!==undefined){input.min=min;input.max=max;input.step=step;}l.append(input);fields.append(l);input.oninput=()=>{if(!input.checkValidity())return;values[key]=type==='number'?Number(input.value):input.value;if(isFill&&type==='color')values.alpha=1;delete layer._fill;state.render();};};
  if(isFill&&kind==='gradient'){gradientWidget=gradientEditor(fields,fillGradient(layer),g=>{layer.fill=setFillGradient(layer.fill,g);delete layer._fill;state.render();});}
  else if(isFill){field('color','颜色','color');if(kind!=='solid')field('color2','背景 / 终点颜色','color');if(kind==='gradient')field('angle','角度（°）','number',-36000,36000,1);
   if(kind==='pattern'){field('scale','缩放（%）','number',1,1000,1);const select=document.createElement('select');select.id='fill-pattern';for(const [v,t] of [['checker','棋盘'],['dots','圆点'],['stripes','条纹'],...(layer._pattern?[['image','自定义图案']]:[])])select.add(new Option(t,v));select.value=values.pattern;select.onchange=()=>{values.pattern=select.value;delete layer._fill;state.render();};fields.append(select);const b=document.createElement('button');b.type='button';b.textContent='导入自定义图案…';b.onclick=async()=>{const owner=session;try{const r=await state.api.importImages();if(session!==owner)return;if(!r.ok)throw new Error(r.error);if(!r.value?.length)return;const image=await decodeImage(r.value[0].data);if(session!==owner)return;const ratio=Math.min(1,512/Math.max(image.width,image.height)),tile=canvas(Math.max(1,Math.round(image.width*ratio)),Math.max(1,Math.round(image.height*ratio)));tile.getContext('2d').drawImage(image,0,0,tile.width,tile.height);state.capacity(tile.width,tile.height,0);layer._pattern=tile;values.data=tile.toDataURL('image/png');values.pattern='image';if(![...select.options].some(o=>o.value==='image'))select.add(new Option('自定义图案','image'));select.value='image';delete layer._fill;state.render();}catch(e){state.toast(e.message);}};fields.append(b);}
  }else{for(const [key,label,,min,max,step] of adjustments[kind][1])field(key,label,'number',min,max,step);if(['photo','gradientMap'].includes(kind))field('color','颜色','color');if(kind==='gradientMap')field('color2','终点颜色','color');if(kind==='selective'){const s=document.createElement('select');s.id='fill-range';for(const [v,t] of [['reds','红色'],['neutrals','中性色'],['blacks','黑色'],['whites','白色']])s.add(new Option(t,v));s.value=values.range;s.onchange=()=>{values.range=s.value;state.render();};fields.prepend(s);}}
  if(kind==='curves'){const holder=document.createElement('div');fields.append(holder);curveEditor(holder,()=>values.points||{rgb:[[0,0],[255,255]]},points=>{values.points=points;state.render();});}
  if(kind==='lookup'){const input=document.createElement('input');input.type='file';input.accept='.cube';input.hidden=true;const button=document.createElement('button');button.type='button';button.textContent=values.lut?.name||'导入 .cube LUT…';button.onclick=()=>input.click();input.onchange=async()=>{const owner=session;try{if(!input.files[0])return;const lut=parseCube(await input.files[0].text(),input.files[0].name);if(session!==owner)return;values.lut=lut;button.textContent=values.lut.name;state.render();}catch(error){state.toast(error.message);}finally{input.value='';}};fields.append(button,input);}
  const current=session;current.edit=state.beginDeferred({before,forceChanged:!existing,read:()=>JSON.stringify({fill:layer.fill,adjustment:layer.adjustment}),valid:()=>state.project()===project&&project.layers.includes(layer)&&!isLocked(project,layer),restore:()=>{if(existing){if(layer.fill)layer.fill=current.original;else layer.adjustment=current.original;layer._pattern=current.pattern;delete layer._fill;}else project.layers=project.layers.filter(l=>l!==layer);project.activeId=activeId;}});
  state.refresh();dialog.showModal();state.render();
 }
 dialog.querySelector('form').onsubmit=e=>{e.preventDefault();if(!session)return;const s=session;session=null;gradientWidget?.destroy();gradientWidget=null;try{const result=s.edit.finish(false,()=>state.changed('已保存可编辑填充 / 调整图层'));if(result.changed&&s.layer.fill?.kind==='gradient')rememberGradientDefaults(localStorage,fillGradient(s.layer),s.layer.opacity);}catch(error){state.toast(error.message);}dialog.close();state.render();state.refresh();};
 function restore(){gradientWidget?.destroy();gradientWidget=null;if(!session)return;const s=session;session=null;try{s.edit.finish(true);}catch(error){state.toast(error.message);}state.render();state.refresh();}
 dialog.querySelector('#fill-cancel').onclick=()=>{restore();dialog.close();};dialog.addEventListener('cancel',restore);dialog.addEventListener('close',()=>{if(!dialog.open)restore();});
 document.addEventListener('pointerdown',e=>{if(popup&&!e.target.closest('.fill-menu,#create-fill'))closePopup();});document.addEventListener('keydown',e=>{if(e.key==='Escape')closePopup();});return {menu,open};
}
