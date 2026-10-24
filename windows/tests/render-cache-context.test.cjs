const {test}=require('node:test'),assert=require('node:assert/strict');
const {renderCacheContext:key}=require('../src/render-cache-context.mjs');
test('surface context invalidates on backend, scale, proof and working color changes',()=>{
 const p={colorMode:'RGB',colorSpace:'sRGB'},initial=key(p);assert.equal(key(p),initial);for(const options of [{backend:'canvas2d'},{scale:.5},{proof:false}])assert.notEqual(key(p,options),initial);assert.notEqual(key({...p,colorMode:'CMYK'}),initial);assert.notEqual(key({...p,colorSpace:'other'}),initial);
});
test('profile mutation invalidates even when its object identity is reused',()=>{
 const p={colorProfile:{data:'original'}},before=key(p);assert.equal(key(p),before);p.colorProfile.data='replacement';assert.notEqual(key(p),before);assert.equal(key(p),key(p));
});
