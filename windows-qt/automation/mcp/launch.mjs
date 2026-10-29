import {randomBytes} from 'node:crypto';
import {spawn} from 'node:child_process';
import {access} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import path from 'node:path';
import {callEditor} from './pipe-client.mjs';

const options=new Map();
for(let i=2;i<process.argv.length;i+=2){
 const key=process.argv[i],value=process.argv[i+1];
 if(!['--executable','--profile'].includes(key)||!value||!path.isAbsolute(value)||options.has(key))throw new Error('Use --executable and --profile with unique absolute paths.');
 options.set(key,value);
}
const executable=options.get('--executable')??fileURLToPath(new URL('../../PrismPhotoStudio.exe',import.meta.url));
await access(executable);
const connection={name:'compositor-'+randomBytes(16).toString('hex'),token:randomBytes(32).toString('hex')};
const env={...process.env,COMPOSITOR_AUTOMATION_PIPE:connection.name,COMPOSITOR_AUTOMATION_TOKEN:connection.token};
const args=options.has('--profile')?['--profile',options.get('--profile')]:[];
const child=spawn(executable,args,{env,windowsHide:true,detached:true,stdio:'ignore'});
try{
 await new Promise((resolve,reject)=>{child.once('spawn',resolve);child.once('error',reject);});
 let ready=false;
 for(let attempt=0;attempt<50;++attempt){
  if(child.exitCode!==null)throw new Error('Native editor exited before opening its automation endpoint.');
  try{const result=await callEditor(connection,'list_documents',{});if(result.ok){ready=true;break;}}catch{}
  await new Promise(resolve=>setTimeout(resolve,100));
 }
 if(!ready)throw new Error('Native editor automation endpoint did not become ready.');
 child.unref();
 console.log(JSON.stringify({mcpServers:{compositor:{command:process.execPath,args:[fileURLToPath(new URL('./server.mjs',import.meta.url))],env:{COMPOSITOR_AUTOMATION_PIPE:connection.name,COMPOSITOR_AUTOMATION_TOKEN:connection.token}}}},null,2));
}catch(error){child.kill();throw error;}
