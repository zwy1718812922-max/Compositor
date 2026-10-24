const {test}=require('node:test'),assert=require('node:assert/strict');
const {applyCurves}=require('../src/filter-color.mjs'),{captureLUT,sameLUT,lutSnapshotBytes}=require('../src/lut-snapshot.mjs');
test('curve lookup follows nested point edits and channel insertion/removal',()=>{
 const points={rgb:[[0,0],[255,255]]},source=()=>new Uint8ClampedArray([80,140,210,123]),fresh=()=>applyCurves(source(),structuredClone(points));applyCurves(source(),points);
 points.rgb[0][1]=45;assert.deepEqual(applyCurves(source(),points),fresh());points.red=[[0,0],[255,200]];assert.deepEqual(applyCurves(source(),points),fresh());delete points.red;assert.deepEqual(applyCurves(source(),points),fresh());assert.equal(applyCurves(source(),points)[3],123);
});
test('LUT snapshots distinguish sample/domain mutations and accept equivalent replacement arrays',()=>{
 const lut={size:2,name:'Test',min:[0,0,0],max:[1,1,1],data:Array.from({length:24},(_,n)=>n/24)},copy=captureLUT(lut);assert(sameLUT(copy,structuredClone(lut)));lut.data[23]=.875;assert(!sameLUT(copy,lut));lut.data[23]=23/24;lut.min[0]=-.1;assert(!sameLUT(copy,lut));lut.min[0]=0;lut.max[1]=2;assert(!sameLUT(copy,lut));lut.max[1]=1;lut.data=[...lut.data];assert(sameLUT(copy,lut));assert.equal(lutSnapshotBytes(copy),(24+6)*8+8);
});
test('LUT snapshots own their data, including in-place replacement of size and name',()=>{
 const lut={size:2,name:'A',min:[0,0,0],max:[1,1,1],data:Array(24).fill(0)},copy=captureLUT(lut);lut.data.fill(1);assert(copy.data.every(v=>v===0));lut.data.fill(0);lut.size=3;assert(!sameLUT(copy,lut));lut.size=2;lut.name='B';assert(!sameLUT(copy,lut));
});
