import {test} from 'node:test';
import assert from 'node:assert/strict';
import {createAutomationService,planAutomationOperations} from '../../src/app/automation-service.mjs';
function fixture(){
 const state={revision:0,dirty:false},layer={id:'text',type:'text',text:'hello',x:0},d={id:'doc',name:'test',documentState:state,project:{width:640,height:480,layers:[layer]},history:{undoStack:[],redoStack:[]}};let busy=false,calls=0,current='doc';
 const adapter={documents:()=>[d],current:()=>current,busy:()=>busy,isLocked:l=>!!l.locked,activate:id=>{current=id;return true;},apply:async ops=>{calls++;const plan=planAutomationOperations(ops,d.project,{isLocked:(_p,l)=>!!l.locked});for(const op of plan)Object.assign(layer,op.properties);d.history.undoStack.push({});state.revision++;return {changed:true};}};
 return {service:createAutomationService(adapter),adapter,d,layer,state,setBusy:v=>busy=v,get calls(){return calls;}};
}
const edit={documentId:'doc',expectedRevision:0,operationId:'edit-1',operations:[{type:'update_layer',layerId:'text',properties:{x:50,text:'world'}}]};
test('write rejects stale revision and exact retry replays without touching content',async()=>{
 const f=fixture(),s=f.service;const first=await s.invoke('apply_operations',structuredClone(edit));assert(first.ok);assert.equal(first.value.revision,1);
 const retry=await s.invoke('apply_operations',structuredClone(edit));assert(retry.ok);assert(retry.value.replayed);assert.equal(f.calls,1);
 const stale=await s.invoke('apply_operations',{...edit,operationId:'edit-2'});assert.equal(stale.code,'STALE_REVISION');assert.equal(f.calls,1);
 const conflict=await s.invoke('apply_operations',{...edit,expectedRevision:1});assert.equal(conflict.code,'OPERATION_ID_CONFLICT');
});
test('validates entire batch before any mutation, including locked and nontext fields',async()=>{
 const f=fixture();let response=await f.service.invoke('apply_operations',{...edit,operations:[...edit.operations,{type:'update_layer',layerId:'missing',properties:{opacity:.5}}]});assert.equal(response.code,'LAYER_NOT_FOUND');assert.equal(f.layer.x,0);assert.equal(f.state.revision,0);
 f.layer.locked=true;response=await f.service.invoke('apply_operations',edit);assert.equal(response.code,'LAYER_LOCKED');f.layer.locked=false;f.layer.type='raster';response=await f.service.invoke('apply_operations',edit);assert.equal(response.code,'INVALID_ARGUMENT');
});
test('busy input, concurrent dispatch, hidden document and disposed service refuse edits',async()=>{
 const f=fixture();f.setBusy(true);assert.equal((await f.service.invoke('apply_operations',edit)).code,'BUSY');f.setBusy(false);
 let resolve;f.adapter.apply=()=>new Promise(r=>resolve=r);const pending=f.service.invoke('apply_operations',edit);assert.equal((await f.service.invoke('get_document',{documentId:'doc'})).code,'BUSY');resolve({changed:false});await pending;
 f.adapter.current=()=>null;assert.equal((await f.service.invoke('apply_operations',{...edit,operationId:'other'})).code,'DOCUMENT_NOT_ACTIVE');f.service.dispose();assert.equal((await f.service.invoke('list_documents',{})).code,'HOST_CLOSED');
});
test('read bounds, unknown fields, dangerous properties, and missing write IDs are rejected',async()=>{
 const f=fixture();assert.equal((await f.service.invoke('get_layers',{documentId:'doc',limit:201})).code,'INVALID_ARGUMENT');assert.equal((await f.service.invoke('get_document',{documentId:'doc',extra:1})).code,'INVALID_ARGUMENT');assert.equal((await f.service.invoke('apply_operations',{...edit,operationId:undefined})).code,'INVALID_ARGUMENT');
 assert.throws(()=>planAutomationOperations([{type:'update_layer',layerId:'text',properties:JSON.parse('{"__proto__":{"polluted":true}}')}],f.d.project,{isLocked:()=>false}),/字段/);assert.equal({}.polluted,undefined);
 assert.throws(()=>planAutomationOperations([{type:'create_shape',kind:'rect',width:Infinity,height:10,color:'#ffffff'}],f.d.project,{isLocked:()=>false}),/数值/);
 f.layer.text='x'.repeat(2500);const read=await f.service.invoke('get_layers',{documentId:'doc'});assert(read.ok);assert.equal(read.value.layers[0].text.length,2000);assert(read.value.layers[0].textTruncated);
});
