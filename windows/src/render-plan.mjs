import {hasEffects} from './effect-model.mjs';
export function compositionMode(layer,clipped=[]){
 if(layer.type==='adjustment')return 'adjustment';
 if(!clipped.length&&layer.type==='group'&&layer.blend==='pass-through'&&!hasEffects(layer)&&(layer.fillOpacity??1)===1)return layer.opacity===1&&!layer.mask?.enabled?(layer.artboard?'artboard':'passthrough'):'backdrop';
 if(!clipped.length&&layer.type!=='group'&&!layer.mask?.enabled&&!hasEffects(layer)&&(layer.fillOpacity??1)===1)return 'direct';
 return 'surface';
}
// A runtime plan retains layer resources; it never crosses the persistence boundary.
export function createRenderPlan(project){
 const children=new Map(),nodes=new Map(),units=new Map(),clipOwners=new Map();
 for(const layer of project.layers){const parent=layer.parentId||null;if(!children.has(parent))children.set(parent,[]);children.get(parent).push(layer);nodes.set(layer.id,{layer,parent});}
 for(const [parent,layers] of children){const ordered=[];for(let i=0;i<layers.length;i++){const layer=layers[i];if(layer.clipping)continue;const clipped=[];if(layer.type!=='adjustment')while(layers[i+1]?.clipping){const upper=layers[++i];clipped.push(upper);clipOwners.set(upper.id,layer.id);}const unit={layer,clipped,mode:compositionMode(layer,clipped)};ordered.push(unit);nodes.get(layer.id).unit=unit;}units.set(parent,ordered);}
 function descendants(id){const result=[];for(const layer of children.get(id)||[]){if(layer.type==='group')result.push(...descendants(layer.id));result.push(layer);}return result;}
 function affectedLayers(ids){
  const affected=new Set(ids.filter(id=>nodes.has(id)));let changed=true;
  while(changed){changed=false;const add=id=>{if(id&&nodes.has(id)&&!affected.has(id)){affected.add(id);changed=true;}};for(const id of affected){const node=nodes.get(id);add(node.parent);const owner=clipOwners.get(id)||id;add(owner);for(const clip of nodes.get(owner)?.unit?.clipped||[])add(clip.id);}}
  let fullFrame=false;for(const list of units.values()){let dirty=false;for(const unit of list){dirty||=affected.has(unit.layer.id);if(dirty&&unit.mode==='adjustment'&&unit.layer.visible&&unit.layer.opacity)fullFrame=true;}}
  return{layers:project.layers.filter(layer=>affected.has(layer.id)),fullFrame};
 }
 return {version:1,layers:project.layers,nodes,children:parent=>children.get(parent||null)||[],siblings:parent=>units.get(parent||null)||[],descendants,affectedLayers};
}
