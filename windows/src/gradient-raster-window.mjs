// Keep a one-pixel guard for antialiasing while retaining the device pixel grid.
export function gradientRasterWindow(size,matrix,bounds){
 if(!bounds)return{x:0,y:0,width:size.width,height:size.height};
 const points=[[bounds.x,bounds.y],[bounds.x+bounds.width,bounds.y],[bounds.x,bounds.y+bounds.height],[bounds.x+bounds.width,bounds.y+bounds.height]].map(([x,y])=>({x:matrix.a*x+matrix.c*y+matrix.e,y:matrix.b*x+matrix.d*y+matrix.f}));
 if(points.some(p=>!Number.isFinite(p.x)||!Number.isFinite(p.y)))return{x:0,y:0,width:size.width,height:size.height};
 const x=Math.max(0,Math.min(size.width,Math.floor(Math.min(...points.map(p=>p.x)))-1)),y=Math.max(0,Math.min(size.height,Math.floor(Math.min(...points.map(p=>p.y)))-1)),right=Math.max(0,Math.min(size.width,Math.ceil(Math.max(...points.map(p=>p.x)))+1)),bottom=Math.max(0,Math.min(size.height,Math.ceil(Math.max(...points.map(p=>p.y)))+1));
 return{x,y,width:Math.max(0,right-x),height:Math.max(0,bottom-y)};
}
