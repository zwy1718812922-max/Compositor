import ctypes
from ctypes import wintypes
import datetime
import json
import os
from pathlib import Path
import subprocess
import time

ROOT=Path(__file__).resolve().parents[1]
RUN=ROOT/'validation'/('capacity-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
RUN.mkdir(parents=True)
env=os.environ.copy();env['PATH']=str(ROOT/'.tools/bin')+os.pathsep+env['PATH']

class Counters(ctypes.Structure):
 _fields_=[('cb',wintypes.DWORD),('PageFaultCount',wintypes.DWORD)]+[(name,ctypes.c_size_t) for name in ['PeakWorkingSetSize','WorkingSetSize','QuotaPeakPagedPoolUsage','QuotaPagedPoolUsage','QuotaPeakNonPagedPoolUsage','QuotaNonPagedPoolUsage','PagefileUsage','PeakPagefileUsage']]

with (RUN/'native.stdout.log').open('wb') as out,(RUN/'native.stderr.log').open('wb') as err:
 process=subprocess.Popen([str(ROOT/'build/Release/Release/capacity_fixture.exe'),str(RUN/'data')],env=env,stdout=out,stderr=err,creationflags=subprocess.CREATE_NO_WINDOW)
 peak=0;start=time.monotonic()
 try:
  while process.poll() is None:
   counters=Counters();counters.cb=ctypes.sizeof(counters)
   if ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(process._handle)),ctypes.byref(counters),counters.cb):peak=max(peak,counters.PeakWorkingSetSize)
   if time.monotonic()-start>600:raise RuntimeError('Capacity run exceeded 600 seconds')
   time.sleep(.2)
 finally:
  if process.poll() is None:process.terminate();process.wait(timeout=10)
 if process.returncode:raise RuntimeError((RUN/'native.stderr.log').read_text(encoding='utf-8',errors='replace'))

check=r"""
(async()=>{
 const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
 const base='E:/Compositor/windows',out=process.argv[2],expected=JSON.parse(fs.readFileSync(path.join(out,'results.json'))).sourceRgbaSha256;
 const {PNG}=require(path.join(base,'node_modules/pngjs'));const {readContainer}=require(path.join(base,'project-container.cjs'));
 const container=await readContainer(path.join(out,'96mp.ccompx'));try{await container.verifyAll();assert.equal(container.project.width,12000);assert.equal(container.project.height,8000);}finally{await container.close();}
 // Independent streaming pngjs decoder, with no C++ codec or pixel implementation.
 await new Promise((resolve,reject)=>{fs.createReadStream(path.join(out,'96mp-export.png')).pipe(new PNG()).on('parsed',function(){try{assert.equal(this.width,12000);assert.equal(this.height,8000);const actual=crypto.createHash('sha256').update(this.data).digest('hex');assert.equal(actual,expected);fs.writeFileSync(path.join(out,'independent.json'),JSON.stringify({result:'passed',decoder:'unchanged baseline pngjs',rgbaSha256:actual,pixels:96000000}));resolve();}catch(error){reject(error);}}).on('error',reject);});
})().catch(e=>{console.error(e);process.exitCode=1});
"""
(RUN/'independent.cjs').write_text(check,encoding='utf-8')
result=subprocess.run(['node','--max-old-space-size=4096',str(RUN/'independent.cjs'),str(RUN/'data')],capture_output=True,creationflags=subprocess.CREATE_NO_WINDOW,timeout=180)
(RUN/'independent.stdout.log').write_bytes(result.stdout);(RUN/'independent.stderr.log').write_bytes(result.stderr)
if result.returncode:raise RuntimeError(result.stderr.decode('utf-8','replace')[-2400:])
report=json.loads((RUN/'data/results.json').read_text(encoding='utf-8'));report['nativePeakWorkingSetBytes']=peak;report['independentExportDecoder']='pngjs';report['runWallSeconds']=time.monotonic()-start
(RUN/'summary.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print(json.dumps({'evidence':str(RUN),'result':'passed','nativePeakWorkingSetBytes':peak,'saveMs':report['saveMs'],'loadMs':report['loadAndHashMs'],'exportMs':report['exportMs']}),flush=True)
