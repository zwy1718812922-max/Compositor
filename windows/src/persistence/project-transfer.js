import {serialize,pixelRevision,baseLayer} from '../editor.js';
import {exportPNG} from '../tiled-export.js';
import {releasePreview} from '../render-preview.js';
import {memoryBudget} from '../memory-budget.mjs';
import {validateProject} from './project-schema.mjs';
function encode(bytes){let value='';for(let at=0;at<bytes.length;at+=8192)value+=String.fromCharCode(...bytes.subarray(at,at+8192));return btoa(value);}
async function invoke(api,method,payload){const response=await api[method](payload);if(!response?.ok)throw new Error(response?.error||'项目保存失败。');return response.value;}
export async function writeProjectContainer(api,project,{session,valid=()=>true,progress=()=>{}}={}){
 const sources=new Map();for(const layer of project.layers)for(const item of [layer,layer.mask])if(item?.canvas&&!sources.has(item.canvas))sources.set(item.canvas,{revision:pixelRevision(item.canvas)});
 const current=()=>valid()&&[...sources].every(([source,info])=>pixelRevision(source)===info.revision);
 try{
  let completed=0;
  for(const [source,info] of sources){
   if(!current())throw new Error('保存时文档已改变，已保留原文件。');
   await invoke(api,'beginProjectAsset',{sessionId:session.sessionId,width:source.width,height:source.height});let sequence=0;
   const p={width:source.width,height:source.height,colorMode:'RGB',layers:[{...baseLayer('Asset'),canvas:source}]};
   try{await exportPNG(p,{backend:'canvas2d',proof:false,valid:current,sink:{async write(bytes){for(let at=0;at<bytes.length;at+=session.maxChunkBytes){if(!current())throw new Error('保存已取消或文档已改变。');await invoke(api,'writeProjectAsset',{sessionId:session.sessionId,sequence,data:encode(bytes.subarray(at,at+session.maxChunkBytes))});sequence++;}}}});}
   finally{releasePreview(p);memoryBudget.release(p);}
   info.asset=await invoke(api,'finishProjectAsset',{sessionId:session.sessionId,sequence});progress(++completed/Math.max(1,sources.size)*100);
  }
  if(!current())throw new Error('保存时文档已改变，已保留原文件。');
  const dto=serialize(project,false,new Map(),item=>({asset:sources.get(item.canvas).asset}));validateProject(dto);
  return await invoke(api,'commitProjectSave',{sessionId:session.sessionId,project:dto});
 }catch(error){await api.abortProjectSave({sessionId:session.sessionId}).catch(()=>{});throw error;}
}
