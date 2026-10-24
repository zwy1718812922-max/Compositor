export function snapPanelEdges(rect,others,viewport,threshold=10){
 let x=rect.x,y=rect.y,bestX=threshold+1,bestY=threshold+1,guides=[];
 const candidatesX=[{value:0,line:0},{value:viewport.width-rect.width,line:viewport.width}],candidatesY=[{value:42,line:42},{value:viewport.height-rect.height,line:viewport.height}];
 for(const other of others){
  if(rect.y+rect.height>=other.y-threshold&&rect.y<=other.y+other.height+threshold)candidatesX.push({value:other.x,line:other.x},{value:other.x+other.width,line:other.x+other.width},{value:other.x-rect.width,line:other.x},{value:other.x+other.width-rect.width,line:other.x+other.width});
  if(rect.x+rect.width>=other.x-threshold&&rect.x<=other.x+other.width+threshold)candidatesY.push({value:other.y,line:other.y},{value:other.y+other.height,line:other.y+other.height},{value:other.y-rect.height,line:other.y},{value:other.y+other.height-rect.height,line:other.y+other.height});
 }
 let vertical,horizontal;
 for(const c of candidatesX){const delta=Math.abs(rect.x-c.value);if(c.value>=0&&c.value+rect.width<=viewport.width&&delta<=threshold&&delta<bestX){x=c.value;bestX=delta;vertical=c.line;}}
 for(const c of candidatesY){const delta=Math.abs(rect.y-c.value);if(c.value>=42&&c.value+rect.height<=viewport.height&&delta<=threshold&&delta<bestY){y=c.value;bestY=delta;horizontal=c.line;}}
 if(vertical!==undefined)guides.push({axis:'x',value:vertical});if(horizontal!==undefined)guides.push({axis:'y',value:horizontal});return{x,y,guides};
}
