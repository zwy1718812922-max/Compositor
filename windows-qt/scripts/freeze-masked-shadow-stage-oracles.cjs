// Test-only browser oracle. It never participates in the native product runtime.
const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const output=path.resolve(__dirname,'../tests/fixtures/masked-shadow-stage-oracles.json');
if(fs.existsSync(output))throw Error('Reference already frozen; refuse overwrite.');
const profile=path.resolve(__dirname,'../validation/masked-shadow-stage-profile');fs.mkdirSync(profile,{recursive:true});app.setPath('userData',profile);
app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});
 await window.loadURL('file:///E:/Compositor/windows/src/index.html');
 const result=await window.webContents.executeJavaScript(`(async()=>{
  const editor=await import('file:///E:/Compositor/windows/src/editor.js');const {renderPreview,releasePreview}=await import('file:///E:/Compositor/windows/src/render-preview.js');
  const {defaultEffect,validateStyles}=await import('file:///E:/Compositor/windows/src/effect-model.mjs');
  const {applyEffects}=await import('file:///E:/Compositor/windows/src/effects.js');
  const cases=[];
  function pixels(name,color,box){const layer=editor.rasterLayer(name,96,80);const context=layer.canvas.getContext('2d');context.fillStyle=color;context.fillRect(...box);return layer;}
  function base(){return {width:96,height:80,resolution:300,colorSpace:'sRGB',colorMode:'RGB',layers:[],_backend:'cpu'};}
  function add(name,project){if(project.layers.length!==1||!project.layers[0].mask||!project.layers[0].styles?.dropShadow)return;const layer=project.layers[0],box=editor.renderBounds(layer,project),raw=editor.canvas(box.width,box.height),ctx=raw.getContext('2d');ctx.translate(-box.x,-box.y);editor.drawLayer(ctx,{...layer,opacity:1,blend:'source-over',visible:true});const mask=editor.maskSurface(project,layer.mask,box);ctx.globalCompositeOperation='destination-in';ctx.drawImage(mask,box.x,box.y);const output=applyEffects(raw,layer);project.activeId=layer.id;const serialized=editor.serialize(project);serialized.version=15;cases.push({name,project:serialized,box,raw:raw.toDataURL().split(',')[1],mask:mask.toDataURL().split(',')[1],output:output.toDataURL().split(',')[1]});editor.releaseRasterPixels(project);}
  for(const [x,y] of [[-21,13],[60,-11],[18,57]])for(const kind of ['gradientOverlay','bevel','dropShadow'])for(const grouped of [false,true])for(const masked of [false,true]){
   const project=base(),layer=editor.rasterLayer('Outside',64,48);const p=layer.canvas.getContext('2d');p.fillStyle='rgba(179,84,41,.7)';p.fillRect(3,4,57,39);p.clearRect(17,13,12,10);Object.assign(layer,{x,y});
   const style={...defaultEffect(kind),enabled:true,size:7,distance:8,angle:0,texture:true,contour:'ring',gradientType:'radial'};
   if(masked){const mask=editor.rasterLayer('mask',28,26,'#000000');mask.canvas.getContext('2d').fillStyle='#ffffff';mask.canvas.getContext('2d').fillRect(6,5,16,16);layer.mask={canvas:mask.canvas,x:x+8,y:y+7,scale:1,rotation:0,density:.6,feather:2,defaultColor:255,enabled:true,linked:false};}
   if(grouped){const group=editor.groupLayer('Styled group');group.opacity=.7;group.styles={[kind]:style};layer.parentId=group.id;project.layers=[group,layer];}else{layer.styles={[kind]:style};project.layers=[layer];}
   add('offcanvas-'+x+'-'+y+'-'+kind+'-'+grouped+'-'+masked,project);
  }
  return {cases};
 })()`);
 result.sources={};for(const file of ['editor.js','effects.js','effect-model.mjs','render-plan.mjs','fill-renderer.js','render-preview.js','render-request.mjs','gpu-renderer.js'])result.sources[file]=crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/'+file)).digest('hex');
 fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:result.cases.length}));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
