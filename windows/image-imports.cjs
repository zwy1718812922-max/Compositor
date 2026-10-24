const fs=require('node:fs/promises'),crypto=require('node:crypto');
function createImageImports(){
 const entries=new Map();
 async function release(token){const entry=entries.get(token);if(!entry)return;entries.delete(token);entry.stream?.destroy();await entry.handle.close().catch(()=>{});}
 return{
  async select(file){if(entries.size>=32)throw Error('待导入图片过多。');const handle=await fs.open(file,'r');try{const bytes=Buffer.alloc(24),{bytesRead}=await handle.read(bytes,0,24,0);if(bytesRead!==24||bytes.subarray(0,8).toString('hex')!=='89504e470d0a1a0a'||bytes.toString('ascii',12,16)!=='IHDR')throw Error('PNG 图片损坏。');const width=bytes.readUInt32BE(16),height=bytes.readUInt32BE(20);if(!width||!height||width>16384||height>16384)throw Error('图片尺寸超过限制。');const token=crypto.randomUUID().replaceAll('-','');entries.set(token,{handle});return{token,url:'compositor-image://selected/'+token,pixelCount:width*height};}catch(error){await handle.close();throw error;}},
  open(token){const entry=entries.get(token);if(!entry||entry.stream)throw Error('图片导入令牌无效。');entry.stream=entry.handle.createReadStream({start:0,autoClose:false});return entry.stream;},
  release,async close(){await Promise.all([...entries.keys()].map(release));},get size(){return entries.size;}
 };
}
module.exports={createImageImports};
