// Test-only browser oracle. It never participates in the native product runtime.
const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const output=path.resolve(__dirname,'../tests/fixtures/effects-blur-oracles.json');
if(fs.existsSync(output))throw Error('Reference already frozen; refuse overwrite.');
const profile=path.resolve(__dirname,'../validation/effects-blur-oracle-profile');fs.mkdirSync(profile,{recursive:true});app.setPath('userData',profile);
app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});
 await window.loadURL('file:///E:/Compositor/windows/src/index.html');
 const result=await window.webContents.executeJavaScript(`(async()=>{
  const editor=await import('file:///E:/Compositor/windows/src/editor.js');
  const {defaultEffect}=await import('file:///E:/Compositor/windows/src/effect-model.mjs');
  const {curveSettings}=await import('file:///E:/Compositor/windows/src/curve-model.mjs');
  const cases=[];
  function pixels(name,color,box){const layer=editor.rasterLayer(name,96,80);const context=layer.canvas.getContext('2d');context.fillStyle=color;context.fillRect(...box);return layer;}
  function base(){return {width:96,height:80,resolution:300,colorSpace:'sRGB',colorMode:'RGB',layers:[],_backend:'cpu'};}
  function add(name,project,tolerance=2){project.activeId=project.layers.at(-1).id;const serialized=editor.serialize(project);serialized.version=15;const canvas=editor.composite(project,undefined,false),bytes=canvas.getContext('2d').getImageData(0,0,96,80).data;let data='';for(const value of bytes)data+=String.fromCharCode(value);cases.push({name,project:serialized,output:btoa(data),maxPremultipliedDifference:tolerance,maxAlphaDifference:1});editor.releaseRasterPixels(project);}
  for(const kind of ['dropShadow','outerGlow','innerShadow','satin'])for(const size of [2,7,13])for(const angle of [0,120]){const project=base();const layer=pixels('effect','#b35429',[25,23,40,30]);layer.styles={[kind]:{...defaultEffect(kind),enabled:true,size,angle,distance:8}};project.layers=[layer];add('effect-'+kind+'-'+size+'-'+angle,project);}
  for(const feather of [.5,1.5,3,13])for(const gray of [0,255]){const project=base();const layer=pixels('masked','#cb7040',[0,0,96,80]);const mask=editor.rasterLayer('mask',30,25,'#000000');mask.canvas.getContext('2d').fillStyle='#ffffff';mask.canvas.getContext('2d').fillRect(5,4,18,16);layer.mask={canvas:mask.canvas,x:20,y:15,scale:1,rotation:0,defaultColor:gray,density:.7,feather,enabled:true,linked:false};project.layers=[layer];add('mask-feather-'+feather+'-'+gray,project);}
  return {cases};
 })()`);
 result.sources={};for(const file of ['editor.js','effects.js','effect-model.mjs','render-plan.mjs','fill-renderer.js'])result.sources[file]=crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/'+file)).digest('hex');
 fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:result.cases.length}));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
