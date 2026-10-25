const {chromium,_electron:electron}=require('@playwright/test'),{spawn}=require('node:child_process'),net=require('node:net'),path=require('node:path'),fs=require('node:fs/promises');
const root=path.resolve(__dirname,'../..');
async function launchValidationHost({electronHost=false,folder,automationEnv={},nativeExecutable,electronExecutable,profilePath}){
 folder=path.resolve(folder);
 const label=electronHost?'electron':'native',profile=profilePath?path.resolve(profilePath):path.join(folder,label+'-profile-'+Date.now());await fs.mkdir(folder,{recursive:true});
 let app,browser,child,page;const errors=[];
 async function close(){
  if(app){await app.evaluate(({app})=>app.exit(0)).catch(()=>{});await app.close().catch(()=>{});app=null;}
  if(page&&!electronHost)await Promise.race([page.evaluate(()=>window.desktop.testConfigure({exit:true})).catch(()=>{}),new Promise(resolve=>setTimeout(resolve,1000))]);
  await browser?.close().catch(()=>{});browser=null;
  if(child&&child.exitCode===null){await new Promise(resolve=>setTimeout(resolve,300));if(child.exitCode===null)child.kill();}child=null;
 }
 try{
  if(electronHost){const env={...process.env,...automationEnv};delete env.ELECTRON_RUN_AS_NODE;app=await electron.launch({...(electronExecutable?{executablePath:electronExecutable}:{}),args:[...(electronExecutable?[]:[root]),'--user-data-dir='+profile],env});page=await app.firstWindow();}
  else{
   const server=net.createServer();await new Promise((resolve,reject)=>{server.once('error',reject);server.listen(0,'127.0.0.1',resolve);});const port=server.address().port;await new Promise(resolve=>server.close(resolve));
   child=spawn(nativeExecutable||path.join(root,'dist/lite-unpacked/Compositor 中文版.exe'),[],{env:{...process.env,...automationEnv,COMPOSITOR_TEST:'1',COMPOSITOR_DEBUG_PORT:String(port),COMPOSITOR_PROFILE:profile},windowsHide:true,stdio:'ignore'});
   let spawnError;child.on('error',error=>spawnError=error);let endpoint;
   for(let i=0;i<100;i++){if(spawnError)throw spawnError;if(child.exitCode!==null)throw new Error('Test host exited: '+child.exitCode);try{endpoint=await(await fetch('http://127.0.0.1:'+port+'/json/version')).json();break;}catch{}await new Promise(resolve=>setTimeout(resolve,100));}
   if(!endpoint)throw new Error('Test host debugging endpoint unavailable');browser=await chromium.connectOverCDP(endpoint.webSocketDebuggerUrl);page=browser.contexts()[0].pages()[0];await page.waitForURL('https://compositor.local/src/index.html');
  }
  page.setDefaultTimeout(15000);page.on('pageerror',error=>errors.push(error.message));await page.locator('#startup-screen').waitFor({state:'hidden'});
  async function configure({open,save}){if(electronHost)await app.evaluate(({dialog},value)=>{dialog.showOpenDialog=async()=>({canceled:!value.open,filePaths:value.open?[value.open]:[]});dialog.showSaveDialog=async()=>({canceled:!value.save,filePath:value.save});},{open,save});else await page.evaluate(value=>window.desktop.testConfigure(value),{open,save});}
  async function command(action){
   await page.waitForFunction(()=>document.body.getAttribute('aria-busy')==='false');const before=await page.evaluate(()=>Number(document.body.dataset.commandSerial||0));
   if(electronHost)await app.evaluate(({BrowserWindow},value)=>BrowserWindow.getAllWindows()[0].webContents.send('command',value),action);else await page.evaluate(command=>window.desktop.testConfigure({command}),action);
   await page.waitForFunction(value=>Number(document.body.dataset.commandSerial||0)>value,before);await page.waitForFunction(()=>document.body.getAttribute('aria-busy')==='false'||!!document.querySelector('dialog[open]'));
  }
  return {page,label,profile,errors,configure,command,close,crashRenderer:()=>app.evaluate(({BrowserWindow})=>BrowserWindow.getAllWindows()[0].webContents.forcefullyCrashRenderer()),pid:child?.pid||app?.process()?.pid};
 }catch(error){await close();throw error;}
}
module.exports={launchValidationHost,root};
