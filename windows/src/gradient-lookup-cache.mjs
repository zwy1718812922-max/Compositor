import {memoryBudget} from './memory-budget.mjs';
export function createGradientLookupCache(budget,{limit=4*1024*1024}={}){
 const owners=new WeakMap();
 function remove(owner,state,key){const entry=state.entries.get(key);if(!entry)return;state.entries.delete(key);state.bytes-=entry.bytes;budget.delete(entry);if(!state.entries.size)owners.delete(owner);}
 return{
  get(owner,key,build){
   if(!owner)return build();let state=owners.get(owner);if(!state){state={entries:new Map(),bytes:0,hits:0,builds:0};owners.set(owner,state);}const old=state.entries.get(key);
   if(old){state.hits++;state.entries.delete(key);state.entries.set(key,old);budget.touch(old);return old.lookup;}
   state.builds++;const lookup=build(),bytes=lookup.byteLength+key.length*2;if(bytes>Math.min(limit,budget.limit)){if(!state.entries.size)owners.delete(owner);return lookup;}
   const entry={lookup,bytes};state.entries.set(key,entry);state.bytes+=bytes;budget.set(entry,bytes,()=>remove(owner,state,key),owner,'gradient');
   while(state.bytes>limit&&state.entries.size)remove(owner,state,state.entries.keys().next().value);
   return lookup;
  },
  clear(owner){const state=owners.get(owner);if(state)for(const key of state.entries.keys())remove(owner,state,key);owners.delete(owner);},
  stats(owner){const state=owners.get(owner);return{entries:state?.entries.size||0,bytes:state?.bytes||0,hits:state?.hits||0,builds:state?.builds||0};}
 };
}
export const gradientLookupCache=createGradientLookupCache(memoryBudget);
