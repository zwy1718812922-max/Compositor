const {test}=require('node:test'),assert=require('node:assert/strict');
const {createRenderBounds,sceneRenderPadding}=require('../src/render-bounds.mjs'),{shapeSettings}=require('../src/shape-model.mjs'),{createRenderPlan}=require('../src/render-plan.mjs');
const bounds=createRenderBounds({bounds:l=>l.shape||l.size||{width:1,height:1},transformPoint:(l,p)=>({x:l.x+p.x*(l.scale||1),y:l.y+p.y*(l.scale||1)}),hasFilters:l=>!!l.filters?.length});
test('miter stroke expansion is included before transformation and rounding',()=>{
 const l={type:'shape',x:10,y:20,scale:1,shape:{...shapeSettings('rect',100,50),stroke:'#fff',strokeWidth:10,strokeAlign:'outside',lineJoin:'miter'}};assert.deepEqual(bounds(l),{x:-94,y:-84,width:308,height:258});
});
test('filtered bounds ignore stale alpha bounds and include scaled filter expansion',()=>{
 const l={type:'raster',x:10,y:20,scale:2,size:{width:80,height:60},_bounds:{x:20,y:20,width:10,height:10},filters:[{kind:'motion',enabled:true,strength:1,values:{radius:5}}]};assert.deepEqual(bounds(l),{x:-4,y:6,width:188,height:148});
});
test('pass-through adjustments cover the whole document and export halo includes ancestors',()=>{
 const group={id:'group',type:'group',x:0,y:0,visible:true,opacity:1,blend:'pass-through'},adjust={id:'adjust',type:'adjustment',parentId:'group',visible:true,opacity:1},p={width:900,height:700,layers:[adjust,group]};p._renderPlan=createRenderPlan(p);assert.deepEqual(bounds(group,p),{x:0,y:0,width:900,height:700});
 group.styles={dropShadow:{enabled:true,size:3,distance:8}};adjust.mask={enabled:true,feather:2};assert.equal(sceneRenderPadding(p),27);
});
