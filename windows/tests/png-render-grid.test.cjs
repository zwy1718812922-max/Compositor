const {test}=require('node:test'),assert=require('node:assert/strict'),{pngRenderChunks}=require('../src/png-render-grid.mjs');
test('stable PNG grid covers shape paints and enabled overlay paints',()=>{
 const {needsStablePNGGrid:needs}=require('../src/png-render-grid.mjs');
 for(const layer of [{type:'fill',fill:{kind:'gradient'}},{type:'shape',shape:{paint:{kind:'pattern'}}},{type:'shape',shape:{paint:{kind:'gradient'}}},{type:'raster',styles:{gradientOverlay:{enabled:true}}},{type:'group',styles:{patternOverlay:{enabled:true}}}])assert(needs({layers:[layer]}));
 for(const layer of [{type:'raster'},{type:'shape',shape:{paint:{kind:'solid'}}},{type:'raster',styles:{gradientOverlay:{enabled:false}}},{type:'raster',stylesEnabled:false,styles:{patternOverlay:{enabled:true}}}])assert(!needs({layers:[layer]}));
});
test('PNG fragments cover every pixel once across render and encoding boundaries',()=>{
 for(const [width,height,size,band] of [[1157,193,97,31],[513,137,211,113],[65,513,1000,137]]){const seen=new Uint8Array(width*height),grids=new Set();for(let y=0;y<height;y+=band)for(const {core:c,renderCore:r} of pngRenderChunks(width,height,y,Math.min(band,height-y),size,{stableGrid:true})){
  assert.equal(r.x%512,0);assert.equal(r.y%64,0);assert(c.x>=r.x&&c.y>=r.y&&c.x+c.width<=r.x+r.width&&c.y+c.height<=r.y+r.height);grids.add(JSON.stringify(r));for(let yy=c.y;yy<c.y+c.height;yy++)for(let x=c.x;x<c.x+c.width;x++)seen[yy*width+x]++;
 }assert(seen.every(n=>n===1));assert.equal(grids.size,Math.ceil(width/512)*Math.ceil(height/64));}
});
test('PNG single-tile and legacy paths retain their coordinate contracts',()=>{
 const small=[...pngRenderChunks(137,101,13,13,17,{stableGrid:true,singleTile:true})];assert(small.every(p=>p.renderCore.x===0&&p.renderCore.y===0&&p.renderCore.width===137&&p.renderCore.height===101));
 const legacy=[...pngRenderChunks(513,100,31,31,97)];assert.equal(legacy.length,6);assert(legacy.every(p=>p.core===p.renderCore));
});
