import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {StdioClientTransport} from '@modelcontextprotocol/sdk/client/stdio.js';
import {randomBytes} from 'node:crypto';
import {createRequire} from 'node:module';
import {fileURLToPath} from 'node:url';
import path from 'node:path';
import fs from 'node:fs/promises';
import assert from 'node:assert/strict';
import {callEditor} from './pipe-client.mjs';
const require=createRequire(import.meta.url),{launchValidationHost,root}=require('../scripts/lib/validation-host.cjs');
const folder=path.resolve(process.argv.find(v=>v.startsWith('--folder='))?.slice(9)||path.join(root,'validation/mcp-first-'+new Date().toISOString().replace(/[:.]/g,'-'))),electronHost=process.argv.includes('--electron');
const name='compositor-'+randomBytes(16).toString('hex'),token=randomBytes(32).toString('hex'),automationEnv={COMPOSITOR_AUTOMATION_PIPE:name,COMPOSITOR_AUTOMATION_TOKEN:token};
const host=await launchValidationHost({folder,electronHost,automationEnv,nativeExecutable:process.env.COMPOSITOR_NATIVE_EXECUTABLE}),client=new Client({name:'compositor-verifier',version:'1.0.0'}),transport=new StdioClientTransport({command:process.execPath,args:[fileURLToPath(new URL('./server.mjs',import.meta.url))],env:{...process.env,...automationEnv},stderr:'pipe'});let stderr='';
try{
 transport.stderr?.on('data',data=>stderr+=data.toString());await client.connect(transport);
 const catalog=await client.listTools();assert.equal(catalog.tools.length,9);const resource=await client.readResource({uri:'compositor://guide'});assert(resource.contents[0].text.includes('expectedRevision'));
 async function call(name,args,code){const response=await client.callTool({name,arguments:args});if(code){assert(response.isError,JSON.stringify(response));const value=JSON.parse(response.content[0].text);assert.equal(value.code,code);return value;}assert(!response.isError,JSON.stringify(response));return name==='get_preview'?response:JSON.parse(response.content[0].text);}
 assert.equal((await call('list_documents',{})).documents.length,0);
 const created=await call('create_document',{operationId:'new-1',width:640,height:480,name:'MCP 验收',background:'transparent'}),documentId=created.documentId;
 const png1=await call('get_preview',{documentId,maxEdge:256}),blank=png1.content[1].data;assert.equal(JSON.parse(png1.content[0].text).width,256);
 const request={documentId,expectedRevision:created.revision,operationId:'batch-1',operations:[{type:'create_text',properties:{name:'标题',text:'AI 操作测试',x:40,y:80,fontSize:48,color:'#ffffff'}},{type:'create_shape',kind:'rect',width:200,height:100,color:'#4080c0',properties:{name:'卡片',x:30,y:220}}]};
 let edited=await call('apply_operations',request);assert.equal(edited.createdLayerIds.length,2);assert(edited.canUndo);
 assert((await call('apply_operations',request)).replayed);assert.equal((await call('get_layers',{documentId})).total,3);
 await call('apply_operations',{...request,operationId:'stale'},'STALE_REVISION');await call('apply_operations',{...request,expectedRevision:edited.revision},'OPERATION_ID_CONFLICT');
 const after=(await call('get_preview',{documentId,maxEdge:256})).content[1].data;assert.notEqual(after,blank);
 const undo=await call('undo',{documentId,expectedRevision:edited.revision,operationId:'undo-1'});assert.equal((await call('get_layers',{documentId})).total,1);assert.equal((await call('get_preview',{documentId,maxEdge:256})).content[1].data,blank);
 edited=await call('redo',{documentId,expectedRevision:undo.revision,operationId:'redo-1'});assert.equal((await call('get_preview',{documentId,maxEdge:256})).content[1].data,after);
 const textId=edited.createdLayerIds?.[0]||(await call('get_layers',{documentId})).layers.find(l=>l.type==='text').id;
 const update={documentId,expectedRevision:edited.revision,operationId:'update-1',operations:[{type:'update_layer',layerId:textId,properties:{x:100,opacity:.6,text:'已修改'}}]};
 edited=await call('apply_operations',update);let layers=await call('get_layers',{documentId});assert.equal(layers.layers.find(l=>l.id===textId).text,'已修改');
 const noChange=await call('apply_operations',{documentId,expectedRevision:edited.revision,operationId:'no-change',operations:[{type:'update_layer',layerId:textId,properties:{x:100}}]});assert.equal(noChange.changed,false);assert.equal(noChange.revision,edited.revision);
 await call('apply_operations',{...update,operationId:'bad-batch',expectedRevision:edited.revision,operations:[{type:'update_layer',layerId:textId,properties:{x:555}},{type:'update_layer',layerId:'missing',properties:{x:55}}]},'LAYER_NOT_FOUND');assert.equal((await call('get_layers',{documentId})).layers.find(l=>l.id===textId).x,100);
 // A linked mask overflow throws after the first operation; the real history transaction must roll it back.
 const fixture=await host.page.evaluate(async()=>{const e=await import('./editor.js'),l=e.rasterLayer('linked',32,32);l.mask={...e.rasterLayer('mask',32,32),linked:true,enabled:true,defaultColor:255,density:1,feather:0,x:99999};return e.serialize({width:320,height:240,resolution:72,colorMode:'RGB',layers:[l],activeId:l.id});}),fixturePath=path.join(folder,host.label+'-rollback.ccomp');await fs.writeFile(fixturePath,JSON.stringify(fixture));await host.configure({open:fixturePath});await host.command('open');
 const second=(await call('list_documents',{})).documents.find(d=>d.documentId!==documentId);assert(second);const secondLayers=await call('get_layers',{documentId:second.documentId}),linked=secondLayers.layers[0];
 const failed=await client.callTool({name:'apply_operations',arguments:{documentId:second.documentId,expectedRevision:second.revision,operationId:'rollback',operations:[{type:'update_layer',layerId:linked.id,properties:{name:'must rollback'}},{type:'update_layer',layerId:linked.id,properties:{x:10}}]}});assert(failed.isError);const restored=await call('get_layers',{documentId:second.documentId});assert.equal(restored.layers[0].name,linked.name);assert.equal(restored.layers[0].x,0);assert.equal(restored.dirty,false);assert.equal(restored.canUndo,false);
 await call('apply_operations',{...update,expectedRevision:edited.revision,operationId:'inactive'},'DOCUMENT_NOT_ACTIVE');
 await host.page.locator('[data-command="help"]').first().evaluate(button=>button.click());await call('get_document',{documentId},'BUSY');await host.page.locator('#help-dialog').evaluate(dialog=>dialog.close());
 // Restore the first document and verify save/history through the ordinary UI path.
 await call('activate_document',{documentId});const savePath=path.join(folder,host.label+'-edited.ccomp');await host.configure({save:savePath});await host.command('saveAs');assert.equal(JSON.parse(await fs.readFile(savePath,'utf8')).layers.find(l=>l.id===textId).text,'已修改');assert.equal((await call('get_document',{documentId})).dirty,false);
 // Input focus protects unfinished manual edits; after the normal change event, the old revision is stale.
 const beforeManual=await call('get_document',{documentId});await host.page.locator('#layer-opacity').focus();await call('get_document',{documentId},'BUSY');await host.page.locator('#layer-opacity').fill('70');await host.page.locator('#layer-opacity').dispatchEvent('change');await host.page.locator('#layer-opacity').evaluate(input=>input.blur());await call('apply_operations',{...update,expectedRevision:beforeManual.revision,operationId:'after-manual'},'STALE_REVISION');
 // Unknown host methods and locked layers cannot bypass the editing contract.
 assert.equal((await callEditor({name,token},'eval',{script:'1+1'})).code,'UNSUPPORTED_OPERATION');
 assert.equal((await callEditor({name,token:'0'.repeat(64)},'list_documents',{})).code,'UNAUTHORIZED');
 const image=(await call('get_preview',{documentId,maxEdge:640})).content[1];await fs.writeFile(path.join(folder,host.label+'-preview.png'),Buffer.from(image.data,'base64'));
 assert.deepEqual(host.errors,[]);assert.equal(stderr,'');const result={host:host.label,tools:catalog.tools.map(t=>t.name),guide:true,stdio:true,namedPipe:true,preview:true,oneUndoBatch:true,redo:true,idempotency:true,staleGuard:true,atomicValidation:true,rollback:true,inactiveGuard:true,busyGuard:true,inputGuard:true,manualRevisionGuard:true,noChangeNoHistory:true,uiSave:true,unauthorizedRejected:true,unknownMethodRejected:true,errors:host.errors};await fs.writeFile(path.join(folder,host.label+'-result.json'),JSON.stringify(result,null,2));console.log(JSON.stringify({folder,...result}));
}catch(error){await fs.writeFile(path.join(folder,host.label+'-failure.json'),JSON.stringify({message:error.message,stack:error.stack,errors:host.errors,stderr},null,2));throw error;}
finally{await client.close().catch(()=>{});await host.close();}
