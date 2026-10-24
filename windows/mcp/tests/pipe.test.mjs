import {test} from 'node:test';
import assert from 'node:assert/strict';
import {createRequire} from 'node:module';
import {randomBytes} from 'node:crypto';
import {callEditor,connectionFromEnv} from '../pipe-client.mjs';
const require=createRequire(import.meta.url),{createAutomationPipe}=require('../../automation-pipe.cjs');
test('automation stays off by default and refuses malformed startup credentials',()=>{
 assert.equal(createAutomationPipe(()=>{},{}),null);assert.throws(()=>connectionFromEnv({}),/启动器/);assert.throws(()=>createAutomationPipe(()=>{},{COMPOSITOR_AUTOMATION_PIPE:'remote/path',COMPOSITOR_AUTOMATION_TOKEN:'a'.repeat(64)}),/配置无效/);
});
test('bounded pipe requests authenticate before reaching renderer and correlate replies',async()=>{
 const name='compositor-'+randomBytes(12).toString('hex'),token=randomBytes(32).toString('hex');let calls=0;
 const pipe=createAutomationPipe(request=>{calls++;setTimeout(()=>pipe.reply({id:request.id,ok:true,value:{method:request.method}}),5);},{COMPOSITOR_AUTOMATION_PIPE:name,COMPOSITOR_AUTOMATION_TOKEN:token});
 try{
  const replies=await Promise.all(['get_layers','get_document'].map(method=>callEditor({name,token},method,{})));assert.deepEqual(replies.map(r=>r.value.method),['get_layers','get_document']);
  assert.equal((await callEditor({name,token:'b'.repeat(64)},'get_document',{})).code,'UNAUTHORIZED');assert.equal(calls,2);
  await assert.rejects(callEditor({name,token},'get_document',{large:'x'.repeat(128*1024)}),/128 KiB/);assert.equal(calls,2);
 }finally{pipe.close();}
});
