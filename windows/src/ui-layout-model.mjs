export const inspectorPanels=['swatches','properties','mask'];
const panelNames=[...inspectorPanels,'brush','layers','canvas'];
const object=v=>v&&typeof v==='object'&&!Array.isArray(v);
function dimension(v){if(v===undefined||v==='')return '';const n=typeof v==='string'&&/^\d+(\.\d+)?px$/.test(v)?parseFloat(v):v;if(!Number.isFinite(n)||n<0||n>10000)throw new Error('工作区尺寸无效。');return n? n+'px':'';}
export function normalizeLayout(value){
 if(!object(value))throw new Error('工作区布局无效。');
 const layout={width:dimension(value.width),inspector:dimension(value.inspector),brush:dimension(value.brush),auxiliaryWidth:dimension(value.auxiliaryWidth),active:inspectorPanels.includes(value.active)?value.active:'swatches',collapsed:!!value.collapsed,floating:{},details:{},floatingGroups:[]};
 if(value.sidebarOrder!==undefined&&(!Array.isArray(value.sidebarOrder)||value.sidebarOrder.length!==2||!['swatches','brush'].every(name=>value.sidebarOrder.includes(name))))throw new Error('侧栏面板顺序无效。');
 if(value.sidebarGroup!==undefined&&typeof value.sidebarGroup!=='boolean')throw new Error('侧栏面板分组无效。');
 layout.sidebarOrder=value.sidebarOrder?.slice()||['swatches','brush'];layout.sidebarGroup=!!value.sidebarGroup;layout.sidebarActive=['swatches','brush'].includes(value.sidebarActive)?value.sidebarActive:'swatches';
 if(value.floating!==undefined&&!object(value.floating))throw new Error('浮动面板布局无效。');
 for(const [name,position] of Object.entries(value.floating||{})){if(!panelNames.includes(name)||!object(position)||!['x','y','width','height'].every(k=>Number.isFinite(position[k])&&Math.abs(position[k])<=100000)||position.width<1||position.height<1)throw new Error('浮动面板位置无效。');layout.floating[name]={x:position.x,y:position.y,width:Math.min(10000,position.width),height:Math.min(10000,position.height)};}
 if(value.details!==undefined&&!object(value.details))throw new Error('面板展开状态无效。');
 for(const [name,states] of Object.entries(value.details||{})){if(!panelNames.includes(name)||!Array.isArray(states)||states.length>100||states.some(v=>typeof v!=='boolean'))throw new Error('面板展开状态无效。');layout.details[name]=states.slice();}
 if(value.floatingGroups!==undefined&&!Array.isArray(value.floatingGroups))throw new Error('浮动面板分组无效。');
 const grouped=new Set();for(const group of value.floatingGroups||[]){if(!object(group)||!Array.isArray(group.panels)||group.panels.length<2||group.panels.length>4||!group.panels.includes(group.active))throw new Error('浮动面板分组无效。');for(const name of group.panels){if(!['properties','mask','swatches','brush'].includes(name)||!layout.floating[name]||grouped.has(name))throw new Error('浮动面板分组重复或无效。');grouped.add(name);}layout.floatingGroups.push({panels:group.panels.slice(),active:group.active});}
 return layout;
}
export function workspaceName(value){if(typeof value!=='string'||!value.trim()||value.trim().length>64)throw new Error('工作区名称须为 1–64 个字符。');return value.trim();}
export function readWorkspaces(text){
 if(typeof text!=='string'||text.length>1024*1024)throw new Error('工作区文件不能超过 1 MB。');const data=JSON.parse(text);
 if(!object(data)||data.format!=='compositor-ui-workspaces'||data.version!==1||!Array.isArray(data.workspaces)||!data.workspaces.length||data.workspaces.length>100)throw new Error('请选择有效的工作区 JSON 文件。');
 const names=new Set();return data.workspaces.map(item=>{if(!object(item))throw new Error('工作区数据无效。');const name=workspaceName(item.name);if(names.has(name))throw new Error('文件内存在重复的工作区名称。');names.add(name);return{name,layout:normalizeLayout(item.layout)};});
}
export const writeWorkspaces=workspaces=>JSON.stringify({format:'compositor-ui-workspaces',version:1,workspaces},null,2);
export function layoutSignature(value){
 const sort=v=>Array.isArray(v)?v.map(sort):object(v)?Object.fromEntries(Object.keys(v).sort().map(k=>[k,sort(v[k])])):v;
 return JSON.stringify(sort(normalizeLayout(value)));
}
