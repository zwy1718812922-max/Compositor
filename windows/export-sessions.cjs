const fs=require('node:fs/promises'),path=require('node:path'),crypto=require('node:crypto');
const {createPNGCheck}=require('./png-stream-check.cjs');
const MAX_CHUNK=192*1024,MAX_BYTES=512*1024*1024;
function createExportSessions({ttlMs=300000,maxBytes=MAX_BYTES}={}){
 const sessions=new Map(),completed=new Map();let closed=false,closing,opening=0;
 const timer=setInterval(()=>{for(const [id,s] of sessions)if(Date.now()-s.touched>ttlMs)abort({sessionId:id}).catch(()=>{});},Math.min(ttlMs,30000));timer.unref();
 function get(payload){const s=sessions.get(payload?.sessionId);if(!s||s.busy)throw new Error('导出会话不存在、已关闭或正在写入。');s.touched=Date.now();return s;}
 async function begin(file,{width,height}={}){
  if(closed||sessions.size+opening>=4||!Number.isInteger(width)||!Number.isInteger(height)||width<1||height<1||width>16384||height>16384)throw new Error('导出尺寸或会话数量无效。');
  file=path.resolve(file);opening++;try{const directory=path.dirname(file),entries=await fs.opendir(directory);let examined=0;try{for await(const entry of entries){if(++examined>1000)break;const match=/^\.compositor-export-(\d+)-[a-f0-9-]{32,36}\.tmp$/.exec(entry.name);if(!match||!entry.isFile())continue;let alive=true;try{process.kill(Number(match[1]),0);}catch(error){alive=error.code!=='ESRCH';}const candidate=path.join(directory,entry.name);if(!alive&&(await fs.stat(candidate)).mtimeMs<Date.now()-600000)await fs.unlink(candidate);}}catch{ /* Orphan cleanup must not fail a new export. */ }
   const sessionId=crypto.randomUUID(),temp=path.join(directory,'.compositor-export-'+process.pid+'-'+sessionId+'.tmp'),handle=await fs.open(temp,'wx');
   if(closed){await handle.close();await fs.unlink(temp);throw new Error('导出服务已关闭。');}
   sessions.set(sessionId,{file,temp,handle,width,height,next:0,bytes:0,head:Buffer.alloc(0),tail:Buffer.alloc(0),check:createPNGCheck(width,height),touched:Date.now(),busy:false});return{sessionId,maxChunkBytes:MAX_CHUNK};
  }finally{opening--;}
 }
 async function write(payload){
  const s=get(payload);if(payload.sequence!==s.next||typeof payload.data!=='string'||!payload.data.length||payload.data.length%4||payload.data.length>MAX_CHUNK*4/3||!/^[A-Za-z0-9+/]*={0,2}$/.test(payload.data))throw new Error('导出块序号或编码无效。');
  const bytes=Buffer.from(payload.data,'base64');if(!bytes.length||bytes.length>MAX_CHUNK||s.bytes+bytes.length>maxBytes)throw new Error('导出文件超过配额。');s.busy=true;
  try{s.check.write(bytes);for(let at=0;at<bytes.length;){const {bytesWritten}=await s.handle.write(bytes,at,bytes.length-at);if(!bytesWritten)throw new Error('导出写入失败。');at+=bytesWritten;}s.head=Buffer.concat([s.head,bytes.subarray(0,Math.max(0,33-s.head.length))]);s.tail=Buffer.concat([s.tail,bytes]).subarray(-12);s.bytes+=bytes.length;s.next++;return{sequence:s.next,bytes:s.bytes};}
  catch(error){s.failed=true;throw error;}finally{s.busy=false;}
 }
 async function commit(payload){
  const prior=completed.get(payload?.sessionId);if(prior){if(prior.sequence!==payload.sequence||prior.bytes!==payload.bytes)throw new Error('导出完成参数不匹配。');return prior.file;}
  const s=get(payload);if(s.failed||payload.sequence!==s.next||payload.bytes!==s.bytes||s.head.length<33||!s.head.subarray(0,8).equals(Buffer.from('89504e470d0a1a0a','hex'))||s.head.readUInt32BE(8)!==13||s.head.toString('ascii',12,16)!=='IHDR'||s.head.readUInt32BE(16)!==s.width||s.head.readUInt32BE(20)!==s.height||!s.tail.equals(Buffer.from('0000000049454e44ae426082','hex')))throw new Error('PNG 数据不完整或尺寸不匹配。');
  s.busy=true;try{s.check.finish();await s.handle.sync();await s.handle.close();await fs.rename(s.temp,s.file);sessions.delete(payload.sessionId);completed.set(payload.sessionId,{file:s.file,sequence:s.next,bytes:s.bytes});if(completed.size>64)completed.delete(completed.keys().next().value);return s.file;}catch(error){s.failed=true;throw error;}finally{s.busy=false;}
 }
 async function abort(payload){const s=sessions.get(payload?.sessionId);if(!s)return true;if(s.busy)throw new Error('导出写入尚未结束。');sessions.delete(payload.sessionId);await s.handle.close().catch(()=>{});await fs.unlink(s.temp).catch(error=>{if(error.code!=='ENOENT')throw error;});return true;}
 function close(){return closing??=(async()=>{closed=true;clearInterval(timer);for(const s of sessions.values())while(s.busy)await new Promise(r=>setTimeout(r,1));await Promise.all([...sessions.keys()].map(sessionId=>abort({sessionId})));})();}
 return {begin,write,commit,abort,close,stats:()=>({sessions:sessions.size,bytes:[...sessions.values()].reduce((n,s)=>n+s.bytes,0)})};
}
module.exports={createExportSessions,MAX_CHUNK};
