const {test}=require('node:test'),assert=require('node:assert/strict'),{createJobScheduler}=require('../src/job-scheduler.mjs');
const tick=()=>new Promise(r=>setImmediate(r));
test('latest preview cancels waiting callers but keeps reservation until the executor exits',async()=>{
 let release,freed=0,entered=0,abort=false;const scheduler=createJobScheduler({reserve:()=>({release(){freed++;}})}),owner={};
 const first=scheduler.submit({owner,run:async context=>{entered++;context.onCancel(()=>abort=true);await new Promise(r=>release=r);return 1;}});await tick();const second=scheduler.submit({owner,run:async()=>{entered++;return 2;}});
 assert.equal(await first,null);assert(abort);assert.equal(freed,0);assert.equal(entered,1);release();assert.equal(await second,2);assert.equal(freed,2);scheduler.dispose();
});
test('exports are independent, priority burst yields to the oldest work, and stale results are discarded',async()=>{
 const scheduler=createJobScheduler({burst:2}),order=[],owner={};let valid=true,discarded=false;
 const jobs=[scheduler.submit({owner,kind:'export',latest:false,priority:0,run:()=>order.push('export-1')}),scheduler.submit({owner,kind:'export',latest:false,priority:0,run:()=>order.push('export-2')}),...Array.from({length:4},(_,n)=>scheduler.submit({owner:{},priority:5,run:()=>order.push('preview-'+n)}))];await Promise.all(jobs);assert.equal(order[1],'export-1');assert.equal(order[3],'export-2');
 assert.equal(await scheduler.submit({owner,valid:()=>valid,run:()=>{valid=false;return {bitmap:true};},discard:()=>discarded=true}),null);assert(discarded);scheduler.dispose();
});
test('queue overflow, execution failure and resource denial leave the executor reusable',async()=>{
 let finish,deny=false;const scheduler=createJobScheduler({capacity:1,reserve:()=>deny?null:{release(){}}});const first=scheduler.submit({owner:{},run:()=>new Promise(r=>finish=r)});await tick();const queued=scheduler.submit({owner:{},run:()=>3});await assert.rejects(scheduler.submit({owner:{},run:()=>4}),{code:'QUEUE_FULL'});finish(1);assert.equal(await first,1);assert.equal(await queued,3);deny=true;await assert.rejects(scheduler.submit({run:()=>0}),{code:'RESOURCE_LIMIT'});deny=false;await assert.rejects(scheduler.submit({run:()=>{throw Error('worker crash');}}),/worker crash/);assert.equal(await scheduler.submit({run:()=>5}),5);assert.deepEqual(scheduler.stats(),{queued:0,running:0,closed:false});scheduler.dispose();
});
