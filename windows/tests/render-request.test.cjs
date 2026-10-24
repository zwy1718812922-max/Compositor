const {test}=require('node:test'),assert=require('node:assert/strict');
const {createRenderRequest,previewRegion,previewSize}=require('../src/render-request.mjs');
test('viewport requests distinguish document coordinates, device pixels and patch surfaces',()=>{
 const view={revision:9,scale:.75,pixelRatio:2,pan:{x:-75,y:-30},width:300,height:210,matchDisplay:true,patch:true,clip:{x:20,y:30,width:40,height:50}},r=createRenderRequest({width:640,height:480},view,{documentId:3,requestId:8,cancelToken:8});
 assert.deepEqual(r.region,{x:100,y:40,width:400,height:280,scale:1.5});assert.deepEqual(r.rasterSize,{width:600,height:420});assert.deepEqual(r.surfaceSize,{width:40,height:50});assert.equal(r.revision,9);assert.equal(r.coordinateSpace,'document');assert.equal(r.requestId,r.cancelToken);view.clip.width=999;assert.equal(r.clip.width,40);assert(Object.isFrozen(r.region));assert.doesNotThrow(()=>structuredClone(r));
});
test('exact source and export tiles retain their original pixel grid and color policy',()=>{
 const project={width:8192,height:4096,colorMode:'CMYK',colorSpace:'sRGB'},source=createRenderRequest(project,{source:true,pixelRatio:2},{proof:false});assert.deepEqual(source.rasterSize,{width:8192,height:4096});assert.equal(source.quality,'exact');assert.equal(source.colorPolicy.mode,'CMYK');assert.equal(source.colorPolicy.proof,false);
 const tile=createRenderRequest(project,{target:'export-tile',quality:'exact',scale:1,pixelRatio:1,pan:{x:-500,y:-60},width:524,height:80,matchDisplay:true});assert.deepEqual(tile.region,{x:500,y:60,width:524,height:80,scale:1});assert.deepEqual(tile.surfaceSize,{width:524,height:80});assert.equal(tile.target,'export-tile');
});
test('legacy preview budget and fractional ceil rules remain unchanged',()=>{
 const region=previewRegion({width:8192,height:4096});assert.equal(region.scale,.25);assert.deepEqual(previewSize(region),{width:2048,height:1024});assert.deepEqual(previewSize({width:10.01,height:9.01,scale:1},true),{width:11,height:10});assert.deepEqual(previewSize({width:10.01,height:9.01,scale:1},false),{width:10,height:9});
});
test('Worker view proof is honored and explicit caller proof takes precedence',()=>{
 const project={width:20,height:10,colorMode:'CMYK',colorProfile:{data:'profile'}};
 assert.equal(createRenderRequest(project,{proof:false}).colorPolicy.iccProof,false);assert.equal(createRenderRequest(project,{proof:false},{proof:true}).colorPolicy.iccProof,true);
});
