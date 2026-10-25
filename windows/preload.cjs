const { contextBridge, ipcRenderer } = require('electron');
const subscriptions=new Set();
function subscribe(channel,callback){
  const listener=(_event,value)=>callback(value);
  let active=true;
  const unsubscribe=()=>{if(!active)return;active=false;ipcRenderer.removeListener(channel,listener);subscriptions.delete(unsubscribe);};
  subscriptions.add(unsubscribe);ipcRenderer.on(channel,listener);return unsubscribe;
}
window.addEventListener('pagehide',()=>{for(const unsubscribe of subscriptions)unsubscribe();},{once:true});
contextBridge.exposeInMainWorld('desktop', {
  createRasterStore:()=>ipcRenderer.invoke('raster:create'),beginRasterPage:p=>ipcRenderer.invoke('raster:begin',p),writeRasterPage:p=>ipcRenderer.invoke('raster:write',p),commitRasterPage:p=>ipcRenderer.invoke('raster:commit',p),releaseRasterPage:p=>ipcRenderer.invoke('raster:release',p),rasterStoreStats:()=>ipcRenderer.invoke('raster:stats'),
  beginPNGExport:payload=>ipcRenderer.invoke('png:begin',payload),writePNGExport:payload=>ipcRenderer.invoke('png:write',payload),commitPNGExport:payload=>ipcRenderer.invoke('png:commit',payload),abortPNGExport:payload=>ipcRenderer.invoke('png:abort',payload),beginPNGExportBatch:()=>ipcRenderer.invoke('png:batchBegin'),endPNGExportBatch:payload=>ipcRenderer.invoke('png:batchEnd',payload),
  recentSource:payload=>ipcRenderer.invoke('recent:source',payload),
  openProject: file => ipcRenderer.invoke('project:open',file),
  colorProfile:kind=>ipcRenderer.invoke('color:profile',kind),
  pickScreenColor:id=>ipcRenderer.invoke('screen:pickColor',id),
  cancelScreenColor:id=>ipcRenderer.invoke('screen:cancelColor',id),
  saveProject: (project, saveAs) => ipcRenderer.invoke('project:save', project, saveAs),
  aiRun:payload=>ipcRenderer.invoke('ai:run',payload),aiCancel:()=>ipcRenderer.invoke('ai:cancel'),onAiProgress:fn=>subscribe('ai:progress',fn),
  fonts:()=>ipcRenderer.invoke('fonts:list'),
  exportWorkspace:text=>ipcRenderer.invoke('workspace:export',text),
  importImages: () => ipcRenderer.invoke('image:import'),
  beginProjectSave:p=>ipcRenderer.invoke('project:begin',p),beginProjectAsset:p=>ipcRenderer.invoke('project:assetBegin',p),writeProjectAsset:p=>ipcRenderer.invoke('project:assetWrite',p),finishProjectAsset:p=>ipcRenderer.invoke('project:assetEnd',p),commitProjectSave:p=>ipcRenderer.invoke('project:commit',p),abortProjectSave:p=>ipcRenderer.invoke('project:abort',p),releaseProjectSource:p=>ipcRenderer.invoke('project:sourceRelease',p),projectStoreStats:p=>ipcRenderer.invoke('project:stats',p),listRecoveries:p=>ipcRenderer.invoke('recovery:list',p),openRecovery:p=>ipcRenderer.invoke('recovery:open',p),discardRecovery:p=>ipcRenderer.invoke('recovery:discard',p),releaseRecoveryClaim:p=>ipcRenderer.invoke('recovery:release',p),forgetCheckpoint:p=>ipcRenderer.invoke('recovery:forget',p),

  releaseImportedImage:token=>ipcRenderer.invoke('image:release',token),
  exportArtboards:(items,format,resolution)=>ipcRenderer.invoke('artboards:export',items,format,resolution),
  exportImage: (data, format, resolution) => ipcRenderer.invoke('image:export', data, format, resolution),
  exportPsd: payload => ipcRenderer.invoke('psd:export', payload),
  windowAction: action => ipcRenderer.invoke('window:action', action),
  copyImage: data => ipcRenderer.invoke('image:copy', data),
  pasteImage: () => ipcRenderer.invoke('image:paste'),
  setDirty: dirty => ipcRenderer.send('document:dirty', dirty),
  commitDocument: kind => ipcRenderer.send('document:commit', kind),
  rendererReady: () => ipcRenderer.send('renderer:ready'),
  close: () => ipcRenderer.send('document:close'),
  onCommand: callback => subscribe('command',callback),
  onAutomation: callback => subscribe('automation:request',callback),
  automationReply: value => ipcRenderer.send('automation:reply',value)
});
