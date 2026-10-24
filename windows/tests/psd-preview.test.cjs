const {test}=require('node:test'),assert=require('node:assert/strict');
const {readPsd}=require('ag-psd');
const {readPsdPreview}=require('../psd.cjs');
const {psdFixture,bitmap}=require('./psd-fixture.cjs');

for(const alpha of [0,1,32,128,254,255])test('PSD preview matches standard composite decoding at alpha '+alpha,()=>{
 const image=bitmap(8,6,[20,80,140,alpha]),bytes=psdFixture({imageData:image,children:[{name:'edge',imageData:image}]}),before=Buffer.from(bytes);
 const expected=readPsd(bytes,{useImageData:true,skipLayerImageData:true,skipThumbnail:true}).imageData;
 const actual=readPsdPreview(bytes);assert.equal(actual.width,8);assert.equal(actual.height,6);assert.deepEqual(actual.pixels.data,expected.data);assert.deepEqual(bytes,before);
});

test('CMYK preview keeps its separate profile conversion and composite alpha',()=>{
 const {writeCmykPsd}=require('../cmyk-psd.cjs');
 // Deterministic conversion stub tests channel plumbing, not real ICC accuracy.
 const profile={bytes:Buffer.alloc(128),toCmyk(rgb){const out=new Uint8Array(rgb.length/3*4);for(let i=0;i<rgb.length/3;i++)for(let c=0;c<3;c++)out[i*4+c]=255-rgb[i*3+c];return out;},toRgb(ink){const out=new Uint8Array(ink.length/4*3);for(let i=0;i<ink.length/4;i++)for(let c=0;c<3;c++)out[i*3+c]=255-ink[i*4+c];return out;}};
 const image=bitmap(8,6,[20,80,140,128]),rgb=psdFixture({imageData:image,children:[{name:'edge',imageData:image}]}),bytes=writeCmykPsd(rgb,image,profile);
 assert.deepEqual(readPsdPreview(bytes,profile).pixels.data,image.data);
});
