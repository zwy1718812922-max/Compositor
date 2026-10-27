import fs from 'node:fs';
import crypto from 'node:crypto';
import {fileURLToPath} from 'node:url';
import {snapBox,boxGap} from 'file:///E:/Compositor/windows/src/snap-model.mjs';
const output=fileURLToPath(new URL('../tests/fixtures/snap-oracles.json',import.meta.url));
if(fs.existsSync(output))throw Error('Snapping reference already frozen');
let seed=123499;const random=()=>{seed^=seed<<13;seed^=seed>>>17;seed^=seed<<5;return (seed>>>0)/4294967296;};
const targets=[{x:25,y:0,width:0,height:200,axis:'x',canvas:true,guide:true},{x:0,y:100,width:240,height:0,axis:'y',canvas:true,guide:true},{x:0,y:0,width:240,height:200,canvas:true},{x:30,y:50,width:40,height:30,id:'a'},{x:100,y:50,width:40,height:30,id:'b'},{x:170,y:50,width:40,height:30,id:'c'}];
const cases=[];for(let i=0;i<120;++i){const box={x:Math.floor(random()*120)-40,y:Math.floor(random()*120)-40,width:10+Math.floor(random()*50),height:10+Math.floor(random()*50)},dx=Math.floor(random()*180)-40,dy=Math.floor(random()*160)-30,threshold=i%3===0?6:i%3===1?12:0;cases.push({box,targets,dx,dy,threshold,output:snapBox(box,targets,dx,dy,threshold),gaps:['x','y'].map(axis=>boxGap(box,targets[3],axis))});}
for(const x of [69,70,71,169,170,171]){const box={x:0,y:50,width:40,height:30};cases.push({box,targets,dx:x,dy:0,threshold:6,output:snapBox(box,targets,x,0,6),gaps:['x','y'].map(axis=>boxGap(box,targets[3],axis))});}
const source='E:/Compositor/windows/src/snap-model.mjs';fs.writeFileSync(output,JSON.stringify({source:{path:source,sha256:crypto.createHash('sha256').update(fs.readFileSync(source)).digest('hex')},cases}));console.log(JSON.stringify({cases:cases.length}));
