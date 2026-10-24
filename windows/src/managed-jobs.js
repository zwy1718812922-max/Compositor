import {createJobScheduler} from './job-scheduler.mjs';
import {memoryBudget} from './memory-budget.mjs';

// Executors stay isolated (AI must not block interactive rendering), while all
// lanes share admission, task metadata and diagnostics.
const lanes=new Set(),documents=new WeakMap();let serial=0,taskSerial=0;
export function createManagedJobs(lane){
 const scheduler=createJobScheduler({reserve:(bytes,options)=>memoryBudget.reserve(bytes,options)});
 const jobs={...scheduler,submit(options){const owner=options.owner;if(owner&&!documents.has(owner))documents.set(owner,++serial);return scheduler.submit({...options,taskId:++taskSerial,documentId:owner?._documentId??options.documentId??documents.get(owner),revision:options.revision??owner?._revision??0});},snapshot:()=>scheduler.snapshot().map(task=>({...task,lane})),dispose(){scheduler.dispose();lanes.delete(reference);}};
 const reference=new WeakRef(jobs);lanes.add(reference);return jobs;
}
export function managedTasks(){return [...lanes].flatMap(reference=>{const lane=reference.deref();if(lane)return lane.snapshot();lanes.delete(reference);return [];});}
