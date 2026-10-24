const fs=require('node:fs/promises'),path=require('node:path'),assert=require('node:assert/strict');
const {launchValidationHost,root}=require('./lib/validation-host.cjs');
(async()=>{const at=process.argv.indexOf('--folder'),folder=path.resolve(at<0?path.join(root,'validation/architecture-upgrade/png-single-tile-20261024'):process.argv[at+1]),host=await launchValidationHost({folder,electronHost:process.argv.includes('--electron')});try{
 const result=await host.page.evaluate(async()=>{
  const e=await import('./editor.js'),{exportPNG}=await import('./tiled-export.js'),{releasePreview}=await import('./render-preview.js'),{memoryBudget}=await import('./memory-budget.mjs'),rows=[];
  for(const [width,height] of [[512,512],[513,64],[64,513]]){
   const l={...e.baseLayer('Gradient','fill'),width,height,fill:{kind:'gradient',color:'#2869c1',color2:'#f1b82d',angle:17,alpha:.7}},p={width,height,layers:[l]};memoryBudget.activate(p);try{
    const output=await exportPNG(p,{tileSize:97,bandHeight:31,backend:'canvas2d'}),bitmap=await createImageBitmap(output.blob);rows.push({width,height,tiles:output.tiles,peak:output.peakRenderPixels,decoded:[bitmap.width,bitmap.height]});bitmap.close();
    if(width===512){let valid=true,cancelled=false;try{await exportPNG(p,{tileSize:97,bandHeight:31,valid:()=>valid,progress:()=>{valid=false;}});}catch(error){cancelled=error.message.includes('取消');}rows.at(-1).cancelled=cancelled;
     let failed=false;try{await exportPNG(p,{progress:()=>{throw Error('Injected progress failure');}});}catch(error){failed=error.message==='Injected progress failure';}rows.at(-1).failed=failed;
     const recovered=await exportPNG(p,{tileSize:97,bandHeight:31});rows.at(-1).recovered=recovered.tiles===1;
    }
   }finally{releasePreview(p);memoryBudget.release(p);}
  }return{rows,remainingBytes:memoryBudget.stats().bytes};
 });result.errors=host.errors;await fs.writeFile(path.join(folder,host.label+'-boundary.json'),JSON.stringify(result,null,2));for(const row of result.rows){assert.deepEqual(row.decoded,[row.width,row.height]);assert.equal(row.tiles,row.width<=512&&row.height<=512?1:row.width===513?6:9);}assert.equal(result.rows[0].peak,512*512);assert(result.rows[0].cancelled);assert(result.rows[0].failed);assert(result.rows[0].recovered);assert.equal(result.remainingBytes,0);assert.deepEqual(result.errors,[]);console.log(JSON.stringify({host:host.label,...result}));
 }finally{await host.close();}})().catch(e=>{console.error(e);process.exitCode=1;});
