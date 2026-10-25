const {test}=require('node:test'),assert=require('node:assert/strict');
const {createDesktopPort,desktopMethods}=require('../src/platform/desktop-port.mjs');
test('desktop port exposes capabilities, structured outcomes, cancellation and safe errors',async()=>{
 const port=createDesktopPort({openProject:async()=>({ok:true,value:null}),fonts:()=>{throw new Error('private path');},setDirty:()=>{}});
 assert.equal(Object.keys(port.capabilities).length,desktopMethods.length);assert(port.capabilities.fonts);assert.equal(port.capabilities.aiRun,false);
 assert.equal((await port.openProject()).status,'cancelled');assert.equal((await port.setDirty(true)).status,'success');assert.equal((await port.aiRun()).code,'UNSUPPORTED');
 const error=await port.fonts();assert.equal(error.status,'error');assert(!error.error.includes('private'));port.dispose();assert.equal((await port.fonts()).code,'HOST_CLOSED');
});
test('desktop port ignores late replies and releases subscriptions and pending operations',async()=>{
 let reply,emit,stops=0,calls=0;const port=createDesktopPort({fonts:()=>new Promise(r=>reply=r),onCommand:callback=>{emit=callback;return()=>stops++;}}),abort=new AbortController();
 const stop=port.onCommand(()=>calls++);emit('save');assert.equal(calls,1);
 const operation=port.invoke('fonts',[],{signal:abort.signal});await Promise.resolve();abort.abort();assert.equal((await operation).status,'cancelled');reply({ok:true,value:['late']});assert.equal(port.pendingCount,0);
 const pending=port.fonts();await Promise.resolve();port.dispose();assert.equal((await pending).code,'HOST_CLOSED');emit('open');stop();assert.equal(calls,1);assert.equal(stops,1);
});
test('desktop deadlines and abort before dispatch do not retain requests',async()=>{
 let calls=0;const port=createDesktopPort({fonts:()=>{calls++;return new Promise(()=>{});}}),abort=new AbortController();
 const operation=port.invoke('fonts',[],{signal:abort.signal});abort.abort();await operation;assert.equal(calls,0);
 assert.equal((await port.invoke('fonts',[],{timeoutMs:5})).code,'HOST_TIMEOUT');assert.equal(port.pendingCount,0);port.dispose();
});

test('invalid and late project replies release their file source and recovery claim',async()=>{
 const released=[],claims=[];let reply;
 const value={project:{format:'invalid'},storage:{id:'source'},recoveryId:'record',recoveryClaim:'claim'};
 const port=createDesktopPort({openRecovery:async()=>({ok:true,value}),releaseProjectSource:id=>released.push(id),releaseRecoveryClaim:p=>claims.push(p),openProject:()=>new Promise(resolve=>reply=resolve)});
 assert.equal((await port.openRecovery({id:'record'})).ok,false);assert.deepEqual(released,['source']);assert.deepEqual(claims,[{id:'record',claim:'claim'}]);
 const abort=new AbortController(),pending=port.invoke('openProject',[],{signal:abort.signal});await Promise.resolve();await Promise.resolve();abort.abort();await pending;reply({ok:true,value});await new Promise(resolve=>setImmediate(resolve));assert.deepEqual(released,['source','source']);assert.equal(claims.length,2);port.dispose();
});
