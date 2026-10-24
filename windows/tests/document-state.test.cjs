const {test}=require('node:test'),assert=require('node:assert/strict');
const {createDocumentState}=require('../src/app/document-state.mjs');
test('savepoint clears dirty only for the revision that was written',()=>{
 const state=createDocumentState();state.setDirty(true);const save=state.beginSave();state.setDirty(true);assert(state.completeSave(save));assert(state.dirty);assert.equal(state.savedRevision,save.revision);assert.equal(state.completeSave(save),false);
 assert(state.completeSave(state.beginSave()));assert.equal(state.dirty,false);
});
test('foreign, cancelled and superseded save results never clear another state',()=>{
 const state=createDocumentState(true),other=createDocumentState(true),first=state.beginSave(),second=state.beginSave();assert.equal(state.completeSave(first),false);assert.equal(other.completeSave(second),false);state.cancelSave(second);assert.equal(state.completeSave(second),false);assert(state.dirty);assert(other.dirty);assert.equal(state.savedRevision,null);
});
test('a failed or cancelled write preserves the last successful savepoint',()=>{
 const state=createDocumentState();state.setDirty(true);state.completeSave(state.beginSave());const savedRevision=state.savedRevision;state.setDirty(true);const failed=state.beginSave();state.cancelSave(failed);assert.equal(state.savedRevision,savedRevision);assert(state.dirty);assert.equal(state.completeSave(failed),false);
});
test('undo and redo snapshot identities follow the latest savepoint without entering DTOs',()=>{
 const state=createDocumentState(),original=state.rememberSnapshot({x:1});state.setDirty(true);const edited=state.rememberSnapshot({x:2});state.completeSave(state.beginSave());
 assert(state.restoreSnapshot(original));assert(state.dirty);assert(state.restoreSnapshot(edited));assert.equal(state.dirty,false);
 state.restoreSnapshot(original);state.completeSave(state.beginSave());state.restoreSnapshot(edited);assert(state.dirty);state.restoreSnapshot(original);assert.equal(state.dirty,false);assert.deepEqual(original,{x:1});assert.equal(state.restoreSnapshot({x:1}),false);
});
test('cancel restores the content identity even when an in-flight save completes later',()=>{
 const state=createDocumentState(),marker=state.capture(),save=state.beginSave();state.setDirty(true);state.restore(marker);assert(state.completeSave(save));assert.equal(state.dirty,false);assert.equal(createDocumentState().restore(marker),false);
});
test('runtime state follows its session snapshot without entering persistence DTOs',async()=>{
 const {createDocumentSessions}=await import('../src/app/document-sessions.mjs');let current={documentState:createDocumentState(),project:{},dirty:false},id=0;
 const sessions=createDocumentSessions({capture:()=>current,createId:()=>String(++id)}),first=sessions.add();const saved=first.documentState.beginSave();sessions.beginNew();current={documentState:createDocumentState(true),project:{},dirty:true};sessions.add();assert(first.documentState.completeSave(saved));assert(current.documentState.dirty);
 current=sessions.activate(first.id);assert.equal(current.documentState.dirty,false);assert.equal(current.documentState,first.documentState);
});
