import {canvas} from './editor.js';
import {renderPreview,releasePreview,preparePreviewFilters} from './render-preview.js';
import {tileWindow} from './tile-grid.mjs';
import {pngRenderChunks,needsStablePNGGrid} from './png-render-grid.mjs';
export {sceneRenderPadding as scenePadding} from './render-bounds.mjs';
import {sceneRenderPadding as scenePadding} from './render-bounds.mjs';
export function renderTile(target,project,tile,{padding=scenePadding(project),backend,background,proof=true}={}){const area=tileWindow(tile,project.width,project.height,padding);renderPreview(target,project,background,proof,{target:'export-tile',quality:'exact',scale:1,pixelRatio:1,pan:{x:-area.x,y:-area.y},width:area.width,height:area.height,matchDisplay:true,backend});return{area,offsetX:tile.x-area.x,offsetY:tile.y-area.y};}
const crcTable=Array.from({length:256},(_,value)=>{let crc=value;for(let n=0;n<8;n++)crc=crc&1?0xedb88320^(crc>>>1):crc>>>1;return crc>>>0;});
function chunk(type,data){const output=new Uint8Array(data.length+12),view=new DataView(output.buffer);view.setUint32(0,data.length);output.set([...type].map(c=>c.charCodeAt(0)),4);output.set(data,8);let crc=0xffffffff;for(let n=4;n<output.length-4;n++)crc=crcTable[(crc^output[n])&255]^(crc>>>8);view.setUint32(output.length-4,(crc^0xffffffff)>>>0);return output;}
// Only one row band and its padded render tile are live; compressed IDAT chunks stream out.
export async function exportPNG(project,{tileSize=512,bandHeight=64,backend,proof=true,valid=()=>true,progress=()=>{},sink,resolution}={}){
 if(!Number.isInteger(tileSize)||tileSize<1||tileSize>16384||!Number.isInteger(bandHeight)||bandHeight<1||bandHeight>16384)throw new Error('PNG 分块参数无效。');
 if(resolution!==undefined&&(!Number.isFinite(resolution)||resolution<1||resolution>9600))throw new Error('导出分辨率无效。');
 const width=project.width,height=project.height,header=new Uint8Array(13),view=new DataView(header.buffer);view.setUint32(0,width);view.setUint32(4,height);header[8]=8;header[9]=6;
 // A non-solid scene fitting one standard render tile can reuse its exact frame.
 // Larger non-solid documents use the default 512x64 grid independently of encoding.
 const stableGrid=needsStablePNGGrid(project),singleTile=width<=512&&height<=512&&stableGrid;
 const pieces=sink?null:[],emit=async data=>{if(!valid())throw new Error('导出已取消');if(sink)await sink.write(data);else pieces.push(data);};
 await emit(new Uint8Array([137,80,78,71,13,10,26,10]));await emit(chunk('IHDR',header));await emit(chunk('sRGB',new Uint8Array([0])));
 if(resolution!==undefined){const bytes=new Uint8Array(9),dv=new DataView(bytes.buffer),density=Math.round(resolution/.0254);dv.setUint32(0,density);dv.setUint32(4,density);bytes[8]=1;await emit(chunk('pHYs',bytes));}
 const stream=new CompressionStream('deflate'),writer=stream.writable.getWriter(),reader=stream.readable.getReader();let outputFailure;
 const collect=(async()=>{try{for(;;){const {value,done}=await reader.read();if(done)break;await emit(chunk('IDAT',value));}}catch(error){outputFailure=error;await reader.cancel(error).catch(()=>{});throw error;}})();collect.catch(()=>{});
 const band=canvas(width,Math.min(bandHeight,height)),tile=canvas(1,1),padding=scenePadding(project);let rendered=0;
 let lastKey,peakRenderPixels=0;
 try{for(let y=0;y<height;y+=bandHeight){if(outputFailure)throw outputFailure;if(!valid())throw new Error('导出已取消');const rows=Math.min(bandHeight,height-y);band.height=rows;const ctx=band.getContext('2d');for(const {core,renderCore} of pngRenderChunks(width,height,y,rows,tileSize,{singleTile,stableGrid})){if(!valid())throw new Error('导出已取消');const area=tileWindow(renderCore,width,height,padding),key=JSON.stringify(renderCore);
 if(key!==lastKey){if(!await preparePreviewFilters(project,{scale:1,pan:{x:-area.x,y:-area.y},width:area.width,height:area.height,matchDisplay:true,backend},valid))throw new Error('导出已取消');renderTile(tile,project,renderCore,{padding,backend,proof});rendered++;lastKey=key;peakRenderPixels=Math.max(peakRenderPixels,tile.width*tile.height);}
 ctx.drawImage(tile,core.x-area.x,core.y-area.y,core.width,core.height,core.x,core.y-y,core.width,core.height);}
 const pixels=ctx.getImageData(0,0,width,rows).data,rowBytes=width*4,scanlines=new Uint8Array((rowBytes+1)*rows);for(let row=0;row<rows;row++){const start=row*rowBytes,to=row*(rowBytes+1);scanlines[to]=1;for(let x=0;x<rowBytes;x++)scanlines[to+x+1]=(pixels[start+x]-(x>=4?pixels[start+x-4]:0))&255;}await writer.write(scanlines);progress((y+rows)/height*100);await new Promise(resolve=>setTimeout(resolve,0));}
 await writer.close();await collect;await emit(chunk('IEND',new Uint8Array()));return{...(sink?{streamed:true}:{blob:new Blob(pieces,{type:'image/png'})}),tiles:rendered,peakRenderPixels,backend:tile.dataset?.backend};
 }catch(error){await writer.abort(error).catch(()=>{});await collect.catch(()=>{});throw error;}finally{releasePreview(project,tile);tile.width=tile.height=band.width=band.height=1;}
}
