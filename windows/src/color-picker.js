import {screenColorAvailable,pickScreenColor} from './screen-color.js';
import {fromHex,toHex,rgbToHsv,hsvToRgb,rgbToLab,labToRgb,rgbToCmyk,cmykToRgb,clamp} from './color-values.mjs';
import {initColorProfile,colorProfile} from './color-engine.mjs';
import {createEditTransaction} from './app/edit-transaction.mjs';

export function setupColorPicker(state) {
  const dialog=document.createElement('dialog');dialog.id='color-dialog';dialog.setAttribute('aria-label','拾色器');
  dialog.innerHTML='<form><h1>拾色器</h1><div class="picker-layout"><div class="picker-map"><div id="picker-square"><i></i></div><div id="picker-hue"><i></i></div><button type="button" id="picker-eyedropper">画布取色</button><button type="button" id="picker-screen-eyedropper" title="从整个屏幕取色，包含其他软件；Esc 取消。读取屏幕单像素，不使用画布采样设置。" hidden>全屏取色</button><small id="picker-profile"></small></div><div class="picker-values"><span>新的</span><button type="button" id="picker-new" aria-label="新颜色"></button><button type="button" id="picker-current" aria-label="恢复当前颜色"></button><span>当前</span><div id="picker-fields"></div><label class="hex-field"># <input id="picker-hex" maxlength="7" spellcheck="false" aria-label="十六进制颜色"></label></div><div class="picker-actions"><button type="submit" class="primary">确定</button><button type="button" id="picker-cancel">取消</button><button type="button" id="picker-reset">复位</button><button type="button" id="picker-add">添加到色板</button><button type="button" id="picker-library">颜色库</button><div id="picker-palette" hidden></div></div></div></form>';
  document.body.append(dialog);const $=id=>document.getElementById(id),fields=$('picker-fields'),definitions={h:[0,360,'H','°'],s:[0,100,'S','%'],v:[0,100,'B','%'],r:[0,255,'R',''],g:[0,255,'G',''],b:[0,255,'B',''],l:[0,100,'L',''],a:[-128,127,'a',''],labB:[-128,127,'b',''],c:[0,100,'C','%'],m:[0,100,'M','%'],y:[0,100,'Y','%'],k:[0,100,'K','%']};
  for(const [name,[min,max,label,unit]] of Object.entries(definitions)){const el=document.createElement('label');el.innerHTML=label+': <input type="number" min="'+min+'" max="'+max+'" step="1" id="picker-'+name+'" aria-label="颜色 '+name+'"> '+unit;fields.append(el);}
  let target,original,rgb=[255,255,255],hsv=[0,0,100],profile,transaction,valueTransaction,frame,mode=null,session=0,screenController=null,closing=false;const paletteKey='compositor.userSwatches.v1';let palette=[];
  try{palette=JSON.parse(localStorage.getItem(paletteKey))||[];palette=palette.filter(c=>/^#[\da-f]{6}$/i.test(c)).slice(0,100);}catch{}
  function drawPalette(){const box=$('picker-palette');box.replaceChildren();for(const color of ['#ffffff','#000000','#ff0000','#00ff00','#0000ff',...palette]){const b=document.createElement('button');b.type='button';b.className='swatch';b.style.background=color;b.title=color;b.onclick=()=>set(fromHex(color));box.append(b);}}
  function update(source){
    const hex=toHex(rgb);$('picker-new').style.background=hex;$('picker-current').style.background=original;$('picker-square').style.backgroundColor=toHex(hsvToRgb([hsv[0],100,100]));
    const marker=$('picker-square').firstElementChild;marker.style.left=hsv[1]+'%';marker.style.top=(100-hsv[2])+'%';$('picker-hue').firstElementChild.style.top=hsv[0]/360*100+'%';
    const lab=rgbToLab(rgb),cmyk=rgbToCmyk(rgb,profile),values=[...hsv,...rgb,...lab,...cmyk];Object.keys(definitions).forEach((key,i)=>{if(source!==key)$('picker-'+key).value=Math.round(values[i]);});if(source!=='hex')$('picker-hex').value=hex.slice(1);
    cancelAnimationFrame(frame);frame=requestAnimationFrame(()=>{if(!target||!dialog.open||target.value.toLowerCase()===hex.toLowerCase())return;valueTransaction.preview(value=>value.value=hex);target.dispatchEvent(new Event('input',{bubbles:true}));target.dispatchEvent(new Event('change',{bubbles:true}));});
  }
  function set(color,source){rgb=color.map(v=>clamp(v,0,255));const next=rgbToHsv(rgb);hsv=[next[1]===0?hsv[0]:next[0],next[1],next[2]];update(source);}
  async function open(input){
    if(target||closing||input.disabled)return;target=input;dialog.dataset.colorTarget=input.id;original=input.value;rgb=fromHex(original);hsv=rgbToHsv(rgb);transaction=state.begin?.(input);const token=++session;valueTransaction=createEditTransaction({read:()=>({value:input.value}),write:value=>input.value=value.value,valid:()=>target===input&&session===token});profile=colorProfile(state.project()?.colorProfile?.data);$('picker-palette').hidden=true;drawPalette();dialog.returnValue='cancel';dialog.querySelector('h1').textContent='拾色器（'+(input.getAttribute('aria-label')||'颜色')+'）';update();dialog.showModal();$('picker-hex').focus();$('picker-hex').select();
    if(!profile)try{const data=await state.api.colorProfile('system');if(data.ok&&data.value){const loaded=await initColorProfile(data.value);if(token===session&&target){profile=loaded;update();}}}catch{}
    if(token===session)$('picker-profile').textContent=profile?'CMYK：'+profile.name:'通用 CMYK';
  }
  async function close(commit){
    if(!target||closing)return;closing=true;screenController?.abort();screenController=null;cancelAnimationFrame(frame);
    const input=target,previous=input.value,currentTransaction=transaction;
    try{
      if(commit){const hex=toHex(rgb);valueTransaction.preview(value=>value.value=hex);valueTransaction.commit(()=>input.value=hex);}else valueTransaction.cancel();
      target=null;session++;if(input.value!==previous){input.dispatchEvent(new Event('input',{bubbles:true}));input.dispatchEvent(new Event('change',{bubbles:true}));}
      dialog.close();delete dialog.dataset.colorTarget;await state.end?.(!commit,currentTransaction);
    }catch(error){state.toast?.(error.message);}finally{transaction=null;valueTransaction=null;closing=false;input.focus();}
  }
  for(const name of Object.keys(definitions))$('picker-'+name).addEventListener('input',()=>{const value=Number($('picker-'+name).value);if(!Number.isFinite(value))return;const vals=names=>names.map(k=>Number($('picker-'+k).value));if(['h','s','v'].includes(name)){hsv=vals(['h','s','v']);rgb=hsvToRgb(hsv);update(name);}else if(['r','g','b'].includes(name))set(vals(['r','g','b']),name);else if(['l','a','labB'].includes(name))set(labToRgb(vals(['l','a','labB'])),name);else set(cmykToRgb(vals(['c','m','y','k']),profile),name);});
  $('picker-hex').oninput=()=>{const hex=$('picker-hex').value.replace('#','');if(/^[\da-f]{6}$/i.test(hex))set(fromHex(hex),'hex');};
  for(const id of ['picker-square','picker-hue']){const el=$(id);const move=e=>{const r=el.getBoundingClientRect(),x=clamp((e.clientX-r.left)/r.width),y=clamp((e.clientY-r.top)/r.height);if(id==='picker-hue')hsv[0]=y*359.999;else{hsv[1]=x*100;hsv[2]=(1-y)*100;}rgb=hsvToRgb(hsv);update();};el.onpointerdown=e=>{e.preventDefault();mode=id;el.setPointerCapture(e.pointerId);move(e);};el.onpointermove=e=>{if(mode===id)move(e);};el.onpointerup=el.onpointercancel=()=>mode=null;}
  dialog.querySelector('form').onsubmit=e=>{e.preventDefault();close(true);};$('picker-cancel').onclick=()=>close(false);dialog.oncancel=e=>{e.preventDefault();close(false);};$('picker-reset').onclick=$('picker-current').onclick=()=>set(fromHex(original));
  $('picker-add').onclick=()=>{const color=toHex(rgb);palette=[color,...palette.filter(c=>c!==color)].slice(0,100);localStorage.setItem(paletteKey,JSON.stringify(palette));drawPalette();state.addSwatch?.(color);$('picker-palette').hidden=false;};$('picker-library').onclick=()=>{$('picker-palette').hidden=!$('picker-palette').hidden;};
  $('picker-eyedropper').onclick=()=>{if(!target||!state.sample)return;cancelAnimationFrame(frame);const token=session;dialog.close();state.sample(color=>{if(token!==session||!target)return;dialog.showModal();if(color)set(fromHex(color));else update();$('picker-hex').focus();});};
  $('picker-screen-eyedropper').hidden=!screenColorAvailable();$('picker-screen-eyedropper').onclick=async()=>{if(!target||screenController)return;cancelAnimationFrame(frame);const token=session,controller=new AbortController();screenController=controller;$('picker-screen-eyedropper').disabled=true;try{const result=await pickScreenColor({signal:controller.signal});if(token===session&&target)set(fromHex(result.sRGBHex));}catch(error){if(token===session&&error.name!=='AbortError')state.toast?.('屏幕取色失败：'+error.message);}finally{if(screenController===controller)screenController=null;$('picker-screen-eyedropper').disabled=false;if(token===session&&target)$('picker-hex').focus();}};
  document.addEventListener('click',e=>{if(e.target.matches('input[type=color]')){e.preventDefault();e.stopImmediatePropagation();open(e.target);}},true);
  return {open};
}
