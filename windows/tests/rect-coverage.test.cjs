const {test}=require('node:test'),assert=require('node:assert/strict'),{rectCoverage}=require('../src/rect-coverage.mjs');
const matrix={a:1,b:0,c:0,d:1,e:0,f:0};
test('fractional rectangle bands have analytic corner coverage and preserve total area',()=>{
 const parts=rectCoverage({x:0,y:0,width:183.5,height:90.5},matrix);assert.equal(parts.length,4);assert.deepEqual(parts.at(-1),{x:183,y:90,width:1,height:1,coverage:.25});assert.equal(parts.reduce((sum,p)=>sum+p.width*p.height*p.coverage,0),183.5*90.5);
});
test('subpixel rectangles, negative coordinates and flips never overlap coverage',()=>{
 for(const [rect,m] of [[{x:0,y:0,width:.2,height:.3},{...matrix,e:.1,f:.2}],[{x:0,y:0,width:2.5,height:1.5},{...matrix,a:-1,d:-1,e:.2,f:.3}]]){const parts=rectCoverage(rect,m),seen=new Set();for(const p of parts){assert(p.coverage>0&&p.coverage<=1);for(let y=p.y;y<p.y+p.height;y++)for(let x=p.x;x<p.x+p.width;x++){assert(!seen.has(x+','+y));seen.add(x+','+y);}}assert(Math.abs(parts.reduce((sum,p)=>sum+p.width*p.height*p.coverage,0)-rect.width*rect.height*Math.abs(m.a*m.d))<1e-10);}
});
test('integer, rotated and sheared rectangles preserve the existing drawing path',()=>{
 const rect={x:0,y:0,width:10,height:20};assert.equal(rectCoverage(rect,matrix),null);assert.equal(rectCoverage(rect,{...matrix,b:.2}),null);assert.equal(rectCoverage(rect,{...matrix,c:.2}),null);assert.equal(rectCoverage(rect,{...matrix,e:NaN}),null);
});
