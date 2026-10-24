// Runtime content identities follow history snapshots without entering project DTOs.
export function createDocumentState(initialDirty=false){
 let dirty=initialDirty,revision=initialDirty?1:0,savedRevision=initialDirty?null:0,saveSerial=0,pending=null;
 const owner={},id=crypto.randomUUID(),snapshots=new WeakMap();let content={},savedContent=initialDirty?null:content;
 function capture(){return Object.freeze({owner,content,dirty});}
 function restore(marker){if(marker?.owner!==owner)return false;content=marker.content;revision++;dirty=savedContent===null?marker.dirty:content!==savedContent;return true;}
 return {
  get id(){return id;},
  get dirty(){return dirty;},get revision(){return revision;},get savedRevision(){return savedRevision;},
  setDirty(value){dirty=Boolean(value);if(dirty){revision++;content={};}else if(savedContent)content=savedContent;return dirty;},
  capture,restore,
  rememberSnapshot(snapshot){snapshots.set(snapshot,capture());return snapshot;},
  restoreSnapshot(snapshot){const marker=snapshots.get(snapshot);if(!marker)return false;return restore(marker);},
  beginSave(){return pending=Object.freeze({owner,revision,content,serial:++saveSerial});},
  cancelSave(token){if(pending===token)pending=null;},
  completeSave(token){if(!pending||token!==pending)return false;pending=null;savedRevision=token.revision;savedContent=token.content;dirty=content!==savedContent;return true;}
 };
}
