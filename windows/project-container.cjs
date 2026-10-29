const fs=require('node:fs/promises'),path=require('node:path'),crypto=require('node:crypto');
const {createPNGCheck}=require('./png-stream-check.cjs'),{validateProject}=require('./src/persistence/project-schema.mjs');
const {CONTAINER_MAGIC,CONTAINER_END,MAX_MANIFEST_BYTES,MAX_ASSET_BYTES,MAX_PROJECT_CHUNK,validateContainerIndex}=require('./src/persistence/container-format.mjs');
const hash=bytes=>crypto.createHash('sha256').update(bytes).digest(),hex=bytes=>bytes.toString('hex');
const alive=pid=>{try{process.kill(pid,0);return true;}catch(error){return error.code==='EPERM';}};
async function exact(file,size,position){const bytes=Buffer.alloc(size);let at=0;while(at<size){const r=await file.read(bytes,at,size-at,position+at);if(!r.bytesRead)throw Error('项目文件被截断。');at+=r.bytesRead;}return bytes;}
async function write(file,bytes,position=0){let at=0;while(at<bytes.length){const r=await file.write(bytes,at,bytes.length-at,position+at);if(!r.bytesWritten)throw Error('项目写入中断。');at+=r.bytesWritten;}}
async function replace(temp,target){
 try{await fs.rename(temp,target);}catch(error){
  if(process.platform!=='win32'||!['EPERM','EACCES','EEXIST'].includes(error.code)||!(await fs.stat(target).catch(()=>null))?.isFile())throw error;
  // MoveFileEx cannot replace a pinned Windows reader; ReplaceFile retains that generation.
  const command="$ErrorActionPreference='Stop';[IO.File]::Replace($env:COMPOSITOR_PROJECT_TEMP,$env:COMPOSITOR_PROJECT_TARGET,[NullString]::Value)",exec=require('node:util').promisify(require('node:child_process').execFile);
  await exec(path.join(process.env.SystemRoot,'System32/WindowsPowerShell/v1.0/powershell.exe'),['-NoProfile','-NonInteractive','-EncodedCommand',Buffer.from(command,'utf16le').toString('base64')],{env:{...process.env,COMPOSITOR_PROJECT_TEMP:temp,COMPOSITOR_PROJECT_TARGET:target},windowsHide:true,maxBuffer:65536});
 }
}
async function readContainer(file){
 const handle=await fs.open(file,'r');try{
  const stat=await handle.stat();if(stat.size<56||(await exact(handle,8,0)).toString()!==CONTAINER_MAGIC)throw Error('项目容器文件头无效。');
  const footer=await exact(handle,48,stat.size-48),length=Number(footer.readBigUInt64LE());if(footer.subarray(40).toString()!==CONTAINER_END||!Number.isSafeInteger(length)||length<2||length>MAX_MANIFEST_BYTES||length>stat.size-56)throw Error('项目容器尾部或元数据长度无效。');
  const start=stat.size-48-length,bytes=await exact(handle,length,start);if(!hash(bytes).equals(footer.subarray(8,40)))throw Error('项目元数据校验失败。');const manifest=JSON.parse(bytes.toString('utf8')),assets=validateContainerIndex(manifest,start);validateProject(manifest.project);
  const verified=new Set(),streams=new Set();let closed=false;
  async function verify(id){if(closed)throw Error('项目读取会话已关闭。');const entry=assets.get(id);if(!entry)throw Error('项目资产不存在。');if(verified.has(id))return entry;const digest=crypto.createHash('sha256'),check=createPNGCheck(entry.width,entry.height),buffer=Buffer.alloc(Math.min(1024*1024,entry.length));for(let at=0;at<entry.length;){const count=Math.min(buffer.length,entry.length-at),r=await handle.read(buffer,0,count,entry.offset+at);if(!r.bytesRead)throw Error('项目资产被截断。');const part=buffer.subarray(0,r.bytesRead);digest.update(part);check.write(part);at+=r.bytesRead;}check.finish();if(digest.digest('hex')!==id)throw Error('项目像素资产校验失败。');verified.add(id);return entry;}
  return{project:manifest.project,manifest,manifestHash:hex(footer.subarray(8,40)),async stream(id){const entry=await verify(id);if(closed)throw Error('项目读取会话已关闭。');const stream=require('node:fs').createReadStream(null,{fd:handle.fd,start:entry.offset,end:entry.offset+entry.length-1,autoClose:true,fs:{read(_fd,buffer,offset,length,position,callback){handle.read(buffer,offset,length,position).then(r=>callback(null,r.bytesRead,buffer),callback);},close(_fd,callback){callback(null);}}});streams.add(stream);stream.once('close',()=>streams.delete(stream));return stream;},async verifyAll(){for(const id of assets.keys())await verify(id);},async close(){closed=true;for(const stream of streams)stream.destroy();await handle.close().catch(()=>{});}};
 }catch(error){await handle.close();throw error;}
}
function createProjectContainers({authorizeWrite=()=>{}}={}){
 const sessions=new Map(),completed=new Map(),sources=new Map();let shutting=false,creating=0,opening=0;
 function session(id){const s=sessions.get(id);if(!s)throw Error('项目保存会话不存在。');return s;}
 async function locked(s,run){if(s.cancelled)throw Error('项目保存已取消。');if(s.busy)throw Error('项目保存请求尚未完成。');s.busy=true;try{return await run();}finally{s.busy=false;}}
 async function abort(id){const s=sessions.get(id);if(!s)return;s.cancelled=true;while(s.busy)await new Promise(resolve=>setImmediate(resolve));if(completed.has(id))return{committed:true};sessions.delete(id);await s.file.close().catch(()=>{});await fs.unlink(s.temp).catch(()=>{});}
 return{
  async begin(target,context={}){
   if(shutting||sessions.size+creating>=4)throw Error('项目保存会话过多或宿主正在关闭。');creating++;try{target=path.resolve(target);const directory=path.dirname(target);await fs.access(directory);await authorizeWrite(context,8);
   for(const name of await fs.readdir(directory)){const match=/^\.compositor-project-(\d+)-[a-f0-9]{32}\.tmp$/.exec(name);if(match&&!alive(Number(match[1]))){const orphan=path.join(directory,name),st=await fs.lstat(orphan);if(st.isFile()&&!st.isSymbolicLink())await fs.unlink(orphan).catch(()=>{});}}
   const id=crypto.randomUUID().replaceAll('-',''),temp=path.join(directory,'.compositor-project-'+process.pid+'-'+id+'.tmp'),file=await fs.open(temp,'wx');try{await write(file,Buffer.from(CONTAINER_MAGIC));if(shutting)throw Error('宿主正在关闭。');sessions.set(id,{id,target,temp,file,context,position:8,assets:new Map()});return{sessionId:id,maxChunkBytes:MAX_PROJECT_CHUNK};}catch(error){await file.close();await fs.unlink(temp).catch(()=>{});throw error;}}finally{creating--;}
  },
  async beginAsset(p){const s=session(p.sessionId);return locked(s,async()=>{if(s.current||![p.width,p.height].every(n=>Number.isInteger(n)&&n>0&&n<=16384))throw Error('项目资产尺寸或写入状态无效。');s.current={offset:s.position,width:p.width,height:p.height,length:0,sequence:0,hash:crypto.createHash('sha256'),check:createPNGCheck(p.width,p.height)};return true;});},
  async writeAsset(p){const s=session(p.sessionId);return locked(s,async()=>{const a=s.current;if(!a||p.sequence!==a.sequence||typeof p.data!=='string'||p.data.length>MAX_PROJECT_CHUNK*4/3+4||!/^[A-Za-z0-9+/]+={0,2}$/.test(p.data))throw Error('项目资产块序号或长度无效。');const bytes=Buffer.from(p.data,'base64');if(!bytes.length||bytes.length>MAX_PROJECT_CHUNK||a.length+bytes.length>MAX_ASSET_BYTES)throw Error('项目资产超过当前流式工作区。');await authorizeWrite(s.context,bytes.length);a.check.write(bytes);await write(s.file,bytes,s.position);a.hash.update(bytes);a.length+=bytes.length;a.sequence++;s.position+=bytes.length;return true;});},
  async finishAsset(p){const s=session(p.sessionId);return locked(s,async()=>{const a=s.current;if(!a||p.sequence!==a.sequence)throw Error('项目资产完成序号无效。');a.check.finish();const id=a.hash.digest('hex'),entry={id,offset:a.offset,length:a.length,width:a.width,height:a.height};if(s.assets.has(id)){await s.file.truncate(a.offset);s.position=a.offset;}else s.assets.set(id,entry);s.current=null;return{id,width:a.width,height:a.height};});},
  async commit(p){if(completed.has(p.sessionId))return completed.get(p.sessionId);const s=session(p.sessionId);return locked(s,async()=>{if(s.current)throw Error('项目资产尚未结束。');validateProject(p.project);const manifest={format:'com.compositor.container',version:1,project:p.project,assets:[...s.assets.values()]};validateContainerIndex(manifest,s.position);const bytes=Buffer.from(JSON.stringify(manifest));if(bytes.length>MAX_MANIFEST_BYTES)throw Error('项目元数据超过当前工作区。');await authorizeWrite(s.context,bytes.length+48);const footer=Buffer.alloc(48);footer.writeBigUInt64LE(BigInt(bytes.length));hash(bytes).copy(footer,8);footer.write(CONTAINER_END,40);await write(s.file,bytes,s.position);await write(s.file,footer,s.position+bytes.length);await s.file.sync();await s.file.close();if(s.cancelled)throw Error('项目保存已取消。');await replace(s.temp,s.target);sessions.delete(s.id);const result={path:s.target,name:path.basename(s.target,path.extname(s.target)),manifestHash:hex(footer.subarray(8,40)),bytes:s.position+bytes.length+48,context:s.context};completed.set(s.id,result);if(completed.size>64)completed.delete(completed.keys().next().value);return result;});},
  abort,
  async open(file,{verifyAll=false}={}){if(shutting||sources.size+opening>=64)throw Error('项目读取会话过多或宿主正在关闭。');opening++;let source;try{source=await readContainer(file);if(shutting)throw Error('宿主正在关闭。');if(verifyAll)await source.verifyAll();const id=crypto.randomUUID().replaceAll('-','');sources.set(id,source);return{project:source.project,storage:{id,assetBase:'compositor-project://'+id+'/'},manifestHash:source.manifestHash};}catch(error){await source?.close();throw error;}finally{opening--; }},
  async stream(id,asset){const source=sources.get(id);if(!source)throw Error('项目读取会话不存在。');return source.stream(asset);},
  async release(id){const source=sources.get(id);if(source){sources.delete(id);await source.close();}},
  stats:()=>({writes:sessions.size,reads:sources.size}),
  async close(){shutting=true;while(creating||opening)await new Promise(resolve=>setImmediate(resolve));await Promise.all([...sessions.keys()].map(abort));await Promise.all([...sources.values()].map(s=>s.close()));sources.clear();}
 };
}
module.exports={readContainer,createProjectContainers};
