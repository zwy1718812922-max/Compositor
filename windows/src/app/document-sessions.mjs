// Runtime snapshots retain project/history resources; they are not persistence DTOs.
export function createDocumentSessions({capture,release,releaseSession,createId=()=>crypto.randomUUID()}){
 const documents=[];let current=null;
 function captureCurrent(){const index=documents.findIndex(doc=>doc.id===current);if(index>=0)documents[index]={...capture(),id:current};}
 return {
  get documents(){return documents;},
  get current(){return current;},
  capture:captureCurrent,
  add(){const id=createId();if(documents.some(doc=>doc.id===id))throw new Error('Duplicate document session');const doc={...capture(),id};documents.push(doc);current=id;return doc;},
  beginNew(){captureCurrent();current=null;},
  activate(id){if(!documents.some(doc=>doc.id===id))return null;captureCurrent();const doc=documents.find(doc=>doc.id===id);current=id;return doc;},
  remove(){
   const index=documents.findIndex(doc=>doc.id===current);if(index<0)return null;
   captureCurrent();const [closed]=documents.splice(index,1),next=documents[Math.min(index,documents.length-1)]||null;
   current=next?.id||null;try{release?.(closed.project,closed.history);}finally{releaseSession?.(closed.documentState);}return {closed,next};
  },
  findPath(path){if(!path)return undefined;const target=path.toLowerCase();return documents.find(doc=>[doc.path,doc.sourcePath].some(value=>value&&value.toLowerCase()===target));},
  hasDirty(){captureCurrent();return documents.some(doc=>doc.dirty);}
 };
}
