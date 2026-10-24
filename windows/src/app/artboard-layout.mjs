// Artboard normalization can shift every layer, mask, guide and ruler origin.
// Retain geometry and resource references so a failed commit can restore them.
export function captureArtboardLayout(project){
 const layers=[...project.layers],activeId=project.activeId,width=project.width,height=project.height,ruler=project.ruler;
 const geometry=layers.map(layer=>({layer,name:layer.name,parentId:layer.parentId,x:layer.x,y:layer.y,artboard:layer.artboard&&{...layer.artboard},mask:layer.mask,maskX:layer.mask?.x,maskY:layer.mask?.y}));
 const guides=project.guides,positions=guides?.map(guide=>guide.position);
 return ()=>{
  project.layers=[...layers];project.activeId=activeId;project.width=width;project.height=height;
  for(const item of geometry){const {layer}=item;layer.name=item.name;layer.x=item.x;layer.y=item.y;if(item.parentId===undefined)delete layer.parentId;else layer.parentId=item.parentId;if(item.artboard)layer.artboard={...item.artboard};if(item.mask){layer.mask=item.mask;layer.mask.x=item.maskX;layer.mask.y=item.maskY;delete layer.mask._surface;}}
  if(guides){project.guides=guides;guides.forEach((guide,i)=>guide.position=positions[i]);}else delete project.guides;
  if(ruler===undefined)delete project.ruler;else project.ruler=ruler;
 };
}
