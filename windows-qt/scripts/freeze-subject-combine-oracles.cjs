const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const sourcePath='E:/Compositor/windows/src/cutout.js',source=fs.readFileSync(sourcePath,'utf8');
const start=source.indexOf(' function refined(){'),end=source.indexOf('\n function ',start+1);
if(start<0||end<0)throw Error('Cannot isolate refined');
const output=path.resolve(__dirname,'../tests/fixtures/subject-combine-oracles.json');if(fs.existsSync(output))throw Error('References already frozen');
app.setPath('userData',path.resolve(__dirname,'../validation/subject-combine-profile'));app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});
 await window.loadURL('file:///E:/Compositor/windows/src/index.html');
 const result=await window.webContents.executeJavaScript(`(async()=>{
 const editor=await import('file:///E:/Compositor/windows/src/editor.js');const {canvas,localPoint,maskSurface}=editor;const {affine,inverse}=await import('file:///E:/Compositor/windows/src/affine.mjs');
 const memoryBudget={reserve:()=>({release(){}})};let session;const state={project:()=>session.project};const $=id=>id==='cutout-combine'?{checked:true}:{value:0};
 ${source.slice(start,end)}
 const cases=[];
 for(const transform of [{x:8,y:7,scale:1,rotation:0},{x:-9,y:11,scale:1,rotation:0},{x:8,y:7,scale:2,rotation:0},{x:58,y:7,scale:1,rotation:90},{x:9,y:11,scale:1.2,scaleY:.8,rotation:17,skew:12}])for(const density of [1,.4])for(const feather of [0,2])for(const defaultColor of [0,255]){
  const project={width:96,height:80,resolution:300,colorSpace:'sRGB',colorMode:'RGB',layers:[],_backend:'cpu'};
  const layer=editor.rasterLayer('Subject',64,48,'#888888');Object.assign(layer,transform);const previous=canvas(35,29),p=previous.getContext('2d');p.fillStyle='#333333';p.fillRect(0,0,35,29);p.fillStyle='#eeeeee';p.fillRect(5,4,23,20);
  layer.mask={canvas:previous,x:19,y:16,scale:1,rotation:0,density,feather,defaultColor,enabled:true,linked:false};project.layers=[layer];project.activeId=layer.id;
  const mask=canvas(64,48),ctx=mask.getContext('2d'),gradient=ctx.createLinearGradient(0,0,64,48);gradient.addColorStop(0,'#222222');gradient.addColorStop(1,'#dddddd');ctx.fillStyle=gradient;ctx.fillRect(0,0,64,48);session={mask,project,layer};const png=refined().toDataURL().split(',')[1],serialized=editor.serialize(project);serialized.version=15;
  cases.push({name:'case-'+cases.length,project:serialized,input:mask.toDataURL().split(',')[1],png});editor.releaseRasterPixels(project);
 }
 return {cases};})()`);
 result.sources=['cutout.js','editor.js','affine.mjs'].map(name=>({path:name,sha256:crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/'+name)).digest('hex')}));result.electron=process.versions.electron;
 fs.writeFileSync(output,JSON.stringify(result));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
