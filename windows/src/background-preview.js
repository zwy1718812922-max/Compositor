import {pixelRevision} from './editor.js';
import {memoryBudget} from './memory-budget.mjs';
import {createManagedJobs} from './managed-jobs.js';
import {isPagedCanvas,rasterBitmap} from './raster-canvas.js';
export function setupBackgroundPreview(){
 let worker,project,documentId=0,serial=0,assetSerial=0,epoch=0,known=new WeakMap(),available=new Set(),activeJob,retainedBytes=0;const pending=new Map(),resource={},jobKeys=new WeakMap(),documentIds=new WeakMap();let documentSerial=0;
 const scheduler=createManagedJobs('render');
 function jobKey(p,kind='preview'){let keys=jobKeys.get(p);if(!keys){keys=new Map();jobKeys.set(p,keys);}if(!keys.has(kind))keys.set(kind,{p,kind});return keys.get(kind);}
 function reset(){epoch++;worker?.terminate();worker=null;project=null;known=new WeakMap();available.clear();retainedBytes=0;memoryBudget.delete(resource);for(const request of pending.values())request.resolve(null);pending.clear();}
 function start(){if(worker)return;worker=new Worker(new URL('./preview-worker.js',import.meta.url),{type:'module'});worker.onmessage=({data})=>{const request=pending.get(data.id);pending.delete(data.id);if(!request){data.bitmap?.close();return;}data.error?request.reject(new Error(data.error)):request.resolve(data);};worker.onerror=event=>{event.preventDefault();const failed=[...pending.values()];pending.clear();reset();for(const request of failed)request.reject(new Error(event.message||'后台执行器意外退出。'));};}
 async function request(p,view,valid){
  if(p.layers.some(l=>isPagedCanvas(l.canvas)||isPagedCanvas(l.mask?.canvas))){
   if(!valid())return null;
   if(view.kind==='export'){const {exportPNG}=await import('./tiled-export.js');return exportPNG(p,{...view,valid});}
   if(view.kind!=='raster'){const {canvas}=await import('./editor.js'),{renderPreview,releasePreview,preparePreviewFilters}=await import('./render-preview.js'),target=canvas(1,1);try{if(!await preparePreviewFilters(p,view,valid))return null;const region=renderPreview(target,p,undefined,view.proof??true,view);return {region,bitmap:await createImageBitmap(target),backend:target.dataset.backend,execution:'main-region'};}finally{releasePreview(p,target);target.width=target.height=1;}}
  }
  if(!valid())return null;start();if(project!==p){project=p;documentId++;known=new WeakMap();available.clear();}
  const current=epoch,assets=[],updates=[],prepared=new Map();let outputPort;
  async function bitmapId(source){if(!valid()||current!==epoch)throw cancelled;if(!source)return undefined;if(prepared.has(source))return prepared.get(source);const revision=pixelRevision(source),old=known.get(source);if(old?.revision===revision&&available.has(old.id)){prepared.set(source,old.id);return old.id;}const id=old?.id||++assetSerial,bitmap=await rasterBitmap(source);assets.push({id,bitmap});if(!valid()||current!==epoch)throw cancelled;updates.push({source,id,revision});prepared.set(source,id);return id;}
  function metadata(item){const copy={};for(const [key,value] of Object.entries(item))if(key!=='canvas'&&key!=='mask'&&key!=='data'&&!(value instanceof Path2D)&&(!key.startsWith('_')||key==='_bounds'))copy[key]=structuredClone(value);return copy;}
  try{
   const layers=[];for(const layer of view.kind==='raster'?[]:p.layers){const copy=metadata(layer);copy.bitmapId=await bitmapId(layer.canvas);copy.patternId=await bitmapId(layer._pattern);if(layer.mask)copy.mask={...metadata(layer.mask),bitmapId:await bitmapId(layer.mask.canvas)};layers.push(copy);}
   if(!valid()||current!==epoch)throw cancelled;
   let raster;if(view.kind==='raster')raster={layer:metadata(view.layer),settings:view.settings,sourceId:await bitmapId(view.source),selection:view.selection?{...metadata(view.selection),bitmapId:await bitmapId(view.selection.canvas)}:null};
   if(!valid()||current!==epoch)throw cancelled;
   const sourceBytes=[...prepared.keys()].reduce((n,a)=>n+a.width*a.height*4,0),cacheLimit=Math.max(0,memoryBudget.limit-(memoryBudget.stats().bytes-retainedBytes)-sourceBytes),{sink,progress,...safeView}=view,wireView=raster?{}:safeView;
   const id=++serial,result=new Promise((resolve,reject)=>pending.set(id,{resolve,reject}));let transfer=assets.map(asset=>asset.bitmap),exportPort;
   if(sink){const channel=new MessageChannel();outputPort=channel.port1;exportPort=channel.port2;let sequence=0;outputPort.onmessage=async({data})=>{if(data.type==='progress'){if(valid())progress?.(data.value);return;}try{if(data.sequence!==sequence||!valid())throw new Error('导出已取消');await sink.write(new Uint8Array(data.bytes));sequence++;outputPort.postMessage({sequence:data.sequence});}catch(error){try{outputPort.postMessage({sequence:data.sequence,error:error.message});}catch{}}};transfer.push(exportPort);}
   if(activeJob)activeJob.requestId=id;worker.postMessage({id,documentId,cacheLimit,project:{width:p.width,height:p.height,colorSpace:p.colorSpace,colorMode:p.colorMode,colorProfile:p.colorProfile,layers},view:wireView,raster,assets,exportPort},transfer);updates.forEach(({source,id,revision})=>known.set(source,{id,revision}));available=new Set(prepared.values());const output=await result;if(!output||output.cancelled)return null;retainedBytes=output.retainedBytes||0;memoryBudget.set(resource,retainedBytes,reset,p,'worker');if(!valid()){output.bitmap?.close();return null;}return output;
  }catch(error){assets.forEach(asset=>asset.bitmap.close());if(current!==epoch&&valid()&&!view.sink)return retry;if(error===cancelled||current!==epoch)return null;reset();throw error;}finally{outputPort?.close();}
 }
 const cancelled=Symbol('cancelled'),retry=Symbol('retry');
 function render(p,view,valid=()=>true){const kind=view.kind||'preview',revision=p._revision,versions=(kind==='raster'?[view.source]:p.layers.flatMap(l=>[l.canvas,l.mask?.canvas])).filter(Boolean).map(source=>({source,revision:pixelRevision(source),width:source.width,height:source.height}));if(!documentIds.has(p))documentIds.set(p,++documentSerial);return scheduler.submit({owner:p,documentId:documentIds.get(p),revision:revision??view.revision??0,kind,key:jobKey(p,kind),latest:kind!=='export',priority:view.priority??(memoryBudget.isActive(p)?2:1),estimatedBytes:view.estimatedBytes??Math.min(8*1024*1024,p.width*p.height*4),valid:()=>valid()&&p._revision===revision&&versions.every(v=>pixelRevision(v.source)===v.revision&&v.source.width===v.width&&v.source.height===v.height),discard:value=>value?.bitmap?.close(),async run(context){activeJob=context;context.onCancel(()=>{if(context.requestId)worker?.postMessage({cancel:context.requestId});});try{let result=await request(p,view,context.valid);if(result===retry&&context.valid()&&kind!=='export')result=await request(p,view,context.valid);if(result===retry)throw new Error('后台任务执行器已重建，请重试。');return result;}finally{activeJob=null;}}});}
 function cancel(p,kind){scheduler.cancel(p,kind);}
 function release(p){cancel(p);if(project===p)reset();}
 function clear(){scheduler.clear();reset();}
 const adjust=(p,layer,source,selection,settings,valid)=>render(p,{kind:'raster',priority:3,layer,source,selection,settings},valid);
 return{render,adjust,exportPNG:(p,options={},valid)=>render(p,{...options,kind:'export',priority:1},valid),cancel,clear,release,tasks:()=>scheduler.snapshot(),taskStats:()=>scheduler.stats()};
}
