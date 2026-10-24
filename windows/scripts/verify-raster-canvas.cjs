const {launchValidationHost,root}=require('./lib/validation-host.cjs'),fs=require('node:fs/promises'),path=require('node:path'),assert=require('node:assert/strict');
(async()=>{
 const folder=path.join(root,'validation/architecture-upgrade/raster-canvas-20261024'),host=await launchValidationHost({folder,electronHost:process.argv.includes('--electron')});try{
  const result=await host.page.evaluate(async()=>{
   const {createPixelCanvas,clonePixelCanvas,disposePixelCanvas}=await import('./raster-canvas.js'),{drawRaster}=await import('./raster-access.js'),{memoryBudget}=await import('./memory-budget.mjs');const rows=[];
   for(const kind of ['rect','transform','stroke','fractional-stroke','clip','mask','gradient','image','blur','arc','copy','wide-mask','empty-mask','outside-mask']){
    const native=document.createElement('canvas');native.width=1157;native.height=689;const paged=createPixelCanvas(1157,689,{force:true}),source=document.createElement('canvas');source.width=source.height=128;const sc=source.getContext('2d');sc.fillStyle='#4080c0';sc.fillRect(0,0,128,128);sc.fillStyle='rgba(240,120,30,.4)';sc.fillRect(21,31,60,40);
    for(const target of [native,paged]){const c=target.getContext('2d');c.fillStyle='#c08040';c.fillRect(450,450,200,150);c.save();
     if(kind==='rect'){c.fillStyle='rgba(30,120,210,.7)';c.fillRect(500,500,80,80);c.clearRect(505,505,11,21);}
     if(kind==='transform'){c.translate(512,512);c.rotate(.2);c.scale(1.2,.8);c.fillStyle='#356bbc';c.fillRect(-30,-50,100,80);}
     if(kind==='stroke'){c.beginPath();c.moveTo(490,480);c.lineTo(560,550);c.lineWidth=19;c.lineCap='round';c.strokeStyle='#dd8844';c.stroke();}
     if(kind==='fractional-stroke'){c.beginPath();c.moveTo(490.3,480.7);c.lineTo(560.6,550.2);c.lineWidth=19.4;c.lineCap='round';c.strokeStyle='#dd8844';c.stroke();}
     if(kind==='clip'){c.beginPath();c.rect(495,495,70,70);c.clip();c.translate(20,30);c.fillStyle='#2244aa';c.fillRect(450,450,100,100);}
     if(kind==='mask'){c.globalCompositeOperation='destination-in';c.fillStyle='rgba(255,255,255,.6)';c.fillRect(500,500,100,100);}
     if(kind==='gradient'){const g=c.createLinearGradient(480,480,570,570);g.addColorStop(0,'#4080c0');g.addColorStop(1,'#ffaa44');c.fillStyle=g;c.fillRect(480,480,100,100);}
     if(kind==='image')c.drawImage(source,475,475,160,160);
     if(kind==='blur'){c.filter='blur(5px)';c.drawImage(source,475,475,160,160);}
     if(kind==='arc'){c.beginPath();c.moveTo(480,480);c.arc(540,520,35,0,Math.PI);c.lineTo(580,570);c.arcTo(600,600,500,600,20);c.closePath();c.fillStyle='#2255aa';c.fill();}
     if(kind==='copy'){c.globalCompositeOperation='copy';c.fillStyle='#2255aa';c.fillRect(30,30,20,20);}
     if(kind==='wide-mask'){c.fillStyle='#c08040';c.fillRect(30,30,20,20);c.globalCompositeOperation='destination-in';c.fillStyle='rgba(255,255,255,.6)';c.fillRect(500,500,100,100);}
     if(kind==='empty-mask'||kind==='outside-mask'){const mask=createPixelCanvas(1157,689,{force:true});try{if(kind==='outside-mask')mask.getContext('2d').fillRect(0,0,1157,689);c.globalCompositeOperation='destination-in';drawRaster(c,mask,kind==='outside-mask'?5000:0,0);}finally{disposePixelCanvas(mask);}}
     c.restore();
    }
    const a=native.getContext('2d').getImageData(0,0,1157,689).data,b=paged.getContext('2d').getImageData(0,0,1157,689).data;let changed=0,alpha=0,premult=0,alphaPoint;for(let at=0;at<a.length;at+=4){let mismatch=false;for(let c=0;c<4;c++)mismatch||=a[at+c]!==b[at+c];if(mismatch)changed++;if(Math.abs(a[at+3]-b[at+3])>alpha){alpha=Math.abs(a[at+3]-b[at+3]);alphaPoint={x:at/4%1157,y:Math.floor(at/4/1157),reference:[...a.slice(at,at+4)],actual:[...b.slice(at,at+4)]};}for(let c=0;c<3;c++)premult=Math.max(premult,Math.abs(a[at+c]*a[at+3]/255-b[at+c]*b[at+3]/255));}
    const clone=clonePixelCanvas(paged),before=paged.readRegion({x:500,y:500,width:1,height:1}).data[0];clone.getContext('2d').fillStyle='#000000';clone.getContext('2d').fillRect(500,500,1,1);const isolated=paged.readRegion({x:500,y:500,width:1,height:1}).data[0]===before;rows.push({kind,changed,alpha,premult,alphaPoint,isolated,source:paged.stats()});disposePixelCanvas(clone);disposePixelCanvas(paged);source.width=source.height=native.width=native.height=1;
   }return {rows,remainingBytes:memoryBudget.stats().bytes};
  });result.errors=host.errors;await fs.writeFile(path.join(folder,host.label+'-result.json'),JSON.stringify(result,null,2));console.log(JSON.stringify(result));assert.equal(result.remainingBytes,0);assert.deepEqual(host.errors,[]);for(const row of result.rows){assert(row.isolated);assert.equal(row.alpha,0,JSON.stringify(row));assert(row.premult<=2,JSON.stringify(row));if(['rect','clip','mask'].includes(row.kind))assert.equal(row.changed,0,JSON.stringify(row));}
 }finally{await host.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
