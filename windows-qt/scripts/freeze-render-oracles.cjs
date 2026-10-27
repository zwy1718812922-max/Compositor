// Development-only: freeze independent results from the unchanged MIT baseline.
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const base = 'E:/Compositor/windows/src';
const {filters, filterDefaults, filterPixels} = require(path.join(base,'filter-model.mjs'));
const {blurPixels} = require(path.join(base,'blur-model.mjs'));
const {adjustments, defaults, adjustPixels} = require(path.join(base,'fill-model.mjs'));
const {curveSettings, curveSegments} = require(path.join(base,'curve-model.mjs'));
const width=47,height=35,input=new Uint8ClampedArray(width*height*4);
for(let i=0;i<input.length;i++)input[i]=(i*31+Math.floor(i/17)*23+7)%256;
const cases=[];
for(const kind of Object.keys(filters)){
 if(kind==='beauty')continue;
 const values=filterDefaults(kind);
 if('radius' in values)values.radius=kind==='median'?2:kind==='surface'?3:2.3;
 if(kind==='motion')values.angle=27;
 if(kind==='radial')Object.assign(values,{radius:12,centerX:37,centerY:63});
 if(kind==='curves')values.points={rgb:[[0,0],[72,105],[190,170],[255,255]],red:[[0,12],[255,245]]};
 const output=['motion','radial','average'].includes(kind)?blurPixels(input,width,height,{kind,...values}):filterPixels(input,width,height,{kind,values});
 cases.push({name:'filter-'+kind,category:'filter',kind,values,output:Buffer.from(output).toString('base64'),maxChannelDifference:['curves','gaussian','box','surface','motion','radial','average','usm','highpass'].includes(kind)?1:0});
}
for(const kind of Object.keys(adjustments)){
 const values=defaults(kind);if(kind==='brightness')Object.assign(values,{brightness:13,contrast:17});
 if(kind==='curves')values.points={rgb:[[0,0],[72,105],[190,170],[255,255]],green:[[0,0],[128,130],[255,255]]};
 if(kind==='hue')Object.assign(values,{hue:35,saturation:17,lightness:-7});
 if(kind==='balance')Object.assign(values,{red:9,green:-13,blue:5});
 const output=adjustPixels(new Uint8ClampedArray(input),kind,values);
 cases.push({name:'adjustment-'+kind,category:'adjustment',kind,values,output:Buffer.from(output).toString('base64'),maxChannelDifference:kind==='curves'?1:0});
}
const points=[{x:0,y:20},{x:37,y:85},{x:93,y:10},{x:150,y:100},{x:210,y:15},{x:245,y:75}];
const curves=[];
for(const mode of ['control','interpolate'])for(const degree of [1,2,3,5])for(const closed of [false,true]){
 const shape=curveSettings(mode,points,{degree,closed,closure:'smooth'});
 curves.push({name:mode+'-'+degree+'-'+closed,shape,segments:curveSegments(shape).map(segment=>segment.map(p=>({x:p.x,y:p.y}))),maxCoordinateDifference:1e-6});
}
const result={width,height,input:Buffer.from(input).toString('base64'),cases,curves,sources:{}};
for(const name of ['filter-model.mjs','filter-color.mjs','blur-model.mjs','fill-model.mjs','curve-model.mjs'])result.sources[name]=crypto.createHash('sha256').update(fs.readFileSync(path.join(base,name))).digest('hex');
const output=path.join(__dirname,'../tests/fixtures/render-oracles.json');fs.mkdirSync(path.dirname(output),{recursive:true});
if(fs.existsSync(output))throw Error('Frozen references already exist; do not overwrite after native results.');
fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({cases:cases.length,curves:curves.length}));
