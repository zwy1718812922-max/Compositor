import {writeProjectContainer} from '../persistence/project-transfer.js';
import {createManagedJobs} from '../managed-jobs.js';

export function setupCheckpointRecovery(state){
 const {api}=state,records=new Map(),jobs=createManagedJobs('recovery-checkpoint');let disposed=false,restoring=false;
 const panel=document.createElement('section');panel.id='checkpoint-recovery';panel.hidden=true;
 const title=document.createElement('h2');title.textContent='恢复未保存的项目';const note=document.createElement('p');note.textContent='恢复后将打开未保存副本，原项目文件保持原样。';const list=document.createElement('div');list.id='checkpoint-recovery-list';panel.append(title,note,list);document.getElementById('home-screen').prepend(panel);
 function record(owner){let value=records.get(owner);if(!value){value={serial:0,closed:false,stored:false,lastRevision:-1};records.set(owner,value);}return value;}
 async function call(method,payload){const result=await api[method](payload);if(!result?.ok)throw new Error(result?.error||'恢复副本操作失败。');return result.value;}
 async function releaseOrigin(owner){const origin=owner.recoveryOrigin;if(origin){await call('discardRecovery',origin);owner.recoveryOrigin=null;}}
 async function stop(owner,value){value.serial++;clearTimeout(value.timer);jobs.cancel(owner);if(value.execution)await value.execution;}
 async function forget(owner,value){await stop(owner,value);if(value.stored||value.attempted){await call('forgetCheckpoint',{documentId:owner.id});value.stored=false;value.attempted=false;}await releaseOrigin(owner);}
 async function save(owner,value){
  if(disposed||value.closed||!owner.dirty)return;
  if(!state.idle()){value.timer=setTimeout(()=>save(owner,value),500);return;}
  if(value.lastRevision===owner.revision)return;
  const serial=value.serial;
  try{await jobs.submit({owner,kind:'checkpoint',latest:true,estimatedBytes:0,valid:()=>!disposed&&!value.closed&&serial===value.serial&&owner.dirty,run:async context=>{
   let finish;value.execution=new Promise(resolve=>finish=resolve);
   try{await value.cleaning;const doc=state.capture(owner);if(!doc)return null;const revision=owner.revision,valid=()=>context.valid()&&state.idle()&&owner.revision===revision&&owner.dirty;
    if(!valid())return null;value.attempted=true;
    const session=await call('beginProjectSave',{recovery:{documentId:owner.id,name:doc.name,sourcePath:doc.path||doc.sourcePath||owner.recoverySourcePath||null,revision}});
    await writeProjectContainer(api,doc.project,{session,valid});value.stored=true;value.lastRevision=revision;
    if(owner.recoveryOrigin)await releaseOrigin(owner);document.body.dataset.checkpointSerial=String(Number(document.body.dataset.checkpointSerial||0)+1);return true;
   }finally{finish();value.execution=null;}
  }});}catch(error){if(!disposed&&!value.closed&&serial===value.serial){if(!value.warned){state.toast('自动恢复副本未更新：'+error.message);value.warned=true;}value.timer=setTimeout(()=>save(owner,value),30000);}}
 }
 function changed(owner){if(disposed||!api.capabilities.listRecoveries)return;const value=record(owner);if(value.closed)return;
  if(!owner.dirty){if(value.stored||value.attempted){value.cleaning=forget(owner,value).catch(error=>state.toast('恢复副本清理失败：'+error.message));}return;}
  value.serial++;clearTimeout(value.timer);jobs.cancel(owner);value.timer=setTimeout(()=>save(owner,value),2000);
 }
 async function refresh(){if(disposed||!api.capabilities.listRecoveries)return;const candidates=await call('listRecoveries');list.replaceChildren();panel.hidden=!candidates.length;
  for(const candidate of candidates){const item=document.createElement('article'),label=document.createElement('strong'),detail=document.createElement('p'),restore=document.createElement('button'),discard=document.createElement('button');item.dataset.recoveryId=candidate.id;label.textContent=candidate.name;detail.textContent=(candidate.modifiedUtc?new Date(candidate.modifiedUtc).toLocaleString('zh-CN'):'时间不可读')+(candidate.damaged?' · 将尝试查找完整副本':'');if(candidate.sourcePath)detail.title=candidate.sourcePath;restore.textContent='恢复副本';discard.textContent='放弃恢复';discard.title='永久删除此恢复副本，保留原项目文件';restore.dataset.recoveryAction='restore';discard.dataset.recoveryAction='discard';
   restore.onclick=async()=>{if(restoring||!state.idle()){state.toast('请先完成当前编辑，再恢复项目。');return;}restoring=true;panel.setAttribute('aria-busy','true');try{await state.restore(candidate);await refresh();}catch(error){state.toast('恢复失败，副本已保留：'+error.message);}finally{restoring=false;panel.removeAttribute('aria-busy');}};
   discard.onclick=async()=>{if(restoring)return;try{await call('discardRecovery',{id:candidate.id});await refresh();}catch(error){state.toast(error.message);}};item.append(label,detail,restore,discard);list.append(item);
  }
 }
 return{changed,refresh,
  async saved(owner){const value=record(owner);await forget(owner,value);value.lastRevision=owner.revision;value.warned=false;},
  async closed(owner){const value=record(owner);value.closed=true;try{await forget(owner,value);records.delete(owner);}catch(error){value.closed=false;changed(owner);throw error;}},
  dispose(){disposed=true;for(const value of records.values())clearTimeout(value.timer);jobs.dispose();records.clear();}
 };
}
