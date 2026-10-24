import {sameHistoryState} from './history-transaction.mjs';
// Synchronous model previews do not enter history until confirmation. Pixel
// snapshots and runtime resources are supplied by the caller, never deep cloned.
export function createDeferredTransaction({before,read,restore,restoreState,history,valid=()=>true,forceChanged=false,commit=()=>{},equal=sameHistoryState}){
 const initial=read();let status='active',failure=null,recovery=null;
 function rollback(){restore();restoreState?.(before);}
 function retain(error){
  failure=error;status='failed';
  if(!history.undoStack.includes(before)){history.undoStack.push(before);history.trim();}
 }
 function failedCommit(error,undo,redo){
  failure=error;status='failed';recovery={undo,redo};
  try{rollback();history.undoStack=undo;history.redoStack=redo;history.trim();recovery=null;}catch(rollbackError){error.rollbackError=rollbackError;retain(error);}
  throw error;
 }
 return {
  get status(){return status;},get failure(){return failure;},
  finish(cancel=false,apply=commit){
   if(status!=='active')return {changed:false,status};
   if(!valid()){status='invalid';return {changed:false,status};}
   let unchanged;try{unchanged=cancel||!forceChanged&&equal(initial,read());}catch(error){failedCommit(error,[...history.undoStack],[...history.redoStack]);}
   if(unchanged){
    recovery={undo:[...history.undoStack],redo:[...history.redoStack]};
    try{rollback();recovery=null;status='cancelled';return {changed:false,status};}catch(error){retain(error);throw error;}
   }
   const undo=[...history.undoStack],redo=[...history.redoStack];
   recovery={undo,redo};
   try{history.push(before);apply();recovery=null;status='committed';return {changed:true,status};}
   catch(error){
    failedCommit(error,undo,redo);
   }
  },
  recover(){
   if(status!=='failed'||!valid())return false;
   rollback();if(recovery){history.undoStack=recovery.undo;history.redoStack=recovery.redo;history.trim();recovery=null;}status='cancelled';failure=null;return true;
  }
 };
}
