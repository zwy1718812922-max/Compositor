const {test}=require('node:test'),assert=require('node:assert/strict');
const {createPixelEdit}=require('../src/app/pixel-edit.mjs'),{createDeferredTransaction}=require('../src/app/deferred-transaction.mjs'),{createDocumentState}=require('../src/app/document-state.mjs');
function setup({expand=false}={}){
 const source={pixels:[10,20,30]},target={canvas:source,x:4,data:'original PNG'},state=createDocumentState(),before=state.rememberSnapshot({original:true}),released=[];
 const history={undoStack:[],redoStack:['future'],push(value){this.undoStack.push(value);this.redoStack=[];},trim(){}};let captureError=false;
 const edit=createPixelEdit({before,target,prepare:draft=>({...draft,canvas:{pixels:expand?[255,...draft.canvas.pixels,255]:[...draft.canvas.pixels]},...(expand?{x:0}:{} )}),capture:canvas=>{if(captureError)throw new Error('read failed');return [...canvas.pixels];},transaction:options=>createDeferredTransaction({...options,history,restoreState:snapshot=>state.restoreSnapshot(snapshot)}),release:canvas=>released.push(canvas)});
 return {target,source,state,before,history,edit,released,breakCapture:()=>captureError=true};
}
test('pixel previews leave source pixels and redo untouched until a single commit',()=>{
 const s=setup();s.target.canvas.pixels[0]=90;assert.deepEqual(s.source.pixels,[10,20,30]);assert.deepEqual(s.history.redoStack,['future']);assert.equal(s.history.undoStack.length,0);
 assert(s.edit.finish(false,()=>s.state.setDirty(true)).changed);assert.equal(s.history.undoStack.length,1);assert.equal(s.history.undoStack[0],s.before);assert(s.state.dirty);assert.equal(s.released.length,0);assert.equal(s.edit.finish().changed,false);
});
test('cancel and pixel-identical edits restore exact metadata, savepoint and redo, releasing only the draft',()=>{
 for(const cancel of [true,false]){const s=setup();s.target.canvas.pixels[0]=90;if(!cancel)s.target.canvas.pixels[0]=10;delete s.target.data;s.target.x=9;assert.equal(s.edit.finish(cancel).changed,false);assert.equal(s.target.canvas,s.source);assert.equal(s.target.x,4);assert.equal(s.target.data,'original PNG');assert.equal(s.state.dirty,false);assert.deepEqual(s.history.redoStack,['future']);assert.equal(s.released.length,1);assert.notEqual(s.released[0],s.source);s.edit.finish(true);assert.equal(s.released.length,1);}
});
test('an unchanged expanded mask returns to its compact source representation',()=>{
 const s=setup({expand:true});assert.equal(s.target.x,0);assert.equal(s.target.canvas.pixels.length,5);assert.equal(s.edit.finish(false).changed,false);assert.equal(s.target.x,4);assert.equal(s.target.canvas,s.source);assert.equal(s.history.undoStack.length,0);
});
test('commit failure restores pixels, metadata, history and content identity',()=>{
 const s=setup();s.target.canvas.pixels[0]=90;assert.throws(()=>s.edit.finish(false,()=>{s.state.setDirty(true);throw new Error('render failed');}),/render failed/);assert.equal(s.target.canvas,s.source);assert.equal(s.state.dirty,false);assert.equal(s.history.undoStack.length,0);assert.deepEqual(s.history.redoStack,['future']);assert.equal(s.released.length,1);
});
test('failure while inspecting modified pixels also rolls back and releases the draft',()=>{
 const s=setup();s.target.canvas.pixels[0]=90;s.breakCapture();assert.throws(()=>s.edit.finish(false),/read failed/);assert.equal(s.target.canvas,s.source);assert.equal(s.state.dirty,false);assert.equal(s.history.undoStack.length,0);assert.deepEqual(s.history.redoStack,['future']);assert.equal(s.released.length,1);
});
test('preparation failure and an aliased surface cannot change the target or history',()=>{
 const source={pixels:[10]},target={canvas:source,x:4};let transactions=0;
 const options={before:{},target,capture:()=>assert.fail(),transaction:()=>transactions++,release:()=>assert.fail()};
 assert.throws(()=>createPixelEdit({...options,prepare:()=>{throw new Error('allocation failed');}}),/allocation failed/);assert.throws(()=>createPixelEdit({...options,prepare:draft=>draft}),/isolated surface/);assert.equal(target.canvas,source);assert.equal(target.x,4);assert.equal(transactions,0);
});
test('drafts and rollback never reuse an invalidated appearance cache',()=>{
 const source={pixels:[10]},oldCache={old:true},previewCache={preview:true},target={canvas:source,_surface:oldCache},disposed=[],released=[];
 const tx=createPixelEdit({before:{},target,prepare:draft=>{assert.equal(draft._surface,undefined);return {...draft,canvas:{pixels:[...draft.canvas.pixels]}};},capture:canvas=>[...canvas.pixels],transaction:options=>createDeferredTransaction({...options,history:{undoStack:[],redoStack:[],trim(){}}}),invalidate:layer=>{if(layer._surface)disposed.push(layer._surface);delete layer._surface;},release:canvas=>released.push(canvas)});
 target._surface=previewCache;tx.finish(true);assert.equal(target.canvas,source);assert.equal(target._surface,undefined);assert.deepEqual(disposed,[oldCache,previewCache]);assert.equal(released.length,1);
});
test('only successful confirmation retires the previous source once',()=>{
 for(const cancel of [true,false]){const source={pixels:[10]},target={canvas:source},retired=[],released=[];const tx=createPixelEdit({before:{},target,prepare:draft=>({...draft,canvas:{pixels:[10]}}),capture:canvas=>[...canvas.pixels],transaction:options=>createDeferredTransaction({...options,history:{undoStack:[],redoStack:[],push(s){this.undoStack.push(s);},trim(){}}}),retire:canvas=>retired.push(canvas),release:canvas=>released.push(canvas)});target.canvas.pixels[0]=20;tx.finish(cancel);tx.finish(cancel);assert.deepEqual(retired,cancel?[]:[source]);assert.equal(released.length,cancel?1:0);}
});
