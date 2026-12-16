const { app, BrowserWindow, Menu, ipcMain, dialog, session, protocol, clipboard, ClipboardItem, nativeImage, screen } = require('electron');
const fs = require('node:fs/promises');
const path = require('node:path');
const { pathToFileURL } = require('node:url');
const { readProject, saveProject, atomicWrite, MAX_BYTES } = require('./project.cjs');
const { setImageResolution } = require('./image-metadata.cjs');
const { Worker } = require('node:worker_threads');
let psdWorker, psdSerial = 0; const pendingPsd = new Map();
function processPsd(action,payload) {
  if (!psdWorker) {
    psdWorker = new Worker(path.join(__dirname,'psd-worker.cjs'));
    psdWorker.on('message',message => { const request = pendingPsd.get(message.id); if (!request) return; pendingPsd.delete(message.id); message.error ? request.reject(new Error(message.error)) : request.resolve(message.value); });
    const fail = error => { for (const request of pendingPsd.values()) request.reject(error); pendingPsd.clear(); psdWorker = null; };
    psdWorker.on('error',fail); psdWorker.on('exit',code => { if (code !== 0) fail(new Error('PSD 处理进程已结束，请重试。')); });
  }
  return new Promise((resolve,reject) => { const id = ++psdSerial; pendingPsd.set(id,{resolve,reject}); psdWorker.postMessage({id,action,payload}); });
}
let win, dirty = false, currentPath = null, activeDocumentId=null, pendingPath = null, pendingLegacy = null, screenPicker, automation;
const pngExports=require('./export-sessions.cjs').createExportSessions(),pngBatches=new Map();
let rasterCache,recovery;
const imageImports=require('./image-imports.cjs').createImageImports();
const projectFiles=require('./project-container.cjs').createProjectContainers({authorizeWrite:(context,size)=>recovery?.authorize(context,size)});
protocol.registerSchemesAsPrivileged(['compositor-raster','compositor-image','compositor-project'].map(scheme=>({scheme,privileges:{standard:true,secure:true,corsEnabled:true,supportFetchAPI:true}})));
async function containerFile(file){const h=await fs.open(file,'r');try{const bytes=Buffer.alloc(8);await h.read(bytes,0,8,0);return bytes.toString()==='CCOMP16\n';}finally{await h.close();}}
async function openEditable(file){return await containerFile(file)?projectFiles.open(file):{project:await readProject(file)};}
const index = pathToFileURL(path.join(__dirname, 'src/index.html')).href;
const isTrusted = event => event.sender === win.webContents && event.senderFrame?.url === index;
app.commandLine.appendSwitch('lang', 'zh-CN');
// Use a consistent WebGL2 and Canvas2D rasterizer on the hosted Windows VM.
if (process.env.COMPOSITOR_TEST_SWIFTSHADER === '1' && !app.isPackaged) {
  app.commandLine.appendSwitch('use-angle', 'swiftshader');
  for (const flag of ['enable-accelerated-2d-canvas','enable-gpu-rasterization','ignore-gpu-blocklist']) app.commandLine.appendSwitch(flag);
}
app.setName('Compositor 中文版');
const send = command => win.webContents.send('command', command);
function trusted(event) {
  if (!isTrusted(event)) throw new Error('拒绝未知页面的请求。');
}
function handle(name, callback) {
  ipcMain.handle(name, async (event, ...args) => {
    trusted(event);
    try { return { ok: true, value: await callback(...args) }; }
    catch (error) { return { ok: false, error: error.message }; }
  });
}
app.whenReady().then(() => {
  const isolatedProfile=process.argv.find(arg=>arg.startsWith('--user-data-dir='))?.slice('--user-data-dir='.length);
  rasterCache=require('./raster-store.cjs').createRasterStore(path.join(isolatedProfile||app.getPath('userData'),'RasterCache'));
  recovery=require('./recovery-store.cjs').createRecoveryStore(path.join(isolatedProfile||app.getPath('userData'),'Recovery'));
  handle('recovery:list',()=>recovery.list());handle('recovery:open',p=>recovery.open(p.id,projectFiles));handle('recovery:discard',p=>recovery.discard(p.id,p.claim));handle('recovery:release',p=>recovery.releaseClaim(p.id,p.claim));handle('recovery:forget',p=>recovery.forget(p.documentId));
  protocol.handle('compositor-project',async request=>{try{const url=new URL(request.url);if(request.method!=='GET')throw Error('Invalid project request');const stream=await projectFiles.stream(url.hostname,url.pathname.slice(1));return new Response(require('node:stream').Readable.toWeb(stream),{headers:{'Content-Type':'image/png','Access-Control-Allow-Origin':'*','Cache-Control':'no-store'}});}catch{return new Response(null,{status:404,headers:{'Access-Control-Allow-Origin':'*'}});}});
  handle('project:begin',async p=>{if(p?.recovery){const info=await recovery.begin(p.recovery);let session;try{session=await projectFiles.begin(info.target,info.context);}catch(error){await recovery.failedBegin();throw error;}recovery.bind(session.sessionId,info.context);return session;}let file=currentPath;if(!file||p?.saveAs||path.extname(file).toLowerCase()!=='.ccompx'){const selected=await dialog.showSaveDialog(win,{title:currentPath&&path.extname(currentPath).toLowerCase()!=='.ccompx'?'另存新格式项目（保留旧文件）':'保存项目',defaultPath:currentPath?currentPath.replace(/\.[^.]+$/,'.ccompx'):'未命名.ccompx',filters:[{name:'Compositor v16 项目',extensions:['ccompx']},{name:'旧版 v15 项目',extensions:['ccomp']}]});if(selected.canceled)return null;file=selected.filePath;}if(path.extname(file).toLowerCase()==='.ccomp'){pendingLegacy=file;return{legacy:true};}if(path.extname(file).toLowerCase()!=='.ccompx')file+='.ccompx';return projectFiles.begin(file,{documentId:p?.documentId||null});});
  handle('project:assetBegin',p=>projectFiles.beginAsset(p));handle('project:assetWrite',p=>projectFiles.writeAsset(p));handle('project:assetEnd',p=>projectFiles.finishAsset(p));
  handle('project:commit',async p=>{const output=await projectFiles.commit(p);if(output.context?.recovery)return recovery.accept(output);if(!output.context?.documentId||output.context.documentId===activeDocumentId)currentPath=output.path;return output;});handle('project:abort',async p=>{await projectFiles.abort(p.sessionId);await recovery.aborted(p.sessionId);return true;});handle('project:sourceRelease',id=>projectFiles.release(id));handle('project:stats',()=>({...projectFiles.stats(),recovery:recovery.stats()}));
  protocol.handle('compositor-image',request=>{try{const url=new URL(request.url);if(request.method!=='GET'||url.hostname!=='selected')throw Error('Invalid image request');return new Response(require('node:stream').Readable.toWeb(imageImports.open(url.pathname.slice(1))),{headers:{'Content-Type':'image/png','Access-Control-Allow-Origin':'*','Cache-Control':'no-store'}});}catch{return new Response(null,{status:404,headers:{'Access-Control-Allow-Origin':'*'}});}});
  handle('image:release',token=>imageImports.release(token));
  protocol.handle('compositor-raster',async request=>{try{const url=new URL(request.url);if(request.method!=='GET')throw Error('Unsupported raster request');const bytes=await rasterCache.read(url.hostname,url.pathname.slice(1));return new Response(bytes,{headers:{'Content-Type':'application/octet-stream','Access-Control-Allow-Origin':'*','Cache-Control':'no-store'}});}catch{return new Response(null,{status:404,headers:{'Access-Control-Allow-Origin':'*','Cache-Control':'no-store'}});}});
  handle('raster:create',()=>rasterCache.create());handle('raster:begin',p=>rasterCache.begin(p));handle('raster:write',p=>rasterCache.write(p));handle('raster:commit',p=>rasterCache.commit(p));handle('raster:release',p=>rasterCache.release(p));handle('raster:stats',()=>rasterCache.stats());
  handle('png:batchBegin',async()=>{if(pngBatches.size>=4)throw new Error('画板导出会话过多。');const selected=await dialog.showOpenDialog(win,{title:'选择全部画板的导出文件夹',properties:['openDirectory','createDirectory']});if(selected.canceled)return null;const batchId=require('node:crypto').randomUUID();pngBatches.set(batchId,selected.filePaths[0]);return {batchId};});
  handle('png:batchEnd',async payload=>{pngBatches.delete(payload?.batchId);return true;});
  handle('png:begin',async payload=>{let file;if(payload?.batchId){const directory=pngBatches.get(payload.batchId);if(!directory)throw new Error('画板导出会话无效。');const {exportName}=require('./src/export-name.mjs'),name=exportName(payload.name);let index=1;do{file=path.join(directory,name+(index===1?'':' ('+index+')')+'.png');index++;}while(await fs.stat(file).then(()=>true,()=>false));}else{const selected=await dialog.showSaveDialog(win,{title:'导出 PNG',defaultPath:'作品.png',filters:[{name:'PNG',extensions:['png']}]});if(selected.canceled)return null;file=selected.filePath;}return pngExports.begin(file,payload);});
  handle('png:write',payload=>pngExports.write(payload));handle('png:commit',payload=>pngExports.commit(payload));handle('png:abort',payload=>pngExports.abort(payload));
  session.defaultSession.setPermissionRequestHandler((_web, _permission, callback) => callback(false));
  win = new BrowserWindow({ width: 1440, height: 960, minWidth: 1024, minHeight: 720, frame: false, backgroundColor: '#262626', title: 'Compositor 中文版', icon: path.join(__dirname, 'assets/icon.ico'), webPreferences: { preload: path.join(__dirname, 'preload.cjs'), contextIsolation: true, nodeIntegration: false, sandbox: true, spellcheck: false } });
  win.webContents.setWindowOpenHandler(() => ({ action: 'deny' }));
  win.webContents.on('render-process-gone',()=>{dirty=false;if(!win.isDestroyed())win.destroy();});
  win.webContents.on('will-navigate', event => event.preventDefault());
  win.on('close', event => {
    if (dirty) {
      event.preventDefault();
      send('close');
    }
  });
  const item = (label, accelerator, command) => ({ label, accelerator, registerAccelerator:false, click: () => send(command) });
  Menu.setApplicationMenu(Menu.buildFromTemplate([
    { label: '文件(&F)', submenu: [item('关闭当前项目','Ctrl+W','closeDocument'), item('新建画布', 'Ctrl+N', 'new'), item('打开项目或 PSD…', 'Ctrl+O', 'open'), item('导入图片…', 'Ctrl+I', 'import'), { type: 'separator' }, item('保存项目', 'Ctrl+S', 'save'), item('项目另存为…', 'Ctrl+Shift+S', 'saveAs'), item('导出图片…', 'Ctrl+Shift+E', 'export'), { type: 'separator' }, { label: '退出', click: () => win.close() }] },
    { label: '编辑(&E)', submenu: [item('后退一步', 'Ctrl+Z', 'undo'), item('前进一步', 'Ctrl+Y', 'redo'), {...item('重做', 'Ctrl+Shift+Z', 'redo'),visible:false}, { type: 'separator' }, { label: '剪切文字', role: 'cut' }, { label: '复制文字', role: 'copy' }, { label: '粘贴文字', role: 'paste' }, { type: 'separator' }, item('复制可见画面（选区或全画布）', 'Ctrl+Shift+C', 'copyMerged'), item('粘贴图片为图层', 'Ctrl+Shift+V', 'pasteImage'), item('使用前景色填充', 'Shift+F5', 'fillSelection'), item('清除像素（选区或整个图层）', undefined, 'clearSelection'), { type: 'separator' }, item('首选项…', 'Ctrl+K', 'preferences')] },
    { label: '图像(&I)', submenu: [item('图像大小…', undefined, 'imageSize'), item('画布大小…', undefined, 'canvasSize'), item('裁剪到选区', undefined, 'cropSelection'), { type: 'separator' }, item('图像调整…', undefined, 'adjust')] },
    { label: '图层(&L)', submenu: [item('新建图层', 'Ctrl+Shift+N', 'addLayer'), item('复制图层', 'Ctrl+J', 'duplicate'), item('删除图层', undefined, 'deleteLayer'), item('向上移动', undefined, 'raise'), item('向下移动', undefined, 'lower'), item('创建图层组', 'Ctrl+G', 'group'), item('取消分组', 'Ctrl+Shift+G', 'ungroup'), item('创建 / 释放剪贴蒙版', 'Ctrl+Alt+G', 'clipping'), { type: 'separator' }, item('栅格化文字', undefined, 'rasterize'), item('向下合并', 'Ctrl+E', 'mergeDown'), item('合并可见图层', 'Ctrl+Shift+M', 'mergeVisible')] },
    { label: '图层样式', submenu: [item('自由变换','Ctrl+T','freeTransform'),item('图层样式…',undefined,'layerStyles'),item('清除图层样式',undefined,'clearStyles')] },
    { label: '选择(&S)', submenu: [item('全选', 'Ctrl+A', 'selectAll'), item('取消选区', 'Ctrl+D', 'deselect')] },
    { label:'滤镜(&T)',submenu:[item('编辑滤镜栈…',undefined,'filterStack'),item('AI 美颜…',undefined,'filter:beauty'),{label:'模糊',submenu:[['gaussian','高斯模糊…'],['box','方框模糊…'],['motion','动感模糊…'],['radial','径向模糊…'],['surface','表面模糊…'],['average','平均…']].map(([kind,label])=>item(label,undefined,'filter:'+kind))},...['usm','highpass','median','curves','lut'].map(kind=>item({usm:'USM 锐化…',highpass:'高反差保留…',median:'中值去噪…',curves:'曲线…',lut:'颜色查找 / LUT…'}[kind],undefined,'filter:'+kind)),item('选择主体 / 移除背景…',undefined,'removeBackground')] },
    { label: '视图(&V)', submenu: [item('标尺','Ctrl+R','toggleRulers'),item('参考线','Ctrl+;','toggleGuides'),item('适合窗口', 'Ctrl+0', 'fit'), item('实际像素', 'Ctrl+1', 'actual'), { label: '全屏', role: 'togglefullscreen' }] },
    { label: '帮助(&H)', submenu: [item('使用说明与快捷键', undefined, 'help'), { label: '关于 Compositor 中文版', click: () => dialog.showMessageBox(win, { type: 'info', title: '关于', message: 'Compositor 中文版 ' + app.getVersion(), detail: '基于 robbietilton/Compositor 的独立 Windows 核心功能移植。\n原项目及本移植使用 MIT 许可证。\n支持分层 PSD、图层组、像素蒙版、剪贴蒙版、绘画、中文文字、选区裁剪、渐变、调整与图片导入导出。' }) }] }
  ]));
  win.setMenuBarVisibility(false);
  // A transparent desktop-sized host avoids Electron's window-clipped eyedropper.
  handle('screen:pickColor',async id=>{
    if(typeof id!=='string'||id.length>100||screenPicker)throw new Error('屏幕取色正在进行。');
    const displays=screen.getAllDisplays().map(d=>d.bounds),x=Math.min(...displays.map(r=>r.x)),y=Math.min(...displays.map(r=>r.y)),right=Math.max(...displays.map(r=>r.x+r.width)),bottom=Math.max(...displays.map(r=>r.y+r.height));
    const overlay=new BrowserWindow({x,y,width:right-x,height:bottom-y,frame:false,transparent:true,resizable:false,skipTaskbar:true,alwaysOnTop:true,show:false,webPreferences:{contextIsolation:true,nodeIntegration:false,sandbox:true,backgroundThrottling:false}}),request={id,overlay};screenPicker=request;
    overlay.setMenu(null);overlay.webContents.setWindowOpenHandler(()=>({action:'deny'}));overlay.webContents.on('will-navigate',event=>event.preventDefault());
    try{await overlay.loadFile(path.join(__dirname,'src','screen-color-host.html'));if(overlay.isDestroyed())return null;overlay.show();overlay.focus();const result=await overlay.webContents.executeJavaScript('(async()=>{try{return{hex:(await new EyeDropper().open()).sRGBHex};}catch(error){return{error:error.message,name:error.name};}})()',true);if(result.name==='AbortError')return null;if(result.error)throw new Error(result.error);return result.hex;}
    catch(error){if(overlay.isDestroyed())return null;throw error;}
    finally{if(screenPicker===request)screenPicker=null;if(!overlay.isDestroyed())overlay.destroy();if(!screenPicker&&!win.isDestroyed())win.focus();}
  });
  handle('screen:cancelColor',id=>{if(screenPicker?.id===id){const request=screenPicker;screenPicker=null;request.overlay.destroy();return true;}return false;});
  win.on('closed',()=>{if(screenPicker&&!screenPicker.overlay.isDestroyed())screenPicker.overlay.destroy();});
  handle('window:action', action => {
    if (action === 'minimize') win.minimize();
    else if (action === 'maximize') win.isMaximized() ? win.unmaximize() : win.maximize();
    else if (action === 'close') win.close();
    else throw new Error('未知窗口操作。');
  });
  ipcMain.on('document:dirty', (event, value) => { if(isTrusted(event))dirty = Boolean(value); });
  const ai=require('./ai-service.cjs').createAiService(p=>{if(!win.isDestroyed())win.webContents.send('ai:progress',p);});
  handle('ai:run',p=>ai.run(p));handle('ai:cancel',()=>ai.cancel());win.on('closed',()=>ai.cancel());
  handle('fonts:list',()=>new Promise((resolve,reject)=>{require('node:child_process').execFile('powershell.exe',['-NoProfile','-ExecutionPolicy','Bypass','-File',path.join(__dirname.replace('app.asar','app.asar.unpacked'),'native','fonts.ps1')],{windowsHide:true,encoding:'utf8',maxBuffer:2*1024*1024},(error,out)=>error?reject(error):resolve(JSON.parse(out.replace(/^\uFEFF/,''))));}));
  handle('workspace:export',async text=>{require('./src/ui-layout-model.mjs').readWorkspaces(text);const result=await dialog.showSaveDialog(win,{title:'导出工作区',defaultPath:'工作区.json',filters:[{name:'工作区 JSON',extensions:['json']}]});if(result.canceled)return null;await atomicWrite(result.filePath,Buffer.from(text,'utf8'));return result.filePath;});
  handle('color:profile',async kind=>{let file=path.join(process.env.WINDIR,'System32','spool','drivers','color','RSWOP.icm');if(kind==='custom'){const r=await dialog.showOpenDialog(win,{title:'选择 CMYK ICC 配置文件',filters:[{name:'ICC 配置文件',extensions:['icc','icm']}],properties:['openFile']});if(r.canceled)return null;file=r.filePaths[0];}const b=await fs.readFile(file);if(b.length<128||b.length>4*1024*1024||b.toString('ascii',36,40)!=='acsp'||b.toString('ascii',16,20)!=='CMYK')throw new Error('请选择 CMYK ICC 配置文件。');return b.toString('base64');});
  handle('recent:source',async payload=>{const file=payload.path;if(!path.isAbsolute(file)||!['.psd','.ccomp','.ccompx'].includes(path.extname(file).toLowerCase()))throw new Error('最近项目路径无效。');const stat=await fs.stat(file),stamp=stat.mtimeMs+':'+stat.size;if(payload.stamp===stamp)return{stamp};const source=path.extname(file).toLowerCase()==='.psd'?await processPsd('preview',await fs.readFile(file)):await openEditable(file);return{...source,stamp};});
  handle('project:open', async requestedPath => {
    if(requestedPath&&(!path.isAbsolute(requestedPath)||!['.ccomp','.ccompx','.psd'].includes(path.extname(requestedPath).toLowerCase())))throw new Error('最近项目路径无效。');
    const result = requestedPath?{canceled:false,filePaths:[requestedPath]}:await dialog.showOpenDialog(win, { title: '打开项目或 PSD', filters: [{ name: '项目与 Photoshop 文件', extensions: ['ccompx','ccomp','psd'] }, { name: 'Photoshop PSD', extensions: ['psd'] }, { name: 'Compositor 项目', extensions: ['ccompx','ccomp'] }], properties: ['openFile'] });
    if (result.canceled) return null;
    const file = result.filePaths[0];
    if (path.extname(file).toLowerCase() === '.psd') {
      const imported = await processPsd('read',await fs.readFile(file)); pendingPath = null;
      return { ...imported, path: file, name: path.basename(file, path.extname(file)) };
    }
    const opened = await openEditable(result.filePaths[0]);
    pendingPath = result.filePaths[0];
    return { ...opened, path: result.filePaths[0], name: path.basename(result.filePaths[0], path.extname(result.filePaths[0])) };
  });
  handle('psd:export', async payload => {
    const result = await dialog.showSaveDialog(win, { title: '导出分层 PSD', defaultPath: '作品.psd', filters: [{ name: 'Photoshop PSD', extensions: ['psd'] }] });
    if (result.canceled) return null;
    const bytes = await processPsd('write',payload); await atomicWrite(result.filePath, bytes); return result.filePath;
  });
  handle('project:save', async (project, saveAs) => {
    let file = pendingLegacy||(currentPath&&path.extname(currentPath).toLowerCase()==='.ccomp'?currentPath:null);const selectedLegacy=!!pendingLegacy;pendingLegacy=null;
    if (!file || saveAs&&!selectedLegacy) {
      const result = await dialog.showSaveDialog(win, { title: '保存项目', defaultPath: file || '未命名.ccomp', filters: [{ name: 'Compositor 中文版项目', extensions: ['ccomp'] }] });
      if (result.canceled) return null;
      file = result.filePath;
    }
    await saveProject(file, project);
    currentPath = file;
    return { name: path.basename(file, '.ccomp'), path: file };
  });
  handle('image:import', async () => {
    const result = await dialog.showOpenDialog(win, { title: '导入图片为图层', filters: [{ name: '图片', extensions: ['png', 'jpg', 'jpeg', 'webp', 'bmp'] }], properties: ['openFile', 'multiSelections'] });
    if (result.canceled) return [];
    let bytes = 0;
    const images = [];
    try{
    for (const file of result.filePaths) {
      bytes += (await fs.stat(file)).size;
      const mime = { '.png': 'image/png', '.jpg': 'image/jpeg', '.jpeg': 'image/jpeg', '.webp': 'image/webp', '.bmp': 'image/bmp' }[path.extname(file).toLowerCase()];
      if (!mime) throw new Error('不支持此图片格式。');
      images.push(mime==='image/png'?{name:path.basename(file),...await imageImports.select(file)}:{ name: path.basename(file), data: `data:${mime};base64,${(await fs.readFile(file)).toString('base64')}` });
    }
    return images;
    }catch(error){await Promise.all(images.filter(x=>x.token).map(x=>imageImports.release(x.token)));throw error;}
  });
  handle('artboards:export',async(items,format,resolution=72)=>{
    if(!['png','jpeg'].includes(format)||!Array.isArray(items)||!items.length)throw new Error('画板导出数据无效。');
    const mime='image/'+format;let size=0;for(const item of items){if(typeof item.data!=='string'||!item.data.startsWith('data:'+mime+';base64,')||(size+=item.data.length)>MAX_BYTES*1.4)throw new Error('画板导出数据过大或格式无效。');}
    const chosen=await dialog.showOpenDialog(win,{title:'选择全部画板的导出文件夹',properties:['openDirectory','createDirectory']});if(chosen.canceled)return null;
    const directory=chosen.filePaths[0],extension=format==='jpeg'?'jpg':'png',output=[],{exportName}=require('./src/export-name.mjs');
    for(const item of items){const name=exportName(item.name);let index=1,file;do{file=path.join(directory,name+(index===1?'':' ('+index+')')+'.'+extension);index++;}while(await fs.stat(file).then(()=>true,()=>false));await atomicWrite(file,setImageResolution(Buffer.from(item.data.split(',')[1],'base64'),format,resolution));output.push(file);}return output;
  });
  handle('image:export', async (data, format, resolution = 72) => {
    const mime = format === 'png' ? 'image/png' : format === 'jpeg' ? 'image/jpeg' : null;
    if (!mime || typeof data !== 'string' || !data.startsWith(`data:${mime};base64,`) || data.length > MAX_BYTES * 1.4) throw new Error('导出数据无效。');
    const extension = format === 'jpeg' ? 'jpg' : 'png';
    const result = await dialog.showSaveDialog(win, { title: '导出图片', defaultPath: `作品.${extension}`, filters: [{ name: mime, extensions: [extension] }] });
    if (result.canceled) return null;
    await atomicWrite(result.filePath, setImageResolution(Buffer.from(data.split(',')[1], 'base64'), format, resolution));
    return result.filePath;
  });
  handle('image:copy', async data => {
    if (typeof data !== 'string' || !/^data:image\/png;base64,[A-Za-z0-9+/=]+$/.test(data) || data.length > MAX_BYTES * 1.4) throw new Error('复制的图片数据无效。');
    const bytes = Buffer.from(data.split(',')[1], 'base64');
    if (bytes.length < 24 || !bytes.subarray(0, 8).equals(Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]))) throw new Error('复制的图片数据无效。');
    const width = bytes.readUInt32BE(16), height = bytes.readUInt32BE(20);
    if (!width || !height || width > 16384 || height > 16384 || width * height > 16384 * 16384) throw new Error('复制图片超过尺寸限制。');
    const image = nativeImage.createFromBuffer(bytes); if (image.isEmpty()) throw new Error('图片无法解码。');
    await clipboard.write([new ClipboardItem({ 'image/png': new Blob([image.toPNG()], { type: 'image/png' }) })]); return true;
  });
  handle('image:paste', async () => {
    const items = await clipboard.read();
    const item = items.find(i => i.types.includes('image/png')) || items.find(i => i.types.some(t => t.startsWith('image/')));
    if (!item) return null;
    const type = item.types.includes('image/png') ? 'image/png' : item.types.find(t => t.startsWith('image/'));
    const blob = await item.getType(type); if (blob.size > MAX_BYTES) throw new Error('剪贴板图片超过 128 MB。');
    const image = nativeImage.createFromBuffer(Buffer.from(await blob.arrayBuffer())); if (image.isEmpty()) throw new Error('剪贴板图片无法解码。');
    const { width, height } = image.getSize();
    if (width > 16384 || height > 16384 || width * height > 16384 * 16384) throw new Error('剪贴板图片超过尺寸限制。');
    const data = image.toDataURL(); if (data.length > MAX_BYTES * 1.4) throw new Error('剪贴板图片超过 128 MB。');
    return data;
  });
  // The renderer commits a path only after all project images decode successfully.
  ipcMain.on('document:commit', (event, kind) => { trusted(event);activeDocumentId=kind?.documentId||null; currentPath = kind?.kind==='activate'?kind.path:kind === 'open' ? pendingPath : null; pendingPath = null; });
  ipcMain.on('document:close', event => { trusted(event); if (!dirty) win.close(); });
  ipcMain.on('automation:reply',(event,value)=>{trusted(event);automation?.reply(value);});
  ipcMain.on('renderer:ready',event => { trusted(event); win.webContents.send('startup:complete');automation??=require('./automation-pipe.cjs').createAutomationPipe(request=>win.webContents.send('automation:request',request)); });
  win.on('closed',()=>{automation?.close();automation=null;});
  win.loadURL(index);
});
app.on('window-all-closed', () => app.quit());
let exportShutdown=false;
app.on('before-quit',event => {if(!exportShutdown&&(!win||win.isDestroyed())){event.preventDefault();exportShutdown=true;Promise.all([pngExports.close(),rasterCache?.close(),imageImports.close(),projectFiles.close().then(()=>recovery?.close())]).finally(()=>app.quit());return;}automation?.close();pngBatches.clear();psdWorker?.terminate();});
