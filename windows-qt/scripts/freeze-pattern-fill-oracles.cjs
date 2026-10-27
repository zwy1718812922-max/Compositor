// Independent native-port reference: the existing renderer and actual preview entry.
const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const output=path.resolve(__dirname,'../tests/fixtures/pattern-fill-oracles.json');if(fs.existsSync(output))throw Error('References already frozen');
app.setPath('userData',path.resolve(__dirname,'../validation/pattern-fill-oracle-profile'));app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});await window.loadURL('file:///E:/Compositor/windows/src/index.html');
 const result=await window.webContents.executeJavaScript(`(async()=>{
  const editor=await import('file:///E:/Compositor/windows/src/editor.js');const {renderPreview,releasePreview}=await import('file:///E:/Compositor/windows/src/render-preview.js');const {prepareShapePattern}=await import('file:///E:/Compositor/windows/src/shape-paint.mjs');const cases=[];
  const tile=editor.canvas(8,6),ctx=tile.getContext('2d');ctx.fillStyle='#e74a79';ctx.fillRect(0,0,4,3);ctx.fillStyle='rgba(35,137,201,.5)';ctx.fillRect(4,0,4,6);ctx.fillStyle='#44bc51';ctx.fillRect(0,3,2,3);const data=tile.toDataURL('image/png');
  for(const domain of ['fill','shape'])for(const pattern of ['checker','dots','stripes','image'])for(const scale of [100,150])for(const opacity of [1,.4]){
   const properties={kind:'pattern',color:'#2678ba',color2:'#e0b853',pattern,scale,...(pattern==='image'?{data}:{})};const layer=editor.baseLayer('Pattern',domain);Object.assign(layer,{x:8,y:8});
   if(domain==='fill'){Object.assign(layer,{width:80,height:64,fill:{...properties,angle:0,alpha:opacity}});if(pattern==='image')layer._pattern=tile;}
   else{layer.shape={kind:'rect',width:80,height:64,fill:properties.color,stroke:'none',strokeWidth:1,dash:'solid',dashLength:8,dashGap:4,dashMetric:'visible',lineCap:'butt',sides:6,radii:[0,0,0,0],linked:true,paint:{...properties,opacity,offsetX:3,offsetY:-2}};await prepareShapePattern(layer.shape.paint);}
   const project={width:96,height:80,resolution:300,colorSpace:'sRGB',colorMode:'RGB',layers:[layer],activeId:layer.id};const serialized=editor.serialize(project);serialized.version=15;const canvas=editor.canvas(1,1);renderPreview(canvas,project,undefined,false,{target:'viewport',quality:'exact',scale:1,pixelRatio:1,pan:{x:0,y:0},width:96,height:80,matchDisplay:true,backend:'canvas2d'});if(canvas.dataset.backend!=='canvas2d')throw Error('Unexpected reference backend');const bytes=canvas.getContext('2d').getImageData(0,0,96,80).data;let binary='';for(const value of bytes)binary+=String.fromCharCode(value);cases.push({name:'pattern-'+domain+'-'+pattern+'-'+scale+'-'+opacity,project:serialized,output:btoa(binary),maxPremultipliedDifference:2,maxAlphaDifference:1});releasePreview(project,canvas);editor.releaseRasterPixels(project);
  }return {cases};
 })()`);
 result.sources={};for(const file of ['editor.js','fill-renderer.js','shape-paint.mjs','render-preview.js','render-request.mjs'])result.sources[file]=crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/'+file)).digest('hex');fs.writeFileSync(output,JSON.stringify(result));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
