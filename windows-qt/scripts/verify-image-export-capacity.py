"""96MP streaming JPEG and actual main-program PNG export, independently decoded."""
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
from PIL import Image,JpegImagePlugin

Image.MAX_IMAGE_PIXELS=None
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('source',type=Path);parser.add_argument('reference',type=Path);parser.add_argument('--source-rgba-hash',help='Expected active unstyled source hash when the reference includes editable effects');args=parser.parse_args()
source,reference=args.source.resolve(),args.reference.resolve()
out=root/'validation'/('image-export-capacity-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
out.mkdir(parents=True)
cache=Path(os.environ['TEMP'])/'Compositor-qt-validation'/out.name
cache.mkdir(parents=True)
env=os.environ.copy();env.update({'QT_QPA_PLATFORM':'offscreen','TEMP':str(cache),'TMP':str(cache)});env['PATH']=str(root/'.tools/bin')+os.pathsep+env['PATH']
def file_hash(file):
    with file.open('rb') as data:return hashlib.file_digest(data,'sha256').hexdigest()
before={str(file):file_hash(file) for file in (source,reference)}
identity=[{'path':str(file.relative_to(root)),'sha256':file_hash(file)} for directory in ('src','tests','scripts') for file in sorted((root/directory).rglob('*')) if file.is_file() and '__pycache__' not in file.parts]
(out/'source-manifest.json').write_text(json.dumps(identity,indent=2),encoding='utf-8')
class Counters(ctypes.Structure):
    _fields_=[('cb',wintypes.DWORD),('PageFaultCount',wintypes.DWORD)]+[(name,ctypes.c_size_t) for name in ('PeakWorkingSetSize','WorkingSetSize','QuotaPeakPagedPoolUsage','QuotaPagedPoolUsage','QuotaPeakNonPagedPoolUsage','QuotaNonPagedPoolUsage','PagefileUsage','PeakPagefileUsage')]
def run(name,exe,args):
    start=time.monotonic();peak=0;encoding_peak=0
    with (out/(name+'.stdout.log')).open('wb') as stdout,(out/(name+'.stderr.log')).open('wb') as stderr:
        process=subprocess.Popen([str(exe),*map(str,args)],env=env,stdout=stdout,stderr=stderr,creationflags=subprocess.CREATE_NO_WINDOW)
        (out/(name+'-process.json')).write_text(json.dumps({'pid':process.pid,'executable':str(exe),'arguments':list(map(str,args)),'sha256':file_hash(exe),'cache':str(cache)},indent=2),encoding='utf-8')
        try:
            while process.poll() is None:
                counters=Counters();counters.cb=ctypes.sizeof(counters)
                if ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(process._handle)),ctypes.byref(counters),counters.cb):
                    peak=max(peak,counters.PeakWorkingSetSize)
                    if b'"stage":"loaded"' in (out/(name+'.stdout.log')).read_bytes():encoding_peak=max(encoding_peak,counters.WorkingSetSize)
                if time.monotonic()-start>600:raise TimeoutError(name+' exceeded 600 seconds')
                time.sleep(.25)
        finally:
            if process.poll() is None:process.terminate();process.wait(timeout=10)
        if process.returncode:raise RuntimeError((out/(name+'.stderr.log')).read_text(encoding='utf-8',errors='replace'))
    return {'wallSeconds':time.monotonic()-start,'nativePeakWorkingSetBytes':peak,'sampledWorkingSetPeakAfterLoadedBytes':encoding_peak}
def pixels_hash(file,mode):
    digest=hashlib.sha256()
    with Image.open(file) as image:
        assert image.size==(12000,8000)
        for y in range(0,image.height,64):digest.update(image.crop((0,y,image.width,min(y+64,image.height))).convert(mode).tobytes())
    return digest.hexdigest()
summary={'inputHashes':before,'scope':'Real generated 96MP data, bounded native JPEG/main PNG paths, independent Pillow encoding/decoding. Capacity samples, not old/new P50/P95 performance.'}
print(out,flush=True)
try:
    summary['jpeg']=run('jpeg',root/'build/Release/Release/image_export_fixture.exe',[source,out/'native.jpg',92,out/'native.json'])
    summary['jpeg']['report']=json.loads((out/'native.json').read_text())
    summary['png']=run('png-cli',root/'build/Release/Release/PrismPhotoStudio.exe',['--render',source,'--output',out/'native.png'])
    rgba_hash=pixels_hash(reference,'RGBA');assert summary['jpeg']['report']['sourceRgbaSha256']==(args.source_rgba_hash or rgba_hash),'Active raster source pixels changed'
    assert pixels_hash(out/'native.png','RGBA')==rgba_hash
    with Image.open(reference) as image:rgb=image.convert('RGB')
    rgb.save(out/'independent-reference.jpg','JPEG',quality=92,subsampling=2,optimize=False,progressive=False,dpi=(300,300));rgb.close()
    jpeg_hash=pixels_hash(out/'native.jpg','RGB');expected_hash=pixels_hash(out/'independent-reference.jpg','RGB');assert jpeg_hash==expected_hash,'Full decoded JPEG pixels differ from independent encoder'
    with Image.open(out/'native.jpg') as image:assert image.info['dpi']==(300,300);assert JpegImagePlugin.get_sampling(image)==2
    for file in (source,reference):assert file_hash(file)==before[str(file)],'Generated input was modified'
    summary.update({'passed':True,'pngRgbaSha256':rgba_hash,'jpegDecodedRgbSha256':jpeg_hash,'independentDecodedRgbSha256':expected_hash})
except Exception as error:
    summary.update({'passed':False,'error':str(error)})
    raise
finally:
    (out/'summary.json').write_text(json.dumps(summary,indent=2),encoding='utf-8')
print(json.dumps({'passed':True,'evidence':str(out)}),flush=True)
