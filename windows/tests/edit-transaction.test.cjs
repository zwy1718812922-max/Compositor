const {test}=require('node:test'),assert=require('node:assert/strict');
async function setup(){const {createEditTransaction}=await import('../src/app/edit-transaction.mjs');let shapes=[{fill:'#123456'},{fill:'#abcdef'}],valid=true;return {get shapes(){return shapes;},invalidate:()=>valid=false,begin:()=>createEditTransaction({read:()=>shapes,write:value=>shapes=value,valid:()=>valid})};}
test('many previews commit once from the original baseline without retaining aliases',async()=>{
 const state=await setup(),before=structuredClone(state.shapes),transaction=state.begin();let commits=0;
 transaction.preview(shapes=>shapes.forEach(s=>s.fill='#111111'));transaction.preview(shapes=>shapes.forEach(s=>s.fill='#222222'));
 assert(transaction.commit(()=>{assert.deepEqual(state.shapes,before);commits++;state.shapes.forEach(s=>s.fill='#222222');}));
 assert.equal(transaction.commit(()=>commits++),false);assert.equal(transaction.cancel(),false);assert.equal(transaction.preview(()=>{}),false);assert.equal(commits,1);assert(state.shapes.every(s=>s.fill==='#222222'));
});
test('cancel and no-change commit restore exact parameter baselines and produce no commands',async()=>{
 const state=await setup(),before=structuredClone(state.shapes),transaction=state.begin();transaction.preview(shapes=>shapes[0].paint={kind:'gradient'});assert(transaction.cancel());assert.deepEqual(state.shapes,before);
 const noop=state.begin();assert.equal(noop.commit(()=>assert.fail('unexpected history entry')),false);assert.deepEqual(state.shapes,before);
 const reverted=state.begin();reverted.preview(shapes=>shapes[0].fill='#000000');reverted.preview(shapes=>shapes[0].fill=before[0].fill);assert.equal(reverted.commit(()=>assert.fail()),false);
});
test('invalidated target cannot preview or commit stale edits',async()=>{
 const state=await setup(),before=structuredClone(state.shapes),transaction=state.begin();transaction.preview(shapes=>shapes[0].fill='#999999');state.invalidate();assert.equal(transaction.preview(()=>assert.fail()),false);assert.equal(transaction.commit(()=>assert.fail()),false);assert.deepEqual(state.shapes,before);
});
