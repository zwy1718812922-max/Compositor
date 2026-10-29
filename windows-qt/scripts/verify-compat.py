"""Cross-check the C++ container with the unchanged Node/pngjs baseline."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
RUN = ROOT / 'validation' / ('compat-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
RUN.mkdir(parents=True)
BASELINE = Path(r'E:\Compositor\windows')
NATIVE = ROOT / 'build/Release/Release/PrismPhotoStudio.exe'
ENV = os.environ.copy()
ENV['PATH'] = str(ROOT / '.tools/bin') + os.pathsep + ENV['PATH']
ENV['QT_QPA_PLATFORM'] = 'offscreen'


def run(args, name):
    result = subprocess.run([str(a) for a in args], env=ENV, capture_output=True,
                            creationflags=subprocess.CREATE_NO_WINDOW)
    (RUN / (name + '.stdout.log')).write_bytes(result.stdout)
    (RUN / (name + '.stderr.log')).write_bytes(result.stderr)
    if result.returncode:
        raise RuntimeError(f'{name} exit {result.returncode}: {result.stderr.decode("utf-8", "replace")[:1000]}')


generate = r"""
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const baseline=process.argv[2],out=process.argv[3];
const {PNG}=require(path.join(baseline,'node_modules/pngjs'));
const {validateProject}=require(path.join(baseline,'project.cjs'));
const pixels=Buffer.alloc(9*7*4);for(let i=0;i<pixels.length;i++)pixels[i]=(i*31+7)%256;
const encoded=PNG.sync.write({width:9,height:7,data:pixels});
const layer={id:'raster-1',name:'非纯色半透明像素',type:'raster',x:2,y:3,scale:1,rotation:0,opacity:1,blend:'source-over',visible:true,locked:false,data:'data:image/png;base64,'+encoded.toString('base64')};
const text={id:'text-1',name:'中文文字',type:'text',text:'原生迁移兼容测试',font:'Microsoft YaHei',fontSize:32,color:'#abcdef',bold:false,x:10,y:20,scale:1,rotation:0,opacity:1,blend:'source-over',visible:true,locked:false};
for(let version=1;version<=15;version++){
 const p={format:'com.compositor.windows',version,width:128,height:96,activeId:'raster-1',layers:[structuredClone(layer),structuredClone(text)]};
 if(version>=2)Object.assign(p,{resolution:300,colorSpace:'sRGB'});
 if(version>=6)p.colorMode='RGB';
 if(version>=3)p.layers[0].mask={x:0,y:0,scale:1,rotation:0,defaultColor:255,density:.7,feather:0,enabled:true,linked:true,data:layer.data};
 if(version>=4)Object.assign(p.layers[1],{textMode:'paragraph',boxWidth:120,boxHeight:80,align:'center',lineHeight:1.4,letterSpacing:2,fillOpacity:.8});
 if(version>=5)Object.assign(p.layers[0],{scaleY:1.2,skew:.1});
 if(version>=7)Object.assign(p.layers[0],{flipX:true,flipY:false});
 validateProject(p);fs.writeFileSync(path.join(out,'v'+version+'.ccomp'),JSON.stringify(p));
}
fs.writeFileSync(path.join(out,'expected-pixels.sha256'),crypto.createHash('sha256').update(pixels).digest('hex'));
"""
check = r"""
(async()=>{
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const baseline=process.argv[2],out=process.argv[3];
const {PNG}=require(path.join(baseline,'node_modules/pngjs'));
const {validateProject}=require(path.join(baseline,'project.cjs'));
const {readContainer}=require(path.join(baseline,'project-container.cjs'));
const expected=fs.readFileSync(path.join(out,'expected-pixels.sha256'),'utf8'),cases=[];
for(let version=1;version<=15;version++){
 const old=JSON.parse(fs.readFileSync(path.join(out,'v'+version+'.ccomp')));
 const container=await readContainer(path.join(out,'v'+version+'.ccompx'));
 try{
  await container.verifyAll();validateProject(container.project);
  const source=await container.stream(container.project.layers[0].asset.id);const chunks=[];for await(const part of source)chunks.push(part);
  const decoded=PNG.sync.read(Buffer.concat(chunks));assert.equal(crypto.createHash('sha256').update(decoded.data).digest('hex'),expected);
  for(let n=0;n<old.layers.length;n++)for(const [key,value] of Object.entries(old.layers[n])){
   if(key==='data'||key==='mask')continue;assert.deepEqual(container.project.layers[n][key],value,'layer parameter '+key);
  }
  const legacy=JSON.parse(fs.readFileSync(path.join(out,'v'+version+'-back.ccomp')));validateProject(legacy);
  const pixels=PNG.sync.read(Buffer.from(legacy.layers[0].data.slice(22),'base64')).data;assert.equal(crypto.createHash('sha256').update(pixels).digest('hex'),expected);
  if(old.layers[0].mask){const original=PNG.sync.read(Buffer.from(old.layers[0].mask.data.slice(22),'base64')).data;const restored=PNG.sync.read(Buffer.from(legacy.layers[0].mask.data.slice(22),'base64')).data;assert.deepEqual(restored,original);}
  cases.push({version,result:'passed',pixelSha256:expected});
 }finally{await container.close();}
}
fs.writeFileSync(path.join(out,'independent-results.json'),JSON.stringify(cases,null,2));
})().catch(e=>{console.error(e);process.exitCode=1});
"""
(RUN / 'generate.cjs').write_text(generate, encoding='utf-8')
(RUN / 'check.cjs').write_text(check, encoding='utf-8')
run(['node', RUN / 'generate.cjs', BASELINE, RUN], 'generate')
before = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in RUN.glob('v*.ccomp')}
for version in range(1, 16):
    run([NATIVE, '--roundtrip', RUN / f'v{version}.ccomp', '--output', RUN / f'v{version}.ccompx'], f'load-v{version}')
    run([NATIVE, '--roundtrip', RUN / f'v{version}.ccompx', '--output', RUN / f'v{version}-back.ccomp', '--legacy'], f'export-v{version}')
run(['node', RUN / 'check.cjs', BASELINE, RUN], 'independent')
for name, expected in before.items():
    assert hashlib.sha256((RUN / name).read_bytes()).hexdigest() == expected
(RUN / 'summary.json').write_text(json.dumps({'result': 'passed', 'versions': 15, 'native_processes': 30,
    'independent_decoder': 'unchanged baseline Node container + pngjs', 'original_files_unchanged': True,
    'scope': 'Nonuniform RGBA, text properties, masks, affine properties; not all feature schema or rendering parity.'}, indent=2), encoding='utf-8')
print(str(RUN))
