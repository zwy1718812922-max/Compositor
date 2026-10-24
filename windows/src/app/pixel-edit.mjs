// Pixel previews use an isolated surface. The history snapshot supplies the
// immutable baseline; confirmation retains the working surface as document content.
export function createPixelEdit({before,target,prepare,capture,transaction,release,valid,invalidate=()=>{},retire=()=>{},assigned=()=>{},retain=()=>()=>{}}){
 const original={...target};delete original._surface;let draft,edit,baseline,released=false;
 const releaseOriginal=retain(original.canvas);
 function assign(value){invalidate(target);for(const key of Object.keys(target))if(!Object.hasOwn(value,key))delete target[key];Object.assign(target,value);assigned();}
 function cleanup(){if(draft&&!released&&target.canvas!==draft.canvas){released=true;release(draft.canvas);}}
 try{
  draft=prepare({...original});if(draft.canvas===original.canvas)throw new Error('Pixel edits require an isolated surface.');
  baseline=capture(draft.canvas);
  edit=transaction({before,read:()=>capture(draft.canvas),restore:()=>assign(original),valid});
  assign(draft);
 }catch(error){if(draft?.canvas===original.canvas)draft=null;else if(draft&&target.canvas===draft.canvas)assign(original);cleanup();releaseOriginal();throw error;}
 return {
  baseline,get status(){return edit.status;},get failure(){return edit.failure;},
  finish(cancel=false,commit){try{const result=edit.finish(cancel,commit);if(result.changed)retire(original.canvas);return result;}catch(error){if(edit.status==='active')try{edit.finish(true);}catch(rollbackError){error.rollbackError=rollbackError;}throw error;}finally{cleanup();if(edit.status!=='failed')releaseOriginal();}},
  recover(){try{return edit.recover();}finally{cleanup();if(edit.status!=='failed')releaseOriginal();}}
 };
}
