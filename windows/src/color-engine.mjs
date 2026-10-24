import { instantiate,TYPE_RGB_8,TYPE_CMYK_8,INTENT_RELATIVE_COLORIMETRIC,cmsFLAGS_BLACKPOINTCOMPENSATION,cmsInfoDescription } from './vendor/lcms/lcms.js';
let enginePromise,engineInstance;const profiles=new Map(),pending=new Map(),owners=new WeakMap(),entries=new WeakMap();
const IDLE_LIMIT=4;
function dispose(entry){if(entry.forward)entry.engine.cmsDeleteTransform(entry.forward);if(entry.reverse)entry.engine.cmsDeleteTransform(entry.reverse);entry.forward=entry.reverse=0;if(profiles.get(entry.encoded)===entry.profile)profiles.delete(entry.encoded);}
function trim(){const idle=[...profiles.values()].map(p=>entries.get(p)).filter(e=>!e.refs);while(idle.length>IDLE_LIMIT)dispose(idle.shift());}
export function releaseColorProfile(owner){const slot=owners.get(owner);owners.delete(owner);if(slot?.entry&&!--slot.entry.refs)dispose(slot.entry);}
function bind(owner,profile){if(!owner)return profile;let entry=entries.get(profile);
 // Other completed loads can evict an idle result before its awaiting owner resumes.
 if(!entry.forward){profile=profiles.get(entry.encoded)||makeProfile(entry.encoded,profile.bytes,entry.engine);entry=entries.get(profile);}
 if(owners.get(owner)?.entry===entry)return profile;releaseColorProfile(owner);entry.refs++;owners.set(owner,{entry});return profile;
}
export function colorProfileStats(){const all=[...profiles.values()].map(p=>entries.get(p));return{profiles:all.length,owners:all.reduce((n,e)=>n+e.refs,0),transforms:all.reduce((n,e)=>n+!!e.forward+!!e.reverse,0),idle:all.filter(e=>!e.refs).length,pending:pending.size};}
function getEngine(){
 if(!enginePromise)enginePromise=(async()=>{const url=new URL('./vendor/lcms/lcms.wasm',import.meta.url);const binary=typeof process!=='undefined'&&process.versions?.node?await(await import('node:fs/promises')).readFile(url):new Uint8Array(await(await fetch(url)).arrayBuffer());return instantiate({wasmBinary:binary});})().catch(error=>{enginePromise=null;throw error;});
 return enginePromise.then(engine=>engineInstance=engine);
}
export function validIcc(bytes){return bytes.length>=128&&bytes.length<=4*1024*1024&&String.fromCharCode(...bytes.slice(36,40))==='acsp'&&String.fromCharCode(...bytes.slice(16,20))==='CMYK';}
export async function initColorProfile(encoded,owner){
 if(profiles.has(encoded))return bind(owner,profiles.get(encoded));
 let slot;if(owner){releaseColorProfile(owner);slot={};owners.set(owner,slot);}
 let task=pending.get(encoded);if(!task){task=loadProfile(encoded).finally(()=>pending.delete(encoded));pending.set(encoded,task);}
 try{let profile=await task;if(owner&&owners.get(owner)===slot)profile=bind(owner,profile);trim();return profile;}catch(error){if(owner&&owners.get(owner)===slot)owners.delete(owner);throw error;}
}
async function loadProfile(encoded){
 const bytes=Uint8Array.from(atob(encoded),c=>c.charCodeAt(0));if(!validIcc(bytes))throw new Error('需要有效的 CMYK ICC 配置文件。');
 const engine=await getEngine();return profiles.get(encoded)||makeProfile(encoded,bytes,engine);
}
function makeProfile(encoded,bytes,engine){let cmyk,rgb,forward,reverse;
 try{
 cmyk=engine.cmsOpenProfileFromMem(bytes,bytes.length);rgb=engine.cmsCreate_sRGBProfile();if(!cmyk||!rgb||engine.cmsGetColorSpaceASCII(cmyk)!=='CMYK')throw new Error('CMYK 配置文件无法加载。');
 const flags=cmsFLAGS_BLACKPOINTCOMPENSATION;forward=engine.cmsCreateTransform(rgb,TYPE_RGB_8,cmyk,TYPE_CMYK_8,INTENT_RELATIVE_COLORIMETRIC,flags);reverse=engine.cmsCreateTransform(cmyk,TYPE_CMYK_8,rgb,TYPE_RGB_8,INTENT_RELATIVE_COLORIMETRIC,flags);
 if(!forward||!reverse)throw new Error('无法创建 CMYK 颜色转换。');
 const name=engine.cmsGetProfileInfoASCII(cmyk,cmsInfoDescription,'en','US'),entry={encoded,engine,forward,reverse,refs:0};
 // Borrowed picker/export references can outlive cache eviction; rebuild safely on use.
 const transform=(direction,data,size)=>{if(!entry.forward){const live=profiles.get(encoded)||makeProfile(encoded,bytes,engine);try{return direction==='forward'?live.toCmyk(data):live.toRgb(data);}finally{trim();}}return engine.cmsDoTransform(entry[direction],data,size);};
 const profile={name,bytes,toCmyk:rgb=>transform('forward',rgb,rgb.length/3),toRgb:cmyk=>transform('reverse',cmyk,cmyk.length/4)};entry.profile=profile;entries.set(profile,entry);profiles.set(encoded,profile);return profile;
 }catch(error){if(forward)engine.cmsDeleteTransform(forward);if(reverse)engine.cmsDeleteTransform(reverse);throw error;}
 finally{if(rgb)engine.cmsCloseProfile(rgb);if(cmyk)engine.cmsCloseProfile(cmyk);}
}
export function colorProfile(encoded,owner){let profile=profiles.get(encoded);if(!profile&&encoded&&engineInstance){try{const bytes=Uint8Array.from(atob(encoded),c=>c.charCodeAt(0));if(validIcc(bytes))profile=makeProfile(encoded,bytes,engineInstance);}catch{}}
 if(profile)bind(owner,profile);else if(owner)releaseColorProfile(owner);trim();return profile;
}
export function proofPixels(image,profile){const rgb=new Uint8Array(image.data.length/4*3);for(let i=0,j=0;i<image.data.length;i+=4,j+=3)rgb.set(image.data.subarray(i,i+3),j);const proof=profile.toRgb(profile.toCmyk(rgb));for(let i=0,j=0;i<image.data.length;i+=4,j+=3)image.data.set(proof.subarray(j,j+3),i);return image;}
