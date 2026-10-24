const {test}=require('node:test'),assert=require('node:assert/strict');
const model=import('../src/curve-model.mjs');
const close=(a,b,eps=1e-8)=>{assert(Math.abs(a.x-b.x)<eps,`${a.x} != ${b.x}`);assert(Math.abs(a.y-b.y)<eps,`${a.y} != ${b.y}`);};
const points=[{x:30,y:40},{x:100,y:180},{x:250,y:20},{x:380,y:120},{x:500,y:80}];
test('visible round-cap gap remains independent of width and v12 path spacing is preserved',async()=>{
 const {curveSettings,curveDash}=await model;for(const width of [2,10,30]){const s=curveSettings('control',points,{pathStyle:'dash',strokeWidth:width,dashGap:12});assert.equal(curveDash(s)[1]-width,12);assert.equal(curveDash({...s,lineCap:'butt'})[1],12);delete s.dashMetric;assert.deepEqual(curveDash(s),[8,12]);}
});
test('rebuilding fits open and closed curves without mutating inputs',async()=>{
 const {curveSettings,rebuildCurve,curveSegments,curveDeviation}=await model;
 for(const mode of ['interpolate','control'])for(const closed of [false,true])for(const closure of ['smooth','sharp']){const s=curveSettings(mode,points,{closed,closure}),before=structuredClone(s),rebuilt=rebuildCurve(s,12,3),segments=curveSegments(rebuilt);assert.equal(rebuilt.points.length,12);assert.deepEqual(s,before);assert(Number.isFinite(curveDeviation(s,rebuilt)));if(closed)close(segments[0][0],segments.at(-1)[3]);else{const original=curveSegments(s);close(segments[0][0],original[0][0]);close(segments.at(-1)[3],original.at(-1)[3]);}}
 assert.throws(()=>rebuildCurve(curveSettings('control',points),3,5));
});
test('connection preserves both curves and smooth bridge follows endpoint tangents',async()=>{
 const {curveSettings,curveSegments,connectCurves,validateCurve}=await model,a=curveSettings('interpolate',points.slice(0,4)),b=curveSettings('control',points.map(p=>({x:p.x+600,y:p.y+100}))),before=structuredClone([a,b]);
 for(const endA of ['start','end'])for(const endB of ['start','end'])for(const smooth of [false,true]){const joined=connectCurves(a,b,{endA,endB,smooth});validateCurve(joined);assert.equal(joined.bezierChain,true);const segments=curveSegments(joined),leftCount=curveSegments(a).length,bridge=segments[leftCount];assert.equal(segments.length,leftCount+curveSegments(b).length+1);if(smooth){const prev=segments[leftCount-1],next=segments[leftCount+1],u={x:prev[3].x-prev[2].x,y:prev[3].y-prev[2].y},v={x:bridge[1].x-bridge[0].x,y:bridge[1].y-bridge[0].y},w={x:bridge[3].x-bridge[2].x,y:bridge[3].y-bridge[2].y},z={x:next[1].x-next[0].x,y:next[1].y-next[0].y};assert(Math.abs(u.x*v.y-u.y*v.x)<1e-6);assert(Math.abs(w.x*z.y-w.y*z.x)<1e-6);}}
 assert.deepEqual([a,b],before);
});
test('connection transforms compiled interpolation spans without changing chord parameterization',async()=>{
 const {curveSettings,curveSegments,curveAsBezier,connectCurves}=await model,source=curveSettings('interpolate',points),transform=p=>({x:p.x*1.7-p.y*.4+50,y:p.x*.3+p.y*.6-80}),transformed=curveAsBezier(source,transform),original=curveSegments(source),compiled=curveSegments(transformed);original.forEach((s,i)=>s.forEach((p,j)=>close(compiled[i][j],transform(p))));const joined=connectCurves(curveSettings('control',points.slice(0,2)),transformed),tail=curveSegments(joined).slice(-original.length);tail.forEach((s,i)=>s.forEach((p,j)=>close(p,compiled[i][j])));
});
test('interpolation passes through every input, control spline follows its polygon instead',async()=>{
 const {curveSettings,curveSegments,cubicPoint,curvePoint}=await model,s=curveSettings('interpolate',points),segments=curveSegments(s);segments.parameters.forEach((t,i)=>close(curvePoint(s,t),points[i]));
 const controls=points.slice(0,4),bezier=curveSegments(curveSettings('control',controls));assert.equal(bezier.length,1);bezier[0].forEach((p,i)=>close(p,controls[i]));const middle=cubicPoint(bezier[0],.5);close(middle,{x:(controls[0].x+3*controls[1].x+3*controls[2].x+controls[3].x)/8,y:(controls[0].y+3*controls[1].y+3*controls[2].y+controls[3].y)/8});
 for(const mode of ['control','interpolate']){const line=curveSegments(curveSettings(mode,points.slice(0,2)));close(line[0][0],points[0]);close(line[0][3],points[1]);assert(line.flat().every(p=>Number.isFinite(p.x)&&Number.isFinite(p.y)));}
});
test('smooth closed splines meet with the same tangent, sharp closure retains endpoints',async()=>{
 const {curveSettings,curveSegments}=await model;
 for(const mode of ['control','interpolate']){const s=curveSettings(mode,points,{closed:true}),segments=curveSegments(s),a=segments[0],b=segments.at(-1);close(a[0],b[3]);const u={x:a[1].x-a[0].x,y:a[1].y-a[0].y},v={x:b[3].x-b[2].x,y:b[3].y-b[2].y};assert(Math.abs(u.x*v.y-u.y*v.x)<1e-7);assert(u.x*v.x+u.y*v.y>0);const sharp=curveSegments({...s,closure:'sharp'});close(sharp[0][0],points[0]);close(sharp.at(-1)[3],points[0]);}
});
test('tight framing contains the curve plus round caps and scaling preserves geometry',async()=>{
 const {curveSettings,curveSegments,cubicPoint,frameCurve,scaleCurve}=await model;
 for(const mode of ['interpolate','control']){const source=curveSettings(mode,points,{strokeWidth:28}),{shape,x,y}=frameCurve(source);shape.points.forEach((p,i)=>close({x:p.x+x,y:p.y+y},points[i]));for(const segment of curveSegments(shape))for(let step=0;step<=20;step++){const p=cubicPoint(segment,step/20);assert(p.x>=16&&p.x<=shape.width-16);assert(p.y>=16&&p.y<=shape.height-16);}const scaled=scaleCurve(shape,2,.5);scaled.points.forEach((p,i)=>close(p,{x:shape.points[i].x*2,y:shape.points[i].y*.5}));assert.deepEqual(source.points,points);}
});
test('styles include per-dash caps; path mode paints no pixels',async()=>{
 const {curveSettings,paintCurve}=await model;let strokes=0,dashes=[];const ctx={beginPath(){},moveTo(){},bezierCurveTo(){},closePath(){},save(){},restore(){},setLineDash(v){dashes=v;},stroke(){strokes++;}};
 const s=curveSettings('control',points,{pathStyle:'dash',lineCap:'round',dashLength:9,dashGap:7});paintCurve(ctx,s);assert.equal(strokes,1);assert.equal(ctx.lineCap,'round');assert.deepEqual(dashes,[9,9]);paintCurve(ctx,{...s,lineCap:'butt',pathStyle:'solid'});assert.equal(ctx.lineCap,'butt');assert.deepEqual(dashes,[]);paintCurve(ctx,{...s,pathStyle:'path'});assert.equal(strokes,2);
});
test('project v13 round trips path data, rejects malformed paths and rejects paths labeled v11',async()=>{
 const {curveSettings,frameCurve,validateCurve}=await model,{validateProject}=require('../project.cjs'),shape=frameCurve(curveSettings('interpolate',points)).shape;
 const layer={id:'curve',name:'曲线',type:'shape',x:0,y:0,scale:1,rotation:0,opacity:1,blend:'source-over',visible:true,locked:false,shape},project={format:'com.compositor.windows',version:13,width:640,height:480,resolution:300,colorSpace:'sRGB',colorMode:'RGB',activeId:'curve',layers:[layer]};assert.deepEqual(validateProject(JSON.parse(JSON.stringify(project))),project);assert.throws(()=>validateProject({...project,version:11}),/v13|v12/);const legacy=structuredClone(project);legacy.version=12;delete legacy.layers[0].shape.dashMetric;assert.deepEqual(validateProject(legacy),legacy);const joined=structuredClone(project);joined.layers[0].shape=frameCurve((await model).connectCurves(shape,{...shape,points:shape.points.map(p=>({x:p.x+100,y:p.y+50}))})).shape;assert.deepEqual(validateProject(joined),joined);assert.throws(()=>validateProject({...joined,version:12}),/v13/);
 for(const bad of [{degree:0},{degree:12},{degree:2.5},{points:[{x:0,y:0}]},{points:[{x:0,y:0},{x:0,y:0}]},{points:[{x:0,y:0},{x:NaN,y:1}]},{strokeWidth:0},{dashLength:0},{pathStyle:'unknown'},{lineCap:'square'},{points:Array(1025).fill({x:0,y:0})}])assert.throws(()=>validateCurve({...shape,...bad}));
});
test('degrees 1–11 interpolate input points and high-degree drawing approximates the exact spline',async()=>{
 const {curveSettings,curveSegments,curvePoint,cubicPoint}=await model,inputs=Array.from({length:14},(_,i)=>({x:i*25,y:100+50*Math.sin(i*.7)}));
 for(let degree=1;degree<=11;degree++)for(const mode of ['interpolate','control'])for(const closed of [false,true]){const shape=curveSettings(mode,inputs,{degree,closed}),segments=curveSegments(shape);assert(segments.length>0);for(const segment of segments){const t=(segment.parameterStart+segment.parameterEnd)/2,exact=curvePoint(shape,(t-segments.start)/(segments.end-segments.start));close(exact,cubicPoint(segment,.5),.00011);}if(mode==='interpolate')segments.parameters.forEach((t,i)=>close(curvePoint(shape,(t-segments.start)/(segments.end-segments.start)),inputs[i],1e-6));}
 const linear=curveSegments(curveSettings('control',points,{degree:1}));assert.equal(linear.length,points.length-1);linear.forEach((s,i)=>close(cubicPoint(s,.5),{x:(points[i].x+points[i+1].x)/2,y:(points[i].y+points[i+1].y)/2}));
});
