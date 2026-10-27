// Explicit test-only driver for the actual old WebView2 Release host.
const fs=require('node:fs/promises'),path=require('node:path'),crypto=require('node:crypto');
const {launchValidationHost}=require('E:/Compositor/windows/scripts/lib/validation-host.cjs');
const delay=ms=>new Promise(resolve=>setTimeout(resolve,ms));
async function run(planPath){
 const plan=JSON.parse(await fs.readFile(planPath,'utf8')),folder=path.resolve(plan.outputRoot);
 if(plan.schema!==1||await fs.stat(folder).catch(()=>null))throw Error('Use schema 1 and a new output directory');
 for(const entry of Object.values(plan.inputs||{}))if(crypto.createHash('sha256').update(await fs.readFile(entry.path)).digest('hex')!==entry.sha256)throw Error('Input SHA256 differs');
 await fs.mkdir(folder,{recursive:true});const launched=Date.now();let host,runtime;const results=[];
 async function report(passed,error,complete){await fs.writeFile(path.join(folder,'result.json'),JSON.stringify({schema:1,passed,complete,error,runtime,inputs:plan.inputs,results},null,2));}
 try{
  host=await launchValidationHost({electronHost:false,folder,nativeExecutable:plan.nativeExecutable,profilePath:path.join(folder,'profile')});
  await fs.writeFile(path.join(folder,'pid.txt'),String(host.pid));const {page}=host;page.setDefaultTimeout(180000);const cdp=await page.context().newCDPSession(page);runtime=await cdp.send('Browser.getVersion');
  await page.evaluate(()=>{window.__uiBenchmark={};});
  const frames=async()=>page.evaluate(()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve))));
  const measure=async(command,submit)=>{await page.waitForFunction(()=>document.body.getAttribute('aria-busy')==='false');return page.evaluate(async({command,submit})=>{
   const start=performance.now(),epoch=Date.now(),before=Number(document.body.dataset.commandSerial||0);
   if(submit){document.getElementById('export-format').value='png';document.getElementById('export-form').requestSubmit();}
   else window.desktop.testConfigure({command});
   await new Promise((resolve,reject)=>{const limit=start+180000;function check(){if(performance.now()>limit){reject(Error('Command timeout'));return;}if((submit||Number(document.body.dataset.commandSerial||0)>before)&&document.body.getAttribute('aria-busy')==='false'){requestAnimationFrame(()=>requestAnimationFrame(resolve));return;}setTimeout(check,5);}setTimeout(check,0);});
   return {ms:performance.now()-start,startedEpochMs:epoch,completedEpochMs:Date.now()};
  },{command,submit});};
  const camera=async()=>page.evaluate(()=>{const viewport=document.getElementById('viewport'),matrix=new DOMMatrix(getComputedStyle(document.getElementById('canvas-wrap')).transform);return {dpr:devicePixelRatio,innerWidth,innerHeight,width:viewport.clientWidth,height:viewport.clientHeight,zoom:matrix.a,panX:matrix.e,panY:matrix.f,rect:viewport.getBoundingClientRect().toJSON(),quality:document.getElementById('canvas').dataset.quality};});
  const point=async()=>{const value=await camera();return {x:value.rect.x+value.width/2,y:value.rect.y+value.height/2};};
  async function inputTrial(kind,dispatch){
   await page.evaluate(kind=>{
    window.__uiBenchmark.trial=null;
    document.addEventListener(kind,()=>{
     const start=performance.now(),epoch=Date.now();window.__uiBenchmark.trial={start,epoch};
     const finish=()=>requestAnimationFrame(()=>requestAnimationFrame(function check(){if(document.getElementById('viewport').dataset.viewUpdating==='true'||document.body.getAttribute('aria-busy')==='true'){requestAnimationFrame(check);return;}window.__uiBenchmark.trial.result={ms:performance.now()-start,startedEpochMs:epoch,completedEpochMs:Date.now()};}));
     const end=kind==='pointerdown'?'pointerup':kind==='keydown'?'keyup':null;if(end)document.addEventListener(end,finish,{once:true,capture:true});else finish();
    },{once:true,capture:true});
   },kind);
   await dispatch();await page.waitForFunction(()=>!!window.__uiBenchmark.trial?.result);return page.evaluate(()=>window.__uiBenchmark.trial.result);
  }

  for(const step of plan.steps){
   const op=step.op;let sample={ms:0},output;
   if(op==='startup'){if(plan.requireInternalStartup)await page.waitForFunction(()=>!!window.__uiBenchmarkReady);const marker=await page.evaluate(()=>window.__uiBenchmarkReady||null);if(plan.requireInternalStartup&&!marker)throw Error('Internal startup observer is missing');sample=marker?{ms:marker.readyEpochMs-launched,...marker,transportIncluded:false}:{ms:Date.now()-launched,readyEpochMs:Date.now(),transportIncluded:true};}
   else if(op==='undo'||op==='redo')sample=await measure(op);
   else if(op==='editProof'){
    if(await page.locator('body.home-visible').count()){
     await host.command('new');await page.evaluate(()=>{const unit=document.getElementById('new-unit');unit.value='px';unit.dispatchEvent(new Event('change',{bubbles:true}));for(const [id,value]of [['new-width','1280'],['new-height','800'],['new-resolution','72']]){const field=document.getElementById(id);field.value=value;field.dispatchEvent(new Event('input',{bubbles:true}));}const background=document.getElementById('new-background');background.value='transparent';background.dispatchEvent(new Event('change',{bubbles:true}));document.getElementById('new-form').requestSubmit();});await page.locator('#new-dialog').waitFor({state:'hidden'});await frames();
    }
    const before=await page.locator('#layer-list .layer-row').count();await host.command('addLayer');const after=await page.locator('#layer-list .layer-row').count();if(after!==before+1)throw Error('Startup did not accept a layer edit');await host.command('undo');if(await page.locator('#layer-list .layer-row').count()!==before)throw Error('Startup proof did not undo its edit');sample={ms:0,editAccepted:true};
   }
   else if(op==='open'){await host.configure({open:plan.inputs[step.input].path});sample=await measure('open');}
   else if(op==='import'){await host.configure({open:plan.inputs[step.input].path});sample=await measure('import');}
   else if(op==='save'||op==='export'){
    if(path.basename(step.output)!==step.output)throw Error('Use a simple output filename');output=path.join(folder,step.output);if(await fs.stat(output).catch(()=>null))throw Error('Output exists');await host.configure({save:output});if(op==='export'){await host.command('export');sample=await measure(null,true);}else sample=await measure('saveAs');const file=await fs.open(output);try{const header=Buffer.alloc(24);await file.read(header,0,24,0);if(op==='save'&&header.subarray(0,8).toString()!=='CCOMP16\n')throw Error('Output header differs');if(op==='export'&&header.subarray(0,8).toString('hex')!=='89504e470d0a1a0a')throw Error('PNG header differs');}finally{await file.close();}
   }else if(op==='viewport'){
    const trace=[];for(let retry=0;retry<20;++retry){const view=await camera();trace.push(view);if(view.width===step.width&&view.height===step.height)break;await page.evaluate(async({dx,dy})=>{await window.desktop.testConfigure({width:innerWidth+dx+2,height:innerHeight+dy+2});},{dx:step.width-view.width,dy:step.height-view.height});await frames();await delay(50);if(retry===19){await fs.writeFile(path.join(folder,'viewport-trace.json'),JSON.stringify(trace,null,2));throw Error('Viewport dimensions did not converge '+JSON.stringify(view));}}
   }else if(op==='tool'){if(step.value==='hand')await page.locator('[data-tool="hand"]').first().click();else if(step.value==='penControl')await page.evaluate(()=>{const field=document.getElementById('pen-mode');field.value='penControl';field.dispatchEvent(new Event('change',{bubbles:true}));});else throw Error('Unsupported benchmark tool');await frames();
   }else if(op==='actualSize')sample=await measure('actual');
   else if(op==='fit')sample=await measure('fit');
   else if(op==='pan'||op==='center'){
    if(op==='pan')await page.locator('[data-tool="hand"]').first().click();const button=op==='center'?'middle':'left',buttons=op==='center'?4:1;for(let attempt=0;attempt<(op==='center'?160:1);attempt++){const view=await camera(),center=await point(),required=op==='pan'?step.delta:[view.width/2-view.panX-(step.point?.[0]??960)*view.zoom,view.height/2-view.panY-(step.point?.[1]??540)*view.zoom];if(op==='center'&&Math.abs(required[0])<.005&&Math.abs(required[1])<.005)break;const delta=op==='pan'?required:required.map(v=>Math.max(-100,Math.min(100,v)));sample=await inputTrial('pointerdown',async()=>{await cdp.send('Input.dispatchMouseEvent',{type:'mousePressed',...center,button,buttons,clickCount:1});await cdp.send('Input.dispatchMouseEvent',{type:'mouseMoved',x:center.x+delta[0],y:center.y+delta[1],button:'none',buttons});await cdp.send('Input.dispatchMouseEvent',{type:'mouseReleased',x:center.x+delta[0],y:center.y+delta[1],button,buttons:0,clickCount:1});});}
   }else if(op==='zoom'){
    const center=await point();sample=await inputTrial('wheel',()=>cdp.send('Input.dispatchMouseEvent',{type:'mouseWheel',...center,deltaX:0,deltaY:-step.angle*Math.log(1.15)/Math.log(1.05),modifiers:1}));
   }else if(op==='curveSelect'){
    await page.evaluate(()=>{const field=document.getElementById('pen-mode');field.value='penControl';field.dispatchEvent(new Event('change',{bubbles:true}));});const view=await camera(),p={x:view.rect.x+view.panX+step.point[0]*view.zoom,y:view.rect.y+view.panY+step.point[1]*view.zoom};await page.mouse.click(p.x,p.y);await frames();await page.waitForFunction(()=>{const field=document.getElementById('curve-node-x');return field&&!field.disabled&&Number(field.value)===650;});
   }else if(op==='curveMove'){const before=await page.locator('#curve-node-x').inputValue();sample=await inputTrial('keydown',()=>page.keyboard.press(step.delta>0?'ArrowRight':'ArrowLeft'));const after=Number(await page.locator('#curve-node-x').inputValue());if(after!==Number(before)+step.delta)throw Error('Curve point did not move by exactly one pixel');sample.curveWorldX=after;}
   else if(op==='stylesOpen'){await host.command('layerStyles');await page.locator('.fx-kind[data-effect="dropShadow"]').click();await frames();}
   else if(op==='stylesClose'){await page.locator('#fx-cancel').click();await frames();}
   else if(op==='effectPreview')sample=await page.evaluate(async value=>{const field=document.getElementById('fx-distance');if(!field||Number(field.value)===value)throw Error('Missing or unchanged shadow distance');const start=performance.now(),epoch=Date.now();field.value=value;field.dispatchEvent(new Event('input',{bubbles:true}));await new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve)));return {ms:performance.now()-start,startedEpochMs:epoch,completedEpochMs:Date.now()};},step.value);
   else throw Error('Unknown benchmark operation '+op);
   const view=await camera();if(op==='center'&&step.point&&(Math.abs(view.zoom-1)>1e-8||Math.abs((view.width/2-view.panX)/view.zoom-step.point[0])>.01||Math.abs((view.height/2-view.panY)/view.zoom-step.point[1])>.01))throw Error('Benchmark camera did not reach requested actual-size center: '+JSON.stringify(view));results.push({op,label:step.label,warmup:!!step.warmup,...sample,viewportWidth:view.width,viewportHeight:view.height,zoom:view.zoom,centerWorldX:(view.width/2-view.panX)/view.zoom,centerWorldY:(view.height/2-view.panY)/view.zoom,quality:view.quality,output});await report(false,'',false);
  }
  if(host.errors.length)throw Error(host.errors.join('\n'));await report(true,'',true);
 }catch(error){if(host){await host.page.screenshot({path:path.join(folder,'failure.png'),timeout:3000}).catch(()=>{});const state=await host.page.evaluate(()=>({busy:document.body.getAttribute('aria-busy'),serial:document.body.dataset.commandSerial,text:document.body.innerText.slice(0,6000),dialogs:[...document.querySelectorAll('dialog[open]')].map(d=>({id:d.id,text:d.innerText.slice(0,2000)}))})).catch(e=>({error:String(e)}));await fs.writeFile(path.join(folder,'failure-state.json'),JSON.stringify(state,null,2));}await report(false,error.stack,true);throw error;}finally{if(host)await host.close();}
}
run(process.argv[2]).catch(error=>{console.error(error);process.exitCode=1;});
