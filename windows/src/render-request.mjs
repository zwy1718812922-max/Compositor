import {renderColorPolicy} from './render-color-policy.mjs';
// Shared geometry contract for main-thread, Worker and export tile rendering.
const MAX_PREVIEW_PIXELS=2*1024*1024;
export function nativePreviewView(project,view={}){
 // Interactive and background composites use the same pixel grid at every document size.
 return {...view,matchDisplay:true};
}
export function previewSize(region,matchDisplay=true){
 const measure=matchDisplay?value=>Math.ceil(value-1e-8):Math.round;
 return{width:Math.max(1,measure(region.width*region.scale)),height:Math.max(1,measure(region.height*region.scale))};
}
export function previewRegion(project,view={}){
 if(view.source)return {x:0,y:0,width:project.width,height:project.height,scale:1};
 if(view.matchDisplay&&view.scale&&view.width&&view.height&&view.pan){
  const z=view.scale,x=Math.max(0,-view.pan.x/z),y=Math.max(0,-view.pan.y/z);
  const right=Math.min(project.width,(view.width-view.pan.x)/z),bottom=Math.min(project.height,(view.height-view.pan.y)/z);
  return{x,y,width:Math.max(1,right-x),height:Math.max(1,bottom-y),scale:z*(view.pixelRatio||1)};
 }
 const large=project.width*project.height>MAX_PREVIEW_PIXELS;
 let scale=large?Math.min(1,view.scale*(view.pixelRatio||1)||1):1;
 let x=0,y=0,width=project.width,height=project.height;
 if(large&&width*height*scale*scale>MAX_PREVIEW_PIXELS&&view.width&&view.height&&view.pan){
  const padding=96/Math.max(.05,view.scale),right=Math.min(project.width,(view.width-view.pan.x)/view.scale+padding),bottom=Math.min(project.height,(view.height-view.pan.y)/view.scale+padding);
  x=Math.min(project.width-1,Math.max(0,Math.floor(-view.pan.x/view.scale-padding)));y=Math.min(project.height-1,Math.max(0,Math.floor(-view.pan.y/view.scale-padding)));
  width=Math.max(1,Math.ceil(right)-x);height=Math.max(1,Math.ceil(bottom)-y);
 }
 scale=Math.min(scale,Math.sqrt(MAX_PREVIEW_PIXELS/(width*height)));
 // Returning to the same zoom should reuse FX surfaces despite floating-point drift.
 scale=Math.max(.000001,Math.floor(scale*1000000+1e-8)/1000000);
 return{x,y,width,height,scale};
}

export function createRenderRequest(project,view={},context={}){
 const region=Object.freeze(previewRegion(project,view)),rasterSize=Object.freeze(previewSize(region,view.matchDisplay)),clip=view.clip?Object.freeze({...view.clip}):null;
 return Object.freeze({version:1,documentId:context.documentId??view.documentId??null,revision:view.revision??0,requestId:context.requestId??null,cancelToken:context.cancelToken??null,
  target:view.target||view.kind||'viewport',quality:view.quality||(view.source?'exact':'preview'),coordinateSpace:'document',pixelRatio:view.pixelRatio||1,region,rasterSize,
  surfaceSize:Object.freeze(view.patch&&clip?{width:clip.width,height:clip.height}:{...rasterSize}),clip,
  colorPolicy:renderColorPolicy(project,{proof:context.proof??view.proof??true}),requestedBackend:view.backend||project._backend||'auto'});
}
