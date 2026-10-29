"""96MP PSD exchange through the product CLI, checked with the frozen ag-psd."""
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

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'validation' / ('psd-capacity-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
OUT.mkdir()
DATA = Path(sys.argv[1]).resolve()
CACHE = Path(os.environ['TEMP']) / 'Compositor-qt-validation' / OUT.name
CACHE.mkdir(parents=True)
ENV = os.environ.copy()
ENV.update(PATH=str(ROOT / '.tools/bin') + os.pathsep + ENV['PATH'], QT_QPA_PLATFORM='offscreen', TEMP=str(CACHE), TMP=str(CACHE))
EXE = ROOT / 'build/Release/Release/PrismPhotoStudio.exe'


def digest(path):
    with path.open('rb') as file:
        return hashlib.file_digest(file, 'sha256').hexdigest()


class Counters(ctypes.Structure):
    _fields_ = [('cb', wintypes.DWORD), ('PageFaultCount', wintypes.DWORD)] + [(name, ctypes.c_size_t) for name in ('PeakWorkingSetSize', 'WorkingSetSize', 'QuotaPeakPagedPoolUsage', 'QuotaPagedPoolUsage', 'QuotaPeakNonPagedPoolUsage', 'QuotaNonPagedPoolUsage', 'PagefileUsage', 'PeakPagefileUsage')]


def run(name, command, timeout=1200):
    print(name, flush=True)
    started = time.monotonic()
    with (OUT / (name + '.stdout.log')).open('wb') as stdout, (OUT / (name + '.stderr.log')).open('wb') as stderr:
        process = subprocess.Popen(list(map(str, command)), env=ENV, stdout=stdout, stderr=stderr, creationflags=subprocess.CREATE_NO_WINDOW)
        (OUT / (name + '-process.json')).write_text(json.dumps({'pid': process.pid, 'command': list(map(str, command))}, ensure_ascii=False, indent=2), encoding='utf-8')
        peak = 0
        try:
            while process.poll() is None:
                counters = Counters()
                counters.cb = ctypes.sizeof(counters)
                if ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(process._handle)), ctypes.byref(counters), counters.cb):
                    peak = max(peak, counters.PeakWorkingSetSize)
                if time.monotonic() - started > timeout:
                    raise TimeoutError(name)
                time.sleep(.25)
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
    if process.returncode:
        raise RuntimeError(name + ': ' + (OUT / (name + '.stderr.log')).read_text(encoding='utf-8', errors='replace')[-2000:])
    return {'wallSeconds': time.monotonic() - started, 'peakWorkingSetBytes': peak}


