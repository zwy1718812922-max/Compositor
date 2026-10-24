import {randomBytes} from 'node:crypto';
import {spawn} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import path from 'node:path';
import {access} from 'node:fs/promises';

// Run explicitly to enable automation. No installer or client settings are changed.
const root=fileURLToPath(new URL('../',import.meta.url)),electron=process.argv.includes('--electron'),name='compositor-'+randomBytes(16).toString('hex'),token=randomBytes(32).toString('hex');
const profile=process.argv.indexOf('--profile');
if(profile!==-1&&!process.argv[profile+1])throw new Error('--profile 需要绝对路径。');
const profilePath=profile===-1?null:path.resolve(process.argv[profile+1]);
const target=process.argv.indexOf('--executable');
if(target!==-1&&(!process.argv[target+1]||electron))throw new Error('--executable 需要原生宿主路径，不能与 --electron 同用。');
const executable=target!==-1?path.resolve(process.argv[target+1]):electron?path.join(root,'node_modules/electron/dist/electron.exe'):path.join(root,'dist/lite-unpacked/Compositor 中文版.exe');await access(executable);
const env={...process.env,COMPOSITOR_AUTOMATION_PIPE:name,COMPOSITOR_AUTOMATION_TOKEN:token};delete env.ELECTRON_RUN_AS_NODE;
if(profilePath&&!electron)env.COMPOSITOR_PROFILE=profilePath;
const child=spawn(executable,electron?[root,...(profilePath?['--user-data-dir='+profilePath]:[])]:[],{env,windowsHide:true,detached:true,stdio:'ignore'});
await new Promise((resolve,reject)=>{child.once('spawn',resolve);child.once('error',reject);});child.unref();
console.log(JSON.stringify({mcpServers:{compositor:{command:process.execPath,args:[fileURLToPath(new URL('./server.mjs',import.meta.url))],env:{COMPOSITOR_AUTOMATION_PIPE:name,COMPOSITOR_AUTOMATION_TOKEN:token}}}},null,2));
