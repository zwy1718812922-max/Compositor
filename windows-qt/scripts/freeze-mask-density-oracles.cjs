// Test-only lookup from the unchanged editor's actual maskSurface implementation.
const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const output=path.resolve(__dirname,'../tests/fixtures/mask-density-oracles.json');
if(fs.existsSync(output))throw Error('Mask density references already frozen; refuse overwrite.');
app.setPath('userData',path.resolve(__dirname,'../validation/mask-density-oracle-profile'));
app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});
 await window.loadURL('file:///E:/Compositor/windows/src/index.html');
 const result=await window.webContents.executeJavaScript(`(async()=>{
  const {maskSurface,invalidateAppearance}=await import('file:///E:/Compositor/windows/src/editor.js');
  const source=document.createElement('canvas');source.width=256;source.height=1;
  const context=source.getContext('2d'),image=context.createImageData(256,1);
  for(let gray=0;gray<256;gray++)image.data.set([gray,gray,gray,255],gray*4);context.putImageData(image,0,0);
  const project={width:256,height:1,layers:[]},cases=[];
  for(const density of [.25,.75,1]){
   const mask={canvas:source,x:0,y:0,scale:1,scaleY:1,rotation:0,skew:0,defaultColor:255,density,feather:0};
   const data=maskSurface(project,mask).getContext('2d').getImageData(0,0,256,1).data;
   cases.push({density,alpha:Array.from({length:256},(_,gray)=>data[gray*4+3])});invalidateAppearance(mask);
  }
  return {cases,scope:'All grayscale byte values at three densities, actual unchanged maskSurface/Canvas output; preserves weighted-luminance floating-point order.'};
 })()`);
 result.sources={};for(const file of ['editor.js','affine.mjs'])result.sources[file]=crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/'+file)).digest('hex');
 result.electron=process.versions.electron;fs.writeFileSync(output,JSON.stringify(result));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
