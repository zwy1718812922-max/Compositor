const {test}=require('node:test'),assert=require('node:assert/strict');
const {migrateProjectDTO,persistentMetadata}=require('../src/persistence/project-dto.mjs');
const fixture=version=>({format:'com.compositor.windows',version,resolution:72,colorSpace:'sRGB',...(version>=6?{colorMode:'RGB'}:{}),width:640,height:480,activeId:'text',layers:[{id:'text',name:'Text',type:'text',text:'Legacy',font:'Arial',fontSize:48,color:'#abcdef',bold:false,x:12,y:34,scale:1,rotation:0,visible:true,locked:false,opacity:1,blend:'source-over'}]});
test('v1 through v15 migrate to v16 without mutation and preserve v15 content',()=>{
 for(let version=1;version<=15;version++){const input=fixture(version),original=structuredClone(input),output=migrateProjectDTO(input);assert.deepEqual(input,original);assert.equal(output.version,16);assert.deepEqual(output.layers,input.layers);require('../src/persistence/project-schema.mjs').validateProject({...output,version:15});assert.equal(output.resolution,72);assert.deepEqual(migrateProjectDTO(JSON.parse(JSON.stringify(output))),output);}
});
test('migration validates feature versions before promotion and persistence strips runtime state',()=>{
 const input=fixture(1);input.layers[0].parentId='bogus';assert.throws(()=>migrateProjectDTO(input));
 const cache=new(class {})();assert.deepEqual(persistentMetadata({x:1,_cache:cache,canvas:cache,nested:{_surface:cache,width:20},bytes:new Uint8Array([1,2])}),{x:1,nested:{width:20},bytes:[1,2]});assert.throws(()=>persistentMetadata({resource:cache}),/运行时/);
});
test('import pixel transfer buffers keep identity while saved DTOs reject them',()=>{
 const input=fixture(15),pixels={width:2,height:2,data:new Uint8Array(16)};input.layers=[{...input.layers[0],type:'raster',pixels}];
 const result=migrateProjectDTO(input,{allowPixels:true});assert.equal(result.layers[0].pixels,pixels);assert.throws(()=>migrateProjectDTO(input));
});
