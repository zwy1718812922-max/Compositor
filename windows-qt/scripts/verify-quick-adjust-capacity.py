"""Real Qt 96MP adjustment lifecycle and independent old-Worker all-pixel comparison."""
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

root = Path(__file__).resolve().parents[1]
source = Path(sys.argv[1]).resolve()
out = root / 'validation' / ('quick-adjust-capacity-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
out.mkdir()
cache = Path(os.environ['TEMP']) / 'Compositor-qt-validation' / out.name
cache.mkdir(parents=True)
env = os.environ.copy()
env.update(PATH=str(root / '.tools/bin') + os.pathsep + env['PATH'], QT_QPA_PLATFORM='offscreen', TEMP=str(cache), TMP=str(cache))


def digest(path):
    with path.open('rb') as file:
        return hashlib.file_digest(file, 'sha256').hexdigest()


class Counters(ctypes.Structure):
    _fields_ = [('cb', wintypes.DWORD), ('PageFaultCount', wintypes.DWORD)] + [(name, ctypes.c_size_t) for name in ('PeakWorkingSetSize', 'WorkingSetSize', 'QuotaPeakPagedPoolUsage', 'QuotaPagedPoolUsage', 'QuotaPeakNonPagedPoolUsage', 'QuotaNonPagedPoolUsage', 'PagefileUsage', 'PeakPagefileUsage')]


checker = r"""
(async()=>{
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const [source,data,oracleFile,evidence]=process.argv.slice(2),base='E:/Compositor/windows';
const {PNG}=require(path.join(base,'node_modules/pngjs')), {readContainer}=require(path.join(base,'project-container.cjs'));
const hash=b=>crypto.createHash('sha256').update(b).digest('hex'),report=JSON.parse(fs.readFileSync(path.join(data,'results.json'))),oracle=JSON.parse(fs.readFileSync(oracleFile));
assert.equal(oracle.width,256);assert.equal(oracle.height,1);const fixture=oracle.cases[0];assert.deepEqual(fixture.settings,{brightness:137,contrast:166,saturation:100,hue:0,grayscale:0,invert:13,blur:0});assert.equal(fixture.rgbaLookup.length,1024);
for(const [file,expected] of Object.entries(oracle.sources))assert.equal(hash(fs.readFileSync(path.join(base,'src',file))),expected,'Old source identity changed: '+file);
const decode=file=>new Promise((resolve,reject)=>fs.createReadStream(file).pipe(new PNG()).on('parsed',function(){resolve(this)}).on('error',reject));
let input=await decode(path.join(path.dirname(source),'96mp-export.png'));assert.equal(input.width,12000);assert.equal(input.height,8000);assert.equal(hash(input.data),report.sourceRgbaSha256);
for(let i=0;i<input.data.length;i+=4){assert.equal(input.data[i+3],255);for(let c=0;c<3;c++)input.data[i+c]=fixture.rgbaLookup[input.data[i+c]*4+c];}
const expected=hash(input.data);assert.equal(expected,report.adjustedRgbaSha256,'Native raster differs from unchanged old Worker LUT');input=null;
const image=await decode(path.join(data,'adjusted.png'));assert.equal(image.width,12000);assert.equal(image.height,8000);assert.equal(hash(image.data),expected,'Complete exported PNG pixels differ');
const container=await readContainer(path.join(data,'adjusted.ccompx'));try{await container.verifyAll();assert.equal(container.project.width,12000);assert.equal(container.project.height,8000);assert.equal(container.project.layers.length,2);assert.equal(container.project.layers.find(l=>l.id===container.project.activeId).type,'raster');}finally{await container.close();}
fs.writeFileSync(path.join(evidence,'independent.json'),JSON.stringify({passed:true,pixels:96000000,expectedRgbaSha256:expected,maximumDifference:0,oracleSha256:hash(fs.readFileSync(oracleFile)),decoder:'unchanged pngjs and original v16 reader; actual old Worker 256-entry channel transfer'},null,2));
})().catch(error=>{console.error(error);process.exitCode=1});
"""

before = digest(source)
binary = root / 'build/Release/Release/quick_adjust_capacity_fixture.exe'
identity = [{'path': str(file.relative_to(root)), 'sha256': digest(file)} for directory in ('src', 'tests', 'scripts') for file in sorted((root / directory).rglob('*')) if file.is_file() and '__pycache__' not in file.parts]
(out / 'source-manifest.json').write_text(json.dumps({'files': identity, 'executableSha256': digest(binary), 'cmakeSha256': digest(root / 'CMakeLists.txt')}, indent=2), encoding='utf-8')
summary = {'passed': False, 'inputSha256': before, 'temporaryCacheRoot': str(cache), 'scope': 'Real 96MP Qt adjustment preview/cancel/apply, history/save/reopen/export; brightness/contrast/invert only for this capacity sample. Not fair old/new performance.'}
print(out, flush=True)
try:
    command = [str(binary), str(source), str(out / 'data')]
    start = time.monotonic()
    peak = 0
    with (out / 'native.stdout.log').open('wb') as stdout, (out / 'native.stderr.log').open('wb') as stderr:
        process = subprocess.Popen(command, env=env, stdout=stdout, stderr=stderr, creationflags=subprocess.CREATE_NO_WINDOW)
        (out / 'process.json').write_text(json.dumps({'pid': process.pid, 'command': command, 'sha256': digest(binary)}, indent=2), encoding='utf-8')
        try:
            while process.poll() is None:
                counters = Counters()
                counters.cb = ctypes.sizeof(counters)
                if ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(process._handle)), ctypes.byref(counters), counters.cb):
                    peak = max(peak, counters.PeakWorkingSetSize)
                if time.monotonic() - start > 1200:
                    raise TimeoutError('Adjustment lifecycle exceeded 1200 seconds')
                time.sleep(.25)
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
        assert process.returncode == 0, (out / 'native.stderr.log').read_text(encoding='utf-8', errors='replace')
    summary.update(wallSeconds=time.monotonic() - start, nativePeakWorkingSetBytes=peak)
    report = json.loads((out / 'data/results.json').read_text(encoding='utf-8'))
    assert report['passed'] and report['releasedPages'] == 0 and report['cancelCandidateExtraPages'] > 0 and report['cancelPendingJobs'] > 0
    assert report['sourceRgbaSha256'] == '988e72b2d57c05a338ba3e8a542475806b2b6d74a2387d3224a537e6daa345a3'
    (out / 'independent.cjs').write_text(checker, encoding='utf-8')
    result = subprocess.run(['node', '--max-old-space-size=4096', str(out / 'independent.cjs'), str(source), str(out / 'data'), str(root / 'tests/fixtures/quick-adjust-capacity-oracles.json'), str(out)], env=env, capture_output=True, timeout=300, creationflags=subprocess.CREATE_NO_WINDOW)
    (out / 'independent.stdout.log').write_bytes(result.stdout)
    (out / 'independent.stderr.log').write_bytes(result.stderr)
    assert result.returncode == 0, result.stderr.decode('utf-8', 'replace')
    assert digest(source) == before == report['inputFileSha256'], 'Input project changed'
    assert not list(cache.iterdir()), 'Owned temporary files remain after exit'
    summary.update(passed=True, native=report, independent=json.loads((out / 'independent.json').read_text(encoding='utf-8')))
except Exception as error:
    summary['error'] = str(error)
    raise
finally:
    (out / 'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
print(json.dumps({'passed': True, 'evidence': str(out)}), flush=True)
