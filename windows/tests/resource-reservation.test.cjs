const {test}=require('node:test'),assert=require('node:assert/strict'),{createMemoryBudget}=require('../src/memory-budget.mjs');
test('reservation evicts reconstructible data first and never discards authority or leased resources',()=>{
 const b=createMemoryBudget(100),owner={},cache={},source={},events=[];b.set(cache,40,()=>events.push('cache'),owner);b.set(source,40,()=>events.push('source'),owner,'source',{authoritative:true});const lease=b.lease(source),reserved=b.reserve(50,{owner});assert(reserved);assert.deepEqual(events,['cache']);assert.equal(b.stats().reservedBytes,50);assert.equal(b.reserve(11),null);assert.equal(b.stats().bytes,40);reserved.release();reserved.release();lease.release();b.release(owner);assert.equal(b.stats().bytes,40);b.delete(source);assert.equal(b.stats().bytes,0);
});
test('failed admission rolls its reservation back, and release keeps leased caches alive',()=>{
 const b=createMemoryBudget(32),key={},owner={};b.set(key,32,()=>false,owner);assert.equal(b.reserve(1),null);assert.equal(b.stats().reservedBytes,undefined);const lease=b.lease(key);b.release(owner);assert.equal(b.stats().bytes,32);lease.release();b.delete(key);assert.equal(b.stats().entries,0);
});
