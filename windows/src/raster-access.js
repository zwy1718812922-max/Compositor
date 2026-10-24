import {createCanvasRasterSource,isRasterSource} from './raster-source.mjs';
import {memoryBudget} from './memory-budget.mjs';
const adapters=new WeakMap(),views=new WeakMap();
export function releaseRasterView(source){const entry=views.get(source);if(!entry)return;views.delete(source);memoryBudget.delete(entry);entry.canvas.width=entry.canvas.height=1;}
function rasterView(source){const old=views.get(source);if(old?.revision===source.revision){memoryBudget.touch(old);return old.canvas;}releaseRasterView(source);const bytes=source.width*source.height*4;if(bytes>Math.min(384*1024*1024,memoryBudget.limit))return null;const lease=memoryBudget.reserve(bytes,{owner:source,kind:'raster-view'});if(!lease)return null;const bitmap=typeof document==='undefined'?new OffscreenCanvas(source.width,source.height):document.createElement('canvas');bitmap.width=source.width;bitmap.height=source.height;let published=false;
 try{const ctx=bitmap.getContext('2d');for(const tile of source.tiles())if(!tile.empty)ctx.putImageData(new ImageData(source.readRegion(tile).data,tile.width,tile.height),tile.x,tile.y);const entry={canvas:bitmap,revision:source.revision};views.set(source,entry);lease.release();memoryBudget.set(entry,bytes,()=>releaseRasterView(source),source,'raster-view');published=views.get(source)===entry;return published?bitmap:null;}finally{lease.release();if(!published)bitmap.width=bitmap.height=1;}}
export function rasterSource(source){if(isRasterSource(source))return source;let adapter=adapters.get(source);if(!adapter){adapter=createCanvasRasterSource(source);adapters.set(source,adapter);}return adapter;}
export function readRaster(source,region,options){return rasterSource(source).readRegion(region,options);}
// Reads preserve the source coordinate grid; callers own resampling and halo.
export function drawRaster(ctx,source,...args){
 if(!isRasterSource(source)){ctx.drawImage(source,...args);return;}
 if(isRasterSource(ctx.canvas)&&ctx.canvas.kind==='paged-canvas'){ctx.drawImage(source,...args);return;}
 if(ctx._rasterExactSource){const lease=memoryBudget.reserve(source.width*source.height*4,{kind:'legacy-filter-source'});if(!lease)throw new Error('当前资源不足以执行精确的旧式 Canvas 滤镜。');const c=typeof document==='undefined'?new OffscreenCanvas(source.width,source.height):document.createElement('canvas');c.width=source.width;c.height=source.height;try{const painter=c.getContext('2d');for(const tile of source.tiles())if(!tile.empty)painter.putImageData(new ImageData(source.readRegion(tile).data,tile.width,tile.height),tile.x,tile.y);ctx.drawImage(c,...args);}finally{c.width=c.height=1;lease.release();}return;}
 let sx=0,sy=0,sw=source.width,sh=source.height,dx=0,dy=0,dw=sw,dh=sh;
 if(args.length===2)[dx,dy]=args;else if(args.length===4)[dx,dy,dw,dh]=args;else if(args.length===8)[sx,sy,sw,sh,dx,dy,dw,dh]=args;else throw new Error('Invalid raster draw arguments');
 if(sw<=0||sh<=0||dw<=0||dh<=0)return;
 // Large overview reads can reuse an evictable exact Canvas projection. This
 // preserves legacy sampling without making the projection authoritative.
 if(source.kind==='paged-canvas'&&source.width*source.height>4*1024*1024){const m=ctx.getTransform(),scale=Math.min(Math.hypot(m.a,m.b)*dw/sw,Math.hypot(m.c,m.d)*dh/sh);if(scale<1){const projection=rasterView(source);if(projection){ctx.drawImage(projection,...args);return;}}}
 const matrix=ctx.getTransform(),inverse=matrix.inverse(),points=[[0,0],[ctx.canvas.width,0],[0,ctx.canvas.height],[ctx.canvas.width,ctx.canvas.height]].map(([x,y])=>inverse.transformPoint({x,y}));
 const scale=Math.min(Math.hypot(matrix.a,matrix.b)*dw/sw,Math.hypot(matrix.c,matrix.d)*dh/sh),factor=1,blur=/blur\(([\d.]+)px\)/.exec(ctx.filter),halo=Math.ceil((blur?Number(blur[1])*3:0)/Math.max(.000001,scale))+2;
 const left=Math.max(0,sx,Math.floor((sx+(Math.min(...points.map(p=>p.x))-dx)*sw/dw-halo)/factor)*factor),top=Math.max(0,sy,Math.floor((sy+(Math.min(...points.map(p=>p.y))-dy)*sh/dh-halo)/factor)*factor),right=Math.min(source.width,sx+sw,Math.ceil((sx+(Math.max(...points.map(p=>p.x))-dx)*sw/dw+halo)/factor)*factor),bottom=Math.min(source.height,sy+sh,Math.ceil((sy+(Math.max(...points.map(p=>p.y))-dy)*sh/dh+halo)/factor)*factor);
 if(right<=left||bottom<=top){if(['copy','destination-in','source-in','source-out','destination-atop'].includes(ctx.globalCompositeOperation)){const blank=typeof document==='undefined'?new OffscreenCanvas(1,1):document.createElement('canvas');blank.width=blank.height=1;ctx.drawImage(blank,dx,dy,dw,dh);}return;}
 const region={x:Math.floor(left),y:Math.floor(top),width:Math.ceil(right)-Math.floor(left),height:Math.ceil(bottom)-Math.floor(top)},width=Math.max(1,Math.ceil(region.width/factor)),height=Math.max(1,Math.ceil(region.height/factor));
 const lease=memoryBudget.reserve(width*height*4,{kind:'raster-region'});if(!lease)throw new Error('当前资源不足以绘制此像素范围。');
 const bitmap=typeof document==='undefined'?new OffscreenCanvas(width,height):document.createElement('canvas');bitmap.width=width;bitmap.height=height;const target=bitmap.getContext('2d');
 try{for(const tile of source.tiles(region)){if(tile.empty)continue;target.putImageData(new ImageData(source.readRegion(tile).data,tile.width,tile.height),tile.x-region.x,tile.y-region.y);}
  ctx.drawImage(bitmap,0,0,region.width,region.height,dx+(region.x-sx)*dw/sw,dy+(region.y-sy)*dh/sh,region.width*dw/sw,region.height*dh/sh);
 }finally{bitmap.width=bitmap.height=1;lease.release();}
}
