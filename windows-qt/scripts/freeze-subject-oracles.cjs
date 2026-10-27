const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const sourcePath='E:/Compositor/windows/src/cutout.js',source=fs.readFileSync(sourcePath,'utf8');
const start=source.indexOf(' function refined(){'),end=source.indexOf('\n function ',start+1);
if(start<0||end<0)throw Error('Cannot isolate the existing refined function');
const refinedSource=source.slice(start,end);
const output=path.resolve(__dirname,'../tests/fixtures/subject-oracles.json');
if(fs.existsSync(output))throw Error('Subject references already frozen');
app.setPath('userData',path.resolve(__dirname,'../validation/subject-oracle-profile'));
app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});
 const page=path.resolve(__dirname,'../validation/subject-oracle-page.html');fs.writeFileSync(page,'<!doctype html><meta charset="utf-8">');await window.loadFile(page);
 const result=await window.webContents.executeJavaScript(`(()=>{
 const canvas=(w,h)=>Object.assign(document.createElement('canvas'),{width:w,height:h});
 const memoryBudget={reserve:()=>({release(){}})};let session,options;
 const $=id=>id==='cutout-combine'?{checked:false}:{value:options[id]};
 ${refinedSource}
 const cases=[];
 for(const [width,height] of [[72,54],[530,37]]){
  const mask=canvas(width,height),ctx=mask.getContext('2d'),data=ctx.createImageData(width,height);
  for(let y=0;y<height;y++)for(let x=0;x<width;x++){const i=(y*width+x)*4,v=Math.max(0,Math.min(255,Math.round(128+90*Math.sin(x*.13)+75*Math.cos(y*.21))));data.data[i]=data.data[i+1]=data.data[i+2]=v;data.data[i+3]=255;}
  ctx.putImageData(data,0,0);session={mask,project:{},layer:{}};
  for(const edge of [-20,-4,-1,0,1,4,20])for(const feather of [0,.5,2,7]){
   options={'cutout-edge':edge,'cutout-feather':feather};const result=refined();
   cases.push({width,height,edge,feather,input:mask.toDataURL().split(',')[1],png:result.toDataURL().split(',')[1]});
  }
 }
 return {cases};})()`);
 result.source={path:sourcePath,sha256:crypto.createHash('sha256').update(source).digest('hex')};result.electron=process.versions.electron;result.chromium=process.versions.chrome;
 fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:result.cases.length}));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
