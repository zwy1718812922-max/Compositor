const {test}=require('node:test'),assert=require('node:assert/strict');
const {createHistoryTransaction,sameHistoryState}=require('../src/app/history-transaction.mjs'),{createDocumentState}=require('../src/app/document-state.mjs');
function setup(){let value={width:10},restores=0;const documentState=createDocumentState(),history={undoStack:[{old:true}],redoStack:[{future:true}],push(snapshot){this.undoStack.push(snapshot);this.redoStack=[];},trim(){}};
 const options={capture:()=>documentState.rememberSnapshot(structuredClone(value)),restore:async before=>{value=structuredClone(before);restores++;},history,documentState};
 return {history,documentState,get restores(){return restores;},get value(){return value;},change:width=>{value.width=width;documentState.setDirty(true);},begin:()=>createHistoryTransaction(options)};
}
test('continuous preview uses one history entry and cancel preserves preexisting redo and clean state',async()=>{
 const state=setup(),undo=[...state.history.undoStack],redo=[...state.history.redoStack],transaction=state.begin();transaction.checkpoint();state.change(20);transaction.checkpoint();state.change(30);assert.equal(state.history.undoStack.length,2);
 assert.deepEqual(await transaction.finish(true),{changed:false,restored:true});assert.equal(state.value.width,10);assert.deepEqual(state.history.undoStack,undo);assert.deepEqual(state.history.redoStack,redo);assert.equal(state.documentState.dirty,false);assert.equal(state.restores,1);assert.equal(transaction.checkpoint(),false);
});
test('returning to the original value prunes a no-op transaction and restores redo',async()=>{
 const state=setup(),transaction=state.begin();transaction.checkpoint();state.change(20);state.change(10);const result=await transaction.finish();assert.equal(result.changed,false);assert.equal(state.history.undoStack.length,1);assert.equal(state.history.redoStack.length,1);assert.equal(state.documentState.dirty,false);
});
test('commit retains one undo entry and failed restoration retains recoverable history',async()=>{
 const state=setup(),transaction=state.begin();transaction.checkpoint();state.change(20);assert.equal((await transaction.finish()).changed,true);assert.equal(state.history.undoStack.length,2);assert(state.documentState.dirty);
 const failed=createHistoryTransaction({capture:()=>({x:1}),restore:async()=>{throw new Error('decode failed');},history:state.history,documentState:state.documentState});failed.checkpoint();await assert.rejects(failed.finish(true),/decode failed/);assert.equal(state.history.undoStack.length,3);assert(state.documentState.dirty);
});
test('pixel resources stay shared and opaque pixel buffers compare conservatively',()=>{
 const bitmap=new(class {})(),bytes=new Uint8Array([1,2]),a={_tiles:{bitmap,tiles:[{data:bytes}]}};assert(sameHistoryState(a,{_tiles:{bitmap,tiles:[{data:bytes}]}}));assert.equal(sameHistoryState(a,{_tiles:{bitmap,tiles:[{data:new Uint8Array([1,2])}]}}),false);
});
