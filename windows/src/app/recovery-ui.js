export function setupRecoveryUI({valid,refresh,toast}){
 const dialog=document.createElement('dialog');dialog.id='edit-recovery';dialog.innerHTML='<h2>恢复未完成的编辑</h2><p>编辑未能完整恢复，原始撤销快照已保留。可重试恢复编辑前状态。</p><footer><button id="edit-recovery-later">稍后恢复</button><button id="edit-recovery-restore">恢复编辑前状态</button></footer>';document.body.append(dialog);const retry=document.createElement('button');retry.id='edit-recovery-retry';retry.textContent='恢复未完成的编辑';retry.hidden=true;document.getElementById('status').after(retry);const queue=[];
 const show=()=>{if(queue.length&&!dialog.open)dialog.showModal();};retry.onclick=show;
 dialog.querySelector('#edit-recovery-later').onclick=()=>dialog.close();
 dialog.querySelector('#edit-recovery-restore').onclick=async()=>{const pending=queue[0];if(!pending||!valid(pending.owner)){toast('请返回发生错误的文档再恢复。');return;}const button=dialog.querySelector('#edit-recovery-restore');button.disabled=true;try{if(await pending.recover()!==true)throw new Error('恢复尚未完成。');queue.shift();retry.hidden=!queue.length;dialog.close();refresh();show();}catch(error){toast(error.message);}finally{button.disabled=false;}};
 return {offer(entry){if(!queue.some(value=>value.id===entry.id))queue.push(entry);retry.hidden=false;show();},show,get pending(){return!!queue.length;}};
}
