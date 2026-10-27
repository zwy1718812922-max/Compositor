// Test-only independent numerical references from the unchanged old adjustment model.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const source='E:/Compositor/windows/src/fill-model.mjs';
const {adjustPixels,defaults}=require(source);
const output=path.resolve(__dirname,'../tests/fixtures/adjustment-controls-oracles.json');
if(fs.existsSync(output))throw Error('References are frozen');
const width=47,height=35,input=new Uint8ClampedArray(width*height*4);
for(let i=0;i<input.length;++i)input[i]=(i*31+Math.floor(i/17)*23+7)%256;
const cases=[];
function add(kind,values,name){values={...defaults(kind),...values};cases.push({name,kind,values,output:Buffer.from(adjustPixels(new Uint8ClampedArray(input),kind,values)).toString('base64'),maxChannelDifference:kind==='curves'?1:0});}
for(const color of ['#124ab9','#ef3498'])add('photo',{density:63,color},'photo-'+color.slice(1));
add('gradientMap',{color:'#16379a',color2:'#e0ac17'},'gradient-map-colored-ends');
add('gradientMap',{color:'#ffffff',color2:'#000000'},'gradient-map-reversed');
for(const range of ['reds','neutrals','blacks','whites'])add('selective',{range,cyan:32,magenta:-17,yellow:23,black:-12},'selective-'+range);
const data=[];for(let b=0;b<2;++b)for(let g=0;g<2;++g)for(let r=0;r<2;++r)data.push(1-r,1-g,1-b);
for(const amount of [37,100])add('lookup',{amount,lut:{name:'Inversion',size:2,min:[0,0,0],max:[1,1,1],data}},'lookup-cube-'+amount);
for(const channel of ['red','green','blue'])add('curves',{points:{rgb:[[0,0],[72,105],[190,170],[255,255]],[channel]:[[0,12],[128,155],[255,245]]}},'curves-channel-'+channel);
fs.writeFileSync(output,JSON.stringify({width,height,input:Buffer.from(input).toString('base64'),cases,source:{path:source,sha256:crypto.createHash('sha256').update(fs.readFileSync(source)).digest('hex')}}),{flag:'wx'});console.log(JSON.stringify({output,cases:cases.length}));
