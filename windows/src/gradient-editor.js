import {canvasGradient,gradientPreset,gradientAngle,gradientLength,rotateGradient,sampleGradient,validateGradient,MAX_GRADIENT_STOPS} from './gradient-model.mjs';
let serial=0;
export function gradientEditor(container,value,change){
 const id='gradient-node-'+(++serial),root=document.createElement('div');root.className='gradient-editor';
 root.innerHTML='<div class="gradient-editor-tools"><select data-type aria-label="渐变类型"><option value="linear">线性</option><option value="radial">径向</option><option value="angle">角度</option><option value="reflected">对称</option><option value="diamond">菱形</option></select><select data-preset aria-label="渐变预设"><option value="">常用预设…</option><option value="foreground-background">前景色到背景色</option><option value="foreground-transparent">前景色到透明</option><option value="black-white">黑白</option></select><button type="button" data-reverse>反向</button></div><div class="gradient-ramp" title="点击添加颜色节点，拖动节点调整位置"><canvas width="480" height="28"></canvas><div class="gradient-markers"></div></div><div class="gradient-node-fields"><label>颜色 <input type="color" data-color></label><label>位置 <input type="number" data-position min="0" max="100" step="0.1"> %</label><label>不透明度 <input type="number" data-opacity min="0" max="100" step="0.1"> %</label><button type="button" data-delete>删除节点</button></div><div class="gradient-geometry-fields"><label>角度 <input type="number" data-angle min="-36000" max="36000" step="0.1"> °</label><label>长度 / 半径 <input type="number" data-length min="0.1" max="100000" step="0.1"> px</label></div><small class="gradient-editor-hint">点击色带加点，拖动调位置；颜色与透明度按节点设置。</small>';
 container.append(root);const $=key=>root.querySelector('[data-'+key+']'),ramp=root.querySelector('.gradient-ramp'),markers=root.querySelector('.gradient-markers'),preview=root.querySelector('canvas'),abort=new AbortController();$('color').id=id;
 let g=structuredClone(value),selected=0,drag=null,frame=null,queued=null;if(g.reverse){g.stops=g.stops.map(s=>({...s,position:1-s.position})).reverse();g.reverse=false;}
 function update(){
  $('type').value=g.type;const stop=g.stops[selected];$('color').value=stop.color;$('position').value=Math.round(stop.position*1000)/10;$('opacity').value=Math.round(stop.opacity*1000)/10;$('delete').disabled=g.stops.length<=2;
  root.querySelector('.gradient-geometry-fields').hidden=!g.start;if(g.start){$('angle').value=Math.round(gradientAngle(g)*10)/10;$('length').value=Math.round(gradientLength(g)*10)/10;}
  while(markers.children.length<g.stops.length){const node=document.createElement('button');node.type='button';node.className='gradient-stop';markers.append(node);}
  while(markers.children.length>g.stops.length)markers.lastElementChild.remove();
  [...markers.children].forEach((node,i)=>{const s=g.stops[i];node.dataset.index=i;node.style.left=s.position*100+'%';node.style.setProperty('--stop-color',s.color);node.style.setProperty('--stop-opacity',s.opacity);node.classList.toggle('selected',i===selected);node.setAttribute('aria-label','颜色节点 '+(i+1));node.setAttribute('aria-pressed',String(i===selected));node.onclick=event=>{if(event.detail===0){selected=i;update();}};node.title=s.color.toUpperCase()+' · '+Math.round(s.position*1000)/10+'%';});
  const ctx=preview.getContext('2d');ctx.clearRect(0,0,preview.width,preview.height);ctx.fillStyle=canvasGradient(ctx,{...g,type:'linear',start:{x:0,y:0},end:{x:preview.width,y:0}});ctx.fillRect(0,0,preview.width,preview.height);
 }
 function emit(){try{validateGradient(g,!!g.start);if(change(structuredClone(g))===false)return false;update();return true;}catch(error){root.querySelector('.gradient-editor-hint').textContent=error.message;return false;}}
 function position(event){const r=ramp.getBoundingClientRect();return Math.max(0,Math.min(1,(event.clientX-r.x)/r.width));}
 function move(event){if(!drag)return;const stop=drag.stop;stop.position=position(event);g.stops.sort((a,b)=>a.position-b.position);selected=g.stops.indexOf(stop);emit();}
 ramp.addEventListener('pointerdown',event=>{
  if(event.button!==0)return;event.preventDefault();const marker=event.target.closest('.gradient-stop');
  if(marker)selected=Number(marker.dataset.index);else{if(g.stops.length>=MAX_GRADIENT_STOPS)return;const p=position(event),rgba=sampleGradient(g.stops,p),stop={position:p,color:'#'+rgba.slice(0,3).map(v=>Math.round(v).toString(16).padStart(2,'0')).join(''),opacity:rgba[3]};g.stops.push(stop);g.stops.sort((a,b)=>a.position-b.position);selected=g.stops.indexOf(stop);emit();}
  drag={stop:g.stops[selected],before:structuredClone(g)};ramp.setPointerCapture(event.pointerId);update();
 },{signal:abort.signal});
 ramp.addEventListener('pointermove',event=>{if(!drag)return;queued=event;if(frame===null)frame=requestAnimationFrame(()=>{frame=null;const next=queued;queued=null;if(next)move(next);});},{signal:abort.signal});
 const finish=event=>{if(!drag)return;cancelAnimationFrame(frame);frame=null;if(event.type==='pointercancel'){g=drag.before;selected=Math.min(selected,g.stops.length-1);emit();}else if(queued)move(queued);queued=null;drag=null;if(ramp.hasPointerCapture(event.pointerId))ramp.releasePointerCapture(event.pointerId);};
 ramp.addEventListener('pointerup',finish,{signal:abort.signal});ramp.addEventListener('pointercancel',finish,{signal:abort.signal});
 $('color').oninput=()=>{g.stops[selected].color=$('color').value;emit();};
 $('position').oninput=()=>{if($('position').value===''||!$('position').checkValidity())return;const stop=g.stops[selected];stop.position=Number($('position').value)/100;g.stops.sort((a,b)=>a.position-b.position);selected=g.stops.indexOf(stop);emit();};
 $('opacity').oninput=()=>{if($('opacity').value===''||!$('opacity').checkValidity())return;g.stops[selected].opacity=Number($('opacity').value)/100;emit();};
 $('type').onchange=()=>{g.type=$('type').value;emit();};$('delete').onclick=()=>{if(g.stops.length<=2)return;g.stops.splice(selected,1);selected=Math.min(selected,g.stops.length-1);emit();};
 $('reverse').onclick=()=>{g.stops=g.stops.map(s=>({...s,position:1-s.position})).reverse();selected=g.stops.length-1-selected;emit();};
 $('preset').onchange=()=>{if(!$('preset').value)return;g.stops=gradientPreset($('preset').value,document.getElementById('color')?.value,document.getElementById('gradient-color')?.value,g.type).stops;selected=0;$('preset').value='';emit();};
 for(const key of ['angle','length'])$(key).oninput=()=>{if($(key).value===''||!$(key).checkValidity())return;const old=g;g=rotateGradient(g,key==='angle'?Number($('angle').value):gradientAngle(g),key==='length'?Number($('length').value):gradientLength(g));if(!emit()){g=old;update();}};
 update();return{get value(){return structuredClone(g);},set(value){g=structuredClone(value);selected=Math.min(selected,g.stops.length-1);update();},destroy(){abort.abort();cancelAnimationFrame(frame);root.remove();}};
}
