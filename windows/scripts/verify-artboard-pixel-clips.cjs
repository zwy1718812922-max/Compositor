const assert=require('node:assert/strict'),fs=require('node:fs/promises'),path=require('node:path');
const {launchValidationHost,root}=require('./lib/validation-host.cjs');
(async()=>{
 const folder=(await fs.readFile(path.join(root,'validation/architecture-upgrade/latest-p3-artboard.txt'),'utf8')).replace(/^\uFEFF/,'').trim(),baseline=process.argv.includes('--baseline'),host=await launchValidationHost({folder,electronHost:process.argv.includes('--electron')}),{page,label}=host;
 try{const result=await page.evaluate(async()=>{
  const e=await import('./editor.js'),{renderPreview,releasePreview}=await import('./render-preview.js'),{setupBackgroundPreview}=await import('./background-preview.js'),{exportPNG}=await import('./tiled-export.js'),{memoryBudget}=await import('./memory-budget.mjs');
  const pixels=c=>c.getContext('2d').getImageData(0,0,c.width,c.height).data,hash=async data=>[...new Uint8Array(await crypto.subtle.digest('SHA-256',data))].map(n=>n.toString(16).padStart(2,'0')).join('');
  function diff(a,b){let raw=0,changed=0;for(let i=0;i<a.length;i++){raw=Math.max(raw,Math.abs(a[i]-b[i]));if(a[i]!==b[i])changed++;}return{raw,changed};}
  const rows=[],worker=setupBackgroundPreview();
  try{for(const kind of ['adjustment','passthrough','backdrop','nested-artboard'])for(const alpha of [1,.6])for(const boardBackground of ['transparent','#edf1fa'])for(const scale of [.5,1,1.25]){
   const bg={...e.baseLayer('Backdrop','fill'),id:'bg',width:96,height:64,fill:{kind:'solid',color:'#42668a',alpha}},board={...e.groupLayer('Board'),id:'board',x:16,y:12,artboard:{width:32,height:24,background:boardBackground}},sub={...e.groupLayer('Nested'),id:'sub',parentId:'board',opacity:kind==='backdrop'?.55:1},child={...e.baseLayer('Child','fill'),id:'child',parentId:kind==='adjustment'?'board':'sub',x:8,y:8,width:64,height:48,fill:{kind:'solid',color:'#ec7436',alpha:.6}},adjust={...e.baseLayer('Invert','adjustment'),id:'adjust',parentId:child.parentId,opacity:.7,adjustment:{kind:'invert',values:{}}};
   if(kind==='nested-artboard')Object.assign(sub,{x:8,y:8,artboard:{width:64,height:40,background:'transparent'}});
   const p={width:96,height:64,layers:[bg,child,adjust,...(kind==='adjustment'?[]:[sub]),board]},target=e.canvas(1,1),other=e.canvas(1,1),view={scale,pixelRatio:1,pan:{x:0,y:0},width:160,height:120,matchDisplay:true,backend:'canvas2d'};memoryBudget.activate(p);
   try{
    renderPreview(target,p,undefined,true,view);const actual=pixels(target),expected=e.canvas(target.width,target.height),ctx=expected.getContext('2d');ctx.fillStyle=`rgba(66,102,138,${alpha})`;ctx.fillRect(0,0,expected.width,expected.height);
    const before=pixels(expected),left=16*scale,top=12*scale,right=48*scale,bottom=36*scale;
    ctx.save();ctx.beginPath();ctx.rect(left,top,right-left,bottom-top);ctx.clip();if(boardBackground!=='transparent'){ctx.fillStyle=boardBackground;ctx.fillRect(left,top,right-left,bottom-top);}const groupBefore=pixels(expected);ctx.globalAlpha=.6;ctx.fillStyle='#ec7436';ctx.fillRect(8*scale,8*scale,64*scale,48*scale);ctx.restore();
    const im=ctx.getImageData(0,0,expected.width,expected.height);for(let y=top;y<bottom;y++)for(let x=left;x<right;x++){const i=(y*expected.width+x)*4;for(let c=0;c<3;c++)im.data[i+c]=im.data[i+c]*.3+(255-im.data[i+c])*.7;}
    ctx.putImageData(im,0,0);
    if(kind==='backdrop'){const after=pixels(expected),mixed=ctx.createImageData(expected.width,expected.height);mixed.data.set(groupBefore);for(let y=top;y<bottom;y++)for(let x=left;x<right;x++){const i=(y*expected.width+x)*4,a=groupBefore[i+3]/255,b=after[i+3]/255,out=a*.45+b*.55;for(let c=0;c<3;c++)mixed.data[i+c]=out?(groupBefore[i+c]*a*.45+after[i+c]*b*.55)/out:0;mixed.data[i+3]=out*255;}ctx.putImageData(mixed,0,0);}
    const reference=pixels(expected),output=await worker.render(p,view);other.width=target.width;other.height=target.height;other.getContext('2d').drawImage(output.bitmap,0,0);output.bitmap.close();const row={kind,alpha,boardBackground,scale,reference:diff(actual,reference),worker:diff(pixels(other),reference),cpuHash:await hash(actual),referenceHash:await hash(reference)};
    let outside=0;for(let y=0;y<target.height;y++)for(let x=0;x<target.width;x++)if(x<left||x>=right||y<top||y>=bottom){const i=(y*target.width+x)*4;for(let c=0;c<4;c++)if(actual[i+c]!==before[i+c])outside++;}row.outsideChanged=outside;
    const clip={x:12*scale,y:8*scale,width:48*scale,height:32*scale};renderPreview(target,p,undefined,true,{...view,clip,patch:true});const patchReference=e.canvas(clip.width,clip.height);patchReference.getContext('2d').drawImage(expected,clip.x,clip.y,clip.width,clip.height,0,0,clip.width,clip.height);row.patch=diff(pixels(target),pixels(patchReference));
    renderPreview(target,p,undefined,true,view);renderPreview(target,p,undefined,true,{...view,clip});row.dirty=diff(pixels(target),reference);
    if(scale===1){const png=await exportPNG(p,{tileSize:19,bandHeight:11,backend:'canvas2d'}),bitmap=await createImageBitmap(png.blob);other.width=expected.width;other.height=expected.height;other.getContext('2d').drawImage(bitmap,0,0);bitmap.close();row.png=diff(pixels(other),reference);}
    const sibling={...e.baseLayer('Outside sibling','fill'),id:'top',x:60,y:40,width:16,height:8,fill:{kind:'solid',color:'#25a6d4',alpha:1}};p.layers.push(sibling);renderPreview(target,p,undefined,true,view);ctx.fillStyle='#25a6d4';ctx.fillRect(60*scale,40*scale,16*scale,8*scale);row.sibling=diff(pixels(target),pixels(expected));
    p.layers.push({...e.baseLayer('Root invert','adjustment'),id:'root-adjust',adjustment:{kind:'invert',values:{}}});renderPreview(target,p,undefined,true,view);const global=ctx.getImageData(0,0,expected.width,expected.height);for(let i=0;i<global.data.length;i+=4)for(let c=0;c<3;c++)global.data[i+c]=255-global.data[i+c];ctx.putImageData(global,0,0);row.rootAdjustment=diff(pixels(target),pixels(expected));
    rows.push(row);expected.width=expected.height=patchReference.width=patchReference.height=1;
   }finally{worker.release(p);releasePreview(p);memoryBudget.release(p);target.width=target.height=other.width=other.height=1;}
  }}finally{worker.clear();}
  return{rows,remainingBytes:memoryBudget.stats().bytes};
 });result.errors=host.errors;await fs.writeFile(path.join(folder,label+(baseline?'-baseline':'-final')+'.json'),JSON.stringify(result,null,2));assert.deepEqual(host.errors,[]);assert.equal(result.remainingBytes,0);
 if(!baseline)for(const row of result.rows){assert.equal(row.outsideChanged,0,JSON.stringify(row));for(const key of ['reference','worker','patch','dirty','png','sibling','rootAdjustment'])if(row[key])assert.equal(row[key].raw,0,JSON.stringify({key,...row}));}
 console.log(JSON.stringify({host:label,baseline,cases:result.rows.length,png:result.rows.filter(r=>r.png).length,failures:result.rows.filter(r=>r.reference.changed).length,outside:result.rows.filter(r=>r.outsideChanged).length,remainingBytes:result.remainingBytes}));
 }finally{await host.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
