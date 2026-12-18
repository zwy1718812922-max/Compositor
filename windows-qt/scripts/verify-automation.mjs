import assert from 'node:assert/strict';
import {writeFile} from 'node:fs/promises';
import {pathToFileURL,fileURLToPath} from 'node:url';
import path from 'node:path';
const companion=path.resolve(process.argv[3]??fileURLToPath(new URL('../automation/mcp/',import.meta.url)));
const {Client}=await import(pathToFileURL(path.join(companion,'node_modules/@modelcontextprotocol/sdk/dist/esm/client/index.js')));
const {StdioClientTransport}=await import(pathToFileURL(path.join(companion,'node_modules/@modelcontextprotocol/sdk/dist/esm/client/stdio.js')));
const {callEditor}=await import(pathToFileURL(path.join(companion,'pipe-client.mjs')));

const output=process.argv[2];
const connection={name:process.env.COMPOSITOR_AUTOMATION_PIPE,token:process.env.COMPOSITOR_AUTOMATION_TOKEN};
const rejected=await callEditor({...connection,token:'0'.repeat(64)},'list_documents',{});
assert.equal(rejected.code,'UNAUTHORIZED');
const transport=new StdioClientTransport({command:process.execPath,args:[path.join(companion,'server.mjs')],env:{...process.env},stderr:'pipe'});
const client=new Client({name:'compositor-native-verification',version:'1.0.0'});
const calls=[];
try{
 await client.connect(transport);
 const {tools}=await client.listTools();assert.equal(tools.length,9);
 const guide=await client.readResource({uri:'compositor://guide'});assert(guide.contents[0].text.length>100);assert(guide.contents[0].text.includes('C++/Qt'));
 async function invoke(name,args){const result=await client.callTool({name,arguments:args});const text=result.content.find(c=>c.type==='text')?.text;const value=JSON.parse(text);calls.push({name,ok:!result.isError,code:value.code});return {result,value};}
 // The native home screen starts without an active document.
 let {value}=await invoke('create_document',{operationId:'create-baseline',name:'MCP baseline',width:64,height:64,background:'#ffffff'});
 const original=value.documentId;assert(original);
 ({value}=await invoke('list_documents',{}));assert.equal(value.activeDocumentId,original);
 assert(value.documents.some(doc=>doc.documentId===original));
 ({value}=await invoke('create_document',{operationId:'create-1',name:'原生 MCP 测试',width:160,height:120,background:'#204060'}));const id=value.documentId;assert.notEqual(id,original);assert.equal(value.dirty,true);
 const createRevision=value.revision;
 ({value}=await invoke('get_document',{documentId:id}));assert.equal(value.width,160);assert.equal(value.height,120);
 ({value}=await invoke('get_layers',{documentId:id}));assert.equal(value.layers.length,1);const layerId=value.layers[0].id;
 ({value}=await invoke('get_preview',{documentId:id,maxEdge:128}));assert.equal(value.mimeType,'image/png');
 const operation={documentId:id,expectedRevision:createRevision,operationId:'batch-1',operations:[{type:'update_layer',layerId,properties:{opacity:.6}},{type:'create_text',properties:{text:'中文 MCP',x:8,y:12,fontSize:20,color:'#abcdef'}},{type:'create_shape',kind:'ellipse',width:32,height:24,color:'#ff7700',properties:{x:60,y:40}}]};
 ({value}=await invoke('apply_operations',operation));assert.equal(value.layerCount,3);const editedRevision=value.revision;
 ({value}=await invoke('apply_operations',operation));assert.equal(value.replayed,true);assert.equal(value.revision,editedRevision);
 ({value}=await invoke('apply_operations',{...operation,operations:[{type:'update_layer',layerId,properties:{opacity:.4}}]}));assert.equal(value.code,'OPERATION_ID_CONFLICT');
 ({value}=await invoke('undo',{documentId:id,expectedRevision:editedRevision,operationId:'undo-1'}));assert.equal(value.layerCount,1);const undoRevision=value.revision;
 ({value}=await invoke('redo',{documentId:id,expectedRevision:undoRevision,operationId:'redo-1'}));assert.equal(value.layerCount,3);const redoRevision=value.revision;
 ({value}=await invoke('apply_operations',{...operation,operationId:'stale-1'}));assert.equal(value.code,'STALE_REVISION');
 ({value}=await invoke('apply_operations',{documentId:id,expectedRevision:redoRevision,operationId:'invalid-batch',operations:[{type:'update_layer',layerId,properties:{opacity:.3}},{type:'update_layer',layerId:'missing',properties:{name:'bad'}}]}));assert.equal(value.code,'LAYER_NOT_FOUND');
 ({value}=await invoke('get_layers',{documentId:id}));assert.equal(value.revision,redoRevision);assert.equal(value.layers[0].opacity,.6);
 ({value}=await invoke('activate_document',{documentId:original}));assert.equal(value.active,true);
 ({value}=await invoke('undo',{documentId:id,expectedRevision:redoRevision,operationId:'inactive-undo'}));assert.equal(value.code,'DOCUMENT_NOT_ACTIVE');
 await writeFile(output,JSON.stringify({result:'passed',tools:tools.map(t=>t.name),guide:true,unauthorizedRejected:true,calls},null,2));
}finally{await client.close();}
