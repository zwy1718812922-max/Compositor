// Test-only browser oracle. It never participates in the native product runtime.
const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const output=path.resolve(__dirname,'../tests/fixtures/psd-baked-oracles.json');
if(fs.existsSync(output))throw Error('Reference already frozen; refuse overwrite.');
const profile=path.resolve(__dirname,'../validation/psd-baked-oracle-profile');fs.mkdirSync(profile,{recursive:true});app.setPath('userData',profile);
app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});
 await window.loadURL('file:///E:/Compositor/windows/src/index.html');
 const result=await window.webContents.executeJavaScript(`(async()=>{
  const editor=await import('file:///E:/Compositor/windows/src/editor.js');
  const {defaultEffect,validateStyles}=await import('file:///E:/Compositor/windows/src/effect-model.mjs');
  const {preparePsd}=await import('file:///E:/Compositor/windows/src/psd-export.js');
  const cases=[];
  function pixels(name,color,box){const layer=editor.rasterLayer(name,96,80);const context=layer.canvas.getContext('2d');context.fillStyle=color;context.fillRect(...box);return layer;}
  function base(){return {width:96,height:80,resolution:300,colorSpace:'sRGB',colorMode:'RGB',layers:[],_backend:'cpu'};}
  function add(name,project){project.activeId=project.layers[0].id;const input=editor.serialize(project);input.version=15;const prepared=preparePsd(project);prepared.project.version=15;cases.push({name,project:input,prepared:prepared.project,composite:prepared.composite});editor.releaseRasterPixels(project);}
  for(const pattern of ['checker','dots','stripes']){const project=base(),layer=pixels('Pattern','rgba(179,84,41,.7)',[33,27,28,23]);layer.fillOpacity=.35;layer.styles={patternOverlay:{...defaultEffect('patternOverlay'),enabled:true,pattern,size:5,opacity:.6},colorOverlay:{...defaultEffect('colorOverlay'),enabled:true,color:'#cc5577',opacity:.25}};project.layers=[layer];add('pattern-'+pattern,project);}
  for(const contour of ['linear','cone','ring']){const project=base(),layer=pixels('Bevel','rgba(179,84,41,.7)',[33,27,28,23]);layer.fillOpacity=.35;layer.styles={bevel:{...defaultEffect('bevel'),enabled:true,size:3,distance:0,contour,texture:true,depth:175,direction:'down',angle:19}};project.layers=[layer];add('bevel-'+contour,project);}
  return {cases};
 })()`);
 result.sources={};for(const file of ['editor.js','effects.js','effect-model.mjs','render-plan.mjs','fill-renderer.js','psd-export.js'])result.sources[file]=crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/'+file)).digest('hex');
 fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:result.cases.length}));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
