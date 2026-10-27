// Test-only Canvas filter oracle. Refuses to replace its original observations.
const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const output=path.resolve(__dirname,'../tests/fixtures/blur-oracles.json');
if(fs.existsSync(output))throw Error('Blur reference already frozen; refuse overwrite.');
const profile=path.resolve(__dirname,'../validation/blur-oracle-profile');fs.mkdirSync(profile,{recursive:true});app.setPath('userData',profile);app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});
 await window.loadURL('file:///E:/Compositor/windows/src/index.html');
 const result=await window.webContents.executeJavaScript(`(()=>{
  const source=document.createElement('canvas');source.width=96;source.height=80;const ctx=source.getContext('2d');
  ctx.fillStyle='rgba(31,87,197,.7)';ctx.fillRect(17,14,40,29);ctx.fillStyle='rgba(194,74,36,.4)';ctx.fillRect(42,30,28,24);ctx.fillStyle='#408017';ctx.fillRect(0,0,8,12);
  const encoded=bytes=>{let s='';for(const value of bytes)s+=String.fromCharCode(value);return btoa(s);};
  const cases=[];for(const sigma of [.1,.3,.5,.8,1,1.5,1.9,2,2.1,3,5,10,30,75]){const canvas=document.createElement('canvas');canvas.width=96;canvas.height=80;const c=canvas.getContext('2d');c.filter='blur('+sigma+'px)';c.drawImage(source,0,0);cases.push({sigma,output:encoded(c.getImageData(0,0,96,80).data),maxPremultipliedDifference:2,maxAlphaDifference:1});}
  return {width:96,height:80,input:encoded(ctx.getImageData(0,0,96,80).data),cases};
 })()`);
 result.source={electron:process.versions.electron,chromium:process.versions.chrome,appSha256:crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/app.js')).digest('hex')};fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:result.cases.length}));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
