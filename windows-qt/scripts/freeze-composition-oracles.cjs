// Test-only browser oracle. It never participates in the native product runtime.
const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const output=path.resolve(__dirname,'../tests/fixtures/composition-oracles.json');
if(fs.existsSync(output))throw Error('Reference already frozen; refuse overwrite.');
const profile=path.resolve(__dirname,'../validation/oracle-browser-profile');fs.mkdirSync(profile,{recursive:true});app.setPath('userData',profile);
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
  for(const blend of ['source-over','multiply','screen','overlay','darken','lighten','difference','soft-light','hard-light']){
   const project=base();const bottom=pixels('bottom','rgba(65,120,190,.7)',[3,4,75,61]);const top=pixels('top','rgba(200,45,125,.6)',[15,13,70,55]);top.blend=blend;top.opacity=.8;project.layers=[bottom,top];add('blend-'+blend,project);
  }
  {const project=base();const bottom=pixels('base','rgba(200,80,15,.5)',[10,10,40,35]);const top=pixels('clip','rgba(20,120,230,.7)',[0,0,90,75]);top.clipping=true;top.blend='multiply';top.opacity=.65;project.layers=[bottom,top];add('clipping-preserves-owner-alpha',project);}
  for(const isolated of [false,true]){const project=base();const backdrop=pixels('backdrop','#6288af',[0,0,96,80]);const group=editor.groupLayer('group');group.blend=isolated?'source-over':'pass-through';group.opacity=.5;const child=pixels('child','#bc485c',[6,6,60,55]);child.parentId=group.id;child.blend='multiply';project.layers=[backdrop,group,child];add('group-'+(isolated?'isolated':'passthrough'),project);}
  for(const density of [1,.4]){const project=base();const layer=pixels('masked','#cb7040',[0,0,96,80]);const mask=editor.rasterLayer('mask',30,25,'#000000');mask.canvas.getContext('2d').fillStyle='#ffffff';mask.canvas.getContext('2d').fillRect(5,4,18,16);layer.mask={canvas:mask.canvas,x:20,y:15,scale:1,rotation:0,defaultColor:255,density,feather:0,enabled:true,linked:false};project.layers=[layer];add('mask-density-'+density,project);}
  for(const fillOpacity of [0,.35,1]){const project=base();const layer=pixels('fill opacity','#a040d0',[10,10,40,35]);layer.fillOpacity=fillOpacity;layer.styles={colorOverlay:{...defaultEffect('colorOverlay'),enabled:true,color:'#20cc60',opacity:.7}};project.layers=[layer];add('color-overlay-fill-'+fillOpacity,project);}
  for(const kind of ['stroke','innerGlow','gradientOverlay','patternOverlay','bevel']){const project=base();const layer=pixels('effect','#b35429',[25,23,40,30]);layer.styles={[kind]:{...defaultEffect(kind),enabled:true,size:3}};project.layers=[layer];add('effect-'+kind,project);}
  return {cases};
 })()`);
 result.sources={};for(const file of ['editor.js','effects.js','effect-model.mjs','render-plan.mjs','fill-renderer.js'])result.sources[file]=crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/'+file)).digest('hex');
 fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:result.cases.length}));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
