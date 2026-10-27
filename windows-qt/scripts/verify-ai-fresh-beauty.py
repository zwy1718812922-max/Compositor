"""Convert real beauty models in the previously bootstrapped private runtime."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import time

root=Path(__file__).resolve().parents[1]
private=Path('C:/Compositor-qt-validation/ai-fresh-runtime-20261027-153826/AI')
existing=Path(os.environ['LOCALAPPDATA'])/'CompositorZH/AI'
assert private.is_relative_to(Path('C:/Compositor-qt-validation'))
assert (private/'runtime/python.exe').is_file()
assert not (private/'models/beauty-v1/ready.json').exists(),'Fresh conversion already completed; reuse its evidence'
manifest=json.loads((root/'ai/beauty-manifest.json').read_text(encoding='utf-8'))
out=root/'validation'/('ai-fresh-beauty-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'));out.mkdir()
def digest(path):
    with path.open('rb') as stream:return hashlib.file_digest(stream,'sha256').hexdigest()
copied=[]
for category,relative in [('models','models/beauty-v1'),('wheels','cache/beauty-wheels')]:
    destination=private/relative;destination.mkdir(parents=True,exist_ok=True)
    for asset in manifest[category]:
        source=existing/relative/asset['name']
        if not source.is_file():continue
        if digest(source)!=asset['sha256']:continue
        target=destination/asset['name']
        if target.exists():assert digest(target)==asset['sha256']
        else:shutil.copyfile(source,target)
        copied.append({'source':str(source),'destination':str(target),'sha256':asset['sha256']})
assert sum(item['destination'].endswith(asset['name']) for item in copied for asset in manifest['models'])==len(manifest['models'])
(out/'inputs.json').write_text(json.dumps({'reusedVerifiedRawAssets':copied,'convertedModelsReused':False},indent=2),encoding='utf-8')
env=os.environ.copy();env['PATH']=str(root/'.tools/bin')+os.pathsep+env['PATH']
exe=root/'build/Release/Release/ai_fixture.exe'
summary={'passed':False,'root':str(private),'executableSHA256':digest(exe),'scope':'Actual native prepare/publish, private fresh Torch dependencies and four FP32 model conversions. Existing formal AI assets are read-only; verified raw weights are copied to avoid downloads.'}
print(out,flush=True)
try:
    for name,job in [('prepare',{'task':'beautyInstall'}),('status',{'task':'beautyStatus'})]:
        inp=out/(name+'-input.json');output=out/(name+'-result.json');inp.write_text(json.dumps(job),encoding='utf-8')
        start=time.monotonic()
        with (out/(name+'.log')).open('wb') as log:
            process=subprocess.Popen([str(exe),str(private),str(root/'ai'),str(inp),str(output),str(out/'cache')],env=env,stdout=log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
            (out/(name+'-process.json')).write_text(json.dumps({'pid':process.pid,'binary':str(exe),'root':str(private)},indent=2),encoding='utf-8')
            try:code=process.wait(timeout=1800)
            finally:
                if process.poll() is None:process.terminate();process.wait(timeout=15)
        assert code==0,name+' failed; see '+str(out/(name+'.log'))
        result=json.loads(output.read_text(encoding='utf-8'));summary[name]={'seconds':time.monotonic()-start,'result':result}
    assert summary['status']['result']['ready']
    receipt=json.loads((private/'models/beauty-v1/ready.json').read_text(encoding='utf-8'))
    for kind in ('face','retouch','detection','inpainting'):
        for suffix in ('.xml','.bin'):
            file=private/'models/beauty-v1'/(kind+suffix);assert digest(file)==receipt[file.name]
    for item in copied:assert digest(Path(item['source']))==item['sha256'],'Original AI asset changed'
    assert not list(private.glob('.prepare-*')),'Owned preparation remains'
    summary['passed']=True
finally:
    (out/'summary.json').write_text(json.dumps(summary,indent=2),encoding='utf-8')
print(json.dumps({'passed':True,'evidence':str(out)}),flush=True)
