import {gradientLookupCache} from './gradient-lookup-cache.mjs';
import {gradientRasterWindow} from './gradient-raster-window.mjs';
const hex=/^#[\da-f]{6}$/i;
export const MAX_GRADIENT_STOPS=32;
export const gradientTypes={linear:'线性',radial:'径向',angle:'角度',reflected:'对称',diamond:'菱形'};
export function gradientStops(g){const stops=g.stops.map(s=>({...s,opacity:g.useOpacity===false?1:s.opacity}));return g.reverse?stops.map(s=>({...s,position:1-s.position})).reverse():stops;}
export function gradientPosition(type,u,v){return type==='radial'?Math.hypot(u,v):type==='angle'?((Math.atan2(v,u)/(2*Math.PI))%1+1)%1:type==='reflected'?Math.abs(u):type==='diamond'?Math.abs(u)+Math.abs(v):u;}

export const isGradientLayer=layer=>layer?.type==='fill'&&layer.fill?.kind==='gradient';
export const gradientLength=g=>Math.hypot(g.end.x-g.start.x,g.end.y-g.start.y);
export const gradientAngle=g=>Math.atan2(g.end.y-g.start.y,g.end.x-g.start.x)*180/Math.PI;

export function validateGradient(g,geometry=false){
 if(!g||!Object.hasOwn(gradientTypes,g.type)||!Array.isArray(g.stops)||g.stops.length<2||g.stops.length>MAX_GRADIENT_STOPS)throw new Error('渐变需要 2–32 个颜色节点及有效类型。');
 if(['reverse','useOpacity'].some(k=>g[k]!==undefined&&typeof g[k]!=='boolean'))throw new Error('渐变开关无效。');
 let position=-1;
 for(const stop of g.stops){if(!stop||!Number.isFinite(stop.position)||stop.position<position||stop.position<0||stop.position>1||!hex.test(stop.color)||!Number.isFinite(stop.opacity)||stop.opacity<0||stop.opacity>1)throw new Error('渐变节点的颜色、位置或透明度无效。');position=stop.position;}
 if(geometry){for(const p of [g.start,g.end])if(!p||!Number.isFinite(p.x)||!Number.isFinite(p.y)||Math.abs(p.x)>100000||Math.abs(p.y)>100000)throw new Error('渐变控制点无效。');if(gradientLength(g)<.000001)throw new Error('渐变长度不能为零。');}
 else if(g.start!==undefined||g.end!==undefined)throw new Error('此渐变不能包含画布控制点。');
 return g;
}
export function gradientPreset(name,foreground='#000000',background='#ffffff',type='linear'){
 const a=name==='black-white'?'#000000':foreground,b=name==='black-white'?'#ffffff':name==='foreground-transparent'?a:background;
 return{type,stops:[{position:0,color:a,opacity:1},{position:1,color:b,opacity:name==='foreground-transparent'?0:1}]};
}
export function fillGradient(layer){
 if(layer.fill.gradient)return structuredClone(layer.fill.gradient);
 const f=layer.fill,r=f.angle*Math.PI/180,dx=Math.cos(r)*layer.width/2,dy=Math.sin(r)*layer.height/2;
 return{...gradientPreset('foreground-background',f.color,f.color2),start:{x:layer.width/2-dx,y:layer.height/2-dy},end:{x:layer.width/2+dx,y:layer.height/2+dy}};
}
export function setFillGradient(fill,g){
 validateGradient(g,true);return{...fill,gradient:structuredClone(g),color:g.stops[0].color,color2:g.stops.at(-1).color,angle:gradientAngle(g)};
}
export function rotateGradient(g,angle,length=gradientLength(g)){
 const r=angle*Math.PI/180;return{...structuredClone(g),end:{x:g.start.x+Math.cos(r)*length,y:g.start.y+Math.sin(r)*length}};
}
export function gradientSampler(stops){
 const colors=stops.map(s=>({...s,rgb:s.color.slice(1).match(/../g).map(v=>parseInt(v,16))}));
 return t=>{let low=0,high=colors.length;while(low<high){const mid=(low+high)>>1;if(colors[mid].position<=t)low=mid+1;else high=mid;}const a=colors[Math.max(0,low-1)],b=colors[Math.min(colors.length-1,low)],amount=a===b?0:Math.max(0,Math.min(1,(t-a.position)/(b.position-a.position))),alpha=a.opacity+(b.opacity-a.opacity)*amount;return[...a.rgb.map((v,i)=>alpha?(v*a.opacity*(1-amount)+b.rgb[i]*b.opacity*amount)/alpha:v+(b.rgb[i]-v)*amount),alpha];};
}
export function sampleGradient(stops,t){return gradientSampler(stops)(t);}
export function canvasGradient(ctx,g,{gray=false,bounds,owner}={}){
 if(!['linear','radial'].includes(g.type))return proceduralGradient(ctx,g,gray,bounds,owner);
 const gradient=g.type==='radial'?ctx.createRadialGradient(g.start.x,g.start.y,0,g.start.x,g.start.y,gradientLength(g)):ctx.createLinearGradient(g.start.x,g.start.y,g.end.x,g.end.y);
 for(const stop of gradientStops(g)){let rgb=stop.color.slice(1).match(/../g).map(v=>parseInt(v,16));if(gray)rgb=Array(3).fill(Math.round(rgb[0]*.2126+rgb[1]*.7152+rgb[2]*.0722));gradient.addColorStop(stop.position,'rgba('+rgb.join(',')+','+stop.opacity+')');}
 return gradient;
}
export function readGradientDefaults(storage,foreground,background){
 try{const saved=JSON.parse(storage.getItem('compositor.gradient.v1'));validateGradient(saved.gradient);if(!Number.isFinite(saved.opacity)||saved.opacity<0||saved.opacity>1)throw new Error();return structuredClone(saved);}catch{return{gradient:gradientPreset('foreground-background',foreground,background),opacity:1};}
}
export function rememberGradientDefaults(storage,g,opacity=1){
 if(!Number.isFinite(opacity)||opacity<0||opacity>1)throw new Error('渐变整体不透明度无效。');
 const gradient={type:g.type,stops:structuredClone(g.stops),...(g.reverse!==undefined?{reverse:g.reverse}:{}),...(g.useOpacity!==undefined?{useOpacity:g.useOpacity}:{})};validateGradient(gradient);try{storage.setItem('compositor.gradient.v1',JSON.stringify({gradient,opacity}));}catch{}
}

