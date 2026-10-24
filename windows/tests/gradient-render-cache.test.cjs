const {test}=require('node:test'),assert=require('node:assert/strict');
const {createGradientLookupCache}=require('../src/gradient-lookup-cache.mjs'),{createMemoryBudget}=require('../src/memory-budget.mjs'),{gradientRasterWindow}=require('../src/gradient-raster-window.mjs');
test('gradient lookups reuse content within an owner and release with its budget',()=>{
 const budget=createMemoryBudget(1024),cache=createGradientLookupCache(budget),a={},b={};let builds=0;const build=()=>{builds++;return new Uint8ClampedArray(16);},first=cache.get(a,'stops',build);assert.equal(cache.get(a,'stops',build),first);assert.notEqual(cache.get(b,'stops',build),first);assert.equal(builds,2);assert.equal(cache.stats(a).hits,1);budget.release(a);assert.equal(cache.stats(a).entries,0);assert.equal(budget.stats(a).bytes,0);cache.clear(b);assert.equal(budget.stats().bytes,0);
});
test('gradient LRU and insufficient-budget paths do not invalidate borrowed tables',()=>{
 const budget=createMemoryBudget(100),cache=createGradientLookupCache(budget,{limit:25}),owner={},build=()=>new Uint8ClampedArray([1,2,3,4,5,6,7,8]);const first=cache.get(owner,'a',build);cache.get(owner,'b',build);cache.get(owner,'c',build);assert(cache.stats(owner).entries<=2);assert.deepEqual([...first],[1,2,3,4,5,6,7,8]);budget.setLimit(0);assert.equal(cache.stats(owner).bytes,0);assert.deepEqual([...cache.get(owner,'d',build)],[1,2,3,4,5,6,7,8]);assert.equal(budget.stats().bytes,0);
});
test('raster windows preserve fractional device phase and clip to the target',()=>{
 const size={width:1024,height:768},matrix={a:1,b:0,c:0,d:1,e:201.3,f:130.7},rect={x:0,y:0,width:192,height:128};assert.deepEqual(gradientRasterWindow(size,matrix,rect),{x:200,y:129,width:195,height:131});assert.deepEqual(gradientRasterWindow(size,{...matrix,e:-10,f:-20},rect),{x:0,y:0,width:183,height:109});assert.deepEqual(gradientRasterWindow(size,matrix),{x:0,y:0,width:1024,height:768});
});
test('raster windows include rotated/flipped corners and safely handle offscreen fills',()=>{
 const size={width:100,height:80},rect={x:0,y:0,width:20,height:10};assert.deepEqual(gradientRasterWindow(size,{a:0,b:1,c:-1,d:0,e:30,f:5},rect),{x:19,y:4,width:12,height:22});const empty=gradientRasterWindow(size,{a:-1,b:0,c:0,d:1,e:-50,f:0},rect);assert.equal(empty.width,0);
});
