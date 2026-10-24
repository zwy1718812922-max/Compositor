import {canvas,renderInto,maskPixels} from './editor.js';
import {ancestors,descendants,isVisible} from './layer-tree.js';
import {prepareFilters} from './filter-renderer.js';
import {memoryBudget} from './memory-budget.mjs';
import {toHex} from './color-values.mjs';

function samplingCache(owner){
 const entries=new Map();let bytes=0;
 function remove(id){const entry=entries.get(id);if(!entry)return;entries.delete(id);bytes-=entry.surface.width*entry.surface.height*4;memoryBudget.delete(entry);queueMicrotask(()=>{entry.surface.width=entry.surface.height=1;});}
 return{get(id){const entry=entries.get(id);if(entry){entries.delete(id);entries.set(id,entry);memoryBudget.touch(entry);}return entry;},put(id,entry){remove(id);const size=entry.surface.width*entry.surface.height*4;if(size>Math.min(64*1024*1024,memoryBudget.limit))return;entries.set(id,entry);bytes+=size;memoryBudget.set(entry,size,()=>remove(id),owner,'sampling');while(bytes>64*1024*1024&&entries.size>1)remove(entries.keys().next().value);},clear(){for(const id of entries.keys())remove(id);}};
}

function sampleResult(pixels,region,x,y,size,project,approximate=false){
 const half=Math.floor(size/2),rect={x:Math.max(0,x-half),y:Math.max(0,y-half)};rect.width=Math.min(project.width,x+half+1)-rect.x;rect.height=Math.min(project.height,y+half+1)-rect.y;
 const sums=[0,0,0];let alpha=0;for(let py=rect.y;py<rect.y+rect.height;py++)for(let px=rect.x;px<rect.x+rect.width;px++){const i=((py-region.y)*region.width+px-region.x)*4,a=pixels.data[i+3];alpha+=a;for(let c=0;c<3;c++)sums[c]+=pixels.data[i+c]*a;}
 const rgba=[...sums.map(n=>alpha?Math.round(n/alpha):0),Math.round(alpha/(rect.width*rect.height))];return{hex:alpha?toHex(rgba.slice(0,3)):null,rgba,point:{x,y},rect,region,pixels,approximate,reason:alpha?'':'透明区域，未取色'};
}

