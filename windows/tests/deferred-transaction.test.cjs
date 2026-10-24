const {test}=require('node:test'),assert=require('node:assert/strict');
const {createDeferredTransaction}=require('../src/app/deferred-transaction.mjs'),{createDocumentState}=require('../src/app/document-state.mjs');
function setup(){let value=10,broken=false;const state=createDocumentState(),before=state.rememberSnapshot({x:10}),history={undoStack:[],redoStack:[{x:11}],push(item){this.undoStack.push(item);this.redoStack=[];},trim(){}};
 const create=(extra={})=>createDeferredTransaction({before,history,read:()=>value,restore:()=>{if(broken)throw new Error('rollback failed');value=10;},restoreState:snapshot=>state.restoreSnapshot(snapshot),commit:()=>state.setDirty(true),...extra});
 return {state,history,create,get value(){return value;},set value(next){value=next;},breakRestore:()=>broken=true,repair:()=>broken=false};
}
test('previews keep redo until commit and confirmation creates one history entry',()=>{
 const s=setup(),tx=s.create();s.value=20;assert.equal(s.history.undoStack.length,0);assert.equal(s.history.redoStack.length,1);assert(tx.finish().changed);assert(s.state.dirty);assert.equal(s.history.undoStack.length,1);assert.equal(s.history.redoStack.length,0);assert.equal(tx.finish().changed,false);
});
test('cancel and returning to the original value preserve history and saved content',()=>{
 for(const cancel of [true,false]){const s=setup(),tx=s.create();s.value=20;if(!cancel)s.value=10;assert.equal(tx.finish(cancel).changed,false);assert.equal(s.value,10);assert.equal(s.history.undoStack.length,0);assert.equal(s.history.redoStack.length,1);assert.equal(s.state.dirty,false);}
});
test('failed commit rolls back the model, history and dirty state',()=>{
 const s=setup(),tx=s.create();s.value=20;assert.throws(()=>tx.finish(false,()=>{s.state.setDirty(true);throw new Error('commit failed');}),/commit failed/);assert.equal(s.value,10);assert.equal(s.history.undoStack.length,0);assert.equal(s.history.redoStack.length,1);assert.equal(s.state.dirty,false);
});
test('failed rollback retains a recovery snapshot and can retry after the cause is repaired',()=>{
 for(const cancel of [false,true]){const s=setup(),tx=s.create();s.value=20;s.breakRestore();assert.throws(()=>tx.finish(cancel,()=>{throw new Error('commit failed');}));assert.equal(tx.status,'failed');assert.equal(s.history.undoStack.length,1);s.repair();assert(tx.recover());assert.equal(s.value,10);assert.equal(s.history.undoStack.length,0);assert.equal(s.history.redoStack.length,1);assert.equal(tx.status,'cancelled');}
});
test('invalid ownership cannot commit or restore over a different document',()=>{
 const s=setup(),tx=s.create({valid:()=>false,restore:()=>assert.fail()});s.value=20;assert.equal(tx.finish().status,'invalid');assert.equal(s.history.undoStack.length,0);assert.equal(s.value,20);
});
