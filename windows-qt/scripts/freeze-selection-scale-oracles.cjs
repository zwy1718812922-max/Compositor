const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path');
const boundary=process.argv.includes('--boundary'),width=boundary?1024:11,height=boundary?3:7;
const output=path.resolve(__dirname,boundary?'../tests/fixtures/selection-scale-boundary-oracles.json':'../tests/fixtures/selection-scale-oracles.json');
if(fs.existsSync(output))throw Error('Selection scale reference already frozen');
const profile=path.resolve(__dirname,'../validation/selection-scale-profile');fs.mkdirSync(profile,{recursive:true});app.setPath('userData',profile);app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false}});
 await window.loadURL('about:blank');
 const result=await window.webContents.executeJavaScript(`(()=>{
 const width=${width},height=${height};const source=document.createElement('canvas');source.width=width;source.height=height;const ctx=source.getContext('2d');const pixels=ctx.createImageData(width,height);for(let i=0;i<width*height;i++){pixels.data[i*4]=pixels.data[i*4+1]=pixels.data[i*4+2]=255;pixels.data[i*4+3]=(i*71)%256;}ctx.putImageData(pixels,0,0);
 const encoded=bytes=>{let str='';for(const value of bytes)str+=String.fromCharCode(value);return btoa(str);},cases=[];
 for(const [width,height] of ${JSON.stringify(boundary?[[12000,17]]:[[13,11],[17,8],[33,21],[503,401],[1024,683]])}){const c=document.createElement('canvas');c.width=width;c.height=height;const context=c.getContext('2d');context.imageSmoothingEnabled=false;context.drawImage(source,0,0,width,height);const data=context.getImageData(0,0,width,height).data;cases.push({width,height,alpha:encoded(Uint8Array.from({length:width*height},(_,i)=>data[i*4+3]))});}
 return {width,height,input:encoded(Uint8Array.from({length:width*height},(_,i)=>pixels.data[i*4+3])),cases};})()`);
 result.source={electron:process.versions.electron,chromium:process.versions.chrome};fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:result.cases.length}));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
