import {canvas,deserialize} from './editor.js';
import {renderPreview,releasePreview} from './render-preview.js';
import {memoryBudget} from './memory-budget.mjs';
import {initColorProfile} from './color-engine.mjs';
import {getPreferences} from './preferences-store.mjs';
import {createDocumentSessions} from './app/document-sessions.mjs';
import {disposeUnownedRasterPixels} from './raster-canvas.js';
const key='compositor.recentProjects.v1',previewVersion=2;
export function setupWorkspace(state){
 const sessions=createDocumentSessions(state),documents=sessions.documents;let home=false,recents=[];
 try{recents=JSON.parse(localStorage.getItem(key))||[];recents=recents.filter(r=>typeof r.path==='string'&&typeof r.name==='string').slice(0,20);}catch{}
 const tabs=document.getElementById('document-tabs'),activeTab=document.getElementById('active-document-tab'),screen=document.getElementById('home-screen');
 const capture=()=>sessions.capture();
 function render(){
  const current=sessions.current;
  tabs.querySelectorAll('.inactive-document-tab').forEach(e=>e.remove());activeTab.hidden=!current||home;
  for(const doc of documents){if(doc.id===current&&!home){tabs.append(activeTab);continue;}const tab=document.createElement('div');tab.className='inactive-document-tab';tab.setAttribute('role','tab');tab.dataset.documentId=doc.id;tab.setAttribute('aria-selected','false');const name=document.createElement('button');name.textContent=(doc.dirty?'● ':'')+doc.name;name.title=doc.sourcePath||doc.path||doc.name;name.onclick=()=>activate(doc.id);const close=document.createElement('button');close.textContent='×';close.setAttribute('aria-label','关闭 '+doc.name);close.onclick=()=>state.close(doc.id);tab.append(name,close);tabs.append(tab);}
  activeTab.dataset.documentId=current||'';activeTab.setAttribute('role','tab');activeTab.setAttribute('aria-selected','true');
 }
 function add(){sessions.add();home=false;screen.hidden=true;document.body.classList.remove('home-visible');render();}
 function activate(id,force=false){if(!force&&!state.canSwitch())return false;const doc=sessions.activate(id);if(!doc)return false;home=false;screen.hidden=true;document.body.classList.remove('home-visible');state.restore(doc);render();return true;}
 function showHome(){capture();home=true;screen.hidden=false;document.body.classList.add('home-visible');drawRecents();render();refreshRecents();}
 function remove(){const result=sessions.remove();if(!result)return;if(result.next){state.restore(result.next);home=false;screen.hidden=true;document.body.classList.remove('home-visible');}else{state.empty();showHome();}render();}
 function drawRecents(){const list=document.getElementById('recent-projects');list.replaceChildren();document.getElementById('recent-empty').hidden=recents.length>0;for(const item of recents.slice(0,getPreferences().recentLimit)){const card=document.createElement('button');card.className='recent-project';card.title=item.path;const image=document.createElement('img');image.alt='';if(/^data:image\/(jpeg|png|webp);base64,/.test(item.preview||''))image.src=item.preview;else image.hidden=true;const title=document.createElement('strong');title.textContent=item.name;const detail=document.createElement('span');detail.textContent=(item.width&&item.height?item.width+' × '+item.height+' · ':'')+new Date(item.modified).toLocaleString('zh-CN');const path=document.createElement('small');path.textContent=item.path;card.append(image,title,detail,path);card.onclick=()=>state.open(item.path);const wrapper=document.createElement('article'),forget=document.createElement('button');forget.className='forget-recent';forget.textContent='×';forget.title='从最近项目中移除（保留原文件）';forget.onclick=()=>{recents=recents.filter(r=>r.path!==item.path);persist();drawRecents();};wrapper.append(card,forget);list.append(wrapper);}}
 function persist(){try{localStorage.setItem(key,JSON.stringify(recents));}catch{}}
 async function remember(path){if(!path)return;const doc=state.capture(),modified=Date.now();let preview;try{preview=await state.thumbnail(doc.project);}catch{}if(!preview)return;recents=[{path,name:doc.name,width:doc.project.width,height:doc.project.height,preview,modified,previewVersion},...recents.filter(r=>r.path.toLowerCase()!==path.toLowerCase())].sort((a,b)=>b.modified-a.modified).slice(0,20);persist();if(home)drawRecents();}
 let refreshing=false;
 async function refreshRecents(){if(refreshing||!state.api?.recentSource)return;refreshing=true;try{for(const item of recents.slice(0,getPreferences().recentLimit)){if(!home||!state.canSwitch())break;let openedStorage;try{const r=await state.api.recentSource({path:item.path,stamp:item.previewVersion===previewVersion?item.stamp:null});if(!r.ok||!r.value)continue;const source=r.value;openedStorage=source.storage;if(!source.pixels&&!source.project)continue;const thumb=canvas(240,150),ctx=thumb.getContext('2d');ctx.fillStyle='#282828';ctx.fillRect(0,0,240,150);let bitmap,width,height;
   if(source.pixels){width=source.width;height=source.height;bitmap=await createImageBitmap(new ImageData(new Uint8ClampedArray(source.pixels.data),width,height));}
   else{const p=await deserialize(source.project);try{if(p.colorMode==='CMYK')await initColorProfile(p.colorProfile.data,p);width=p.width;height=p.height;bitmap=canvas(1,1);bitmap.style={};bitmap.dataset={};renderPreview(bitmap,p,undefined,true,{scale:Math.min(240/width,150/height)});}finally{releasePreview(p);memoryBudget.release(p);disposeUnownedRasterPixels(p);}}
   const ratio=Math.min(240/width,150/height);ctx.imageSmoothingQuality='high';ctx.drawImage(bitmap,(240-width*ratio)/2,(150-height*ratio)/2,width*ratio,height*ratio);bitmap.close?.();if(!recents.includes(item)||!home)continue;Object.assign(item,{preview:thumb.toDataURL('image/png'),previewVersion,stamp:source.stamp,width,height});persist();drawRecents();
  }catch{ /* Keep missing files in recents without interrupting startup. */ }finally{if(openedStorage)state.api.releaseProjectSource?.(openedStorage.id);}await new Promise(r=>setTimeout(r,0));}}finally{refreshing=false;}}
 document.getElementById('show-home').onclick=()=>{if(state.canSwitch())showHome();};
 document.getElementById('home-back').onclick=()=>{if(sessions.current)activate(sessions.current);};
 return{add,capture,activate,remove,showHome,remember,render,drawRecents,documents,beginNew(){sessions.beginNew();home=false;screen.hidden=true;document.body.classList.remove('home-visible');},current:()=>sessions.current,isHome:()=>home,findPath:path=>sessions.findPath(path),hasDirty:()=>sessions.hasDirty()};
}
