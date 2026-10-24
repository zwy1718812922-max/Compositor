const {launchValidationHost,root}=require('./lib/validation-host.cjs'),fs=require('node:fs/promises'),path=require('node:path'),assert=require('node:assert/strict');
(async()=>{
 const folder=path.join(root,'validation/architecture-upgrade/group-clipped-fill-20261024'),baseline=process.argv.includes('--baseline'),host=await launchValidationHost({folder,electronHost:process.argv.includes('--electron')});
 try{
  const result=await host.page.evaluate(async()=>{
   const e=await import('./editor.js'),{renderPreview,releasePreview}=await import('./render-preview.js'),{exportPNG}=await import('./tiled-export.js'),{memoryBudget}=await import('./memory-budget.mjs'),{setupBackgroundPreview}=await import('./background-preview.js');
   const rows=[];
   for(const x of [20,600])for(const kind of ['solid','gradient','pattern']){
    const width=1157,height=193,base={...e.rasterLayer('Base',96,96,'#c08040'),id:'base',parentId:'group',x,y:40},clip={...e.baseLayer('Clip','fill'),id:'clip',parentId:'group',clipping:true,x:x+16,y:56,width:64,height:64,opacity:.6,blend:'screen',fill:{kind,color:'#356bbc',color2:'#f0c080',alpha:.45,angle:31,scale:100,pattern:'checker'}},group={...e.groupLayer('Group'),id:'group',blend:'source-over',opacity:.79},p={width,height,layers:[base,clip,group]},full=e.composite({...p,_backend:'canvas2d'}),target=e.canvas(1,1);memoryBudget.activate(p);
    const hash=async data=>[...new Uint8Array(await crypto.subtle.digest('SHA-256',data))].map(n=>n.toString(16).padStart(2,'0')).join('');
    const compare=surface=>{const a=surface.getContext('2d').getImageData(0,0,width,height).data,b=full.getContext('2d').getImageData(0,0,width,height).data;let changed=0,alpha=0,premult=0;for(let n=0;n<a.length;n+=4){let different=false;alpha=Math.max(alpha,Math.abs(a[n+3]-b[n+3]));for(let c=0;c<4;c++)different||=a[n+c]!==b[n+c];if(different)changed++;for(let c=0;c<3;c++)premult=Math.max(premult,Math.abs(a[n+c]*a[n+3]/255-b[n+c]*b[n+3]/255));}return{changed,alpha,premult,center:[...surface.getContext('2d').getImageData(x+32,72,1,1).data]};};
    try{
     renderPreview(target,p,undefined,true,{scale:1,backend:'canvas2d'});const preview=compare(target),exports=[];
     for(const [tileSize,bandHeight] of [[512,64],[97,31]]){releasePreview(p);const out=await exportPNG(p,{tileSize,bandHeight,backend:'canvas2d'}),bitmap=await createImageBitmap(out.blob),c=e.canvas(width,height);c.getContext('2d').drawImage(bitmap,0,0);bitmap.close();exports.push({tileSize,bandHeight,...compare(c),hash:await hash(c.getContext('2d').getImageData(0,0,width,height).data)});c.width=c.height=1;}
     const worker=setupBackgroundPreview();let workerPreview,workerPNG;try{const view={scale:1,backend:'canvas2d'},out=await worker.render(p,view),surface=e.canvas(width,height);surface.getContext('2d').drawImage(out.bitmap,0,0);out.bitmap.close();workerPreview=compare(surface);const png=await worker.exportPNG(p,{backend:'canvas2d',tileSize:97,bandHeight:31}),bitmap=await createImageBitmap(png.blob);surface.getContext('2d').clearRect(0,0,width,height);surface.getContext('2d').drawImage(bitmap,0,0);bitmap.close();workerPNG=compare(surface);surface.width=surface.height=1;}finally{worker.clear();}
     rows.push({x,kind,referenceCenter:[...full.getContext('2d').getImageData(x+32,72,1,1).data],preview,exports,workerPreview,workerPNG});
    }finally{releasePreview(p);memoryBudget.release(p);target.width=target.height=full.width=full.height=base.canvas.width=base.canvas.height=1;}
   }return {rows,remainingBytes:memoryBudget.stats().bytes};
  });
  result.errors=host.errors;await fs.mkdir(folder,{recursive:true});await fs.writeFile(path.join(folder,host.label+(baseline?'-baseline':'-final')+'.json'),JSON.stringify(result,null,2));console.log(JSON.stringify({host:host.label,baseline,rows:result.rows}));assert.equal(result.remainingBytes,0);assert.deepEqual(host.errors,[]);
  if(!baseline)for(const row of result.rows){assert.equal(row.preview.changed,0,JSON.stringify(row));for(const out of [...row.exports,row.workerPreview,row.workerPNG])assert.equal(out.changed,0,JSON.stringify(row));assert.equal(row.exports[0].hash,row.exports[1].hash);}
 }finally{await host.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
