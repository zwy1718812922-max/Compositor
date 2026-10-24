import {createPixelCanvas,isPagedCanvas} from './raster-canvas.js';
import {drawRaster} from './raster-access.js';
import {resizeImageProject} from './operations.js';

export async function resizePagedProject(project,width,height,resolution,{method='auto',valid=()=>true,progress=()=>{}}={}){
 const factor=Math.min(width/project.width,height/project.height),sources=new Set(project.layers.flatMap(l=>[l.type==='text'?null:l.canvas,l.mask?.canvas]).filter(Boolean)),outputs=new Map();let next;
 try{let done=0;for(const source of sources){const w=Math.max(1,Math.round(source.width*factor)),h=Math.max(1,Math.round(source.height*factor));if(w===source.width&&h===source.height){outputs.set(source,source);continue;}const output=createPixelCanvas(w,h),ctx=output.getContext('2d');outputs.set(source,output);ctx.imageSmoothingEnabled=method!=='nearest';ctx.imageSmoothingQuality=method==='bilinear'?'low':'high';const step=isPagedCanvas(output)?512:Math.max(w,h);
   for(let y=0;y<h;y+=step)for(let x=0;x<w;x+=step){if(!valid())return null;ctx.save();try{ctx.beginPath();ctx.rect(x,y,Math.min(step,w-x),Math.min(step,h-y));ctx.clip();drawRaster(ctx,source,0,0,w,h);}finally{ctx.restore();}progress((done+(y*w+x)/(w*h))/Math.max(1,sources.size)*100);await new Promise(resolve=>setTimeout(resolve,0));}done++;
  }
  if(!valid())return null;next=resizeImageProject(project,width,height,resolution,{method,resample:source=>outputs.get(source)});progress(100);return next;
 }finally{if(!next)for(const [source,output] of outputs)if(source!==output){if(isPagedCanvas(output))output.dispose();else output.width=output.height=1;}}
}
