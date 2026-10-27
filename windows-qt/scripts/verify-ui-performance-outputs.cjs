// Outside latency sampling: unchanged old reader/pngjs verify every encoded byte
// and the full decoded pixels. Verified identical assets share one decode.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const {readContainer}=require('E:/Compositor/windows/project-container.cjs');
const {PNG}=require('E:/Compositor/windows/node_modules/pngjs');
const dtoSource='E:/Compositor/windows/src/persistence/project-dto.mjs';
const {migrateProjectDTO}=require(dtoSource);
const evidence=path.resolve(process.argv[2]),identity=JSON.parse(fs.readFileSync(path.join(evidence,'identity.json'),'utf8'));
const progress=JSON.parse(fs.readFileSync(path.join(evidence,'progress.json'),'utf8'));
const reportPath=path.join(evidence,'independent-outputs.json');
assert(!fs.existsSync(reportPath),'Keep previous verification evidence');
const hash=bytes=>crypto.createHash('sha256').update(bytes).digest('hex');
const cached=new Map(),projects=[],images=[];
async function decode(stream){return new Promise((resolve,reject)=>{const image=new PNG();stream.on('error',reject);image.on('error',reject).on('parsed',function(){resolve({width:this.width,height:this.height,rgbaSha256:hash(this.data)});});stream.pipe(image);});}
async function normalize(reader){
 await reader.verifyAll();const project=migrateProjectDTO(reader.project);
 async function visit(value){
  if(!value||typeof value!=='object')return;
  for(const [key,item]of Object.entries(value)){
   if(key==='asset'&&item?.id){let decoded=cached.get(item.id);if(!decoded){decoded=await decode(await reader.stream(item.id));cached.set(item.id,decoded);global.gc?.();}assert.equal(decoded.width,item.width);assert.equal(decoded.height,item.height);value[key]={...item,id:decoded.rgbaSha256};}
   else await visit(item);
  }
 }
 await visit(project);return project;
}
(async()=>{
 const original=identity.inputs.largeProject.path,source=await readContainer(original);let expected;
 try{expected=await normalize(source);}finally{await source.close();}
 assert.equal(expected.width,12000);assert.equal(expected.height,8000);
 for(const row of progress.completed){
  const data=path.resolve(row.data),result=JSON.parse(fs.readFileSync(path.join(data,'result.json'),'utf8'));assert(result.passed&&result.complete);
  for(const operation of result.results){
   if(!['save','export'].includes(operation.op))continue;
   const output=path.resolve(operation.output);assert.equal(path.dirname(output),data,'Only this run owns the output');
   if(operation.op==='save'){
    const reader=await readContainer(output);try{const actual=await normalize(reader);assert.deepEqual(actual,expected,'All editable metadata and all source/mask RGBA hashes must survive import/undo/save');projects.push({host:row.host,path:output,allAssetsVerified:true,metadataAndPixelsExact:true});}finally{await reader.close();}
   }else{
    const decoded=await decode(fs.createReadStream(output));assert.equal(decoded.width,12000);assert.equal(decoded.height,8000);assert.equal(decoded.rgbaSha256,'988e72b2d57c05a338ba3e8a542475806b2b6d74a2387d3224a537e6daa345a3','Frozen independent 96MP composite');images.push({host:row.host,path:output,...decoded,pixelsVerified:96000000});global.gc?.();
   }
  }
 }
 assert.equal(projects.length,progress.completed.length*2);assert.equal(images.length,progress.completed.length*2);
 for(const entry of Object.values(identity.inputs)){const file=fs.createReadStream(entry.path),digest=crypto.createHash('sha256');for await(const chunk of file)digest.update(chunk);assert.equal(digest.digest('hex'),entry.sha256,'Original input changed');}
 fs.writeFileSync(reportPath,JSON.stringify({passed:true,projects,images,uniqueAssetsDecoded:cached.size,assetDecodeCache:'Keyed only by independently verified encoded SHA256; every container verifyAll reads all asset bytes.',canonicalMetadata:{module:dtoSource,sha256:hash(fs.readFileSync(dtoSource)),note:'The old DTO migration materializes absent guides and ruler defaults before exact comparison.'},pngDecoder:'unchanged original pngjs',knownCompositeRgbaSha256:'988e72b2d57c05a338ba3e8a542475806b2b6d74a2387d3224a537e6daa345a3'},null,2),{flag:'wx'});console.log(JSON.stringify({passed:true,projects:projects.length,images:images.length,fullPngPixels:images.length*96000000,report:reportPath}));
})().catch(error=>{fs.writeFileSync(path.join(evidence,'independent-outputs-failure-'+Date.now()+'.json'),JSON.stringify({error:error.stack},null,2),{flag:'wx'});console.error(error);process.exitCode=1;});
