const {test}=require('node:test'),assert=require('node:assert/strict');
async function setup(){const {createDocumentSessions}=await import('../src/app/document-sessions.mjs');let value={},id=0;const released=[],sessions=createDocumentSessions({capture:()=>({...value,pan:{...value.pan},selected:[...(value.selected||[])]}),release:(...args)=>released.push(args),createId:()=>String(++id)});return {sessions,released,set:v=>value=v};}

test('switching documents retains independent history, view, selection, dirty and save paths',async()=>{
 const {sessions,set}=await setup(),a={project:{layers:[]},history:{undo:['a']},path:'E:\\作品\\一.ccomp',sourcePath:'E:\\素材\\a.psd',dirty:false,pan:{x:7},selected:['a']},b={project:{layers:[]},history:{undo:['b']},dirty:true,pan:{x:8},selected:['b']};
 set(a);const one=sessions.add();sessions.beginNew();set(b);const two=sessions.add();
 const restored=sessions.activate(one.id);set(restored);assert.equal(restored.project,a.project);assert.equal(restored.history,a.history);assert.deepEqual(restored.pan,{x:7});assert.deepEqual(restored.selected,['a']);
 restored.dirty=true;restored.path='E:\\另存.ccomp';sessions.capture();assert.equal(sessions.findPath('e:\\另存.CCOMP').id,one.id);assert.equal(sessions.findPath('e:\\素材\\A.PSD').id,one.id);assert(sessions.hasDirty());
 const second=sessions.activate(two.id);set(second);assert.equal(second.history,b.history);assert.deepEqual(second.pan,{x:8});assert.deepEqual(second.selected,['b']);assert.equal(second.path,undefined);
});

test('closing releases the latest runtime resources once and chooses the adjacent document',async()=>{
 const {sessions,set,released}=await setup();set({project:{name:'one'},history:{}});const one=sessions.add();sessions.beginNew();set({project:{name:'two'},history:{}});const two=sessions.add();
 const latest={project:{name:'edited'},history:{name:'after undo'}};set(latest);const closed=sessions.remove();assert.equal(closed.closed.id,two.id);assert.equal(closed.next.id,one.id);assert.deepEqual(released,[[latest.project,latest.history]]);
 set(closed.next);assert.equal(sessions.remove().next,null);assert.equal(sessions.current,null);assert.equal(sessions.remove(),null);assert.equal(released.length,2);
});

test('detached new document and invalid activation never delete or capture over another session',async()=>{
 const {sessions,set,released}=await setup();set({project:{name:'keep'},dirty:true});const one=sessions.add();sessions.beginNew();set({project:{name:'unregistered'},dirty:false});
 assert.equal(sessions.activate('missing'),null);assert.equal(sessions.remove(),null);assert(sessions.hasDirty());assert.equal(sessions.documents.length,1);assert.equal(sessions.documents[0].project.name,'keep');assert.equal(released.length,0);
 assert.equal(sessions.activate(one.id).project.name,'keep');
});
