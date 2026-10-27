// Freeze actual old fill/shape rendering with their normal layer bounds.
const fs=require('node:fs/promises'),path=require('node:path'),crypto=require('node:crypto');
const {launchValidationHost}=require('E:/Compositor/windows/scripts/lib/validation-host.cjs');
const extended=process.argv.includes('--extended'),root=path.resolve(__dirname,'..'),output=path.join(root,'tests/fixtures/'+(extended?'fill-ui-affine-oracles.json':'fill-ui-oracles.json'));
const sha=bytes=>crypto.createHash('sha256').update(bytes).digest('hex');
async function main(){
 if(await fs.stat(output).catch(()=>null))throw Error('Actual fill references are frozen; refusing to overwrite');
 const pointer=(await fs.readFile(path.join(root,'validation/latest-webview-benchmark-copy.txt'),'utf8')).trim(),baseline=JSON.parse(await fs.readFile(pointer,'utf8'));
 const folder=path.join(root,'validation','fill-ui-oracle-'+new Date().toISOString().replace(/[:.]/g,'-'));await fs.mkdir(folder);let host;
 try{
  host=await launchValidationHost({electronHost:false,folder,nativeExecutable:baseline.executable,profilePath:path.join(folder,'profile')});await fs.writeFile(path.join(folder,'pid.txt'),String(host.pid));
  const cdp=await host.page.context().newCDPSession(host.page),runtime=await cdp.send('Browser.getVersion');
  const cases=await host.page.evaluate(async(extended)=>{
   const {paintFill}=await import('./fill-renderer.js'),{paintShape,shapeSettings}=await import('./shape-model.mjs');const cases=[],transforms=extended?[{name:'rotated',matrix:[.8,.6,-.6,.8,32.3,1.7]},{name:'mirror-x',matrix:[-.8,.25,.15,.9,63.3,1.7]},{name:'mirror-y',matrix:[.8,.25,.15,-.9,1.3,50.7]},{name:'quarter-turn',matrix:[0,1,-1,0,60.3,1.7]},{name:'thin',matrix:[.012,.006,-.004,.012,31.3,22.7]},{name:'tiny',matrix:[.0012,.0006,-.0004,.0012,31.3,22.7]},{name:'skew',matrix:[1,.08,1.1,.6,-40.3,2.7]},{name:'fractional',matrix:[1,0,0,1,2.3,3.7]}]:[{name:'identity',matrix:null},{name:'affine',matrix:[1.1,.2,-.1,.8,3,2]}];
   for(const type of ['linear','radial','angle','reflected','diamond'])for(const reverse of [false,true])for(const useOpacity of [false,true])for(const transform of transforms)for(const target of ['fill','shape']){
    const transformed=!!transform.matrix,canvas=document.createElement('canvas');canvas.width=72;canvas.height=54;const ctx=canvas.getContext('2d');
    const gradient={type,reverse,useOpacity,start:{x:9,y:11},end:{x:57,y:34},stops:[{position:0,color:'#c52a91',opacity:.2},{position:.3,color:'#34b96d',opacity:.7},{position:1,color:'#f0c731',opacity:1}]};
    if(transformed)ctx.setTransform(...transform.matrix);
    if(target==='fill')paintFill(ctx,{width:72,height:54,fill:{kind:'gradient',color:'#c52a91',gradient}});
    else{const normalized=structuredClone(gradient);for(const key of ['start','end']){normalized[key].x/=72;normalized[key].y/=54;}paintShape(ctx,{...shapeSettings('rect',72,54),paint:{kind:'gradient',opacity:1,gradient:normalized}});}
    const missing=[];if(transform.name==='affine'&&!['linear','radial'].includes(type)){const image=ctx.getImageData(0,0,72,54);for(let y=5;y<=14;++y)missing.push({x:0,y,alpha:image.data[(y*72)*4+3]});}
    cases.push({name:[target,type,reverse?'reverse':'normal',useOpacity?'alpha':'opaque',transform.name].join('-'),target,gradient,transformed,matrix:transform.matrix,helperMissingCoordinates:missing,png:canvas.toDataURL('image/png').split(',')[1]});
   }return cases;
  },extended);
  if(host.errors.length)throw Error(host.errors.join('\n'));
  const sources=[];for(const name of ['fill-renderer.js','shape-model.mjs','shape-paint.mjs','gradient-model.mjs','gradient-raster-window.mjs','gradient-lookup-cache.mjs']){const file=path.join(path.dirname(baseline.executable),'src',name);sources.push({path:file,sha256:sha(await fs.readFile(file))});}
  const result={schema:1,runtime,executable:baseline.executable,executableSha256:sha(await fs.readFile(baseline.executable)),sources,cases};await fs.writeFile(output,JSON.stringify(result),{flag:'wx'});await fs.writeFile(path.join(folder,'summary.json'),JSON.stringify({passed:true,cases:cases.length,output,sha256:sha(await fs.readFile(output)),runtime},null,2));console.log(folder);
 }finally{if(host)await host.close();}
}
main().catch(error=>{console.error(error);process.exitCode=1;});
