function snap(value){const rounded=Math.round(value);return Math.abs(value-rounded)<1e-8?rounded:value;}
function spans(start,end){
 const first=Math.ceil(start),last=Math.floor(end),parts=[];
 if(end<=first)return end>start?[{at:Math.floor(start),size:1,coverage:end-start}]:parts;
 if(start<first)parts.push({at:Math.floor(start),size:1,coverage:first-start});
 if(last>first)parts.push({at:first,size:last-first,coverage:1});
 if(end>last)parts.push({at:last,size:1,coverage:end-last});
 return parts;
}
// Device-aligned bands give fractional corners the same area coverage on every
// Canvas rasterizer. Rotated/sheared rectangles retain their existing path.
export function rectCoverage(rect,matrix){
 const {a,b,c,d,e,f}=matrix;if(b!==0||c!==0||![a,d,e,f,rect.x,rect.y,rect.width,rect.height].every(Number.isFinite))return null;
 const x0=snap(a*rect.x+e),x1=snap(a*(rect.x+rect.width)+e),y0=snap(d*rect.y+f),y1=snap(d*(rect.y+rect.height)+f),left=Math.min(x0,x1),right=Math.max(x0,x1),top=Math.min(y0,y1),bottom=Math.max(y0,y1);
 if([left,right,top,bottom].every(Number.isInteger))return null;
 return spans(left,right).flatMap(x=>spans(top,bottom).map(y=>({x:x.at,y:y.at,width:x.size,height:y.size,coverage:x.coverage*y.coverage})));
}
