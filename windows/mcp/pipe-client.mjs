import net from 'node:net';
export const MAX_REQUEST=128*1024,MAX_RESPONSE=8*1024*1024;
export function connectionFromEnv(env=process.env){
 const name=env.COMPOSITOR_AUTOMATION_PIPE,token=env.COMPOSITOR_AUTOMATION_TOKEN;
 if(!/^compositor-[a-zA-Z0-9-]{1,64}$/.test(name||'')||!(/^[a-f0-9]{64}$/).test(token||''))throw new Error('请先运行 MCP 启动器，并使用它生成的连接配置。');
 return {name,token};
}
export async function callEditor(connection,method,args){
 const bytes=Buffer.from(JSON.stringify({version:1,token:connection.token,method,args}));if(bytes.length>MAX_REQUEST)throw new Error('请求超过 128 KiB，请减少批量操作或文字长度。');
 // A native pipe instance is recreated between calls. Retry only before sending.
 for(let attempt=0;;attempt++)try{return await request(connection,bytes);}catch(error){if(!error.retryableConnect||attempt>=20)throw error;await new Promise(resolve=>setTimeout(resolve,25));}
}
function request(connection,bytes){
 return new Promise((resolve,reject)=>{
  const socket=net.connect('\\\\.\\pipe\\'+connection.name);let buffer=Buffer.alloc(0),length=null,settled=false,connected=false;
  const timer=setTimeout(()=>finish(new Error('OUTCOME_UNKNOWN: 连接超时，请读取文档或用原 operationId 重试。')),34000);
  function finish(error,value){if(settled)return;settled=true;clearTimeout(timer);socket.destroy();error?reject(error):resolve(value);}
  socket.on('connect',()=>{connected=true;const prefix=Buffer.alloc(4);prefix.writeUInt32LE(bytes.length);socket.write(Buffer.concat([prefix,bytes]));});
  socket.on('error',error=>finish(Object.assign(new Error((connected?'OUTCOME_UNKNOWN: 连接中断，请读取文档或用原 operationId 重试。':'HOST_UNAVAILABLE: 软件未启用 MCP、已关闭或连接配置已过期。')+error.code),{retryableConnect:!connected&&['ENOENT','EBUSY'].includes(error.code)})));
  socket.on('data',data=>{if(buffer.length+data.length>MAX_RESPONSE+4){finish(new Error('响应超过大小限制。'));return;}buffer=Buffer.concat([buffer,data]);if(length===null&&buffer.length>=4){length=buffer.readUInt32LE(0);if(length<2||length>MAX_RESPONSE){finish(new Error('响应长度无效。'));return;}}if(length!==null&&buffer.length>=length+4){try{finish(null,JSON.parse(buffer.subarray(4,length+4).toString('utf8')));}catch{finish(new Error('响应格式无效。'));}}});
  socket.on('end',()=>{if(!settled)finish(new Error('OUTCOME_UNKNOWN: 连接提前结束，请读取文档或用原 operationId 重试。'));});
 });
}
