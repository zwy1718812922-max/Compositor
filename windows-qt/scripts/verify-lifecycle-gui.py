"""30 actual Windows Qt document cycles with frozen independent sources and resource trends."""
import ctypes
import argparse
from ctypes import wintypes
import datetime
import hashlib
import json
import os
from pathlib import Path
import statistics
import shutil
import subprocess
import time
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--reuse-input', type=Path)
parser.add_argument('--data-root', type=Path)
arguments = parser.parse_args()
out = root / 'validation' / ('lifecycle-gui-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
out.mkdir()
cache = Path(os.environ['TEMP']) / 'Compositor-qt-validation' / out.name
cache.mkdir(parents=True)
data = arguments.data_root.resolve() if arguments.data_root else out / 'data'
if arguments.data_root:
    assert not data.exists(), 'Use a new external evidence data directory'
    data.parent.mkdir(parents=True, exist_ok=True)
env = os.environ.copy()
env.update(PATH=str(root / '.tools/bin') + os.pathsep + env['PATH'], QT_QPA_PLATFORM='windows', QT_SCALE_FACTOR='1', TEMP=str(cache), TMP=str(cache), COMPOSITOR_LIFECYCLE_DATA=str(data))
env.pop('COMPOSITOR_DISABLE_GPU', None)
binary = root / 'build/Release/Release/lifecycle_gui_tests.exe'


def digest(path):
    with path.open('rb') as file:
        return hashlib.file_digest(file, 'sha256').hexdigest()


class Counters(ctypes.Structure):
    _fields_ = [('cb', wintypes.DWORD), ('PageFaultCount', wintypes.DWORD)] + [(name, ctypes.c_size_t) for name in ('PeakWorkingSetSize', 'WorkingSetSize', 'QuotaPeakPagedPoolUsage', 'QuotaPagedPoolUsage', 'QuotaPeakNonPagedPoolUsage', 'QuotaNonPagedPoolUsage', 'PagefileUsage', 'PeakPagefileUsage')]


def run(name, command, timeout):
    start = time.monotonic()
    print(name, flush=True)
    peak = 0
    with (out / (name + '.stdout.log')).open('wb') as stdout, (out / (name + '.stderr.log')).open('wb') as stderr:
        process = subprocess.Popen(list(map(str, command)), env=env, stdout=stdout, stderr=stderr, creationflags=subprocess.CREATE_NO_WINDOW)
        (out / (name + '-process.json')).write_text(json.dumps({'pid': process.pid, 'command': list(map(str, command))}, ensure_ascii=False, indent=2), encoding='utf-8')
        try:
            while process.poll() is None:
                value = Counters()
                value.cb = ctypes.sizeof(value)
                if ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(process._handle)), ctypes.byref(value), value.cb):
                    peak = max(peak, value.PeakWorkingSetSize)
                if time.monotonic() - start > timeout:
                    raise TimeoutError(name + ' exceeded its deadline')
                time.sleep(.25)
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
    result = {'exitCode': process.returncode, 'seconds': time.monotonic() - start, 'peakWorkingSet': peak}
    summary[name] = result
    assert process.returncode == 0, (out / (name + '.stderr.log')).read_text(encoding='utf-8', errors='replace')[-3000:]
    return result


checker = r"""
(async()=>{
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const [data,stage,evidence]=process.argv.slice(2),base='E:/Compositor/windows',{readContainer}=require(path.join(base,'project-container.cjs')),{PNG}=require(path.join(base,'node_modules/pngjs'));
const fixture=JSON.parse(fs.readFileSync(path.join(data,'fixture.json'))),hash=b=>crypto.createHash('sha256').update(b).digest('hex');assert.equal(fixture.independentSources,8);assert.equal(new Set(fixture.sourceRgbaSha256).size,8);
const decode=async(container,ref)=>new Promise(async(resolve,reject)=>{try{(await container.stream(ref.id)).pipe(new PNG()).on('parsed',function(){assert.equal(this.width,1920);assert.equal(this.height,1080);resolve(hash(this.data))}).on('error',reject)}catch(error){reject(error)}});
if(stage==='input')for(let layer=0;layer<8;layer++){const pixels=Buffer.alloc(1920*1080*4);let seed=(0x6d2b79f5+layer*317)>>>0;for(let i=0;i<pixels.length;i+=4){seed^=seed<<13;seed^=seed>>>17;seed^=seed<<5;pixels[i]=seed&255;pixels[i+1]=(seed>>>8)&255;pixels[i+2]=(seed>>>16)&255;pixels[i+3]=255;}assert.equal(hash(pixels),fixture.sourceRgbaSha256[layer]);if(layer%2===0){for(let y=0;y<1080;y++)for(let x=0;x<1920;x++){const i=(y*1920+x)*4,gray=(Math.floor(x/31)+Math.floor(y/29)+layer*17)%256;pixels[i]=pixels[i+1]=pixels[i+2]=gray;pixels[i+3]=255;}assert.equal(hash(pixels),fixture.maskRgbaSha256[layer]);}}
const cycles=stage==='input'?[{output:path.join(data,'input.ccompx')}]:JSON.parse(fs.readFileSync(path.join(data,'results.json'))).cycles;
for(const row of cycles){const container=await readContainer(row.output);try{await container.verifyAll();assert.equal(container.project.layers.length,8);assert.equal(container.project.width,1920);assert.equal(container.project.height,1080);for(let i=0;i<8;i++){const layer=container.project.layers[i];assert.equal(await decode(container,layer.asset),stage==='outputs'&&i===7?row.editedRgbaSha256:fixture.sourceRgbaSha256[i]);if(i%2===0){assert.equal(await decode(container,layer.mask.asset),fixture.maskRgbaSha256[i]);assert.equal(layer.mask.density,.75);}else assert.equal(layer.mask,undefined);}}finally{await container.close();}}
fs.writeFileSync(path.join(evidence,'independent-'+stage+'.json'),JSON.stringify({passed:true,projects:cycles.length,sourcePixelsPerProject:8*1920*1080,maskPixelsPerProject:4*1920*1080,decoder:'unchanged original v16 reader/pngjs; independently reimplemented frozen xorshift32 and mask input generators'},null,2));
})().catch(error=>{console.error(error);process.exitCode=1});
"""

