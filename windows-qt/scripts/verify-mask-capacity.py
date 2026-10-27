"""Real styled 96MP mask lifecycle with independent complete PNG/alpha checks."""
import argparse
import ctypes
from ctypes import wintypes
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import numpy as np
from PIL import Image

Image.MAX_IMAGE_PIXELS=None
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('source',type=Path);parser.add_argument('--check-existing',type=Path);args=parser.parse_args()
source=args.source.resolve()
reused=args.check_existing.resolve() if args.check_existing else None
out=root/'validation'/(('mask-capacity-independent-' if reused else 'mask-capacity-')+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
out.mkdir()
cache=Path(os.environ['TEMP'])/'Compositor-qt-validation'/out.name
cache.mkdir(parents=True)
env=os.environ.copy();env['PATH']=str(root/'.tools/bin')+os.pathsep+env['PATH'];env.update({'TEMP':str(cache),'TMP':str(cache)})

def digest(file):
    with file.open('rb') as data:return hashlib.file_digest(data,'sha256').hexdigest()

before=digest(source)
identity=[{'path':str(file.relative_to(root)),'sha256':digest(file)} for directory in ('src','tests','scripts') for file in sorted((root/directory).rglob('*')) if file.is_file() and '__pycache__' not in file.parts]
(out/'source-manifest.json').write_text(json.dumps(identity,indent=2),encoding='utf-8')
class Counters(ctypes.Structure):
    _fields_=[('cb',wintypes.DWORD),('PageFaultCount',wintypes.DWORD)]+[(name,ctypes.c_size_t) for name in ('PeakWorkingSetSize','WorkingSetSize','QuotaPeakPagedPoolUsage','QuotaPagedPoolUsage','QuotaPeakNonPagedPoolUsage','QuotaNonPagedPoolUsage','PagefileUsage','PeakPagefileUsage')]

summary={'passed':False,'inputSha256':before,'scope':'Generated real 96MP source with editable color overlay and a full varying grayscale mask; complete alpha, premultiplied appearance, source identity and lifecycle. Capacity samples, not fair old/new performance.'}
print(out,flush=True)
try:
    data=(reused or out)/'data'
    oracle=root/'tests/fixtures/mask-density-oracles.json'
    reference=json.loads(oracle.read_text(encoding='utf-8'))
    alpha_lookup=np.asarray(next(case['alpha'] for case in reference['cases'] if case['density']==.75),dtype=np.int32)
    summary['alphaOracleSha256']=digest(oracle)
    if reused:
        assert before==json.loads((reused/'data/results.json').read_text(encoding='utf-8'))['inputFileSha256']
        summary.update({'nativeRunReused':True,'nativeEvidence':str(reused),'nativeProcess':json.loads((reused/'process.json').read_text(encoding='utf-8'))})
    else:
        binary=root/'build/Release/Release/mask_capacity_fixture.exe';args=[str(binary),str(source),str(out/'data')]
        start=time.monotonic();peak=0;after_load=0
        with (out/'native.stdout.log').open('wb') as stdout,(out/'native.stderr.log').open('wb') as stderr:
            process=subprocess.Popen(args,env=env,stdout=stdout,stderr=stderr,creationflags=subprocess.CREATE_NO_WINDOW)
            (out/'process.json').write_text(json.dumps({'pid':process.pid,'executable':str(binary),'arguments':args[1:],'sha256':digest(binary),'cache':str(cache)},indent=2),encoding='utf-8')
            try:
                while process.poll() is None:
                    counters=Counters();counters.cb=ctypes.sizeof(counters)
                    if ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(process._handle)),ctypes.byref(counters),counters.cb):
                        peak=max(peak,counters.PeakWorkingSetSize)
                        if b'loadedAndHashedMs' in (out/'native.stdout.log').read_bytes():after_load=max(after_load,counters.WorkingSetSize)
                    if time.monotonic()-start>900:raise TimeoutError('Styled mask lifecycle exceeded 900 seconds')
                    time.sleep(.25)
            finally:
                if process.poll() is None:process.terminate();process.wait(timeout=10)
            assert process.returncode==0,(out/'native.stderr.log').read_text(encoding='utf-8',errors='replace')
        summary.update({'wallSeconds':time.monotonic()-start,'nativePeakWorkingSetBytes':peak,'sampledPeakAfterFirstLoadBytes':after_load})
    report=json.loads((data/'results.json').read_text(encoding='utf-8'))
    assert report['passed'] and report['releasedPages']==0
    assert report['sourceRgbaSha256']=='988e72b2d57c05a338ba3e8a542475806b2b6d74a2387d3224a537e6daa345a3'
    hashes=[hashlib.sha256(),hashlib.sha256()];maximum=0;alpha_difference=0
    with Image.open(data/'before.png') as previous,Image.open(data/'applied.png') as applied:
        assert previous.size==applied.size==(12000,8000)
        for y in range(0,8000,64):
            end=min(y+64,8000)
            a=np.asarray(previous.crop((0,y,12000,end)).convert('RGBA')).astype(np.int32)
            b=np.asarray(applied.crop((0,y,12000,end)).convert('RGBA')).astype(np.int32)
            hashes[0].update(a.astype(np.uint8).tobytes());hashes[1].update(b.astype(np.uint8).tobytes())
            gray=(np.arange(12000,dtype=np.int32)[None,:]//37+np.arange(y,end,dtype=np.int32)[:,None]//29)%256
            expected=alpha_lookup[gray]
            alpha_difference=max(alpha_difference,int(np.abs(a[:,:,3]-expected).max()),int(np.abs(b[:,:,3]-expected).max()))
            for array in (a,b):array[:,:,:3]=(array[:,:,:3]*array[:,:,3,None]+127)//255
            maximum=max(maximum,int(np.abs(a-b).max()))
    assert hashes[0].hexdigest()==report['beforeRgbaSha256'] and hashes[1].hexdigest()==report['appliedRgbaSha256'],'Native hashes differ from complete independent PNG decoding'
    assert alpha_difference==0,'Mask density/alpha differs from the independent formula'
    assert maximum<=1,'Appearance changed beyond the existing styled-mask premultiplied criterion'
    assert digest(source)==before,'Generated source project changed'
    summary.update({'passed':True,'native':report,'maximumPremultipliedDifference':maximum,'maximumAlphaDifference':alpha_difference,'beforeRgbaSha256':hashes[0].hexdigest(),'appliedRgbaSha256':hashes[1].hexdigest()})
except Exception as error:
    summary['error']=str(error)
    raise
finally:
    (out/'summary.json').write_text(json.dumps(summary,indent=2),encoding='utf-8')
print(json.dumps({'passed':True,'evidence':str(out)}),flush=True)
