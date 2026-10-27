// Freeze real cached beauty layers through the unchanged old software tile renderer.
const fs=require('node:fs/promises'),path=require('node:path'),crypto=require('node:crypto');
const {launchValidationHost}=require('E:/Compositor/windows/scripts/lib/validation-host.cjs');
const root=path.resolve(__dirname,'..'),output=path.join(root,'tests/fixtures/beauty-viewport-software-oracles.json'),input=path.join(root,'tests/fixtures/beauty-viewport-input.png');
const sha=bytes=>crypto.createHash('sha256').update(bytes).digest('hex');
async function main(){
 for(const file of [output,input])if(await fs.stat(file).catch(()=>null))throw Error('Beauty viewport references are frozen; refusing to overwrite');
 const baseline=JSON.parse(await fs.readFile((await fs.readFile(path.join(root,'validation/latest-webview-benchmark-copy.txt'),'utf8')).trim(),'utf8'));
 const folder=path.join(root,'validation','beauty-viewport-oracle-'+new Date().toISOString().replace(/[:.]/g,'-')),temporary=path.join(folder,'temporary');await fs.mkdir(temporary,{recursive:true});let host;
 try{
  host=await launchValidationHost({folder,nativeExecutable:baseline.executable,profilePath:path.join(folder,'profile'),automationEnv:{TEMP:temporary,TMP:temporary,WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS:'--disable-gpu'}});
  const cdp=await host.page.context().newCDPSession(host.page),runtime=await cdp.send('Browser.getVersion'),browserCdp=await host.page.context().browser().newBrowserCDPSession(),gpu=await browserCdp.send('SystemInfo.getInfo');
  const beauty=JSON.parse(await fs.readFile(path.join(root,'tests/fixtures/beauty-oracles.json'),'utf8')),portrait=JSON.parse(await fs.readFile(path.join(root,'tests/fixtures/beauty-input-oracle.json'),'utf8'));
  const value=await host.page.evaluate(async({beauty,portrait,inputPng})=>{
   const {prepareFilters,drawFiltered,releaseFilters}=await import('./filter-renderer.js'),{makeFilter,filterDefaults,validateFilters}=await import('./filter-model.mjs'),{affine}=await import('./affine.mjs');
   const load=async data=>{const image=new Image;image.src=data;await image.decode();return image;},source=document.createElement('canvas');source.width=641;source.height=529;const ctx=source.getContext('2d');ctx.drawImage(await load('data:image/png;base64,'+inputPng),0,0);ctx.drawImage(await load(portrait.png),113,9);
   const face=structuredClone(beauty.face);face.rect.x=113;face.rect.y=9;const local=structuredClone(face);local.scope='local';local.regions=[{x:163,y:39,width:100,height:120}];const second=structuredClone(face);second.id='overlapping-face';second.rect.x=223;second.rect.y=13;second.settings.smooth=30;second.settings.redness=70;
   const filter=(kind,values={})=>makeFilter(kind,{...filterDefaults(kind),...values}),one=filter('beauty',{faces:[face]}),partial={...filter('beauty',{faces:[local]}),strength:.37};
   const stacks={auto:[one],local:[partial],prefix:[filter('gaussian',{radius:2.7}),{...one,strength:.73},filter('curves',{points:{rgb:[[0,0],[63,21],[187,232],[255,255]]}})],overlap:[filter('beauty',{faces:[face,second]})]};
   const geometries=[['full',{x:0,y:0,scale:1}],['half',{x:0,y:0,scale:.5}],['overview',{x:0,y:0,scale:.125}],['tiny',{x:0,y:0,scale:.02}],['rotate',{x:120,y:80,scale:.8,rotation:17}],['mirror',{x:620,y:55,scale:.7,flipX:true}],['origin',{x:240.3,y:180.7,scale:.4,rotation:-13}]],cases=[];
   for(const [stackName,stack] of Object.entries(stacks))for(const [mode,geometry] of geometries){
    validateFilters(stack);const scale=mode==='origin'?.5:1,region=mode==='origin'?{x:127,y:113,width:640,height:400}:{x:0,y:0,width:800,height:600};const layer={x:0,y:0,scale:1,scaleY:geometry.scale,rotation:0,visible:true,...geometry,canvas:source,filters:stack,_filterBackend:'canvas2d'};layer.x=(layer.x-region.x)*scale;layer.y=(layer.y-region.y)*scale;layer.scale*=scale;layer.scaleY*=scale;const owner={},surface=document.createElement('canvas');surface.width=Math.round(region.width*scale);surface.height=Math.round(region.height*scale);
    try{if(!await prepareFilters({layers:[layer],_owner:owner},{x:0,y:0,width:surface.width,height:surface.height}))throw Error('Old beauty preparation cancelled');const [a,b,c,d]=affine(layer),target=surface.getContext('2d');target.setTransform(a,b,c,d,layer.x,layer.y);drawFiltered(target,layer,owner);cases.push({name:'beauty-'+stackName+'-'+mode,stackName,inputFile:'beauty-viewport-input.png',backend:'canvas2d',geometry,scale,region,png:surface.toDataURL('image/png').split(',')[1]});}finally{releaseFilters(owner);surface.width=surface.height=1;}
   }
   return {width:641,height:529,inputPng:source.toDataURL('image/png').split(',')[1],stacks,cases};
  },{beauty,portrait,inputPng:(await fs.readFile(path.join(root,'tests/fixtures/filter-viewport-input.png'))).toString('base64')});
  if(host.errors.length)throw Error(host.errors.join('\n'));const inputBytes=Buffer.from(value.inputPng,'base64');delete value.inputPng;await fs.writeFile(input,inputBytes,{flag:'wx'});const sources=[];for(const name of ['filter-renderer.js','filter-model.mjs','beauty-model.mjs','beauty-assets.mjs','affine.mjs']){const file=path.join(path.dirname(baseline.executable),'src',name);sources.push({path:file,sha256:sha(await fs.readFile(file))});}
  await fs.writeFile(output,JSON.stringify({schema:1,software:true,gpu,runtime,sources,inputSha256:sha(inputBytes),executable:baseline.executable,executableSha256:sha(await fs.readFile(baseline.executable)),...value}),{flag:'wx'});await fs.writeFile(path.join(folder,'summary.json'),JSON.stringify({passed:true,cases:value.cases.length,output,sha256:sha(await fs.readFile(output)),inputSha256:sha(inputBytes)},null,2));console.log(folder);
 }finally{if(host)await host.close();}
}
main().catch(error=>{console.error(error);process.exitCode=1;});
