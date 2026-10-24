import {childrenOf,descendants,isVisible} from './layer-tree.js';
import {hasEffects,effectPadding} from './effect-model.mjs';
import {shapePadding} from './shape-model.mjs';
import {filterPadding} from './filter-model.mjs';
export function createRenderBounds({bounds,transformPoint,hasFilters}){return function renderBounds(layer,project){
 if(layer.type==='group'&&project){
  if(!layer.artboard&&layer.blend==='pass-through'&&!hasEffects(layer)&&(layer.fillOpacity??1)===1&&(project._renderPlan?.descendants(layer.id)||descendants(project,layer.id)).some(l=>l.type==='adjustment'&&isVisible(project,l)&&l.opacity))return{x:0,y:0,width:project.width,height:project.height};
  const boxes=layer.artboard?[{x:layer.x,y:layer.y,width:layer.artboard.width,height:layer.artboard.height}]:(project._renderPlan?.children(layer.id)||childrenOf(project,layer.id)).filter(l=>l.type!=='adjustment'&&l.visible&&l.opacity).map(l=>renderBounds(l,project));
  if(!boxes.length)return{x:layer.x,y:layer.y,width:0,height:0};
  const pad=effectPadding(layer)+(layer.mask?.enabled?(layer.mask.feather||0)*3:0),x=Math.floor(Math.min(...boxes.map(b=>b.x))-pad),y=Math.floor(Math.min(...boxes.map(b=>b.y))-pad);
  return{x,y,width:Math.ceil(Math.max(...boxes.map(b=>b.x+b.width))+pad)-x,height:Math.ceil(Math.max(...boxes.map(b=>b.y+b.height))+pad)-y};
 }
 const b=(!hasFilters(layer)&&layer._bounds)||{x:0,y:0,...bounds(layer)},sp=layer.type==='shape'?shapePadding(layer.shape):0,points=[[b.x-sp,b.y-sp],[b.x+b.width+sp,b.y-sp],[b.x-sp,b.y+b.height+sp],[b.x+b.width+sp,b.y+b.height+sp]].map(([x,y])=>transformPoint(layer,{x,y}));
 const pad=effectPadding(layer)+filterPadding(layer.filters)*Math.max(layer.scale,layer.scaleY??layer.scale)+(layer.mask?.enabled?(layer.mask.feather||0)*3:0)+(layer.type==='text'&&!layer.textRasterCache?layer.fontSize*Math.max(layer.scale,layer.scaleY??layer.scale):2);
 const x=Math.floor(Math.min(...points.map(p=>p.x))-pad),y=Math.floor(Math.min(...points.map(p=>p.y))-pad);
 return{x,y,width:Math.ceil(Math.max(...points.map(p=>p.x))+pad)-x,height:Math.ceil(Math.max(...points.map(p=>p.y))+pad)-y};
};}

export function sceneRenderPadding(project){const byId=new Map(project.layers.map(l=>[l.id,l]));let maximum=0;for(const layer of project.layers){let padding=0,l=layer;const seen=new Set();while(l&&!seen.has(l.id)){seen.add(l.id);padding+=(hasEffects(l)?effectPadding(l):0)+(l.mask?.enabled?Math.ceil((l.mask.feather||0)*3):0);l=byId.get(l.parentId);}maximum=Math.max(maximum,padding);}return maximum+2;}
