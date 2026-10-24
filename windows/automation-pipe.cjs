const net=require('node:net'),crypto=require('node:crypto');
const MAX_REQUEST=128*1024,MAX_RESPONSE=8*1024*1024;
function createAutomationPipe(send,env=process.env){
 const name=env.COMPOSITOR_AUTOMATION_PIPE,token=env.COMPOSITOR_AUTOMATION_TOKEN;
 if(!name&&!token)return null;
 if(!/^compositor-[a-zA-Z0-9-]{1,64}$/.test(name||'')||!(/^[a-f0-9]{64}$/).test(token||''))throw new Error('自动化连接配置无效。');
 const pending=new Map(),sockets=new Set();let closed=false;
 const failure=(code,error)=>({ok:false,code,error});
 const server=net.createServer(socket=>{
  sockets.add(socket);let buffer=Buffer.alloc(0),length=null,done=false;
  const timer=setTimeout(()=>socket.destroy(),35000);socket.on('error',()=>{});socket.on('close',()=>{clearTimeout(timer);sockets.delete(socket);});
  async function dispatch(request){
   if(typeof request?.token!=='string'||request.token.length!==64||!crypto.timingSafeEqual(Buffer.from(request.token),Buffer.from(token)))return failure('UNAUTHORIZED','自动化连接凭据无效。');
   if(request.version!==1||typeof request.method!=='string'||!request.args||typeof request.args!=='object')return failure('INVALID_REQUEST','自动化协议或请求无效。');
   const id=crypto.randomUUID();return new Promise(resolve=>{const timeout=setTimeout(()=>{pending.delete(id);resolve(failure('OUTCOME_UNKNOWN','等待编辑器超时；请读取文档或用原 operationId 重试。'));},30000);pending.set(id,value=>{clearTimeout(timeout);resolve(value);});try{send({id,method:request.method,args:request.args});}catch{pending.get(id)?.(failure('HOST_CLOSED','编辑器不可用。'));pending.delete(id);}});
  }
  socket.on('data',async data=>{
   if(done)return;if(buffer.length+data.length>MAX_REQUEST+4){socket.destroy();return;}buffer=Buffer.concat([buffer,data]);
   if(length===null&&buffer.length>=4){length=buffer.readUInt32LE(0);if(length<2||length>MAX_REQUEST){socket.destroy();return;}}
   if(length===null||buffer.length<length+4)return;done=true;
   let result;try{result=await dispatch(JSON.parse(buffer.subarray(4,length+4).toString('utf8')));}catch{result=failure('INVALID_REQUEST','自动化请求无法处理。');}
   let bytes=Buffer.from(JSON.stringify(result));if(bytes.length>MAX_RESPONSE)bytes=Buffer.from(JSON.stringify(failure('LIMIT_EXCEEDED','响应超过大小限制。')));
   const prefix=Buffer.alloc(4);prefix.writeUInt32LE(bytes.length);if(!socket.destroyed)socket.end(Buffer.concat([prefix,bytes]));
  });
 });
 server.maxConnections=4;server.on('error',error=>console.error('Automation IPC:',error.code));server.listen('\\\\.\\pipe\\'+name);
 return {reply(value){const complete=pending.get(value?.id);if(complete){pending.delete(value.id);complete(value);}},close(){if(closed)return;closed=true;for(const complete of pending.values())complete(failure('HOST_CLOSED','软件已关闭。'));pending.clear();for(const socket of sockets)socket.destroy();server.close();}};
}
module.exports={createAutomationPipe};
