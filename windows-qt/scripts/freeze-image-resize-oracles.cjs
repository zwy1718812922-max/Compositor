const {app,BrowserWindow}=require('electron');
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const output=path.resolve(__dirname,'../tests/fixtures/image-resize-oracles.json');
if(fs.existsSync(output))throw Error('Image resize reference already frozen');
app.setPath('userData',path.resolve(__dirname,'../validation/image-resize-oracle-profile'));app.commandLine.appendSwitch('disable-gpu');
app.whenReady().then(async()=>{
 const window=new BrowserWindow({show:false,webPreferences:{offscreen:true,backgroundThrottling:false,contextIsolation:true,nodeIntegration:false,webSecurity:false}});await window.loadURL('about:blank');
 const result=await window.webContents.executeJavaScript(`(async()=>{
  const {resizeImageProject}=await import('file:///E:/Compositor/windows/src/operations.js');
  const base=(type,id)=>({id,type,name:id,x:13,y:-7,scale:1.2,scaleY:.8,rotation:23,skew:.15,flipX:true,flipY:false,visible:true,locked:false,opacity:.7,blend:'source-over',parentId:null,clipping:false});
  const shape={kind:'rect',width:80,height:40,fill:'#336699',stroke:'#112233',strokeWidth:2,dash:'solid',dashLength:8,dashGap:4,dashMetric:'visible',lineCap:'butt',sides:6,radii:[3,4,5,6],linked:false};
  const gradient={type:'linear',reverse:false,useOpacity:true,start:{x:2,y:3},end:{x:50,y:31},stops:[{position:0,color:'#123456',opacity:1},{position:1,color:'#abcdef',opacity:.5}]};
  const layers=[{...base('raster','raster'),canvas:{width:80,height:60},cornerRadii:[2,5,7,9],mask:{x:17,y:-3,scale:.9,scaleY:1.1,rotation:-19,skew:.1,flipX:false,flipY:true,enabled:true,linked:true,density:.8,defaultColor:255,feather:4,canvas:{width:72,height:48}},styles:{dropShadow:{enabled:true,size:5,distance:7,angle:30,opacity:.5,color:'#112233'}}},{...base('shape','shape'),shape},{...base('text','text'),text:'Editable',font:'Arial',fontSize:16,bold:false,color:'#112233',canvas:{width:45,height:17},textRasterCache:true},{...base('fill','fill'),width:100,height:80,fill:{kind:'gradient',color:'#000000',color2:'#ffffff',angle:0,scale:100,pattern:'checker',gradient}},{...base('fill','pattern'),width:100,height:80,fill:{kind:'pattern',color:'#112233',color2:'#abcdef',angle:0,scale:50,pattern:'dots'}},{...base('group','board'),x:5,y:7,scale:1,scaleY:1,rotation:0,skew:0,flipX:false,blend:'pass-through',collapsed:false,artboard:{width:96,height:64,background:'transparent'}}];
  const input={version:16,width:160,height:120,resolution:300,colorMode:'RGB',activeId:'raster',layers,guides:[{id:'gx',axis:'x',position:25},{id:'gy',axis:'y',position:31}],ruler:{unit:'mm',visible:true,guidesVisible:true,locked:false,origin:{x:9,y:11}}};
  const cases=[];for(const [width,height] of [[80,60],[320,240],[240,60],[160,120]]){const value=resizeImageProject(input,width,height,144,{resample:(source,w,h)=>({width:w,height:h})});cases.push({width,height,resolution:144,output:value});}
  return {input,cases};})()`);
 const source=path.resolve('E:/Compositor/windows/src/operations.js');result.source={path:source,sha256:crypto.createHash('sha256').update(fs.readFileSync(source)).digest('hex'),electron:process.versions.electron,chromium:process.versions.chrome};fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:result.cases.length}));window.destroy();app.quit();
}).catch(error=>{console.error(error);app.exit(1);});
