import fs from 'node:fs';
import crypto from 'node:crypto';
import {fileURLToPath} from 'node:url';
import {curveSettings,frameCurve} from 'file:///E:/Compositor/windows/src/curve-model.mjs';
const output=fileURLToPath(new URL('../tests/fixtures/curve-frame-oracles.json',import.meta.url));
if(fs.existsSync(output))throw Error('Curve frame reference already frozen');
const cases=[];
for(const mode of ['control','interpolate'])for(const degree of [1,2,3,5,11])for(const closure of ['open','smooth','sharp']){
 const input=curveSettings(mode,[{x:-31.25,y:12},{x:42,y:190.1},{x:87,y:-73},{x:205.5,y:118},{x:325,y:45}],{degree,closed:closure!=='open',closure:closure==='open'?'smooth':closure,strokeWidth:5.5});cases.push({input,output:frameCurve(input)});
}
const source='E:/Compositor/windows/src/curve-model.mjs';fs.writeFileSync(output,JSON.stringify({source:{path:source,sha256:crypto.createHash('sha256').update(fs.readFileSync(source)).digest('hex')},cases}));console.log(JSON.stringify({cases:cases.length}));