export function createColorSampler(){
 const contexts=new WeakMap(),metrics={cacheHits:0,patchRenders:0,previewReads:0};let displayWindow=null;
 function clearPatches(store){store.version++;for(const entry of store.patches.values())memoryBudget.delete(entry);store.patches.clear();}
 function invalidate(project){const stores=contexts.get(project);if(stores)for(const store of stores.values())clearPatches(store);displayWindow=null;}
 function release(project){const stores=contexts.get(project);if(stores)for(const store of stores.values()){clearPatches(store);store.cache.clear();}contexts.delete(project);displayWindow=null;}
 function preview(project,point,display,{size=1}={}){
  const x=Math.floor(point.x),y=Math.floor(point.y);if(x<0||y<0||x>=project.width||y>=project.height)return{reason:'画布外，未取色'};if(!display?.width||!display?.height)return null;
  const ox=Number(display.dataset.originX||0),oy=Number(display.dataset.originY||0),sx=display.width/Number(display.dataset.worldWidth||project.width),sy=display.height/Number(display.dataset.worldHeight||project.height),radius=Math.max(Math.floor(size/2),5),region={x:Math.max(0,x-radius),y:Math.max(0,y-radius)};region.width=Math.min(project.width,x+radius+1)-region.x;region.height=Math.min(project.height,y+radius+1)-region.y;
  const clampX=n=>Math.max(0,Math.min(display.width-1,Math.floor((n-ox+.5)*sx))),clampY=n=>Math.max(0,Math.min(display.height-1,Math.floor((n-oy+.5)*sy))),left=clampX(region.x),top=clampY(region.y),right=clampX(region.x+region.width-1)+1,bottom=clampY(region.y+region.height-1)+1,key=[display.dataset.renderSerial,display.width,display.height,ox,oy,sx,sy].join(':');
  if(!displayWindow||displayWindow.display!==display||displayWindow.key!==key||left<displayWindow.x||top<displayWindow.y||right>displayWindow.right||bottom>displayWindow.bottom){const px=Math.max(0,left-64),py=Math.max(0,top-64),r=Math.min(display.width,right+64),b=Math.min(display.height,bottom+64);displayWindow={display,key,x:px,y:py,right:r,bottom:b,pixels:display.getContext('2d').getImageData(px,py,r-px,b-py)};metrics.previewReads++;}
  const window=displayWindow,pixels=new ImageData(region.width,region.height);for(let py=0;py<region.height;py++)for(let px=0;px<region.width;px++){const a=((clampY(region.y+py)-window.y)*window.pixels.width+clampX(region.x+px)-window.x)*4,b=(py*region.width+px)*4;for(let c=0;c<4;c++)pixels.data[b+c]=window.pixels.data[a+c];}
  return sampleResult(pixels,region,x,y,size,project,true);
 }
 async function sample(project,layer,point,{size=1,scope='visible',mask=false,valid=()=>true}={}){
  const x=Math.floor(point.x),y=Math.floor(point.y);if(x<0||y<0||x>=project.width||y>=project.height)return{reason:'画布外，未取色'};
  if(scope!=='visible'&&(!layer||!isVisible(project,layer)))return{reason:'当前图层不可见，未取色'};
  if(scope==='current'&&layer.type==='adjustment')return{reason:'调整图层没有独立颜色，请使用合并可见图层'};
  const half=Math.floor(size/2),radius=Math.max(half,5),region={x:Math.max(0,x-radius),y:Math.max(0,y-radius)};region.width=Math.min(project.width,x+radius+1)-region.x;region.height=Math.min(project.height,y+radius+1)-region.y;
  let stores=contexts.get(project);if(!stores){stores=new Map();contexts.set(project,stores);}const mode=scope+':'+(scope==='current'&&mask?'mask':'image');let store=stores.get(mode);const identity=scope==='visible'?'visible':layer.id;if(!store||store.identity!==identity){if(store){clearPatches(store);store.cache.clear();}store={identity,version:0,cache:samplingCache(project),target:canvas(1,1),patches:new Map()};stores.set(mode,store);}
  const tx=Math.floor(x/128)*128,ty=Math.floor(y/128)*128,patchKey=tx+':'+ty,version=store.version;let patch=store.patches.get(patchKey);
  if(patch){metrics.cacheHits++;memoryBudget.touch(patch);store.patches.delete(patchKey);store.patches.set(patchKey,patch);}
  else{
  const area={x:Math.max(0,tx-32),y:Math.max(0,ty-32)};area.width=Math.min(project.width,tx+160)-area.x;area.height=Math.min(project.height,ty+160)-area.y;
  let layers=project.layers;
  if(scope!=='visible'){
   const included=new Set((scope==='below'?layers.slice(0,layers.indexOf(layer)+1):[layer,...(layer.type==='group'?descendants(project,layer.id):[])]).map(l=>l.id));for(const parent of ancestors(project,layer))included.add(parent.id);
   layers=layers.filter(l=>included.has(l.id));if(scope==='current')layers=layers.map(l=>l===layer||ancestors(project,layer).includes(l)?{...l,clipping:false}:l);
  }
  const source={...project,layers,_owner:project,_backend:'canvas2d',_renderCache:store.cache,_renderRegion:area,_sampleRegion:true},target=store.target;
  if(target.width!==area.width)target.width=area.width;if(target.height!==area.height)target.height=area.height;target._originX=area.x;target._originY=area.y;
  if(scope==='current'&&mask&&layer.mask){const data=maskPixels(project,layer.mask,area),ctx=target.getContext('2d'),image=ctx.createImageData(target.width,target.height);for(let i=0;i<image.data.length;i+=4){const gray=data[i+3];image.data[i]=image.data[i+1]=image.data[i+2]=gray;image.data[i+3]=255;}ctx.putImageData(image,0,0);}
  else{if(!await prepareFilters({...source,layers:project.layers},area,valid)||!valid())return null;renderInto(target,source,undefined,true);}
  if(!valid()||version!==store.version)return null;metrics.patchRenders++;patch={area,pixels:target.getContext('2d',{willReadFrequently:true}).getImageData(0,0,area.width,area.height)};store.patches.set(patchKey,patch);memoryBudget.set(patch,patch.pixels.data.byteLength,()=>store.patches.delete(patchKey),project,'sampling-pixels');while(store.patches.size>6){const key=store.patches.keys().next().value;memoryBudget.delete(store.patches.get(key));store.patches.delete(key);}
  }
  if(!valid())return null;const pixels=new ImageData(region.width,region.height);for(let row=0;row<region.height;row++){const start=((region.y+row-patch.area.y)*patch.area.width+region.x-patch.area.x)*4;pixels.data.set(patch.pixels.data.subarray(start,start+region.width*4),row*region.width*4);}return sampleResult(pixels,region,x,y,size,project);
 }
 return{sample,preview,invalidate,release,stats:()=>({...metrics})};
}
