// Test data only. Existing source generation and old schema validation stay independent.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {createRequire} from 'node:module';
import {fileURLToPath} from 'node:url';
import {curveSettings,frameCurve} from 'file:///E:/Compositor/windows/src/curve-model.mjs';
import {shapeSettings} from 'file:///E:/Compositor/windows/src/shape-model.mjs';
import {defaultEffect} from 'file:///E:/Compositor/windows/src/effect-model.mjs';
const require=createRequire('E:/Compositor/windows/package.json');
const {PNG}=require('pngjs'),{validateProject}=require('./project.cjs');
const output=path.resolve(fileURLToPath(new URL('../tests/fixtures/performance',import.meta.url)));
if(fs.existsSync(output))throw Error('Performance inputs are frozen; refusing to overwrite');

const base=(id,type)=>({id,name:id,type,x:0,y:0,scale:1,rotation:0,opacity:1,visible:true,locked:false,blend:'source-over'});
const png=(width,height,seed)=>{const image=new PNG({width,height});for(let at=0;at<image.data.length;at+=4){for(let c=0;c<3;++c){seed^=seed<<13;seed^=seed>>>17;seed^=seed<<5;image.data[at+c]=seed&255;}image.data[at+3]=255;}return 'data:image/png;base64,'+PNG.sync.write(image,{colorType:2}).toString('base64');};
const project=layers=>({format:'com.compositor.windows',version:15,width:1920,height:1080,resolution:300,colorMode:'RGB',colorSpace:'sRGB',layers,activeId:layers.at(-1).id});
const points=Array.from({length:1024},(_,i)=>({x:650+i*.6,y:540+200*Math.sin(i*.09)}));
const curve={...base('curve-1024','shape'),...frameCurve(curveSettings('control',points,{degree:3,stroke:'#ee4488',strokeWidth:3}))};
const curveProject=project([{...base('background','fill'),width:1920,height:1080,fill:{kind:'solid',color:'#263141',color2:'#ffffff',angle:0,scale:100,pattern:'checker',alpha:1}},curve]);
const effectsProject=project([{...base('noise-background','raster'),data:png(1920,1080,0x3e295d71)},
 {...base('rectangle','shape'),x:650,y:380,shape:shapeSettings('rect',250,170,'#d3a537')},
 {...base('ellipse','shape'),x:1030,y:430,shape:shapeSettings('ellipse',220,160,'#4268c4')},
 {...base('editable-text','text'),x:710,y:690,text:'Compositor 中文 · Qt',font:'Microsoft YaHei',fontSize:48,bold:false,color:'#ffffff'},
 {...base('shadow-target','raster'),x:896,y:476,data:png(128,128,0xa38bc419),styles:{dropShadow:{...defaultEffect('dropShadow'),enabled:true,size:6,distance:7,opacity:.7,angle:35}}}]);
for(const value of [curveProject,effectsProject])validateProject(value);
fs.mkdirSync(output);
const files={};for(const [name,value]of Object.entries({'curve-1024.ccomp':curveProject,'text-shapes-effects.ccomp':effectsProject})){validateProject(value);const bytes=Buffer.from(JSON.stringify(value));fs.writeFileSync(path.join(output,name),bytes,{flag:'wx'});files[name]={sha256:crypto.createHash('sha256').update(bytes).digest('hex'),bytes:bytes.length};}
const sources={};for(const file of ['curve-model.mjs','shape-model.mjs','effect-model.mjs','persistence/project-schema.mjs'])sources[file]=crypto.createHash('sha256').update(fs.readFileSync('E:/Compositor/windows/src/'+file)).digest('hex');
fs.writeFileSync(path.join(output,'manifest.json'),JSON.stringify({schema:1,seedBackground:'0x3e295d71',seedTarget:'0xa38bc419',curveFirstPoint:points[0],curvePoints:1024,files,sources,generatedAt:new Date().toISOString()},null,2),{flag:'wx'});console.log(output);
