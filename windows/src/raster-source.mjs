// Pixel pages are immutable after publication; forks share pages until a write.
import {createPixelPage,retainPixelPage,releasePixelPage,pixelPageData,pixelPageResidentBytes,pixelPageResource,canSharePixelPage} from './pixel-page.mjs';
export const RASTER_TILE_SIZE=512;
const live=new WeakSet();
const pageResources=new WeakMap();
const uniformPages=new Map();
const coreFinalizer=typeof FinalizationRegistry==='undefined'?null:new FinalizationRegistry(record=>{for(const page of record.pages.values())releasePixelPage(page);record.pages.clear();});
function sharedPage(data){let key;if(data.byteLength%4===0&&data.byteOffset%4===0){const words=new Uint32Array(data.buffer,data.byteOffset,data.byteLength/4),value=words[0];if(words.every(v=>v===value))key=data.length+':'+value;}const old=key&&uniformPages.get(key)?.deref();if(old){if(canSharePixelPage(old))return old;uniformPages.delete(key);}const page=createPixelPage(data);if(key){uniformPages.set(key,new WeakRef(page));if(uniformPages.size>256)uniformPages.delete(uniformPages.keys().next().value);}return page;}
export function pixelResource(page){if(!ArrayBuffer.isView(page))return pixelPageResource(page);let resource=pageResources.get(page);if(!resource){resource=Object.freeze({bytes:page.byteLength});pageResources.set(page,resource);}return resource;}
function integer(value,min,max){if(!Number.isSafeInteger(value)||value<min||value>max)throw new Error('Raster coordinate out of range');return value;}
function size(width,height){integer(width,1,16384);integer(height,1,16384);}
function rect(r){if(!r||!Number.isSafeInteger(r.x)||!Number.isSafeInteger(r.y))throw new Error('Invalid raster region');size(r.width,r.height);return r;}
function intersection(a,b){const x=Math.max(a.x,b.x),y=Math.max(a.y,b.y);return {x,y,width:Math.max(0,Math.min(a.x+a.width,b.x+b.width)-x),height:Math.max(0,Math.min(a.y+a.height,b.y+b.height)-y)};}
export function isRasterSource(value){return live.has(value);}
export function registerRasterFacade(source){if(!source||typeof source.readRegion!=='function'||typeof source.tiles!=='function')throw new Error('Invalid raster facade');live.add(source);return source;}
export function createTileRasterSource(width,height,{tileSize=RASTER_TILE_SIZE,maxBytes=512*1024*1024,onBytes=()=>{},allocate=n=>new Uint8ClampedArray(n),_pages,_revision=0}={}){
 size(width,height);integer(tileSize,16,1024);integer(maxBytes,0,Number.MAX_SAFE_INTEGER);const pages=_pages?new Map(_pages):new Map();for(const page of pages.values())retainPixelPage(page);const record={pages};let revision=_revision,closed=false;
 function valid(){if(closed)throw new Error('Raster source is released');}
 function box(tx,ty){return{x:tx*tileSize,y:ty*tileSize,width:Math.min(tileSize,width-tx*tileSize),height:Math.min(tileSize,height-ty*tileSize)};}
 function key(tx,ty){return ty*Math.ceil(width/tileSize)+tx;}
 function selected(r){const area=intersection(rect(r),{x:0,y:0,width,height}),result=[];if(area.width&&area.height)for(let ty=Math.floor(area.y/tileSize);ty<Math.ceil((area.y+area.height)/tileSize);ty++)for(let tx=Math.floor(area.x/tileSize);tx<Math.ceil((area.x+area.width)/tileSize);tx++)result.push({tx,ty,key:key(tx,ty),box:box(tx,ty)});return result;}
 function bytes(map=pages){return [...new Set(map.values())].reduce((n,p)=>n+pixelPageResidentBytes(p),0);}
 function logicalBytes(map=pages){return [...new Set(map.values())].reduce((n,p)=>n+p.length,0);}
 const source={width,height,tileSize,kind:'tiles',get revision(){return revision;},get closed(){return closed;},
  readRegion(r,{halo=0}={}){valid();integer(halo,0,4096);r=rect(r);const region={x:r.x-halo,y:r.y-halo,width:r.width+2*halo,height:r.height+2*halo};size(region.width,region.height);const output=allocate(region.width*region.height*4);if(output.length!==region.width*region.height*4)throw new Error('Invalid raster allocation');for(const tile of selected(region)){const handle=pages.get(tile.key);if(!handle)continue;const page=pixelPageData(handle),area=intersection(region,tile.box);for(let y=0;y<area.height;y++){const from=((area.y+y-tile.box.y)*tile.box.width+area.x-tile.box.x)*4,to=((area.y+y-region.y)*region.width+area.x-region.x)*4;output.set(page.subarray(from,from+area.width*4),to);}}return {...region,data:output,revision};},
  writeRegion(r,data,{expectedRevision=revision}={}){valid();r=rect(r);if(expectedRevision!==revision)throw Object.assign(new Error('Raster revision changed'),{code:'STALE_REVISION'});if(!(data instanceof Uint8ClampedArray||data instanceof Uint8Array)||data.length!==r.width*r.height*4)throw new Error('Invalid raster pixels');const next=new Map(pages);let changed=false;
   for(const tile of selected(r)){const prior=pages.get(tile.key),previous=prior?pixelPageData(prior):null,page=allocate(tile.box.width*tile.box.height*4);if(page.length!==tile.box.width*tile.box.height*4)throw new Error('Invalid raster allocation');if(previous)page.set(previous);const area=intersection(r,tile.box);for(let y=0;y<area.height;y++){const from=((area.y+y-r.y)*r.width+area.x-r.x)*4,to=((area.y+y-tile.box.y)*tile.box.width+area.x-tile.box.x)*4;page.set(data.subarray(from,from+area.width*4),to);}if(previous?page.every((v,n)=>v===previous[n]):page.every(v=>v===0))continue;changed=true;if(page.some(v=>v!==0))next.set(tile.key,sharedPage(page));else next.delete(tile.key);}
   if(!changed)return false;if(logicalBytes(next)>maxBytes)throw Object.assign(new Error('Raster page budget exceeded'),{code:'RESOURCE_LIMIT'});const nextBytes=bytes(next);onBytes(nextBytes);for(const [key,page] of next)if(pages.get(key)!==page)retainPixelPage(page);for(const [key,page] of pages)if(next.get(key)!==page)releasePixelPage(page);pages.clear();for(const pair of next)pages.set(...pair);revision++;return true;
  },
  fork({onBytes=()=>{}}={}){valid();return createTileRasterSource(width,height,{tileSize,maxBytes,onBytes,allocate,_pages:pages,_revision:revision});},
  tiles(r={x:0,y:0,width,height}){valid();return selected(r).map(t=>({...t.box,revision,empty:!pages.has(t.key)}));},
  // A snapshot exposes read-only region access, never mutable page arrays.
  snapshot(){return source.fork();},
  stats(){return {width,height,tileSize,revision,tiles:pages.size,bytes:bytes(),logicalBytes:logicalBytes(),closed};},
  resources(){valid();return [...pages.values()].map(pixelResource);},
  dispose(){if(closed)return;closed=true;coreFinalizer?.unregister(record);for(const page of pages.values())releasePixelPage(page);pages.clear();onBytes(0);}
 };live.add(source);coreFinalizer?.register(source,record,record);return source;
}

