const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path');
const anisotropic=process.argv.includes('--anisotropic');
const output=path.resolve(__dirname,anisotropic?'../tests/fixtures/resampling-anisotropic-oracles.json':'../tests/fixtures/resampling-oracles.json');
if(fs.existsSync(output))throw Error('Resampling reference already frozen');
const profile=path.resolve(__dirname,'../validation/resampling-oracle-profile');fs.mkdirSync(profile,{recursive:true});app.setPath('userData',profile);app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false}});await window.loadURL('about:blank');
 const result=await window.webContents.executeJavaScript(`(()=>{
  const width=31,height=23,source=document.createElement('canvas');source.width=width;source.height=height;const ctx=source.getContext('2d'),input=ctx.createImageData(width,height);let seed=97123;for(let i=0;i<input.data.length;i++){seed^=seed<<13;seed^=seed>>>17;seed^=seed<<5;input.data[i]=seed&255;}ctx.putImageData(input,0,0);
  const encoded=bytes=>{let str='';for(const value of bytes)str+=String.fromCharCode(value);return btoa(str);},cases=[];
  for(const method of ['nearest','bilinear','bicubic'])for(const [w,h] of ${JSON.stringify(anisotropic?[[63,5],[7,41],[16,23],[31,12],[30,22],[5,5],[12,8],[62,46],[1,63],[63,1]]:[[7,5],[15,11],[63,41],[1,1],[31,23]])}){const c=document.createElement('canvas');c.width=w;c.height=h;const p=c.getContext('2d');p.imageSmoothingEnabled=method!=='nearest';p.imageSmoothingQuality=method==='bicubic'?'high':'low';p.drawImage(source,0,0,w,h);cases.push({method,width:w,height:h,rgba:encoded(p.getImageData(0,0,w,h).data),maxAlphaDifference:1,maxPremultipliedDifference:2});}
  return {width,height,input:encoded(ctx.getImageData(0,0,width,height).data),cases};})()`);
 result.source={electron:process.versions.electron,chromium:process.versions.chrome};fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:result.cases.length}));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
