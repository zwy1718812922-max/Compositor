const {test}=require('node:test'),assert=require('node:assert/strict');
const {createRenderPlan,compositionMode}=require('../src/render-plan.mjs');
const layer=(id,type='raster',extra={})=>({id,type,visible:true,opacity:1,blend:'source-over',...extra});
test('render plan preserves sibling order, group children and clipping adjustment semantics',()=>{
 const bg=layer('background'),group=layer('group','group',{blend:'pass-through'}),image=layer('image','raster',{parentId:'group'}),clip=layer('clip','raster',{parentId:'group',clipping:true}),adjust=layer('adjust','adjustment',{parentId:'group',clipping:true}),top=layer('top');
 const p={layers:[bg,image,clip,adjust,group,top]},plan=createRenderPlan(p);assert.deepEqual(plan.children(null).map(l=>l.id),['background','group','top']);assert.deepEqual(plan.siblings('group').map(u=>[u.layer.id,u.clipped.map(l=>l.id)]),[['image',['clip','adjust']]]);assert.deepEqual(plan.descendants('group').map(l=>l.id),['image','clip','adjust']);assert.equal(plan.siblings()[1].mode,'passthrough');assert.equal(plan.siblings('group')[0].mode,'surface');
});
test('orphan clipping is skipped and an adjustment does not consume the next clipping layer',()=>{
 const plan=createRenderPlan({layers:[layer('orphan','raster',{clipping:true}),layer('adjust','adjustment'),layer('clip','raster',{clipping:true}),layer('last')]});assert.deepEqual(plan.siblings().map(u=>[u.layer.id,u.clipped.length]),[['adjust',0],['last',0]]);
});
test('composition modes retain masks, backdrop opacity, isolation, artboards and fill opacity',()=>{
 const group=layer('group','group',{blend:'pass-through'});assert.equal(compositionMode(group),'passthrough');assert.equal(compositionMode({...group,artboard:{}}),'artboard');assert.equal(compositionMode({...group,opacity:.5}),'backdrop');assert.equal(compositionMode({...group,mask:{enabled:true}}),'backdrop');assert.equal(compositionMode({...group,blend:'multiply'}),'surface');assert.equal(compositionMode(layer('image','raster',{fillOpacity:.5})),'surface');
});
test('dirty propagation includes the clipping base and every enclosing group',()=>{
 const group=layer('group','group',{blend:'multiply'}),base=layer('base','raster',{parentId:'group'}),clip=layer('clip','raster',{parentId:'group',clipping:true}),other=layer('other'),plan=createRenderPlan({layers:[base,clip,group,other]}),affected=plan.affectedLayers(['clip']);assert.deepEqual(affected.layers.map(l=>l.id),['base','clip','group']);assert.equal(affected.fullFrame,false);
});
test('backdrop adjustments conservatively invalidate the whole output only when affected',()=>{
 const p={layers:[layer('below'),layer('adjust','adjustment'),layer('above')]},plan=createRenderPlan(p);assert(plan.affectedLayers(['below']).fullFrame);assert(plan.affectedLayers(['adjust']).fullFrame);assert.equal(plan.affectedLayers(['above']).fullFrame,false);p.layers[1].visible=false;assert.equal(plan.affectedLayers(['below']).fullFrame,false);
});
