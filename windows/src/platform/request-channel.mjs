// Owns host requests independently of the document and UI lifecycle.
export function createRequestChannel(send) {
 let serial=0,closed=false;const pending=new Map();
 const failure=(code,error)=>({ok:false,error,code});
 function finish(id,result){const entry=pending.get(id);if(!entry)return false;pending.delete(id);if(entry.timer)clearTimeout(entry.timer);entry.resolve(result);return true;}
 return {
  invoke(method,payload,{timeoutMs=0}={}){
   if(closed)return Promise.resolve(failure('HOST_CLOSED','桌面连接已关闭。'));
   return new Promise(resolve=>{
    const id=++serial,entry={resolve};pending.set(id,entry);
    // Interactive dialogs intentionally have no deadline unless explicitly supplied.
    if(timeoutMs>0)entry.timer=setTimeout(()=>finish(id,failure('HOST_TIMEOUT','桌面请求超时。')),timeoutMs);
    try{send({id,method,payload});}catch(error){finish(id,failure('HOST_SEND_FAILED',error.message));}
   });
  },
  receive(message){return message&&Number.isInteger(message.id)&&finish(message.id,message.result);},
  dispose(){if(closed)return;closed=true;for(const id of pending.keys())finish(id,failure('HOST_CLOSED','桌面连接已关闭。'));},
  get pendingCount(){return pending.size;}
 };
}