CHECKER = r'''
(async()=>{
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict'),crypto=require('node:crypto');
const base='E:/Compositor/windows',out=process.argv[2],kind=process.argv[3],expected=process.argv[4],source=process.argv[5];
const {readPsd,initializeCanvas}=require(path.join(base,'node_modules/ag-psd'));
const {PNG}=require(path.join(base,'node_modules/pngjs'));
const {readContainer}=require(path.join(base,'project-container.cjs'));
const hash=bytes=>crypto.createHash('sha256').update(bytes).digest('hex');
initializeCanvas(()=>{throw Error('Unexpected Canvas allocation')},(width,height)=>({width,height,data:new Uint8ClampedArray(width*height*4)}));
let psd=readPsd(fs.readFileSync(path.join(out,kind+'.psd')),{useImageData:true,skipThumbnail:true});
assert.equal(psd.width,12000);assert.equal(psd.height,8000);assert.equal(psd.children.length,2);
assert.equal(psd.children[0].name,'背景');assert.equal(psd.children[0].imageData.width,12000);assert.equal(psd.children[0].imageData.height,8000);assert.ok(psd.children[0].imageData.data.every(value=>value===0),'transparent background changed');
const layer=psd.children[1];assert.equal(layer.name,'96MP imported source');assert.equal(layer.left,0);assert.equal(layer.top,0);
assert.equal(layer.imageData.width,12000);assert.equal(layer.imageData.height,8000);
assert.equal(hash(layer.imageData.data),source,'independent PSD source pixels');
assert.equal(hash(psd.imageData.data),expected,'independent PSD merged pixels');
if(kind==='effects'){assert.equal(layer.effects.solidFill[0].enabled,true);assert.equal(layer.effects.solidFill[0].opacity,.25);assert.deepEqual(layer.effects.solidFill[0].color,{r:39,g:101,b:159});}
psd=null;
const container=await readContainer(path.join(out,kind+'.ccompx'));
try{await container.verifyAll();const project=container.project;assert.equal(project.width,12000);assert.equal(project.height,8000);assert.equal(project.layers.length,2);assert.equal(project.layers[0].name,'背景');assert.equal(project.layers[1].name,'96MP imported source');if(kind==='effects'){assert.equal(project.layers[1].styles.colorOverlay.enabled,true);assert.equal(project.layers[1].styles.colorOverlay.opacity,.25);assert.equal(project.layers[1].styles.colorOverlay.color.toLowerCase(),'#27659f');}}finally{await container.close();}
const image=await new Promise((resolve,reject)=>fs.createReadStream(path.join(out,kind+'.png')).pipe(new PNG()).on('parsed',function(){resolve(this)}).on('error',reject));
assert.equal(image.width,12000);assert.equal(image.height,8000);assert.equal(hash(image.data),expected,'reimported full PNG pixels');
fs.writeFileSync(path.join(out,kind+'-independent.json'),JSON.stringify({passed:true,pixelsPerImage:96000000,sourceRgbaSha256:source,mergedRgbaSha256:expected,editableEffects:kind==='effects'},null,2));
})().catch(error=>{console.error(error);process.exitCode=1});
'''

print(OUT, flush=True)
summary = {'passed': False, 'scope': '96MP correctness/capacity, not fair old/new performance or arbitrary PSD coverage.', 'stages': {}, 'temporaryCacheRoot': str(CACHE)}
inputs = [DATA / '96mp.ccompx', DATA / '96mp-effects.ccompx']
before = {str(path): digest(path) for path in inputs}
identity = [{'path': str(path.relative_to(ROOT)), 'sha256': digest(path)} for directory in ('src', 'tests', 'scripts') for path in sorted((ROOT / directory).rglob('*')) if path.is_file() and '__pycache__' not in path.parts]
(OUT / 'source-manifest.json').write_text(json.dumps({'executableSha256': digest(EXE), 'files': identity, 'inputs': before}, indent=2), encoding='utf-8')
(OUT / 'independent.cjs').write_text(CHECKER, encoding='utf-8')
try:
    for kind, project, expected in (
        ('plain', inputs[0], '988e72b2d57c05a338ba3e8a542475806b2b6d74a2387d3224a537e6daa345a3'),
        ('effects', inputs[1], '72660c6a9ea9b3eec2fe2b08c6418cf0e6694a511da8dcef9005d7c03cd6c8a8'),
    ):
        summary['stages'][kind + '-export'] = run(kind + '-export', [EXE, '--export-psd', project, '--output', OUT / (kind + '.psd')])
        summary['stages'][kind + '-import'] = run(kind + '-import', [EXE, '--import-psd', OUT / (kind + '.psd'), '--output', OUT / (kind + '.ccompx')])
        summary['stages'][kind + '-render'] = run(kind + '-render', [EXE, '--render', OUT / (kind + '.ccompx'), '--no-proof', '--output', OUT / (kind + '.png')])
        summary['stages'][kind + '-independent'] = run(kind + '-independent', ['node', '--max-old-space-size=4096', OUT / 'independent.cjs', OUT, kind, expected, '988e72b2d57c05a338ba3e8a542475806b2b6d74a2387d3224a537e6daa345a3'])
    assert {str(path): digest(path) for path in inputs} == before, 'Input project changed'
    remaining = list(CACHE.iterdir())
    assert not remaining, 'Native processes retained temporary paging/spool files: ' + str(remaining)
    summary['passed'] = True
except Exception as error:
    summary['error'] = str(error)
    raise
finally:
    (OUT / 'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
print(json.dumps({'passed': True, 'evidence': str(OUT)}), flush=True)
