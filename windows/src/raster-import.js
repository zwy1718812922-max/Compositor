import {memoryBudget} from './memory-budget.mjs';
import {createPixelCanvas,isPagedCanvas,disposePixelCanvas} from './raster-canvas.js';
import {flushPixelPages} from './pixel-page.mjs';
import {pngPixels} from './persistence/project-schema.mjs';

// Keep the decoded image and a bounded copy workspace admitted until publication.
export async function importRasterPixels(data,decode,{fit,pixelCount,valid=()=>true,progress=()=>{}}={}){
 let image,pixels,lease,workspace,projection,projectionLease;const png=typeof data==='string'&&data.startsWith('data:image/png;base64,'),headroom=4*1024*1024;
 try{
  if(png||pixelCount){const count=png?pngPixels(data):pixelCount;if(!Number.isSafeInteger(count)||count<1||count>16384*16384)throw new Error('图片尺寸无效。');lease=memoryBudget.reserve(count*4+headroom,{kind:'decode-workspace'});if(!lease)throw new Error('当前资源不足以解码此图片，请关闭其他文档后重试。');}
  image=await decode(data);const width=image.naturalWidth||image.width,height=image.naturalHeight||image.height;
  if(pixelCount&&pixelCount!==width*height)throw new Error('图片在读取时已改变，请重新导入。');
  if(!lease){lease=memoryBudget.reserve(width*height*4+headroom,{kind:'decode-workspace'});if(!lease)throw new Error('当前资源不足以导入此图片，请关闭其他文档后重试。');}
  if(!valid())throw new Error('图片导入已取消。');
  const ratio=fit?Math.min(1,fit.width/width,fit.height/height):1,w=Math.max(1,Math.round(width*ratio)),h=Math.max(1,Math.round(height*ratio));pixels=createPixelCanvas(w,h);
  if(!isPagedCanvas(pixels)){pixels.getContext('2d').drawImage(image,0,0,w,h);return pixels;}
  if(ratio!==1){projectionLease=memoryBudget.reserve(w*h*4,{kind:'import-resampling'});if(!projectionLease)throw new Error('当前资源不足以缩放导入此图片，请关闭其他文档后重试。');projection=document.createElement('canvas');projection.width=w;projection.height=h;projection.getContext('2d').drawImage(image,0,0,w,h);}
  workspace=document.createElement('canvas');workspace.width=workspace.height=512;const ctx=workspace.getContext('2d'),tiles=pixels.tiles();
  for(let n=0;n<tiles.length;n++){
   if(!valid())throw new Error('图片导入已取消。');const tile=tiles[n],stats=memoryBudget.stats();
   if(stats.bytes+(stats.reservedBytes||0)+tile.width*tile.height*8>memoryBudget.limit)await flushPixelPages({all:true});
   ctx.reset();ctx.drawImage(projection||image,-tile.x,-tile.y);pixels.writeRegion(tile,ctx.getImageData(0,0,tile.width,tile.height).data);
   progress((n+1)/tiles.length*100);if(n%8===7)await new Promise(resolve=>setTimeout(resolve,0));
  }
  if(w*h*4>128*1024*1024)await flushPixelPages({all:true});
  if(!valid())throw new Error('图片导入已取消。');return pixels;
 }catch(error){if(pixels)disposePixelCanvas(pixels);throw error;}
 finally{if(workspace)workspace.width=workspace.height=1;if(projection)projection.width=projection.height=1;projectionLease?.release();if(image)image.src='';lease?.release();}
}