export function createCanvasRasterSource(canvas,{revision=()=>0,invalidate=()=>{}}={}){
 if(!canvas||!Number.isInteger(canvas.width)||typeof canvas.getContext!=='function')throw new Error('Canvas source required');let closed=false;
 function valid(){if(closed)throw new Error('Raster source is released');}
 const source={kind:'canvas',get width(){return canvas.width;},get height(){return canvas.height;},get revision(){return revision();},readRegion(r,{halo=0}={}){valid();r=rect(r);integer(halo,0,4096);const area={x:r.x-halo,y:r.y-halo,width:r.width+2*halo,height:r.height+2*halo};size(area.width,area.height);return {...area,data:canvas.getContext('2d').getImageData(area.x,area.y,area.width,area.height).data,revision:revision()};},writeRegion(r,data,{expectedRevision=revision()}={}){valid();r=rect(r);if(expectedRevision!==revision())throw Object.assign(new Error('Raster revision changed'),{code:'STALE_REVISION'});if(data.length!==r.width*r.height*4)throw new Error('Invalid raster pixels');canvas.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(data),r.width,r.height),r.x,r.y);invalidate(r);return true;},snapshot(options={}){valid();const target=createTileRasterSource(canvas.width,canvas.height,options);try{for(const tile of target.tiles())target.writeRegion(tile,source.readRegion(tile).data);return target;}catch(error){target.dispose();throw error;}},dispose(){closed=true;}};live.add(source);return source;
}
