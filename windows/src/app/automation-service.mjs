// Automation shares document ownership and history with interactive commands.
export const AUTOMATION_VERSION=1;
export const automationMethods=Object.freeze(['list_documents','get_document','get_layers','get_preview','activate_document','create_document','apply_operations','undo','redo']);
const writes=new Set(['create_document','apply_operations','undo','redo']);
export function automationError(code,message){return Object.assign(new Error(message),{code});}
const fail=(code,message)=>{throw automationError(code,message);};
const object=value=>value&&typeof value==='object'&&!Array.isArray(value)&&Object.getPrototypeOf(value)===Object.prototype;
function keys(value,allowed){if(!object(value)||Object.keys(value).some(key=>!allowed.includes(key)))fail('INVALID_ARGUMENT','参数包含不支持的字段。');}
function string(value,max=200){if(typeof value!=='string'||!value.length||value.length>max)fail('INVALID_ARGUMENT','字符串为空或超过长度限制。');return value;}
function number(value,min,max,integer=false){if(!Number.isFinite(value)||value<min||value>max||integer&&!Number.isInteger(value))fail('INVALID_ARGUMENT','数值超出范围。');return value;}
function color(value){if(typeof value!=='string'||!/^#[a-f\d]{6}$/i.test(value))fail('INVALID_ARGUMENT','颜色必须为 #RRGGBB。');return value;}
const common=['name','x','y','scale','scaleY','rotation','opacity','visible'];
const text=['text','font','fontSize','color','bold','italic','underline','align','lineHeight','letterSpacing'];
function properties(value,{textOnly=false,create=false}={}){
 keys(value,textOnly?[...common,...text]:common);
 if(!Object.keys(value).length&&!create)fail('INVALID_ARGUMENT','至少提供一个属性。');
 for(const [key,v] of Object.entries(value)){
  if(['name','font'].includes(key))string(v,200);
  else if(key==='text'){if(typeof v!=='string'||v.length>8000)fail('INVALID_ARGUMENT','文字长度最多 8000。');}
  else if(key==='color')color(v);
  else if(['visible','bold','italic','underline'].includes(key)){if(typeof v!=='boolean')fail('INVALID_ARGUMENT','属性必须为布尔值。');}
  else if(key==='align'){if(!['left','center','right'].includes(v))fail('INVALID_ARGUMENT','文字对齐无效。');}
  else{const ranges={x:[-100000,100000],y:[-100000,100000],scale:[.01,100],scaleY:[.01,100],rotation:[-36000,36000],opacity:[0,1],fontSize:[1,1000],lineHeight:[.5,5],letterSpacing:[-100,1000]};number(v,...ranges[key]);}
 }
 return {...value};
}
export function planAutomationOperations(operations,project,{isLocked}){
 if(!Array.isArray(operations)||!operations.length||operations.length>50)fail('INVALID_ARGUMENT','每批需要 1–50 个操作。');
 return operations.map(op=>{
  if(!object(op))fail('INVALID_ARGUMENT','操作必须为对象。');
  if(op.type==='update_layer'){
   keys(op,['type','layerId','properties']);string(op.layerId);
   const layer=project.layers.find(l=>l.id===op.layerId);if(!layer)fail('LAYER_NOT_FOUND','图层不存在。');
   if(isLocked(project,layer))fail('LAYER_LOCKED','请先由用户解锁图层。');
   const values=properties(op.properties,{textOnly:layer.type==='text'});
   if((layer.type==='group'||layer.type==='adjustment'||layer.artboard)&&['x','y','scale','scaleY','rotation'].some(key=>Object.hasOwn(values,key)))fail('UNSUPPORTED_OPERATION','首版不支持组、画板或调整层的几何变换。');
   return {type:op.type,layerId:layer.id,properties:values};
  }
  if(op.type==='create_text'){
   keys(op,['type','properties']);const values=properties(op.properties,{textOnly:true,create:true});string(values.text,8000);return {type:op.type,properties:values};
  }
  if(op.type==='create_shape'){
   keys(op,['type','kind','width','height','color','properties']);if(!['rect','ellipse','triangle','polygon','line'].includes(op.kind))fail('INVALID_ARGUMENT','形状类型无效。');
   number(op.width,.0001,16384);number(op.height,.0001,16384);color(op.color);
   return {...op,properties:properties(op.properties||{},{create:true})};
  }
  fail('UNSUPPORTED_OPERATION','不支持的编辑操作。');
 });
}
function stable(value){return JSON.stringify(value,(_key,v)=>object(v)?Object.fromEntries(Object.keys(v).sort().map(k=>[k,v[k]])):v);}
export function createAutomationService(adapter){
 let running=false,closed=false;const completed=new Map();
 function doc(id){string(id);const result=adapter.documents().find(d=>d.id===id);if(!result)fail('DOCUMENT_NOT_FOUND','文档不存在或已关闭。');return result;}
 function describe(d){return {documentId:d.id,name:d.name,width:d.project.width,height:d.project.height,colorMode:d.project.colorMode||'RGB',revision:d.documentState.revision,dirty:d.documentState.dirty,active:adapter.current()===d.id,layerCount:d.project.layers.length,canUndo:d.history.undoStack.length>0,canRedo:d.history.redoStack.length>0};}
 function layerInfo(l,p){const result={};for(const key of ['id','type','parentId',...common,...text])if(l[key]!==undefined)result[key]=key==='text'?l[key].slice(0,2000):l[key];if(l.text?.length>2000)result.textTruncated=true;result.locked=adapter.isLocked(l,p);if(l.shape)result.shape={kind:l.shape.kind,width:l.shape.width,height:l.shape.height,fill:l.shape.fill,stroke:l.shape.stroke};return result;}
 async function dispatch(method,args){
  if(closed)fail('HOST_CLOSED','自动化连接已关闭。');
  if(!automationMethods.includes(method))fail('UNSUPPORTED_OPERATION','工具不存在。');
  if(!object(args))fail('INVALID_ARGUMENT','参数必须为对象。');
  let signature;
  if(writes.has(method)){
   string(args.operationId,100);signature=stable({method,args});const previous=completed.get(args.operationId);
   if(previous){if(previous.signature!==signature)fail('OPERATION_ID_CONFLICT','operationId 已被其他请求使用。');return {...previous.result,replayed:true};}
  }
  if(running||adapter.busy())fail('BUSY','用户正在编辑或存在未完成事务，请稍后重新读取文档。');
  running=true;
  try{
   let result;
   if(method==='list_documents'){keys(args,[]);result={documents:adapter.documents().map(describe),activeDocumentId:adapter.current(),protocolVersion:AUTOMATION_VERSION};}
   else if(method==='create_document'){
    keys(args,['operationId','width','height','name','background']);number(args.width,1,16384,true);number(args.height,1,16384,true);string(args.name,200);if(args.background!=='transparent')color(args.background);
    await adapter.createDocument(args);result=describe(doc(adapter.current()));
   }else{
    const allowed={get_document:['documentId'],get_layers:['documentId','offset','limit'],get_preview:['documentId','maxEdge'],activate_document:['documentId'],apply_operations:['documentId','expectedRevision','operationId','operations'],undo:['documentId','expectedRevision','operationId'],redo:['documentId','expectedRevision','operationId']};keys(args,allowed[method]);
    const d=doc(args.documentId);
    if(method==='get_document')result=describe(d);
    else if(method==='get_layers'){const offset=args.offset??0,limit=args.limit??100;number(offset,0,100000,true);number(limit,1,200,true);result={...describe(d),offset,total:d.project.layers.length,layers:d.project.layers.slice(offset,offset+limit).map(l=>layerInfo(l,d.project))};}
    else if(method==='activate_document'){if(!adapter.activate(d.id))fail('BUSY','无法切换文档。');result=describe(doc(d.id));}
    else{
     if(adapter.current()!==d.id)fail('DOCUMENT_NOT_ACTIVE','请先 activate_document，避免修改隐藏文档。');
     if(method==='get_preview'){number(args.maxEdge??768,64,1024,true);result={...describe(d),...await adapter.preview(args.maxEdge??768)};}
     else{
      number(args.expectedRevision,0,Number.MAX_SAFE_INTEGER,true);if(args.expectedRevision!==d.documentState.revision)fail('STALE_REVISION','文档已改变，请重新读取后再编辑。');
      if(method==='apply_operations')result={...await adapter.apply(args.operations),...describe(doc(d.id))};
      else{const can=method==='undo'?d.history.undoStack.length:d.history.redoStack.length;if(!can)fail('NO_HISTORY','没有可撤销或重做的操作。');await adapter.travel(method==='undo');result=describe(doc(d.id));}
     }
    }
   }
   if(signature){completed.set(args.operationId,{signature,result});if(completed.size>128)completed.delete(completed.keys().next().value);}
   return result;
  }finally{running=false;}
 }
 return {async invoke(method,args){try{return {ok:true,value:await dispatch(method,args)};}catch(error){return {ok:false,code:error.code||'AUTOMATION_ERROR',error:error.message||'自动化操作失败。'};}},dispose(){closed=true;completed.clear();}};
}
