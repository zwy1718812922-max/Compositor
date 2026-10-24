const auxiliaryPanels=['properties','mask'],groupPanels=[...auxiliaryPanels,'swatches','brush'];
const contains=(point,rect)=>rect&&point.x>=rect.x&&point.x<=rect.x+rect.width&&point.y>=rect.y&&point.y<=rect.y+rect.height;

export function panelDropTarget({point,names,ctrlKey,rail,auxiliary,sidebar,slots=[],floatingTargets=[]}){
 if(ctrlKey)return null;
 if(names.every(name=>groupPanels.includes(name)))for(const target of floatingTargets)if(contains(point,target.rect))return{kind:'tabs',target:target.id,rect:target.rect,label:'合并为浮动标签'};
 if(names.every(name=>auxiliaryPanels.includes(name))&&(contains(point,auxiliary)||contains(point,{x:rail.x-36,y:rail.y,width:rail.width+48,height:rail.height})))return{kind:'rail',label:'停靠到属性 / 蒙版栏'};
 if(!names.every(name=>['swatches','brush'].includes(name)))return null;
 const other=slots.find(slot=>!names.includes(slot.name)&&!slot.floating);
 if(names.length===1&&other){
  if(contains(point,other.header))return{kind:'sidebarTabs',name:names[0],active:names[0],rect:other.rect,label:'色板 / 画笔合并为标签'};
  if(contains(point,{x:other.rect.x,y:other.rect.y+other.rect.height-10,width:other.rect.width,height:10}))return{kind:'sidebarOrder',name:names[0],order:[other.name,names[0]],rect:{x:other.rect.x,y:other.rect.y+other.rect.height-3,width:other.rect.width,height:6},label:'放在'+(other.name==='brush'?'画笔':'色板')+'下方'};
  if(contains(point,{x:other.rect.x,y:other.rect.y-8,width:other.rect.width,height:8}))return{kind:'sidebarOrder',name:names[0],order:[names[0],other.name],rect:{x:other.rect.x,y:other.rect.y-3,width:other.rect.width,height:6},label:'放在'+(other.name==='brush'?'画笔':'色板')+'上方'};
 }
 if(contains(point,{x:rail.x-20,y:sidebar.y,width:sidebar.x+sidebar.width-rail.x+20,height:sidebar.height})){
  if(names.length===2)return{kind:'sidebarTabs',active:names[0],rect:slots.find(slot=>slot.name==='swatches').rect,label:'色板 / 画笔整组停靠'};
  const slot=slots.find(slot=>slot.name===names[0]);return{kind:'home',name:names[0],rect:slot.rect,label:'返回'+(names[0]==='brush'?'画笔':'色板')+'位置'};
 }
 return null;
}

// Keep the requested rectangle separate from the rectangle fitted to this viewport.
export function fitPanelRect(rect,viewport){
 const width=Math.max(1,Math.min(rect.width,Math.max(1,viewport.width-20))),height=Math.max(1,Math.min(rect.height,Math.max(1,viewport.height-55)));
 return{x:Math.max(0,Math.min(rect.x,viewport.width-width)),y:Math.max(42,Math.min(rect.y,Math.max(42,viewport.height-height))),width,height};
}