function proceduralGradient(ctx,g,gray,bounds,owner){
 const matrix=ctx.getTransform(),region=gradientRasterWindow(ctx.canvas,matrix,bounds),width=Math.max(1,region.width),height=Math.max(1,region.height),c=new OffscreenCanvas(ctx.canvas.width,ctx.canvas.height),out=c.getContext('2d'),pixels=out.createImageData(width,height),data=pixels.data,m=matrix.inverse(),dx=g.end.x-g.start.x,dy=g.end.y-g.start.y,length2=dx*dx+dy*dy,stops=gradientStops(g);
 const lookup=gradientLookupCache.get(owner,owner?JSON.stringify([stops,gray]):'',()=>{const sample=gradientSampler(stops),table=new Uint8ClampedArray(4096*4);for(let i=0;i<4096;i++){const color=sample(i/4095);if(gray)color[0]=color[1]=color[2]=color[0]*.2126+color[1]*.7152+color[2]*.0722;table.set([color[0],color[1],color[2],color[3]*255],i*4);}return table;});
 for(let y=0;y<region.height;y++)for(let x=0;x<region.width;x++){const px=m.a*(x+region.x+.5)+m.c*(y+region.y+.5)+m.e-g.start.x,py=m.b*(x+region.x+.5)+m.d*(y+region.y+.5)+m.f-g.start.y,u=(px*dx+py*dy)/length2,v=(-px*dy+py*dx)/length2,t=gradientPosition(g.type,u,v),at=Math.round(Math.max(0,Math.min(1,t))*4095)*4,i=(y*width+x)*4;data[i]=lookup[at];data[i+1]=lookup[at+1];data[i+2]=lookup[at+2];data[i+3]=lookup[at+3];}
 // Keep the original pattern extent and transform; translating a cropped pattern
 // can change Canvas sampling at rotated/fractional coordinates.
 out.putImageData(pixels,region.x,region.y);const pattern=ctx.createPattern(c,'no-repeat');pattern.setTransform(m);return pattern;
}
