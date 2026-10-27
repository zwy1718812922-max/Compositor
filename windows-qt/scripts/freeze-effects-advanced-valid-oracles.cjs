// Test-only browser oracle. It never participates in the native product runtime.
const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const output=path.resolve(__dirname,'../tests/fixtures/effects-advanced-valid-oracles.json');
if(fs.existsSync(output))throw Error('Reference already frozen; refuse overwrite.');
const profile=path.resolve(__dirname,'../validation/effects-advanced-valid-oracle-profile');fs.mkdirSync(profile,{recursive:true});app.setPath('userData',profile);
app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});
 await window.loadURL('file:///E:/Compositor/windows/src/index.html');
 const result=await window.webContents.executeJavaScript(`(async()=>{
  const editor=await import('file:///E:/Compositor/windows/src/editor.js');
  const {defaultEffect,validateStyles}=await import('file:///E:/Compositor/windows/src/effect-model.mjs');
  const {curveSettings}=await import('file:///E:/Compositor/windows/src/curve-model.mjs');
  const cases=[];
  function pixels(name,color,box){const layer=editor.rasterLayer(name,96,80);const context=layer.canvas.getContext('2d');context.fillStyle=color;context.fillRect(...box);return layer;}
  function base(){return {width:96,height:80,resolution:300,colorSpace:'sRGB',colorMode:'RGB',layers:[],_backend:'cpu'};}
  function add(name,project,tolerance=2){for(const layer of project.layers)if(layer.styles)validateStyles(layer.styles);project.activeId=project.layers.at(-1).id;const serialized=editor.serialize(project);serialized.version=15;const canvas=editor.composite(project,undefined,false),bytes=canvas.getContext('2d').getImageData(0,0,96,80).data;let data='';for(const value of bytes)data+=String.fromCharCode(value);cases.push({name,project:serialized,output:btoa(data),maxPremultipliedDifference:tolerance,maxAlphaDifference:1});editor.releaseRasterPixels(project);}
  for(const kind of ['bevel','stroke','innerShadow','innerGlow','satin','colorOverlay','gradientOverlay','patternOverlay','outerGlow','dropShadow'])for(const fillOpacity of [0,.35,1])for(const variant of [0,1]){
   const project=base(),layer=pixels('complex effect','rgba(179,84,41,.65)',[11,9,60,48]);const ctx=layer.canvas.getContext('2d');ctx.clearRect(22,20,17,13);ctx.fillStyle='#2784cb';ctx.fillRect(51,37,22,18);layer.fillOpacity=fillOpacity;
   layer.styles={[kind]:{...defaultEffect(kind),enabled:true,size:variant?11:3,distance:variant?7:2,angle:variant?19:120,spread:variant?35:0,position:variant?'inside':'center',source:variant?'center':'edge',pattern:variant?'dots':'stripes',contour:variant?'ring':'cone',texture:!!variant,direction:variant?'down':'up',depth:175,opacity:.63}};project.layers=[layer];add('advanced-'+kind+'-'+fillOpacity+'-'+variant,project);
  }
  for(const type of ['linear','radial','angle','reflected','diamond'])for(const reverse of [false,true]){
   const project=base(),layer=pixels('stops','#b35429',[11,9,62,46]);layer.styles={gradientOverlay:{...defaultEffect('gradientOverlay'),enabled:true,angle:27,gradient:{type,reverse,useOpacity:true,stops:[{position:0,color:'#e9447c',opacity:.3},{position:.4,color:'#27c97d',opacity:.7},{position:1,color:'#4466dd',opacity:1}]}}};project.layers=[layer];add('advanced-stops-'+type+'-'+reverse,project);
  }
  return {cases};
 })()`);
 result.sources={};for(const file of ['editor.js','effects.js','effect-model.mjs','render-plan.mjs','fill-renderer.js'])result.sources[file]=crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/'+file)).digest('hex');
 fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:result.cases.length}));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
