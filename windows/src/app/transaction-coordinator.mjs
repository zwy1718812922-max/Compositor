// One registry owns synchronous and asynchronous edit lifecycles per document.
export function createTransactionCoordinator({onRecovery=()=>{}}={}){
 const active=new Set(),failed=new Set();let serial=0;
 function track(edit,{owner,before,history,recover}={}){
  const entry={id:++serial,owner,before,edit,pending:null,recover:recover||(()=>edit.recover?.())};active.add(entry);
  function complete(result){active.delete(entry);return result;}
  function failure(error){active.delete(entry);if(history?.undoStack.includes(before)){failed.add(entry);onRecovery({id:entry.id,error,owner,recover:async()=>{const result=await entry.recover();if(result===true)failed.delete(entry);return result;}});}throw error;}
  const proxy=new Proxy(edit,{get(target,key){if(key!=='finish')return Reflect.get(target,key);return(...args)=>{if(entry.pending)return entry.pending;try{const result=target.finish(...args);if(result?.then){entry.pending=Promise.resolve(result).then(complete,failure);return entry.pending;}return complete(result);}catch(error){return failure(error);}};}});entry.proxy=proxy;return proxy;
 }
 return {track,get activeCount(){return active.size;},get recoveryCount(){return failed.size;},canLeave:()=>!active.size&&!failed.size,async cancelAll(owner){for(const entry of [...active].reverse())if(!owner||entry.owner===owner){if(entry.pending)await entry.pending;else await entry.proxy.finish(true);active.delete(entry);}},snapshot:()=>[...active].map(({id,owner})=>({id,owner}))};
}
