import {memoryBudget} from './memory-budget.mjs';
function base64(bytes){let text='';for(let at=0;at<bytes.length;at+=8192)text+=String.fromCharCode(...bytes.subarray(at,at+8192));return btoa(text);}
async function hash(bytes){return [...new Uint8Array(await crypto.subtle.digest('SHA-256',bytes))].map(n=>n.toString(16).padStart(2,'0')).join('');}
export function createRasterDisk(api){
 let ready,cachedBytes=0;const cache=new Map(),cacheLimit=64*1024*1024;
 function forget(entry){if(cache.get(entry.url)!==entry)return;cache.delete(entry.url);cachedBytes-=entry.bytes.byteLength;memoryBudget.delete(entry);}
 function clearCache(){for(const entry of [...cache.values()])forget(entry);}
 async function call(method,payload){const result=await api[method](payload);if(!result.ok)throw new Error(result.error||'像素分页失败。');return result.value;}
 const initialize=()=>ready||(ready=call('createRasterStore').catch(error=>{ready=null;throw error;}));
 return {
  async write(bytes){const store=await initialize(),pageId=crypto.randomUUID().replaceAll('-',''),sha256=await hash(bytes),identity={sessionId:store.sessionId,pageId};try{await call('beginRasterPage',{...identity,length:bytes.length,sha256});let sequence=0;for(let at=0;at<bytes.length;at+=store.maxChunkBytes){await call('writeRasterPage',{...identity,sequence,data:base64(bytes.subarray(at,at+store.maxChunkBytes))});sequence++;}return {...await call('commitRasterPage',{...identity,sequence,sha256}),sessionId:store.sessionId};}catch(error){await call('releaseRasterPage',identity).catch(()=>{});throw error;}},
  read(record){const cached=cache.get(record.url);if(cached?.length===record.length&&cached.sha256===record.sha256){cache.delete(record.url);cache.set(record.url,cached);memoryBudget.touch(cached);return cached.bytes;}if(cached)forget(cached);const request=new XMLHttpRequest();request.open('GET',record.url,false);request.overrideMimeType('text/plain; charset=x-user-defined');request.send();if(request.status!==200||request.responseText.length!==record.length)throw new Error('像素分页读取或校验失败。');const text=request.responseText,bytes=new Uint8ClampedArray(record.length);for(let at=0;at<bytes.length;at++)bytes[at]=text.charCodeAt(at)&255;while(cachedBytes+bytes.byteLength>cacheLimit&&cache.size)forget(cache.values().next().value);const lease=memoryBudget.reserve(bytes.byteLength,{kind:'raster-read'});if(lease){const entry={...record,bytes};cache.set(record.url,entry);cachedBytes+=bytes.byteLength;lease.release();memoryBudget.set(entry,bytes.byteLength,()=>forget(entry),memoryBudget.activeOwner,'raster-read');}return bytes;},
  release:record=>{const entry=cache.get(record.url);if(entry)forget(entry);return call('releaseRasterPage',{sessionId:record.sessionId,pageId:record.pageId});},
  clearCache,
  stats:()=>call('rasterStoreStats')
 };
}
