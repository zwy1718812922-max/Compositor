import {exportName} from '../src/export-name.mjs';
import { Buffer } from 'buffer';
import { validateProject } from '../project.cjs';
import { setImageResolution } from '../image-metadata.cjs';
import { readPsdBytes } from './psd-input.mjs';
import {createRequestChannel} from '../src/platform/request-channel.mjs';
globalThis.Buffer=Buffer;
let serial=0,worker;const psdRequests=new Map(),listeners=new Set(),aiListeners=new Set(),automationListeners=new Set();
const channel=createRequestChannel(message=>chrome.webview.postMessage(message));
const invoke=(method,payload)=>channel.invoke(method,payload);
function subscribe(collection,callback){const listener=value=>callback(value);collection.add(listener);return()=>collection.delete(listener);}
function receive({data}){if(data.automationRequest){automationListeners.forEach(fn=>fn(data.automationRequest));return;}if(data.aiProgress){aiListeners.forEach(fn=>fn(data.aiProgress));return;}if(data.command){listeners.forEach(fn=>fn(data.command));return;}channel.receive(data);}
chrome.webview.addEventListener('message',receive);
window.addEventListener('pagehide',()=>{channel.dispose();chrome.webview.removeEventListener('message',receive);listeners.clear();aiListeners.clear();automationListeners.clear();for(const request of psdRequests.values())request.reject(new Error('桌面连接已关闭。'));psdRequests.clear();worker?.terminate();worker=null;},{once:true});
function psd(action,payload){if(!worker){worker=new Worker('/native/psd-browser-worker.js',{type:'module'});worker.onmessage=({data})=>{const r=psdRequests.get(data.id);if(!r)return;psdRequests.delete(data.id);data.error?r.reject(new Error(data.error)):r.resolve(data.value);};worker.onerror=()=>{for(const r of psdRequests.values())r.reject(new Error('PSD 处理进程已结束。'));psdRequests.clear();worker.terminate();worker=null;};}return new Promise((resolve,reject)=>{const id=++serial;psdRequests.set(id,{resolve,reject});worker.postMessage({id,action,payload},['read','preview'].includes(action)?[payload.bytes.buffer]:[]);});}
window.desktop={
  createRasterStore:()=>invoke('raster:create'),beginRasterPage:p=>invoke('raster:begin',p),writeRasterPage:p=>invoke('raster:write',p),commitRasterPage:p=>invoke('raster:commit',p),releaseRasterPage:p=>invoke('raster:release',p),rasterStoreStats:()=>invoke('raster:stats'),
  beginPNGExport:payload=>invoke('png:begin',payload),writePNGExport:payload=>invoke('png:write',payload),commitPNGExport:payload=>invoke('png:commit',payload),abortPNGExport:payload=>invoke('png:abort',payload),beginPNGExportBatch:()=>invoke('png:batchBegin'),endPNGExportBatch:payload=>invoke('png:batchEnd',payload),
  onAutomation:fn=>subscribe(automationListeners,fn),automationReply:payload=>invoke('automation:reply',payload),
  async recentSource(payload){const response=await invoke('recent:source',payload);if(!response.ok||response.value?.source!=='psd')return response;try{const opened=response.value,bytes=await readPsdBytes(opened,{request:invoke,fetchFile:url=>fetch(url),decodeBase64:data=>Buffer.from(data,'base64')});let profile;if(new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength).getUint16(24)===4){const r=await invoke('color:profile','system');if(r.ok)profile=r.value;}return{ok:true,value:{...await psd('preview',{bytes,profile}),stamp:opened.stamp}};}catch(error){return{ok:false,error:error.message};}},
  async openProject(file){const response=await invoke('project:open',file);if(!response.ok||!response.value)return response;try{const opened=response.value;if(opened.source==='psd'){const bytes=await readPsdBytes(opened,{request:invoke,fetchFile:url=>fetch(url),decodeBase64:data=>Buffer.from(data,'base64')});if(bytes.length<26)throw new Error('PSD 文件不完整，无法读取文件头。');let profile;if(new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength).getUint16(24)===4){const r=await invoke('color:profile','system');if(r.ok)profile=r.value;}const imported=await psd('read',{bytes,profile});return{ok:true,value:{...imported,name:opened.name,path:opened.path}};}validateProject(opened.project);return response;}catch(error){return{ok:false,error:error.message};}},
  async saveProject(project,saveAs){try{validateProject(project);return await invoke('project:save',{project,saveAs});}catch(error){return{ok:false,error:error.message};}},
  aiRun:payload=>invoke('ai:run',payload),aiCancel:()=>invoke('ai:cancel'),onAiProgress:fn=>subscribe(aiListeners,fn),
  fonts:()=>invoke('fonts:list'),
  colorProfile:kind=>invoke('color:profile',kind),
  pickScreenColor:id=>invoke('screen:pickColor',id),
  cancelScreenColor:id=>invoke('screen:cancelColor',id),
  exportWorkspace:text=>invoke('workspace:export',text),
  importImages:()=>invoke('image:import'),
  beginProjectSave:p=>invoke('project:begin',p),beginProjectAsset:p=>invoke('project:assetBegin',p),writeProjectAsset:p=>invoke('project:assetWrite',p),finishProjectAsset:p=>invoke('project:assetEnd',p),commitProjectSave:p=>invoke('project:commit',p),abortProjectSave:p=>invoke('project:abort',p),releaseProjectSource:p=>invoke('project:sourceRelease',p),projectStoreStats:p=>invoke('project:stats',p),listRecoveries:p=>invoke('recovery:list',p),openRecovery:p=>invoke('recovery:open',p),discardRecovery:p=>invoke('recovery:discard',p),releaseRecoveryClaim:p=>invoke('recovery:release',p),forgetCheckpoint:p=>invoke('recovery:forget',p),

  releaseImportedImage:token=>invoke('project:release',token),
  async exportArtboards(items,format,resolution){try{if(!['png','jpeg'].includes(format)||!Array.isArray(items)||!items.length)throw new Error('画板导出数据无效。');const encoded=items.map(item=>({name:exportName(item.name),data:setImageResolution(Buffer.from(item.data.split(',')[1],'base64'),format,resolution).toString('base64')}));return await invoke('artboards:export',{items:encoded,format});}catch(error){return {ok:false,error:error.message};}},
  async exportImage(data,format,resolution){try{const bytes=setImageResolution(Buffer.from(data.split(',')[1],'base64'),format,resolution);return await invoke('image:export',{data:bytes.toString('base64'),format});}catch(error){return{ok:false,error:error.message};}},
  async exportPsd(payload){try{const selected=await invoke('psd:select');if(!selected.ok||!selected.value)return selected;const bytes=await psd('write',payload);return await invoke('psd:write',{path:selected.value,data:Buffer.from(bytes).toString('base64')});}catch(error){return{ok:false,error:error.message};}},
  windowAction:action=>invoke('window:action',action),copyImage:data=>invoke('image:copy',data),pasteImage:()=>invoke('image:paste'),setDirty:dirty=>invoke('document:dirty',dirty),commitDocument:kind=>invoke('document:commit',kind),close:()=>invoke('document:close'),rendererReady:()=>invoke('renderer:ready'),onCommand:callback=>subscribe(listeners,callback)
};
if(window.__COMPOSITOR_TEST_HOST__)window.desktop.testConfigure=payload=>invoke('test:configure',payload);
document.addEventListener('pointerdown',event=>{if(event.button===0&&event.target.closest('.topbar')&&!event.target.closest('button,nav,input'))invoke('window:drag');});
document.addEventListener('keydown',event=>{
  if(event.defaultPrevented||event.isComposing)return;
  if(event.ctrlKey){const input=event.target.matches('input,textarea,select');if(input&&['a','c','x','v','z','y'].includes(event.key.toLowerCase())&&!event.shiftKey)return;
    const key=(event.shiftKey?'shift+':'')+(event.altKey?'alt+':'')+event.key.toLowerCase(),commands={n:'new',w:'closeDocument',r:'toggleRulers',';':'toggleGuides',o:'open',i:'import',s:'save','shift+s':'saveAs','shift+e':'export',z:'undo','shift+z':'redo',y:'redo',j:'duplicate',g:'group','shift+g':'ungroup','alt+g':'clipping',t:'freeTransform',e:'mergeDown','shift+m':'mergeVisible',a:'selectAll',d:'deselect','0':'fit','1':'actual','shift+c':'copyMerged','shift+v':'pasteImage','shift+n':'addLayer',k:'preferences'};
    if(commands[key]){event.preventDefault();listeners.forEach(fn=>fn(commands[key]));}
  }else if(event.key==='F5'){event.preventDefault();if(event.shiftKey)listeners.forEach(fn=>fn('fillSelection'));}
},true);
