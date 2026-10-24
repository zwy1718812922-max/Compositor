const {launchValidationHost,root}=require('./lib/validation-host.cjs'),fs=require('node:fs/promises'),path=require('node:path');
(async()=>{
 const folder=path.join(root,'validation/architecture-upgrade/export-surfaces-20261024'),host=await launchValidationHost({folder,electronHost:process.argv.includes('--electron')});
 try{
  const result=await host.page.evaluate(async()=>{
   const e=await import('./editor.js'),{shapeSettings}=await import('./shape-model.mjs'),{defaultEffect}=await import('./effect-model.mjs'),{exportPNG}=await import('./tiled-export.js'),{releasePreview}=await import('./render-preview.js'),{memoryBudget}=await import('./memory-budget.mjs');
   const rows=[];for(const [width,height] of [[6000,4000],[12000,8000]]){
    const shape={...e.baseLayer('Shape','shape'),id:'shape',parentId:'group',x:width*.1,y:height*.1,shape:{...shapeSettings('rect',width*.6,height*.6,'#4080c0'),stroke:'#103050',strokeWidth:30,strokeAlign:'outside'}},source=e.rasterLayer('Source',512,512,'#c08040');Object.assign(source,{id:'source',parentId:'group',x:width*.25,y:height*.25,styles:{dropShadow:{...defaultEffect('dropShadow'),enabled:true,size:8}}});source.canvas.getContext('2d').fillStyle='rgba(32,96,180,.5)';source.canvas.getContext('2d').fillRect(63,47,257,301);
    const mask=e.canvas(256,256),g=mask.getContext('2d');g.fillStyle='white';g.fillRect(0,0,256,256);g.fillStyle='#808080';g.fillRect(0,0,96,256);source.mask={canvas:mask,x:source.x,y:source.y,scale:2,rotation:0,defaultColor:255,density:1,feather:2,enabled:true,linked:true};
    const clip={...e.baseLayer('Clip','fill'),id:'clip',parentId:'group',clipping:true,x:source.x+128,y:source.y+96,width:256,height:256,opacity:.6,blend:'screen',fill:{kind:'solid',color:'#356bbc',alpha:.45}},group={...e.groupLayer('Group'),id:'group',blend:'source-over',opacity:.79},p={width,height,resolution:300,colorMode:'RGB',layers:[shape,source,clip,group],activeId:'shape'};
    memoryBudget.activate(p);const counts=new Map(),original=CanvasRenderingContext2D.prototype.getImageData,draw=CanvasRenderingContext2D.prototype.drawImage;let draws=0,drawPixels=0;
    CanvasRenderingContext2D.prototype.getImageData=function(x,y,w,h,...args){const stack=new Error().stack.split('\n').slice(2,5).join('\n'),key=stack+' '+w+'x'+h,entry=counts.get(key)||{stack,width:w,height:h,calls:0,pixels:0};entry.calls++;entry.pixels+=w*h;counts.set(key,entry);return original.call(this,x,y,w,h,...args);};
    CanvasRenderingContext2D.prototype.drawImage=function(...args){draws++;drawPixels+=this.canvas.width*this.canvas.height;return draw.apply(this,args);};
    try{const start=performance.now(),out=await exportPNG(p,{backend:'canvas2d'});rows.push({width,height,ms:performance.now()-start,draws,drawPixels,readbacks:[...counts.values()].sort((a,b)=>b.pixels-a.pixels).slice(0,15),tiles:out.tiles,bytes:out.blob.size,retained:memoryBudget.stats()});}finally{CanvasRenderingContext2D.prototype.getImageData=original;CanvasRenderingContext2D.prototype.drawImage=draw;releasePreview(p);memoryBudget.release(p);}
   }return rows;
  });
  await fs.writeFile(path.join(folder,host.label+'-profile.json'),JSON.stringify({rows:result,errors:host.errors},null,2));console.log(JSON.stringify(result));
 }finally{await host.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
