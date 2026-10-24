function percentile(values,p){if(!values.length)return null;const sorted=[...values].sort((a,b)=>a-b);return sorted[Math.max(0,Math.ceil(sorted.length*p)-1)];}
function memorySummary(rows,samples=[]){
 const windows=samples.map(s=>[s.beginUtcMs,s.endUtcMs]),timed=rows.filter(r=>windows.some(([a,b])=>r.utcMs>=a&&r.utcMs<=b)),gaps=rows.slice(1).map((r,i)=>r.utcMs-rows[i].utcMs),peaks={};
 for(const row of rows)for(const process of row.processes||[])peaks[process.pid]=Math.max(peaks[process.pid]||0,process.lifetimePeakWorkingSet);
 const max=(list,key)=>list.length?Math.max(...list.map(r=>r[key])):null;
 return{samples:rows.length,timedSamples:timed.length,phasePeakWorkingSet:max(rows,'workingSet'),phasePeakPrivateBytes:max(rows,'privateBytes'),timedPeakWorkingSet:max(timed,'workingSet'),timedPeakPrivateBytes:max(timed,'privateBytes'),maxProcessCount:rows.length?Math.max(...rows.map(r=>r.processes.length)):0,intervalP50Ms:percentile(gaps,.5),intervalP95Ms:percentile(gaps,.95),maxIntervalMs:gaps.length?Math.max(...gaps):null,lifetimePeakWorkingSetByPid:peaks};
}
module.exports={percentile,memorySummary};
