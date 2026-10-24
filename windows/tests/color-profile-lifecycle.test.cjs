const {test}=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs/promises'),path=require('node:path'),{pathToFileURL}=require('node:url');
let serial=0;
async function setup(){
 const handles=new Set();let next=0;const engine={cmsOpenProfileFromMem:()=>++next,cmsCreate_sRGBProfile:()=>++next,cmsGetColorSpaceASCII:()=>'CMYK',cmsGetProfileInfoASCII:()=>'Test CMYK',cmsCloseProfile(){},cmsCreateTransform(){const id=++next;handles.add(id);return id;},cmsDeleteTransform(id){assert(handles.delete(id),'transform must be live and deleted once');},cmsDoTransform(id,input){assert(handles.has(id),'conversion must use a live transform');return input.slice();}};
 const symbol='compositor-test-icc-'+ ++serial;globalThis[symbol]=engine;
 const file=path.resolve(__dirname,'../src/color-engine.mjs'),wasm=pathToFileURL(path.resolve(__dirname,'../src/vendor/lcms/lcms.wasm')).href;
 let source=await fs.readFile(file,'utf8');source=source.replace(/^import .*from '\.\/vendor\/lcms\/lcms\.js';/,`const instantiate=async()=>globalThis[${JSON.stringify(symbol)}],TYPE_RGB_8=1,TYPE_CMYK_8=2,INTENT_RELATIVE_COLORIMETRIC=0,cmsFLAGS_BLACKPOINTCOMPENSATION=0,cmsInfoDescription=0;`).replace("new URL('./vendor/lcms/lcms.wasm',import.meta.url)",`new URL(${JSON.stringify(wasm)})`);
 const api=await import('data:text/javascript;base64,'+Buffer.from(source).toString('base64'));
 const encoded=id=>{const bytes=Buffer.alloc(128);bytes.write('CMYK',16);bytes.write('acsp',36);bytes[100]=id;return bytes.toString('base64');};return{api,handles,encoded,cleanup:()=>delete globalThis[symbol]};
}
test('ICC async initialization and synchronous lookup share one live transform pair',async()=>{
 const {api,handles,encoded,cleanup}=await setup();try{const warm={},a={},b={};await api.initColorProfile(encoded(0),warm);api.releaseColorProfile(warm);
 const pending=api.initColorProfile(encoded(1),a),synchronous=api.colorProfile(encoded(1),b),loaded=await pending;assert.equal(loaded,synchronous);assert.equal(api.colorProfileStats().owners,2);assert.equal(handles.size,2);api.releaseColorProfile(a);assert.equal(handles.size,2);api.releaseColorProfile(b);assert.equal(handles.size,0);
 }finally{cleanup();}
});
test('ICC parallel owners survive idle eviction and all transforms are eventually released',async()=>{
 const {api,handles,encoded,cleanup}=await setup();try{const owners=Array.from({length:12},()=>({}));const profiles=await Promise.all(owners.map((owner,i)=>api.initColorProfile(encoded(i),owner)));
 assert.equal(api.colorProfileStats().owners,12);assert.equal(handles.size,24);for(const profile of profiles)assert.deepEqual(profile.toCmyk(new Uint8Array([10,20,30])),new Uint8Array([10,20,30]));for(const owner of owners)api.releaseColorProfile(owner);assert.equal(handles.size,0);assert.equal(api.colorProfileStats().profiles,0);
 }finally{cleanup();}
});