identity = [{'path': str(file.relative_to(root)), 'sha256': digest(file)} for directory in ('src', 'tests', 'scripts') for file in sorted((root / directory).rglob('*')) if file.is_file() and '__pycache__' not in file.parts]
(out / 'source-manifest.json').write_text(json.dumps({'files': identity, 'executableSha256': digest(binary), 'cmakeSha256': digest(root / 'CMakeLists.txt'), 'protocolSha256': digest(root / 'docs/lifecycle-protocol.md')}, indent=2), encoding='utf-8')
(out / 'independent.cjs').write_text(checker, encoding='utf-8')
summary = {'passed': False, 'scope': 'Actual Windows Qt lifecycle and all-source correctness; not fair old/new performance. GPU bytes are tracked GL ownership, not driver-wide VRAM.', 'temporaryRoot': str(cache), 'dataRoot': str(data)}
print(out, flush=True)
try:
    if arguments.reuse_input:
        frozen_input = arguments.reuse_input.resolve()
        data.mkdir()
        shutil.copyfile(frozen_input, data / 'input.ccompx')
        shutil.copyfile(frozen_input.parent / 'fixture.json', data / 'fixture.json')
        summary['reusedInput'] = {'path': str(frozen_input), 'sha256': digest(frozen_input), 'newCopySha256': digest(data / 'input.ccompx')}
        assert summary['reusedInput']['sha256'] == summary['reusedInput']['newCopySha256']
    else:
        run('prepare', [binary, '--prepare', data], 180)
    run('independent-input', ['node', '--max-old-space-size=4096', out / 'independent.cjs', data, 'input', out], 180)
    frozen = digest(data / 'input.ccompx')
    (out / 'frozen-input.json').write_text(json.dumps({'sha256': frozen, 'fixture': json.loads((data / 'fixture.json').read_text(encoding='utf-8')), 'beforeLifecycleMeasurement': True}, indent=2), encoding='utf-8')
    run('lifecycle', [binary, '-o', str(out / 'gui.xml') + ',junitxml'], 1800)
    xml = ET.parse(out / 'gui.xml').getroot()
    assert not any(int(xml.get(key, '0')) for key in ('failures', 'errors', 'skipped'))
    report = json.loads((data / 'results.json').read_text(encoding='utf-8'))
    assert report['passed'] and len(report['cycles']) == 30
    assert digest(data / 'input.ccompx') == frozen == report['inputSha256']
    for index, row in enumerate(report['cycles']):
        assert row['iteration'] == index and digest(Path(row['output'])) == row['outputSha256']
        assert all(row['closed'][key] == 0 for key in ('pages', 'resident', 'backing', 'pendingDeletes', 'gpuBytes', 'jobs', 'reserved'))
    run('independent-outputs', ['node', '--max-old-space-size=4096', out / 'independent.cjs', data, 'outputs', out], 600)
    trends = {}
    for key in ('workingSet', 'privateBytes', 'handles', 'gdiObjects', 'userObjects', 'heapAllocated', 'heapCommitted', 'heapReserved', 'heapCount', 'widgets', 'topLevelWidgets'):
        values = [row['closed'][key] for row in report['cycles']]
        warm = values[5:]
        midpoint = (len(warm) - 1) / 2
        slope = sum((i - midpoint) * value for i, value in enumerate(warm)) / sum((i - midpoint) ** 2 for i in range(len(warm)))
        trends[key] = {'all30': values, 'firstFiveMedian': statistics.median(values[:5]), 'lastFiveMedian': statistics.median(values[-5:]), 'afterFiveWarmupSlopePerCycle': slope, 'minimum': min(values), 'maximum': max(values)}
    assert not list(cache.iterdir()), 'Owned native temporary files remain after process exit'
    summary.update(passed=True, cycles=30, trends=trends, native=report, independent=json.loads((out / 'independent-outputs.json').read_text(encoding='utf-8')))
except Exception as error:
    summary['error'] = str(error)
    raise
finally:
    (out / 'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
print(json.dumps({'passed': True, 'evidence': str(out)}), flush=True)
