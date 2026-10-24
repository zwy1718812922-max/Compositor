const {launchValidationHost,root}=require('./lib/validation-host.cjs'),path=require('node:path'),fs=require('node:fs/promises'),crypto=require('node:crypto'),os=require('node:os'),assert=require('node:assert/strict');
const fixtureVersion=1;
(async()=>{
 const folder=path.join(root,'validation/architecture-upgrade/batch-02'),host=await launchValidationHost({folder,electronHost:process.argv.includes('--electron')});
 try{
  const result=await host.page.evaluate(async fixtureVersion=>{
   const e=await import('./editor.js'),{shapeSettings}=await import('./shape-model.mjs'),{defaultEffect}=await import('./effect-model.mjs'),{renderPreview,releasePreview}=await import('./render-preview.js'),{memoryBudget}=await import('./memory-budget.mjs');
   const cases=[],cycles=[],before=memoryBudget.stats();
   const tick=()=>new Promise(resolve=>setTimeout(resolve,0));
   for(const [width,height] of [[2048,2048],[6000,4000],[12000,8000]])for(const complex of [false,true]){
    const layer={...e.baseLayer('shape','shape'),id:'shape',x:width*.1,y:height*.1,shape:{...shapeSettings('rect',width*.6,height*.6,'#4080c0'),stroke:'#103050',strokeWidth:30,strokeAlign:'outside'}};
    const source=e.rasterLayer('source',512,512,'#c08040');source.id='source';source.x=width*.25;source.y=height*.25;source.scale=width/2048;
    const project={width,height,resolution:300,colorMode:'RGB',layers:[layer,source],activeId:layer.id};
    if(complex){const group=e.groupLayer('group');group.id='group';group.blend='source-over';layer.parentId=group.id;source.parentId=group.id;layer.styles={dropShadow:{...defaultEffect('dropShadow'),enabled:true,size:16}};layer.mask={canvas:e.canvas(256,256),x:0,y:0,scale:width/256,rotation:0,defaultColor:255,density:1,feather:4,enabled:true,linked:true};const maskContext=layer.mask.canvas.getContext('2d');maskContext.fillStyle='#ffffff';maskContext.fillRect(0,0,256,256);maskContext.fillStyle='#808080';maskContext.fillRect(0,0,96,256);project.layers.push(group);}
    const descriptor={fixtureVersion,width,height,complex,layerCount:project.layers.length,sourcePixels:512*512,maskPixels:complex?256*256:0,viewport:{width:960,height:640},scale:Math.min(960/width,640/height)};
    for(const requestedBackend of ['canvas2d','auto']){
     const target=e.canvas(1,1),view={scale:descriptor.scale,width:960,height:640,pan:{x:0,y:0},pixelRatio:1,matchDisplay:true,...(requestedBackend==='canvas2d'?{backend:'canvas2d'}:{})},samples=[],resources=[];
     memoryBudget.activate(project);releasePreview(project);await tick();
     const start=performance.now();renderPreview(target,project,undefined,true,view);target.getContext('2d').getImageData(0,0,1,1);const coldMs=performance.now()-start;
     for(let n=0;n<13;n++){const start=performance.now();renderPreview(target,project,undefined,true,view);target.getContext('2d').getImageData(0,0,1,1);const elapsed=performance.now()-start;if(n>=3){samples.push(elapsed);resources.push(memoryBudget.stats().bytes);}await tick();}
     const sorted=[...samples].sort((a,b)=>a-b),actualBackend=target.dataset.backend,retained=memoryBudget.stats(),centerRGBA=[...target.getContext('2d').getImageData(Math.floor(target.width*.5),Math.floor(target.height*.5),1,1).data];
     releasePreview(project);memoryBudget.release(project);target.width=target.height=1;await tick();
     cases.push({descriptor,requestedBackend,actualBackend,centerRGBA,coldMs,samplesMs:samples,p50Ms:sorted[Math.ceil(sorted.length*.5)-1],p95Ms:sorted[Math.ceil(sorted.length*.95)-1],managedSampleBytes:resources,retained,afterRelease:memoryBudget.stats()});
    }
    for(const item of [source,layer.mask].filter(Boolean))item.canvas.width=item.canvas.height=1;
   }
   for(let n=0;n<20;n++){const source=e.rasterLayer('cycle',256,256,'#123456'),project={width:2048,height:2048,layers:[source]},target=e.canvas(1,1);memoryBudget.activate(project);renderPreview(target,project,undefined,false,{scale:.25});releasePreview(project);memoryBudget.release(project);source.canvas.width=source.canvas.height=target.width=target.height=1;await tick();cycles.push(memoryBudget.stats());}
   const gl=document.createElement('canvas').getContext('webgl2'),extension=gl?.getExtension('WEBGL_debug_renderer_info'),gpu=gl?{vendor:gl.getParameter(extension?extension.UNMASKED_VENDOR_WEBGL:gl.VENDOR),renderer:gl.getParameter(extension?extension.UNMASKED_RENDERER_WEBGL:gl.RENDERER)}:null;gl?.getExtension('WEBGL_lose_context')?.loseContext();
   return {fixtureVersion,cases,cycles,before,after:memoryBudget.stats(),runtime:{userAgent:navigator.userAgent,devicePixelRatio,hardwareConcurrency:navigator.hardwareConcurrency,gpu},measurement:'Synchronous visible-region render plus one-pixel readback; cold is cache-cold within this process, not OS-cold startup. Managed bytes are retained estimates, not process/GPU memory peaks.'};
  },fixtureVersion);
  const hash=value=>crypto.createHash('sha256').update(value).digest('hex');
  for(const item of result.cases){item.fixtureHash=hash(JSON.stringify(item.descriptor));assert.equal(item.samplesMs.length,10);assert(item.samplesMs.every(Number.isFinite));assert(item.centerRGBA[3]>0,'Fixture center unexpectedly empty');}
  assert.deepEqual(host.errors,[]);assert(result.cycles.every(value=>value.bytes<=result.before.bytes),'Managed resources grew after close');
  const sourceFiles=['src/editor.js','src/workspace.js','src/app/document-sessions.mjs','src/render-preview.js','src/gpu-renderer.js','src/memory-budget.mjs','src/shape-model.mjs','scripts/benchmark-architecture.cjs'],sourceHashes={};for(const file of sourceFiles)sourceHashes[file]=hash(await fs.readFile(path.join(root,file)));
  Object.assign(result,{host:host.label,recorded:new Date().toISOString(),machine:{platform:os.platform(),release:os.release(),arch:os.arch(),cpu:os.cpus()[0]?.model,totalMemory:os.totalmem()},sourceHashes,errors:host.errors,scope:'Fixed fit-to-view Canvas/GPU cases and managed release cycles. Does not benchmark Worker, exports, AI, whole-process peaks or full-resolution large gradients.'});
  await fs.writeFile(path.join(folder,host.label+'-benchmark.json'),JSON.stringify(result,null,2));console.log(JSON.stringify({host:host.label,cases:result.cases.map(c=>({size:[c.descriptor.width,c.descriptor.height],complex:c.descriptor.complex,requested:c.requestedBackend,actual:c.actualBackend,p95Ms:c.p95Ms})),before:result.before.bytes,after:result.after.bytes,cycles:result.cycles.length}));
 }finally{await host.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
