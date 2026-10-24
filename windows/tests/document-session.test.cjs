const {test}=require('node:test'),assert=require('node:assert/strict');
const {documentSessionSnapshot}=require('../src/app/document-session.mjs');
test('session boundary retains document resources, copies transient values and excludes preferences',()=>{
 const state={project:{layers:[]},history:{undoStack:[]},documentState:{},pan:{x:1,y:2},selected:['a'],savedColors:['#123456','#ffffff'],tool:'brush',editTarget:'mask',preferences:{theme:'dark'}};
 const result=documentSessionSnapshot(state);assert.equal(result.project,state.project);assert.equal(result.history,state.history);assert.equal(result.documentState,state.documentState);assert.equal(result.tool,'brush');assert.equal(result.editTarget,'mask');assert(!Object.hasOwn(result,'preferences'));
 state.pan.x=9;state.selected.push('b');state.savedColors[0]='#000000';assert.equal(result.pan.x,1);assert.deepEqual(result.selected,['a']);assert.equal(result.savedColors[0],'#123456');assert.throws(()=>documentSessionSnapshot({}),/Incomplete/);
});
