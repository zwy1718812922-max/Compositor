// Encoding fragments may vary; non-solid rasterization uses fixed document coordinates.
export function needsStablePNGGrid(project){return project.layers.some(layer=>{
 const nonSolid=paint=>paint?.kind==='gradient'||paint?.kind==='pattern';
 return layer.type==='fill'&&nonSolid(layer.fill)||layer.type==='shape'&&nonSolid(layer.shape?.paint)||layer.stylesEnabled!==false&&(layer.styles?.gradientOverlay?.enabled||layer.styles?.patternOverlay?.enabled);
});}
export function* pngRenderChunks(width,height,y,rows,tileSize,{singleTile=false,stableGrid=false}={}){
 for(let top=y;top<y+rows;){const bottom=stableGrid&&!singleTile?Math.min(y+rows,(Math.floor(top/64)+1)*64):y+rows;
  for(let x=0;x<width;){const right=stableGrid&&!singleTile?Math.min(width,x+tileSize,(Math.floor(x/512)+1)*512):Math.min(width,x+tileSize),core={x,y:top,width:right-x,height:bottom-top};
   const gx=Math.floor(x/512)*512,gy=Math.floor(top/64)*64,renderCore=singleTile?{x:0,y:0,width,height}:stableGrid?{x:gx,y:gy,width:Math.min(512,width-gx),height:Math.min(64,height-gy)}:core;
   yield{core,renderCore};x=right;
  }top=bottom;
 }
}
