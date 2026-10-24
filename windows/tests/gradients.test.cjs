const {test}=require('node:test');
const assert=require('node:assert/strict');
const {gradientPreset,validateGradient,fillGradient,sampleGradient,rotateGradient,gradientAngle,gradientLength,readGradientDefaults,rememberGradientDefaults}=require('../src/gradient-model.mjs');
const {validateProject}=require('../project.cjs');
const {defaultEffect}=require('../src/effect-model.mjs');
function layer(){return{id:'gradient',name:'渐变',type:'fill',x:0,y:0,rotation:0,scale:1,opacity:1,blend:'source-over',visible:true,locked:false,width:800,height:600,fill:{kind:'gradient',color:'#ff0000',color2:'#0000ff',angle:0,scale:100,pattern:'checker'}};}
function project(version=14){return{format:'com.compositor.windows',version,width:800,height:600,resolution:300,colorSpace:'sRGB',colorMode:'RGB',activeId:'gradient',layers:[layer()]};}
test('v14 saves editable geometry and translucent stops while v13 retains legacy gradients',()=>{
 const p=project(),g=gradientPreset('foreground-transparent','#ff0000','#0000ff');Object.assign(g,{start:{x:100,y:200},end:{x:500,y:200}});p.layers[0].fill.gradient=g;assert.equal(validateProject(p),p);assert.deepEqual(validateProject(JSON.parse(JSON.stringify(p))),p);
 const old=project(13);assert.equal(validateProject(old),old);assert.throws(()=>validateProject({...p,version:13}),/v14/);
 p.layers[0].styles={gradientOverlay:{...defaultEffect('gradientOverlay'),gradient:gradientPreset('foreground-transparent')}};assert.equal(validateProject(p),p);const bad=project(13);bad.layers[0].styles=p.layers[0].styles;assert.throws(()=>validateProject(bad),/v14/);
});
test('gradient validation rejects invalid alpha, geometry, unordered stops and excessive nodes',()=>{
 const valid={...gradientPreset('black-white'),start:{x:0,y:0},end:{x:100,y:0}};
 for(const change of [g=>g.stops[0].opacity=NaN,g=>g.stops[1].opacity=2,g=>g.stops[1].position=-1,g=>g.stops[0].color='red',g=>g.end={...g.start},g=>g.start.x=Infinity,g=>g.type='unknown',g=>g.stops=Array.from({length:33},(_,i)=>({position:i/32,color:'#ffffff',opacity:1}))]){const g=structuredClone(valid);change(g);assert.throws(()=>validateGradient(g,true));}
 assert.throws(()=>validateGradient(valid));const duplicate={...valid,stops:[{position:.5,color:'#ff0000',opacity:1},{position:.5,color:'#0000ff',opacity:1}]};assert.equal(validateGradient(duplicate,true),duplicate);
});
test('legacy endpoints preserve old two-color appearance and geometry operations keep their anchor',()=>{
 const l=layer();l.fill.angle=90;const g=fillGradient(l);assert(Math.abs(g.start.x-400)<1e-8);assert(Math.abs(g.start.y)<1e-8);assert(Math.abs(g.end.y-600)<1e-8);assert.equal(l.fill.gradient,undefined);
 const rotated=rotateGradient(g,30,250);assert.deepEqual(rotated.start,g.start);assert(Math.abs(gradientAngle(rotated)-30)<1e-8);assert(Math.abs(gradientLength(rotated)-250)<1e-8);
});
test('transparent endpoints preserve color and hard stops choose the right-hand color',()=>{
 const fade=gradientPreset('foreground-transparent','#f02040').stops;assert.deepEqual(sampleGradient(fade,.5),[240,32,64,.5]);assert.deepEqual(sampleGradient(fade,1),[240,32,64,0]);
 const stops=[{position:0,color:'#ff0000',opacity:1},{position:.5,color:'#ff0000',opacity:1},{position:.5,color:'#0000ff',opacity:1},{position:1,color:'#0000ff',opacity:1}];assert.deepEqual(sampleGradient(stops,.5),[0,0,255,1]);assert.deepEqual(sampleGradient(stops,-1),[255,0,0,1]);
});
test('persistent defaults retain node values but never placement; corrupted records fall back safely',()=>{
 const values=new Map(),storage={getItem:k=>values.get(k)||null,setItem:(k,v)=>values.set(k,v)},g={...gradientPreset('foreground-transparent','#123456',undefined,'radial'),start:{x:5,y:9},end:{x:40,y:80}};
 rememberGradientDefaults(storage,g,.45);const restored=readGradientDefaults(storage,'#ff0000','#ffffff');assert.equal(restored.gradient.type,'radial');assert.equal(restored.opacity,.45);assert.equal(restored.gradient.start,undefined);assert.equal(restored.gradient.stops[0].color,'#123456');restored.gradient.stops[0].color='#000000';assert.equal(readGradientDefaults(storage).gradient.stops[0].color,'#123456');
 assert.throws(()=>rememberGradientDefaults(storage,g,2));values.set('compositor.gradient.v1','{"gradient":{"type":"bad"}}');assert.equal(readGradientDefaults(storage,'#abcdef','#fedcba').gradient.stops[0].color,'#abcdef');
});

test('PSD gradient effects preserve all matching color/opacity stops on round trip',()=>{
 const {exportEffects,importEffects}=require('../psd-effects.cjs'),gradient={type:'radial',stops:[{position:0,color:'#ff0000',opacity:1},{position:.4,color:'#00ff00',opacity:.7},{position:1,color:'#0000ff',opacity:0}]},styles={gradientOverlay:{...defaultEffect('gradientOverlay'),enabled:true,gradient}},effects=exportEffects({styles}),warnings=new Set(),restored=importEffects(effects,300,warnings,'渐变');assert.deepEqual(restored.gradientOverlay.gradient,gradient);assert.equal(warnings.size,0);
});
