import fs from 'node:fs';
import crypto from 'node:crypto';
import {fileURLToPath} from 'node:url';
import {shapeSettings,cornerGeometry} from 'file:///E:/Compositor/windows/src/shape-model.mjs';
const output=fileURLToPath(new URL('../tests/fixtures/shape-geometry-oracles.json',import.meta.url));
if(fs.existsSync(output))throw Error('Shape reference already frozen');
const cases=[];
for(const kind of ['rect','ellipse','triangle','polygon','line'])for(const [width,height] of [[80,60],[13,200],[400,7]])for(const rounded of [false,true]){
  const shape=shapeSettings(kind,width,height,'#123456');shape.sides=7;
  if(rounded){shape.radii=[1,2,3,3];if(kind==='triangle'||kind==='polygon')shape.vertexRadii=Array.from({length:kind==='triangle'?3:7},(_,i)=>Math.min(width,height)/2*(i%3+1)/3);}
  cases.push({shape,corners:cornerGeometry(shape)});
}
const source='E:/Compositor/windows/src/shape-model.mjs';fs.writeFileSync(output,JSON.stringify({source:{path:source,sha256:crypto.createHash('sha256').update(fs.readFileSync(source)).digest('hex')},cases}));console.log(JSON.stringify({cases:cases.length}));
