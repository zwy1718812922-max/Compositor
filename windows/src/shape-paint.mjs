import {validateGradient,gradientPreset,canvasGradient} from './gradient-model.mjs';
const patterns=new Map();
const bitmap=(w,h)=>new OffscreenCanvas(w,h);
export function validateShapePaint(p){
 if(!p||!['none','solid','gradient','pattern'].includes(p.kind)||!Number.isFinite(p.opacity)||p.opacity<0||p.opacity>1||!/^#[\da-f]{6}$/i.test(p.color))throw new Error('形状填充无效。');
 if(p.gradient)validateGradient(p.gradient,true);
 if(p.kind==='gradient'&&!p.gradient)throw new Error('缺少渐变。');
 if(p.pattern!==undefined&&!['checker','dots','stripes','image'].includes(p.pattern)||['scale','offsetX','offsetY'].some(k=>p[k]!==undefined&&(!Number.isFinite(p[k])||Math.abs(p[k])>100000))||p.scale!==undefined&&(p.scale<1||p.scale>1000)||p.color2!==undefined&&!/^#[\da-f]{6}$/i.test(p.color2))throw new Error('图案参数无效。');
 if(p.data!==undefined&&(typeof p.data!=='string'||!/^data:image\/png;base64,[\da-z+/]+=*$/i.test(p.data)))throw new Error('图案图片无效。');
 if(p.kind==='pattern'&&p.pattern==='image'&&!p.data)throw new Error('缺少图案图片。');
}
export function shapePaint(s){return structuredClone(s.paint||{kind:s.fill==='none'?'none':'solid',color:s.fill==='none'?'#ffffff':s.fill,opacity:1,pattern:'checker',color2:'#ffffff',scale:100,offsetX:0,offsetY:0,gradient:{...gradientPreset('black-white'),start:{x:0,y:.5},end:{x:1,y:.5}}});}
export function shapeGradient(s){const g=structuredClone(shapePaint(s).gradient);for(const key of ['start','end'])g[key]={x:g[key].x*s.width,y:g[key].y*s.height};return g;}
export async function prepareShapePattern(p){if(!p?.data||patterns.has(p.data))return;const bytes=Uint8Array.from(atob(p.data.split(',')[1]),c=>c.charCodeAt(0)),image=await createImageBitmap(new Blob([bytes],{type:'image/png'}));if(image.width>512||image.height>512){image.close();throw new Error('图案不能超过 512 像素。');}patterns.set(p.data,image);}
export function shapeFillStyle(ctx,s){const p=s.paint;if(p.kind==='gradient')return canvasGradient(ctx,shapeGradient(s));if(p.kind!=='pattern')return p.color;
 const tile=bitmap(32,32),t=tile.getContext('2d');t.fillStyle=p.color2||'#ffffff';t.fillRect(0,0,32,32);t.fillStyle=p.color;
 const image=patterns.get(p.data);if(p.pattern==='image'&&image){tile.width=image.width;tile.height=image.height;t.drawImage(image,0,0);}else if(p.pattern==='dots'){t.beginPath();t.arc(16,16,6,0,2*Math.PI);t.fill();}else if(p.pattern==='stripes')t.fillRect(0,0,16,32);else{t.fillRect(0,0,16,16);t.fillRect(16,16,16,16);}
 const pattern=ctx.createPattern(tile,'repeat');pattern.setTransform(new DOMMatrix().translate(p.offsetX||0,p.offsetY||0).scale((p.scale||100)/100));return pattern;
}
