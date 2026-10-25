import {migrateProjectDTO} from '../persistence/project-dto.mjs';
import {validateProject} from '../persistence/project-schema.mjs';
import {materializeAssets} from '../persistence/container-format.mjs';
export const DESKTOP_PROTOCOL_VERSION=1;
export const desktopMethods=Object.freeze(['recentSource','openProject','saveProject','colorProfile','pickScreenColor','cancelScreenColor','aiRun','aiCancel','fonts','exportWorkspace','importImages','releaseImportedImage','exportArtboards','exportImage','exportPsd','windowAction','copyImage','pasteImage','setDirty','commitDocument','rendererReady','close','beginPNGExport','writePNGExport','commitPNGExport','abortPNGExport','beginPNGExportBatch','endPNGExportBatch','createRasterStore','beginRasterPage','writeRasterPage','commitRasterPage','releaseRasterPage','rasterStoreStats','beginProjectSave','beginProjectAsset','writeProjectAsset','finishProjectAsset','commitProjectSave','abortProjectSave','releaseProjectSource','projectStoreStats','listRecoveries','openRecovery','discardRecovery','releaseRecoveryClaim','forgetCheckpoint']);
const cancellable=new Set(['openProject','saveProject','pickScreenColor','exportWorkspace','importImages','exportArtboards','exportImage','exportPsd','beginPNGExport','beginPNGExportBatch']);
export function createDesktopPort(bridge){
 let closed=false,serial=0;const pending=new Map(),subscriptions=new Set();
 const failure=(operationId,code,message)=>({ok:false,status:'error',error:message,code,operationId,retryable:false});
 async function releaseOpened(value){
  if(!value)return;
  await Promise.allSettled([
   value.storage&&Promise.resolve().then(()=>bridge.releaseProjectSource?.(value.storage.id)),
   value.recoveryId&&Promise.resolve().then(()=>bridge.releaseRecoveryClaim?.({id:value.recoveryId,claim:value.recoveryClaim}))
  ]);
 }
 async function invoke(method,args=[],{signal,timeoutMs=0}={}){
  const operationId=++serial;
  if(closed)return failure(operationId,'HOST_CLOSED','桌面连接已关闭。');
  if(!desktopMethods.includes(method)||typeof bridge[method]!=='function')return failure(operationId,'UNSUPPORTED','当前宿主不支持此操作。');
  if(signal?.aborted)return {ok:true,value:null,status:'cancelled',operationId};
  return new Promise(resolve=>{
   let timer;const abort=()=>finish({ok:true,value:null,status:'cancelled',operationId});
   function finish(result){if(!pending.delete(operationId))return;clearTimeout(timer);signal?.removeEventListener('abort',abort);resolve(result);}
   pending.set(operationId,()=>finish(failure(operationId,'HOST_CLOSED','桌面连接已关闭。')));signal?.addEventListener('abort',abort,{once:true});
   if(timeoutMs>0)timer=setTimeout(()=>finish(failure(operationId,'HOST_TIMEOUT','桌面请求超时。')),timeoutMs);
   Promise.resolve().then(()=>{if(!pending.has(operationId))return;if(method==='saveProject')validateProject(args[0]);if(method==='commitProjectSave')validateProject(args[0]?.project);return bridge[method](...args);}).then(async result=>{
    const opens=['openProject','recentSource','openRecovery'].includes(method);
    if(!pending.has(operationId)){if(opens)await releaseOpened(result?.value);return;}
    const response=result&&typeof result.ok==='boolean'?{...result}:{ok:true,value:result};
    if(!response.ok){finish({...failure(operationId,response.code||'HOST_ERROR',response.error||'桌面操作失败。'),...response,status:'error',operationId});return;}
    if(opens&&response.value){const opened=response.value;try{response.value={...opened};for(const key of ['project','preview'])if(response.value[key])response.value[key]=materializeAssets(migrateProjectDTO(response.value[key],{allowPixels:true}),response.value.storage);}catch(error){await releaseOpened(opened);throw error;}}
    finish({...response,status:cancellable.has(method)&&response.value==null?'cancelled':'success',operationId});
   }).catch(()=>finish(failure(operationId,'HOST_ERROR','桌面操作失败，请重试。')));
  });
 }
 function subscribe(method,callback){if(closed||typeof bridge[method]!=='function')return()=>{};let active=true;const stop=bridge[method](value=>{if(!closed&&active)callback(value);});const unsubscribe=()=>{if(!active)return;active=false;stop?.();subscriptions.delete(unsubscribe);};subscriptions.add(unsubscribe);return unsubscribe;}
 const port={protocolVersion:DESKTOP_PROTOCOL_VERSION,capabilities:Object.freeze(Object.fromEntries(desktopMethods.map(name=>[name,typeof bridge[name]==='function']))),invoke,onCommand:fn=>subscribe('onCommand',fn),onAiProgress:fn=>subscribe('onAiProgress',fn),dispose(){if(closed)return;closed=true;for(const stop of subscriptions)stop();for(const stop of [...pending.values()])stop();},get pendingCount(){return pending.size;}};
 for(const method of desktopMethods)port[method]=(...args)=>invoke(method,args);
 // Optional reverse automation channel; renderer edits still own their transactions.
 port.onAutomation=fn=>subscribe('onAutomation',fn);
 port.automationReply=value=>bridge.automationReply?.(value);
 if(bridge.testConfigure)port.testConfigure=(...args)=>bridge.testConfigure(...args);
 return port;
}
