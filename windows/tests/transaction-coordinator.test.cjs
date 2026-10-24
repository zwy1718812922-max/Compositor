const {test}=require('node:test'),assert=require('node:assert/strict');
const {createTransactionCoordinator}=require('../src/app/transaction-coordinator.mjs'),{createDeferredTransaction}=require('../src/app/deferred-transaction.mjs'),{createHistoryTransaction}=require('../src/app/history-transaction.mjs'),{createDocumentState}=require('../src/app/document-state.mjs');
const history=()=>({undoStack:[],redoStack:[{future:true}],push(value){this.undoStack.push(value);this.redoStack=[];},trim(){}});
test('coordinator cancels nested edits in reverse order and only for their owner',async()=>{
 const coordinator=createTransactionCoordinator(),owner={},other={},calls=[];
 coordinator.track({finish:cancel=>calls.push(['outer',cancel])},{owner});coordinator.track({finish:cancel=>calls.push(['inner',cancel])},{owner});const last=coordinator.track({finish:()=>{}},{owner:other});
 assert.equal(coordinator.canLeave(),false);await coordinator.cancelAll(owner);assert.deepEqual(calls,[['inner',true],['outer',true]]);assert.equal(coordinator.activeCount,1);last.finish();assert(coordinator.canLeave());
});
test('asynchronous cancellation blocks leaving until restoration completes',async()=>{
 const coordinator=createTransactionCoordinator();let resolve,calls=0;const edit=coordinator.track({finish(){calls++;return new Promise(r=>resolve=r);}}),pending=edit.finish(true);assert.equal(edit.finish(true),pending);assert.equal(calls,1);assert.equal(coordinator.canLeave(),false);resolve(true);await pending;assert(coordinator.canLeave());
});
test('failed cancel offers retry, retains snapshot and redo, and recovers through coordinator',async()=>{
 const h=history(),before={value:1},redo=[...h.redoStack];let broken=true,value=2,recovery;
 const coordinator=createTransactionCoordinator({onRecovery:entry=>recovery=entry});coordinator.track(createDeferredTransaction({before,read:()=>value,restore:()=>{if(broken)throw new Error('restore failed');value=1;},history:h}),{before,history:h});
 await assert.rejects(coordinator.cancelAll(),/restore failed/);assert.equal(coordinator.recoveryCount,1);assert(h.undoStack.includes(before));assert.equal(coordinator.canLeave(),false);broken=false;await recovery.recover();assert.equal(value,1);assert.deepEqual(h.undoStack,[]);assert.deepEqual(h.redoStack,redo);assert(coordinator.canLeave());
});
test('history restore retry preserves original history stacks and saved content marker',async()=>{
 const h=history(),state=createDocumentState();let value=1,broken=true,recovery;const redo=[...h.redoStack],coordinator=createTransactionCoordinator({onRecovery:entry=>recovery=entry});
 const raw=createHistoryTransaction({capture:()=>state.rememberSnapshot({value}),restore:async snapshot=>{if(broken)throw new Error('decode failed');value=snapshot.value;},history:h,documentState:state}),edit=coordinator.track(raw,{before:raw.before,history:h});edit.checkpoint();value=2;state.setDirty(true);await assert.rejects(edit.finish(true),/decode failed/);assert.equal(state.dirty,true);broken=false;await recovery.recover();assert.equal(value,1);assert.equal(state.dirty,false);assert.deepEqual(h.undoStack,[]);assert.deepEqual(h.redoStack,redo);assert(coordinator.canLeave());
});
test('failed final history capture remains recoverable instead of trapping the document',async()=>{
 const h=history(),state=createDocumentState();let captureFails=false,value=1,recovery;const coordinator=createTransactionCoordinator({onRecovery:entry=>recovery=entry});
 const raw=createHistoryTransaction({capture:()=>{if(captureFails)throw new Error('read failed');return state.rememberSnapshot({value});},restore:async before=>value=before.value,history:h,documentState:state}),edit=coordinator.track(raw,{before:raw.before,history:h});edit.checkpoint();value=2;state.setDirty(true);captureFails=true;await assert.rejects(edit.finish(),/read failed/);assert(recovery);assert.equal(await recovery.recover(),true);assert.equal(value,1);assert.equal(state.dirty,false);assert(coordinator.canLeave());
});
test('failed deferred comparison rolls back immediately and retains redo',()=>{
 const h=history(),redo=[...h.redoStack];let value=1,reads=0;const before={value:1},edit=createDeferredTransaction({before,history:h,read:()=>{if(reads++)throw new Error('pixel read failed');return value;},restore:()=>value=1});value=2;assert.throws(()=>edit.finish(),/pixel read failed/);assert.equal(value,1);assert.deepEqual(h.undoStack,[]);assert.deepEqual(h.redoStack,redo);
});
