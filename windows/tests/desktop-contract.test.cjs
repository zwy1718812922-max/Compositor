const {test}=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),{EventEmitter}=require('node:events');

test('host channel correlates responses, ignores duplicates and releases all requests on close',async()=>{
 const {createRequestChannel}=await import('../src/platform/request-channel.mjs'),sent=[],channel=createRequestChannel(m=>sent.push(m));
 const first=channel.invoke('project:open'),second=channel.invoke('project:save',{name:'作品'});
 assert.equal(channel.pendingCount,2);channel.receive({id:sent[1].id,result:{ok:true,value:'saved'}});
 assert.deepEqual(await second,{ok:true,value:'saved'});assert.equal(channel.receive({id:sent[1].id,result:{ok:false}}),false);
 channel.dispose();assert.equal((await first).code,'HOST_CLOSED');assert.equal(channel.pendingCount,0);assert.equal((await channel.invoke('fonts:list')).code,'HOST_CLOSED');assert.equal(sent.length,2);
});

test('host channel handles synchronous send failures and opt-in deadlines without retaining requests',async()=>{
 const {createRequestChannel}=await import('../src/platform/request-channel.mjs');
 const broken=createRequestChannel(()=>{throw new Error('transport unavailable');});assert.equal((await broken.invoke('project:open')).code,'HOST_SEND_FAILED');assert.equal(broken.pendingCount,0);
 const channel=createRequestChannel(()=>{});assert.equal((await channel.invoke('fonts:list',null,{timeoutMs:5})).code,'HOST_TIMEOUT');assert.equal(channel.pendingCount,0);assert.equal(channel.receive({id:1,result:{ok:true}}),false);channel.dispose();
});

// Exercise both shipped adapters, including the sandboxed Electron preload.
for(const host of ['electron','native'])test(host+' subscriptions unsubscribe independently and release on page close',async()=>{
 const lifecycle=new EventEmitter(),ipc=new EventEmitter(),webview=new EventEmitter();let desktop;
 const context={window:{addEventListener:(type,fn)=>lifecycle.on(type,fn)},document:{addEventListener:()=>{}},chrome:{webview:{addEventListener:(type,fn)=>webview.on(type,fn),removeEventListener:(type,fn)=>webview.off(type,fn),postMessage:()=>{}}},Set,Map,console};
 if(host==='electron'){
  context.require=name=>{assert.equal(name,'electron');return{contextBridge:{exposeInMainWorld:(name,value)=>desktop=value},ipcRenderer:ipc};};
  vm.runInNewContext(fs.readFileSync(path.join(__dirname,'../preload.cjs'),'utf8'),context);
 }else{
  const esbuild=require('esbuild'),result=await esbuild.build({entryPoints:[path.join(__dirname,'../native/bridge.js')],bundle:true,write:false,platform:'browser',format:'iife',plugins:[{name:'contract-stubs',setup(build){build.onResolve({filter:/^(buffer|\.\.\/project\.cjs|\.\.\/image-metadata\.cjs)$/},args=>({path:args.path,namespace:'stub'}));build.onLoad({filter:/.*/,namespace:'stub'},()=>({contents:'export const Buffer={};export function validateProject(){};export function setImageResolution(){};'}));}}]});
  vm.runInNewContext(result.outputFiles[0].text,context);desktop=context.window.desktop;
 }
 const emit=(type,value)=>host==='electron'?ipc.emit(type==='command'?'command':'ai:progress',{},value):webview.emit('message',{data:type==='command'?{command:value}:{aiProgress:value}});
 const calls=[],callback=value=>calls.push(value),first=desktop.onCommand(callback),second=desktop.onCommand(callback),progress=desktop.onAiProgress(callback);
 assert.equal(typeof first,'function');emit('command','save');assert.deepEqual(calls,['save','save']);first();first();emit('command','open');emit('progress',42);assert.deepEqual(calls,['save','save','open',42]);
 lifecycle.emit('pagehide');second();progress();emit('command','close');emit('progress',99);assert.equal(calls.length,4);
 if(host==='electron'){assert.equal(ipc.listenerCount('command'),0);assert.equal(ipc.listenerCount('ai:progress'),0);}else assert.equal(webview.listenerCount('message'),0);
});
