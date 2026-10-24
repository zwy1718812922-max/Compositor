const assert=require('node:assert/strict'),fs=require('node:fs/promises'),path=require('node:path'),crypto=require('node:crypto');
const {launchValidationHost,root}=require('./lib/validation-host.cjs');
(async()=>{
 const folder=(await fs.readFile(path.join(root,'validation/architecture-upgrade/latest-p3-plan.txt'),'utf8')).replace(/^\uFEFF/,'').trim(),baseline=process.argv.includes('--baseline'),host=await launchValidationHost({folder,electronHost:process.argv.includes('--electron')}),{page,label}=host;
 try{
  const result=await page.evaluate(async()=>{
   const e=await import('./editor.js'),{renderPreview,releasePreview}=await import('./render-preview.js'),{defaultEffect}=await import('./effect-model.mjs'),{shapeSettings}=await import('./shape-model.mjs'),{makeFilter}=await import('./filter-model.mjs'),{canonicalize}=await import('./layer-tree.js'),{memoryBudget}=await import('./memory-budget.mjs'),{gpuStatus}=await import('./gpu-renderer.js');
   const hash=async bytes=>[...new Uint8Array(await crypto.subtle.digest('SHA-256',bytes))].map(n=>n.toString(16).padStart(2,'0')).join(''),rows=[];
   function scene(kind){
    const bg={...e.baseLayer('Background','fill'),id:'background',width:320,height:240,fill:{kind:'solid',color:'#8294ad',alpha:1}},l=e.rasterLayer('Pixels',100,80);l.id='image';l.x=55;l.y=70;const c=l.canvas.getContext('2d');c.fillStyle='#f06020';c.fillRect(5,6,86,65);c.fillStyle='#2060dd';c.fillRect(40,12,30,35);let layers=[bg,l];
    if(['mask','backdrop','clip'].includes(kind)){const m=e.canvas(80,65),ctx=m.getContext('2d');ctx.fillStyle='white';ctx.fillRect(5,4,65,55);l.mask={canvas:m,x:60,y:75,scale:1,rotation:0,enabled:true,linked:false,defaultColor:0,density:.8,feather:2};}
    if(['shadow','isolated','artboard'].includes(kind))l.styles={dropShadow:{...defaultEffect('dropShadow'),enabled:true,size:3,distance:8}};
    if(['isolated','backdrop','artboard'].includes(kind)){const g=e.groupLayer('Group');g.id='group';g.blend=kind==='isolated'?'multiply':'pass-through';g.opacity=kind==='backdrop'?.6:.85;if(kind==='artboard'){g.artboard={width:200,height:150,background:'#ffffff'};g.x=20;g.y=30;}l.parentId=g.id;layers=[bg,g,l];}
    if(kind==='clip'){const clip=e.rasterLayer('Clipped',140,60,'#20dd70');Object.assign(clip,{id:'clip',x:40,y:80,opacity:.65,blend:'screen',clipping:true});layers.push(clip);}
    if(kind==='adjustment'){layers.push({...e.baseLayer('Adjustment','adjustment'),id:'adjustment',adjustment:{kind:'brightness',values:{brightness:20,contrast:8}},opacity:.7});}
    if(kind==='gradient'){layers.push({...e.baseLayer('Gradient','fill'),id:'gradient',width:320,height:240,opacity:.4,fill:{kind:'gradient',color:'#ee2040',color2:'#2080dd',angle:35,scale:100,pattern:'checker'}});}
    if(kind==='filter'){l.filters=[makeFilter('gaussian',{radius:2})];l.rotation=12;}
    if(kind==='shape'){layers.push({...e.baseLayer('Shape','shape'),id:'shape',x:160,y:50,rotation:15,shape:{...shapeSettings('rect',70,90,'#50cc70'),stroke:'#ffffff',strokeWidth:12,strokeAlign:'outside',lineJoin:'miter'}});}
    const p={width:320,height:240,colorMode:'RGB',layers,activeId:l.id};canonicalize(p);return p;
   }
   for(const kind of ['simple','mask','shadow','isolated','backdrop','artboard','clip','adjustment','gradient','filter','shape'])for(const scale of [.5,1,1.25]){
    const p=scene(kind),target=e.canvas(1,1);memoryBudget.activate(p);try{const view={scale,pixelRatio:1,pan:{x:0,y:0},width:400,height:300,matchDisplay:true,backend:'canvas2d'},region=renderPreview(target,p,undefined,true,view),cpu=target.getContext('2d').getImageData(0,0,target.width,target.height).data,cpuHash=await hash(cpu),bounds=p.layers.filter(l=>l.type!=='adjustment').map(l=>({id:l.id,bounds:e.renderBounds(l,p)}));renderPreview(target,p,undefined,true,{...view,backend:'webgl2'});const gpu=target.getContext('2d').getImageData(0,0,target.width,target.height).data;rows.push({kind,scale,region,cpuHash,gpuHash:await hash(gpu),bounds,backend:target.dataset.backend,reason:gpuStatus().reason,diagnostic:target.dataset.fallbackCode||null});}finally{releasePreview(p);memoryBudget.release(p);target.width=target.height=1;}
   }
   return{rows,remainingBytes:memoryBudget.stats().bytes};
  });
  assert.equal(result.remainingBytes,0);assert.deepEqual(host.errors,[]);if(!baseline)for(const row of result.rows){if(row.kind==='clip')assert.equal(row.diagnostic,'CLIPPING');if(['backdrop','artboard'].includes(row.kind))assert.equal(row.diagnostic,'BACKDROP_GROUP');}
  if(!baseline){const original=JSON.parse(await fs.readFile(path.join(folder,label+'-baseline.json'),'utf8'));for(let i=0;i<result.rows.length;i++){const current=result.rows[i],before=original.rows[i];assert.deepEqual([current.kind,current.scale,current.cpuHash,current.gpuHash,current.bounds],[before.kind,before.scale,before.cpuHash,before.gpuHash,before.bounds],JSON.stringify({kind:current.kind,scale:current.scale}));}}
  result.errors=host.errors;await fs.writeFile(path.join(folder,label+(baseline?'-baseline':'-planned')+'.json'),JSON.stringify(result,null,2));console.log(JSON.stringify({host:label,baseline,cases:result.rows.length,remainingBytes:result.remainingBytes,errors:host.errors}));
 }finally{await host.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
