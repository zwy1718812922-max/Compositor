const {test}=require('node:test'),assert=require('node:assert/strict');
const {numericScrubValue:value}=require('../src/numeric-scrub-value.mjs');
test('degree drags move one integer step over a deliberate distance and preserve bounds',()=>{
 const degree={initial:3,step:1,min:1,max:11,pixelsPerStep:12};
 assert.equal(value(degree,4),'3');assert.equal(value(degree,12),'4');assert.equal(value(degree,-12),'2');assert.equal(value(degree,36),'6');assert.equal(value(degree,1000),'11');assert.equal(value(degree,-1000),'1');
 assert.equal(value(degree,12,{shiftKey:true}),'3');assert.equal(value(degree,120,{shiftKey:true}),'4');assert.equal(value(degree,12,{altKey:true}),'11');
});
test('ordinary decimal fields keep existing sensitivity, fine adjustment and exact input precision',()=>{
 const width={initial:20,step:.1,min:0,max:500};assert.equal(value(width,25),'22.5');assert.equal(value(width,25,{shiftKey:true}),'20.3');assert.equal(value(width,-500),'0.0');assert.equal(value({initial:0,step:1e-3},1),'0.001');
});
