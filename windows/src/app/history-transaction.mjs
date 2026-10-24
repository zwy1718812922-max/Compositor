// Immutable pixel snapshots stay shared. Opaque resources compare by identity,
// so checking a parameter preview never clones or scans full bitmap contents.
export function sameHistoryState(a,b){
 if(Object.is(a,b))return true;
 if(!a||!b||typeof a!=='object'||typeof b!=='object')return false;
 if(Array.isArray(a)||Array.isArray(b))return Array.isArray(a)&&Array.isArray(b)&&a.length===b.length&&a.every((value,i)=>sameHistoryState(value,b[i]));
 const plain=value=>Object.getPrototypeOf(value)===Object.prototype||Object.getPrototypeOf(value)===null;
 if(!plain(a)||!plain(b))return false;
 const keys=Object.keys(a);return keys.length===Object.keys(b).length&&keys.every(key=>Object.hasOwn(b,key)&&sameHistoryState(a[key],b[key]));
}
export function createHistoryTransaction({capture,restore,history,documentState,valid=()=>true}){
 const before=capture(),marker=documentState.capture(),undo=[...history.undoStack],redo=[...history.redoStack];let active=true,pushed=false,failed=false;
 return {
  before,get pushed(){return pushed;},
  async recover(){if(!failed||!valid())return false;await restore(before);if(!valid())return false;history.undoStack=undo;history.redoStack=redo;history.trim();documentState.restore(marker);failed=false;return true;},
  checkpoint(){if(!active||!valid())return false;if(!pushed){history.push(before);pushed=true;}return true;},
  async finish(cancel=false){
   if(!active)return {changed:false,restored:false};active=false;
   if(!valid())return {changed:false,restored:false,invalid:true};
   if(!pushed)return {changed:false,restored:false};
   try{if(cancel||sameHistoryState(before,capture())){
    // Restore first. A failed restore must not discard the user's undo history.
    await restore(before);
    if(!valid())return {changed:false,restored:false,invalid:true};
    history.undoStack=undo;history.redoStack=redo;history.trim();documentState.restore(marker);
    return {changed:false,restored:true};
   }
   return {changed:true,restored:false};}catch(error){failed=true;throw error;}
  }
 };
}
