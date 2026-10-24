// One executor is shared without conflating caller cancellation with executor exit.
export function createJobScheduler({capacity=32,now=()=>Date.now(),burst=4,reserve=()=>({release(){}})}={}){
 const queued=[],running=new Map();let serial=0,starts=0,closed=false,pumping=false;
 const failure=(code,message)=>Object.assign(new Error(message),{code});
 function settle(job,value,error){if(job.settled)return;job.settled=true;error?job.reject(error):job.resolve(value);}
 function cancelJob(job){if(job.cancelled)return;job.cancelled=true;job.controller.abort();try{job.cancel?.();}catch{}settle(job,null);}
 function choose(){const sorted=[...queued].sort((a,b)=>b.priority-a.priority||a.order-b.order);return starts%burst===burst-1?queued[0]:sorted[0];}
 async function pump(){
  if(pumping)return;pumping=true;
  try{while(!closed&&queued.length){const job=choose();queued.splice(queued.indexOf(job),1);if(job.cancelled||!job.valid()){settle(job,null);continue;}
   let lease;try{lease=reserve(job.estimatedBytes,{owner:job.owner,kind:job.kind});if(!lease)throw failure('RESOURCE_LIMIT','任务所需工作区超过当前资源预算。');}catch(error){settle(job,null,error);continue;}
   running.set(job.taskId,job);starts++;
   const context={taskId:job.taskId,documentId:job.documentId,revision:job.revision,kind:job.kind,signal:job.controller.signal,valid:()=>!closed&&!job.cancelled&&job.valid(),onCancel:fn=>{job.cancel=fn;if(job.cancelled)fn();}};
   try{const value=await job.run(context);if(context.valid())settle(job,value);else{job.discard?.(value);settle(job,null);}}
   catch(error){if(job.cancelled||closed)settle(job,null);else settle(job,null,error);}
   finally{running.delete(job.taskId);lease.release();}
  }}finally{pumping=false;}
 }
 function submit({taskId,owner,documentId,revision=0,kind='preview',priority=1,estimatedBytes=0,latest=true,key=owner,valid=()=>true,run,discard}){
  if(closed)return Promise.reject(failure('SCHEDULER_CLOSED','任务调度器已关闭。'));
  if(!Number.isFinite(estimatedBytes)||estimatedBytes<0||typeof run!=='function')return Promise.reject(failure('INVALID_TASK','任务参数无效。'));
  const order=++serial;if(latest){for(const job of [...queued,...running.values()])if(job.latest&&job.key===key)cancelJob(job);for(let n=queued.length-1;n>=0;n--)if(queued[n].cancelled)queued.splice(n,1);}
  if(queued.length>=capacity)return Promise.reject(failure('QUEUE_FULL','后台任务队列已满，请稍后重试。'));
  return new Promise((resolve,reject)=>{queued.push({taskId:taskId??order,order,owner,documentId,revision,kind,priority,estimatedBytes,latest,key,valid,run,discard,resolve,reject,controller:new AbortController(),submittedAt:now()});queueMicrotask(pump);});
 }
 return {submit,cancel(owner,kind){for(const job of [...queued,...running.values()])if((!owner||job.owner===owner)&&(!kind||job.kind===kind))cancelJob(job);for(let n=queued.length-1;n>=0;n--)if(queued[n].cancelled)queued.splice(n,1);},clear(){for(const job of [...queued,...running.values()])cancelJob(job);queued.length=0;},dispose(){this.clear();closed=true;},stats:()=>({queued:queued.length,running:running.size,closed}),snapshot:()=>[...running.values(),...queued].map(({taskId,documentId,revision,kind,priority,estimatedBytes,submittedAt,cancelled})=>({taskId,documentId,revision,kind,priority,estimatedBytes,submittedAt,cancelled}))};
}
