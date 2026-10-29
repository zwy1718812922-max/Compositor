const {spawnSync}=require('node:child_process'),fs=require('node:fs'),path=require('node:path');
const root=path.resolve(__dirname,'..'),folder=path.join(root,'validation/architecture-upgrade/p6-20261024/regression'),prior=path.join(root,'validation/architecture-upgrade/p3-p5-final-20261024'),results=[];fs.mkdirSync(folder,{recursive:true});fs.copyFileSync(path.join(prior,'reference.icm'),path.join(folder,'reference.icm'));
const entries=[
 {name:'ui',args:['node_modules/@playwright/test/cli.js','test','tests/advanced.spec.cjs','tests/background-memory.spec.cjs','tests/filters.spec.cjs','tests/gpu-tiles.spec.cjs','tests/interaction.spec.cjs','tests/tool-interactions.spec.cjs']},
 ...['verify-project-container','verify-p1-p2'].flatMap(name=>['native','electron'].map(host=>({name:name+'-'+host,args:['scripts/'+name+'.cjs',...(host==='electron'?['--electron']:[])]}))),
 {name:'p3-p5',args:['scripts/verify-p3-p5.cjs','--folder',folder]},
 ...['native','electron'].flatMap(host=>[
  {name:'color-'+host,args:['scripts/verify-render-color.cjs','--folder',folder,'--reference',path.join(prior,host+'-final.json'),...(host==='electron'?['--electron']:[])]},
  {name:'nonsolid-'+host,args:['scripts/verify-nonsolid-edges.cjs','--folder',path.join(folder,'nonsolid'),'--reference',path.join(root,'validation/architecture-upgrade/capacity-20261024/regression/nonsolid',host+'.json'),...(host==='electron'?['--electron']:[])]}
 ]),
 ...['native','electron'].map(host=>({name:'mcp-'+host,args:['mcp/verify.mjs','--folder='+path.join(folder,'mcp'),...(host==='electron'?['--electron']:[])]}))
];
const state=path.join(folder,'runs.json'),completed=process.argv.includes('--resume')&&fs.existsSync(state)?JSON.parse(fs.readFileSync(state,'utf8')):[];results.push(...completed);
for(const entry of entries){if(completed.some(r=>r.name===entry.name&&r.status===0))continue;const start=Date.now(),run=spawnSync(process.execPath,entry.args,{cwd:root,encoding:'utf8',windowsHide:true,maxBuffer:8*1024*1024});fs.writeFileSync(path.join(folder,entry.name+'.log'),(run.stdout||'')+(run.stderr||''));results.push({name:entry.name,status:run.status,ms:Date.now()-start});fs.writeFileSync(state,JSON.stringify(results,null,2));console.log(entry.name+' '+(run.status===0?'PASS':'FAIL'));if(run.status!==0){console.error((run.stderr||run.stdout||String(run.error)).slice(-2500));process.exitCode=1;break;}}
