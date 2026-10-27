import fs from 'node:fs';
import crypto from 'node:crypto';
import {fileURLToPath} from 'node:url';
import {curveSettings,rebuildCurve,connectCurves,curveDeviation} from 'file:///E:/Compositor/windows/src/curve-model.mjs';
const output=fileURLToPath(new URL('../tests/fixtures/curve-operation-oracles.json',import.meta.url));
if(fs.existsSync(output))throw Error('Curve operation reference already frozen');
const cases=[];
for(const mode of ['control','interpolate'])for(const closure of ['open','smooth','sharp'])for(const degree of [1,3,5]){
 const input=curveSettings(mode,[{x:10,y:20},{x:45,y:120},{x:150,y:45},{x:200,y:140},{x:260,y:80}],{closed:closure!=='open',closure:closure==='open'?'smooth':closure}),result=rebuildCurve(input,8,degree);cases.push({kind:'rebuild',input,count:8,degree,output:result,deviation:curveDeviation(input,result)});
}
for(const touching of [false,true])for(const endA of ['start','end'])for(const endB of ['start','end'])for(const smooth of [false,true]){
 const a=curveSettings('control',[{x:10,y:20},{x:40,y:100},{x:150,y:20}]),b=curveSettings('interpolate',[{x:touching?150:170,y:20},{x:220,y:150},{x:300,y:40}]);cases.push({kind:'connect',a,b,endA,endB,smooth,output:connectCurves(a,b,{endA,endB,smooth})});
}
const source='E:/Compositor/windows/src/curve-model.mjs';fs.writeFileSync(output,JSON.stringify({source:{path:source,sha256:crypto.createHash('sha256').update(fs.readFileSync(source)).digest('hex')},cases}));console.log(JSON.stringify({cases:cases.length}));
