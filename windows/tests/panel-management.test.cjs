const {test}=require('node:test'),assert=require('node:assert/strict');
const model=Promise.all([import('../src/ui-layout-model.mjs'),import('../src/panel-docking-model.mjs')]);
test('old layouts default to separate panels; sidebar state round trips without image data',async()=>{
 const [{normalizeLayout,readWorkspaces,writeWorkspaces,layoutSignature}]=await model;
 const old=normalizeLayout({floating:{},details:{}});assert.deepEqual(old.sidebarOrder,['swatches','brush']);assert.equal(old.sidebarGroup,false);
 const layout={...old,sidebarOrder:['brush','swatches'],sidebarGroup:true,sidebarActive:'brush'};
 const result=readWorkspaces(writeWorkspaces([{name:'绘画',layout}]))[0].layout;assert.deepEqual(result,layout);
 assert.equal(layoutSignature(layout),layoutSignature(Object.fromEntries(Object.entries(layout).reverse())));
 for(const bad of [{sidebarOrder:['brush','brush']},{sidebarOrder:['layers','brush']},{sidebarGroup:'yes'}])assert.throws(()=>normalizeLayout(bad));
});
test('fitting a layout never mutates its requested rectangle',async()=>{
 const [, {fitPanelRect}]=await model,rect={x:900,y:600,width:700,height:500},original={...rect};
 const small=fitPanelRect(rect,{width:800,height:550});assert(small.x>=0&&small.y>=42);assert(small.x+small.width<=800);assert(small.y+small.height<=550);assert.deepEqual(rect,original);
 assert.deepEqual(fitPanelRect(rect,{width:1800,height:1200}),rect);
});
test('drop priority, sidebar grouping, order, group return, and Ctrl bypass',async()=>{
 const [, {panelDropTarget}]=await model;
 const setup={point:{x:950,y:115},names:['brush'],ctrlKey:false,rail:{x:850,y:80,width:40,height:700},sidebar:{x:890,y:80,width:300,height:700},slots:[{name:'swatches',rect:{x:890,y:80,width:300,height:210},header:{x:890,y:80,width:300,height:30}},{name:'brush',floating:true,rect:{x:890,y:294,width:300,height:180}}]};
 assert.equal(panelDropTarget(setup).kind,'home');assert.equal(panelDropTarget({...setup,point:{x:950,y:95}}).kind,'sidebarTabs');
 assert.deepEqual(panelDropTarget({...setup,point:{x:950,y:285}}).order,['swatches','brush']);
 assert.deepEqual(panelDropTarget({...setup,point:{x:950,y:75}}).order,['brush','swatches']);
 assert.equal(panelDropTarget({...setup,names:['brush','swatches']}).kind,'sidebarTabs');
 assert.equal(panelDropTarget({...setup,names:['mask','brush']}),null);
 assert.equal(panelDropTarget({...setup,ctrlKey:true}),null);
 assert.equal(panelDropTarget({...setup,names:['properties'],point:{x:865,y:115},floatingTargets:[{id:1,rect:{x:860,y:110,width:300,height:30}}]}).kind,'tabs');
});
