export const curveTools=['penInterpolate','penControl'];
export const MAX_CURVE_POINTS=1024;
const add=(a,b)=>({x:a.x+b.x,y:a.y+b.y}),sub=(a,b)=>({x:a.x-b.x,y:a.y-b.y}),mul=(a,k)=>({x:a.x*k,y:a.y*k}),mix=(a,b,t)=>add(mul(a,1-t),mul(b,t));
const cache=new WeakMap();

function deBoor(points,degree,knots,t){
 let lo=degree,hi=points.length;if(t>=knots[hi])lo=hi-1;else{while(hi-lo>1){const mid=(lo+hi)>>1;if(t<knots[mid])hi=mid;else lo=mid;}}
 const span=lo,d=points.slice(span-degree,span+1).map(p=>({...p}));
 for(let r=1;r<=degree;r++)for(let j=degree;j>=r;j--){const k=span-degree+j,den=knots[k+degree-r+1]-knots[k],alpha=den?(t-knots[k])/den:0;d[j]=mix(d[j-1],d[j],alpha);}return d[degree];
}
function splineSpan(points,degree,knots,t){let lo=degree,hi=points.length;if(t>=knots[hi])return hi-1;while(hi-lo>1){const mid=(lo+hi)>>1;if(t<knots[mid])hi=mid;else lo=mid;}return lo;}
function basis(points,degree,knots,t){
 const span=splineSpan(points,degree,knots,t),values=[1],left=[],right=[];
 for(let j=1;j<=degree;j++){left[j]=t-knots[span+1-j];right[j]=knots[span+j]-t;let saved=0;for(let r=0;r<j;r++){const den=right[r+1]+left[j-r],v=den?values[r]/den:0;values[r]=saved+right[r+1]*v;saved=left[j-r]*v;}values[j]=saved;}return{start:span-degree,values};
}
function solveInterpolation(rows,points){
 const n=points.length,x=points.map(p=>p.x),y=points.map(p=>p.y);
 for(let i=0;i<n;i++){let pivot=i;for(let k=i+1;k<n;k++)if(Math.abs(rows[k].get(i)||0)>Math.abs(rows[pivot].get(i)||0))pivot=k;
  if(Math.abs(rows[pivot].get(i)||0)<1e-12)throw new Error('当前点列无法稳定生成此阶数曲线，请降低阶数或调整点的位置。');
  if(pivot!==i){[rows[i],rows[pivot]]=[rows[pivot],rows[i]];[x[i],x[pivot]]=[x[pivot],x[i]];[y[i],y[pivot]]=[y[pivot],y[i]];}
  const diag=rows[i].get(i);for(let k=i+1;k<n;k++){const value=rows[k].get(i);if(!value)continue;const factor=value/diag;rows[k].delete(i);for(const [j,v] of rows[i])if(j>i){const next=(rows[k].get(j)||0)-factor*v;if(Math.abs(next)<1e-15)rows[k].delete(j);else rows[k].set(j,next);}x[k]-=factor*x[i];y[k]-=factor*y[i];}
 }
 for(let i=n-1;i>=0;i--){for(const [j,v] of rows[i])if(j>i){x[i]-=v*x[j];y[i]-=v*y[j];}x[i]/=rows[i].get(i);y[i]/=rows[i].get(i);}return x.map((v,i)=>({x:v,y:y[i]}));
}
function interpolateSpline(points,periodic,requested){
 const n=points.length,degree=Math.min(requested,n-1);let knots,parameters,extended;
 if(periodic){knots=Array.from({length:n+degree*2+1},(_,i)=>i);parameters=points.map((_,i)=>degree+((i-(degree-1)/2+n)%n));extended=[...points,...points.slice(0,degree)];}
 else{parameters=[0];for(let i=1;i<n;i++)parameters.push(parameters.at(-1)+Math.max(.0001,Math.hypot(points[i].x-points[i-1].x,points[i].y-points[i-1].y)));const total=parameters.at(-1);parameters=parameters.map(v=>v/total);knots=Array(n+degree+1).fill(1);for(let i=0;i<=degree;i++)knots[i]=0;for(let j=1;j<n-degree;j++){let sum=0;for(let i=j;i<j+degree;i++)sum+=parameters[i];knots[j+degree]=sum/degree;}extended=points;}
 const rows=parameters.map(t=>{const b=basis(extended,degree,knots,t),row=new Map();b.values.forEach((v,j)=>{const i=(b.start+j)%n;if(Math.abs(v)>1e-15)row.set(i,(row.get(i)||0)+v);});return row;}),controls=solveInterpolation(rows,points);
 const segments=splineSegments(periodic?[...controls,...controls.slice(0,degree)]:controls,degree,knots,periodic?degree+n:knots[n]);segments.parameters=parameters;return segments;
}
function splineSegments(controls,degree,knots,end){
 const derivatives=controls.slice(0,-1).map((p,i)=>mul(sub(controls[i+1],p),degree/(knots[i+degree+1]-knots[i+1]))),derivativeKnots=knots.slice(1,-1),segments=[];
 const evaluate=t=>deBoor(controls,degree,knots,t),derivative=t=>deBoor(derivatives,degree-1,derivativeKnots,t);
 function fit(a,b,depth=0){const p0=evaluate(a),p1=evaluate(b),dt=(b-a)/3,segment=degree===1?[p0,mix(p0,p1,1/3),mix(p0,p1,2/3),p1]:[p0,add(p0,mul(derivative(a),dt)),sub(p1,mul(derivative(b),dt)),p1];segment.parameterStart=a;segment.parameterEnd=b;let error=0;if(degree>3)for(let j=1;j<8;j++){const actual=evaluate(a+(b-a)*j/8),fitted=cubicPoint(segment,j/8);error=Math.max(error,Math.hypot(actual.x-fitted.x,actual.y-fitted.y));}
  if(error>.0001){if(depth>=16)throw new Error('此高阶曲线无法保持绘制精度，请降低阶数。');const mid=(a+b)/2;fit(a,mid,depth+1);fit(mid,b,depth+1);}else{if(segments.length>=65536)throw new Error('此高阶曲线细分过多，请降低阶数或减少点数。');segments.push(segment);}}
 for(let i=degree;i<controls.length&&knots[i]<end;i++)if(knots[i+1]>knots[i])fit(knots[i],knots[i+1]);segments.evaluate=evaluate;segments.start=knots[degree];segments.end=end;return segments;
}
function controlSpline(points,periodic,requested){
 const degree=Math.min(requested,points.length-1),originalCount=points.length,controls=periodic?[...points,...points.slice(0,degree)]:points;
 const knots=periodic?Array.from({length:controls.length+degree+1},(_,i)=>i):Array.from({length:controls.length+degree+1},(_,i)=>i<=degree?0:i>=controls.length?controls.length-degree:i-degree);
 return splineSegments(controls,degree,knots,periodic?degree+originalCount:knots[controls.length]);
}
export function curveSegments(shape){
 if(shape.bezierChain){const segments=[];for(let i=0;i<shape.points.length-1;i+=3){const segment=shape.points.slice(i,i+4);segment.parameterStart=i/3;segment.parameterEnd=i/3+1;segments.push(segment);}segments.start=0;segments.end=segments.length;segments.evaluate=t=>cubicPoint(segments[Math.min(segments.length-1,Math.floor(t))],t>=segments.length?1:t%1);return segments;}
 const old=cache.get(shape);if(old&&old.points===shape.points&&old.mode===shape.mode&&old.closed===shape.closed&&old.closure===shape.closure&&old.degree===shape.degree)return old.segments;
 let points=shape.points;if(points.length<2)return[];const periodic=shape.closed&&shape.closure==='smooth'&&points.length>=3;if(shape.closed&&!periodic)points=[...points,points[0]];
 const effective=Math.min(shape.degree,shape.points.length-1),segments=shape.mode==='control'?controlSpline(points,periodic,effective):interpolateSpline(points,periodic,effective);cache.set(shape,{points:shape.points,mode:shape.mode,closed:shape.closed,closure:shape.closure,degree:shape.degree,segments});return segments;
}
export function cubicPoint(segment,t){const [a,b,c,d]=segment,u=1-t;return add(add(mul(a,u*u*u),mul(b,3*u*u*t)),add(mul(c,3*u*t*t),mul(d,t*t*t)));}
export function curvePoint(shape,t){const segments=curveSegments(shape);return segments.evaluate(segments.start+t*(segments.end-segments.start));}
export function traceCurve(ctx,shape){const segments=curveSegments(shape);ctx.beginPath();if(!segments.length)return;ctx.moveTo(segments[0][0].x,segments[0][0].y);for(const [,a,b,p] of segments)ctx.bezierCurveTo(a.x,a.y,b.x,b.y,p.x,p.y);if(shape.closed)ctx.closePath();}
export function curveSettings(mode,points,settings={}){return{kind:'path',mode,degree:3,points:points.map(p=>({...p})),closed:false,closure:'smooth',width:1,height:1,fill:'none',stroke:'#7aa2ff',strokeWidth:2,pathStyle:'solid',lineCap:'round',dashLength:8,dashGap:4,dashMetric:'visible',...settings};}
export function validateCurve(shape){
 if(shape.dashMetric!==undefined&&!['visible','path'].includes(shape.dashMetric))throw new Error('虚线间距方式无效。');
 if(shape.bezierChain!==undefined&&typeof shape.bezierChain!=='boolean'||shape.bezierChain&&(shape.mode!=='control'||shape.degree!==3||shape.closed||(shape.points?.length-1)%3!==0))throw new Error('连接曲线数据无效。');
 const finite=(n,a,b)=>Number.isFinite(n)&&n>=a&&n<=b;
 if(!shape||shape.kind!=='path'||!['interpolate','control'].includes(shape.mode)||!Number.isInteger(shape.degree)||!finite(shape.degree,1,11)||!Array.isArray(shape.points)||shape.points.length<2||shape.points.length>MAX_CURVE_POINTS||shape.points.some(p=>!p||!finite(p.x,-100000,100000)||!finite(p.y,-100000,100000))||typeof shape.closed!=='boolean'||shape.closed&&shape.points.length<3||!['smooth','sharp'].includes(shape.closure)||!['solid','dash','path'].includes(shape.pathStyle)||!['round','butt'].includes(shape.lineCap)||!finite(shape.width,.0001,16384)||!finite(shape.height,.0001,16384)||!/^#[\da-f]{6}$/i.test(shape.stroke)||!finite(shape.strokeWidth,.1,500)||!finite(shape.dashLength,.1,10000)||!finite(shape.dashGap,.1,10000)||shape.fill!=='none')throw new Error('曲线路径属性无效。');
 for(let i=1;i<shape.points.length;i++)if(!shape.bezierChain&&Math.hypot(shape.points[i].x-shape.points[i-1].x,shape.points[i].y-shape.points[i-1].y)<.0001)throw new Error('相邻曲线点不能重合。');
 if(shape.closed&&Math.hypot(shape.points[0].x-shape.points.at(-1).x,shape.points[0].y-shape.points.at(-1).y)<.0001)throw new Error('闭合端点无需重复保存。');
}
export function frameCurve(shape){
 validateCurve(shape);const segments=curveSegments(shape);if(!segments.length)throw new Error('曲线至少需要两个点。');let left=Infinity,top=Infinity,right=-Infinity,bottom=-Infinity;const include=p=>{left=Math.min(left,p.x);top=Math.min(top,p.y);right=Math.max(right,p.x);bottom=Math.max(bottom,p.y);};
 for(const segment of segments){include(segment[0]);include(segment[3]);for(const axis of ['x','y']){const [a,b,c,d]=segment.map(p=>p[axis]),A=-a+3*b-3*c+d,B=2*(a-2*b+c),C=b-a,discriminant=B*B-4*A*C,roots=Math.abs(A)<1e-12?(Math.abs(B)<1e-12?[]:[-C/B]):discriminant>=0?[(-B+Math.sqrt(discriminant))/(2*A),(-B-Math.sqrt(discriminant))/(2*A)]:[];for(const t of roots)if(t>0&&t<1)include(cubicPoint(segment,t));}}
 const pad=shape.strokeWidth/2+2,x=Math.floor(left-pad),y=Math.floor(top-pad),width=Math.max(1,Math.ceil(right+pad)-x),height=Math.max(1,Math.ceil(bottom+pad)-y);
 const result={...shape,width,height,points:shape.points.map(p=>({x:p.x-x,y:p.y-y}))};validateCurve(result);return{shape:result,x,y};
}
export function scaleCurve(shape,sx,sy){return{...shape,width:shape.width*sx,height:shape.height*sy,points:shape.points.map(p=>({x:p.x*sx,y:p.y*sy}))};}
export function paintCurve(ctx,shape){
 if(shape.pathStyle==='path')return;traceCurve(ctx,shape);ctx.save();ctx.strokeStyle=shape.stroke;ctx.lineWidth=shape.strokeWidth;ctx.lineJoin='round';ctx.lineCap=shape.lineCap;ctx.setLineDash(shape.pathStyle==='dash'?curveDash(shape):[]);ctx.stroke();ctx.restore();
}
export function curveDash(shape){return[shape.dashLength,shape.dashGap+(shape.dashMetric==='visible'&&shape.lineCap==='round'?shape.strokeWidth:0)];}

function sampledCurve(shape,count=256){const segments=curveSegments(shape),samples=[];for(const segment of segments)for(let i=0;i<8;i++)samples.push(cubicPoint(segment,i/8));samples.push(segments.at(-1)[3]);const lengths=[0];for(let i=1;i<samples.length;i++)lengths.push(lengths.at(-1)+Math.hypot(samples[i].x-samples[i-1].x,samples[i].y-samples[i-1].y));let index=1;return Array.from({length:count},(_,i)=>{const d=lengths.at(-1)*i/(count-1);while(index<lengths.length-1&&lengths[index]<d)index++;return mix(samples[index-1],samples[index],(d-lengths[index-1])/(lengths[index]-lengths[index-1]||1));});}
export function curveDeviation(a,b,transform=p=>p){const distance=(p,line)=>{let best=Infinity;for(let i=1;i<line.length;i++){const x=line[i-1],y=line[i],dx=y.x-x.x,dy=y.y-x.y,t=Math.max(0,Math.min(1,((p.x-x.x)*dx+(p.y-x.y)*dy)/(dx*dx+dy*dy||1)));best=Math.min(best,Math.hypot(p.x-x.x-t*dx,p.y-x.y-t*dy));}return best;},x=sampledCurve(a).map(transform),y=sampledCurve(b).map(transform);return Math.max(...x.map(p=>distance(p,y)),...y.map(p=>distance(p,x)));}
export function curveAsBezier(shape,transform=p=>p){const segments=curveSegments(shape);return{...shape,mode:'control',degree:3,closed:false,bezierChain:true,points:[segments[0][0],...segments.flatMap(s=>s.slice(1))].map(transform)};}
export function rebuildCurve(shape,count,degree){
 if(!Number.isInteger(count)||count<Math.max(2,degree+1)||count>128||!Number.isInteger(degree)||degree<1||degree>11)throw new Error('重建点数须为阶数 + 1 至 128，阶数为 1–11。');
 const periodic=shape.closed&&shape.closure==='smooth',sharp=shape.closed&&!periodic,n=count+(sharp?1:0),extended=n+(periodic?degree:0),knots=periodic?Array.from({length:extended+degree+1},(_,i)=>i):Array.from({length:n+degree+1},(_,i)=>i<=degree?0:i>=n?n-degree:i-degree),start=periodic?degree:0,end=periodic?degree+n:n-degree,samples=sampledCurve(shape,Math.max(256,count*8)),fixed=periodic?new Map():new Map([[0,samples[0]],[n-1,samples.at(-1)]]),free=Array.from({length:n},(_,i)=>i).filter(i=>!fixed.has(i)),lookup=new Map(free.map((i,j)=>[i,j])),rows=free.map((_,i)=>new Map([[i,1e-10]])),rhs=free.map(()=>({x:0,y:0}));
 samples.forEach((p,i)=>{const b=basis(Array(extended),degree,knots,start+(end-start)*i/(samples.length-1)),weights=new Map();b.values.forEach((v,j)=>{const k=(b.start+j)%n;weights.set(k,(weights.get(k)||0)+v);});let q={...p};for(const [k,v] of weights)if(fixed.has(k))q=sub(q,mul(fixed.get(k),v));for(const [k,v] of weights)if(lookup.has(k)){const a=lookup.get(k);rhs[a]=add(rhs[a],mul(q,v));for(const [l,w] of weights)if(lookup.has(l)){const c=lookup.get(l);rows[a].set(c,(rows[a].get(c)||0)+v*w);}}});
 const solved=free.length?solveInterpolation(rows,rhs):[],points=Array.from({length:n},(_,i)=>fixed.get(i)||solved[lookup.get(i)]);if(sharp)points.pop();const result={...shape,mode:'control',degree,points};delete result.bezierChain;frameCurve(result);return result;
}
export function connectCurves(a,b,{endA='end',endB='start',smooth=false}={}){
 if(a.closed||b.closed)throw new Error('请先打开两条曲线。');
 const spans=(shape,reverse)=>{let s=curveSegments(shape).map(s=>s.map(p=>({...p})));if(reverse)s=s.reverse().map(s=>s.reverse());return s;},left=spans(a,endA==='start'),right=spans(b,endB==='end'),last=left.at(-1),first=right[0],p=last[3],q=first[0],distance=Math.hypot(q.x-p.x,q.y-p.y),unit=v=>mul(v,1/(Math.hypot(v.x,v.y)||1));
 if(distance>.0001){let c=mix(p,q,1/3),d=mix(p,q,2/3);if(smooth){c=add(p,mul(unit(sub(p,last[2])),distance/3));d=sub(q,mul(unit(sub(first[1],q)),distance/3));}left.push([p,c,d,q]);}
 else{first[0]={...p};if(smooth){let direction=unit(add(unit(sub(p,last[2])),unit(sub(first[1],q))));if(Math.hypot(direction.x,direction.y)<.1)direction=unit(sub(p,last[2]));last[2]=sub(p,mul(direction,Math.hypot(p.x-last[2].x,p.y-last[2].y)));first[1]=add(p,mul(direction,Math.hypot(first[1].x-q.x,first[1].y-q.y)));}}
 const segments=[...left,...right],points=[segments[0][0],...segments.flatMap(s=>s.slice(1))];if(points.length>MAX_CURVE_POINTS)throw new Error('连接后的控制点过多，请先重建为较少点数。');const result={...a,mode:'control',degree:3,closed:false,bezierChain:true,points};frameCurve(result);return result;
}
