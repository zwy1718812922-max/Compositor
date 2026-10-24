const {test}=require('node:test'),assert=require('node:assert/strict');
const {validateProject}=require('../project.cjs');
const {supportsProjectVersion,CURRENT_PROJECT_VERSION,PROJECT_FORMAT}=require('../src/persistence/project-format.mjs');
test('all supported project versions read without upgrading the supplied DTO',()=>{
 for(let version=1;version<=CURRENT_PROJECT_VERSION;version++){
  const p={format:PROJECT_FORMAT,version,width:10,height:10,resolution:72,colorSpace:'sRGB',...(version>=6?{colorMode:'RGB'}:{}),activeId:'g',layers:[{id:'g',name:'text',type:'text',text:'旧项目',font:'Arial',fontSize:12,color:'#000000',bold:false,x:0,y:0,scale:1,rotation:0,opacity:1,blend:'source-over',visible:true,locked:false}]},before=structuredClone(p);
  validateProject(p);assert.deepEqual(p,before);
 }
 for(const version of [0,-1,1.5,NaN,Infinity,'15',CURRENT_PROJECT_VERSION+1])assert.equal(supportsProjectVersion(version),false);
});
test('native format constants are generated from the shared contract',()=>{
 const {nativeFormatSource}=require('../scripts/generate-native-format.cjs'),source=nativeFormatSource();
 assert(source.includes('CurrentVersion = '+CURRENT_PROJECT_VERSION+';'));assert(source.includes(JSON.stringify(PROJECT_FORMAT)));
});
