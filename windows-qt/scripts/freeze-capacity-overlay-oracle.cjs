// Test-only reference from the unchanged browser effect implementation.
const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const output=path.resolve(__dirname,'../tests/fixtures/capacity-overlay-oracle.json');
if(fs.existsSync(output))throw Error('Reference already frozen; refuse overwrite.');
app.setPath('userData',path.resolve(__dirname,'../validation/capacity-overlay-oracle-profile'));app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});
 await window.loadURL('file:///E:/Compositor/windows/src/index.html');
 const result=await window.webContents.executeJavaScript(`(async()=>{
  const {applyEffects}=await import('file:///E:/Compositor/windows/src/effects.js');
  const canvas=document.createElement('canvas');canvas.width=256;canvas.height=1;const context=canvas.getContext('2d'),image=context.createImageData(256,1);
  for(let i=0;i<256;i++)image.data.set([i,i,i,255],i*4);context.putImageData(image,0,0);
  const effect={enabled:true,color:'#27659f',opacity:.25,blend:'source-over'};
  const output=applyEffects(canvas,{styles:{colorOverlay:effect}}).getContext('2d').getImageData(0,0,256,1).data;
  return {effect,rgbaLookup:Array.from(output),scope:'All 256 opaque input channel values, actual unchanged applyEffects and Canvas output.'};
 })()`);
 result.sources={};for(const file of ['effects.js','effect-model.mjs'])result.sources[file]=crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/'+file)).digest('hex');
 result.electron=process.versions.electron;fs.writeFileSync(output,JSON.stringify(result));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
