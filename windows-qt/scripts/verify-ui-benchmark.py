"""Calibrate the real native/WebView2 measurement drivers; these are pilot samples."""
import argparse
import datetime
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import time

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--host', choices=('native', 'webview', 'both'), default='both')
arguments = parser.parse_args()
out = root / 'validation' / ('benchmark-calibration-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
out.mkdir()
spec = importlib.util.spec_from_file_location('memory_samples', root / 'scripts/windows-process-samples.py')
memory = importlib.util.module_from_spec(spec)
spec.loader.exec_module(memory)
fixture = root / 'tests/fixtures/performance'
inputs = {key: {'path': str(fixture / name), 'sha256': hashlib.sha256((fixture / name).read_bytes()).hexdigest()}
          for key, name in [('curve', 'curve-1024.ccomp'), ('effects', 'text-shapes-effects.ccomp')]}
frozen = json.loads((fixture / 'manifest.json').read_text(encoding='utf-8'))
for entry in inputs.values():
    assert frozen['files'][Path(entry['path']).name]['sha256'] == entry['sha256']
steps = [{'op': 'startup'}, {'op': 'editProof'}, {'op': 'open', 'input': 'curve'}, {'op': 'tool', 'value': 'penControl'},
         {'op': 'viewport', 'width': 800, 'height': 600}, {'op': 'actualSize'}, {'op': 'center'},
         {'op': 'curveSelect', 'point': [650, 540]}, {'op': 'curveMove', 'delta': 1},
         {'op': 'curveMove', 'delta': -1}, {'op': 'open', 'input': 'effects'}, {'op': 'tool', 'value': 'hand'}, {'op': 'viewport', 'width': 800, 'height': 600},
         {'op': 'actualSize'}, {'op': 'center'}, {'op': 'stylesOpen'},
         {'op': 'effectPreview', 'value': 9}, {'op': 'effectPreview', 'value': 11},
         {'op': 'stylesClose'}, {'op': 'save', 'output': 'copy.ccompx'},
         {'op': 'export', 'output': 'output.png'}]
env = os.environ.copy()
env.update(PATH=str(root / '.tools/bin') + os.pathsep + env['PATH'],
           QT_QPA_PLATFORM='windows', QT_SCALE_FACTOR='1')
reports = []
for host in ('native', 'webview') if arguments.host == 'both' else (arguments.host,):
    folder = out / host
    folder.mkdir()
    data = folder / 'data'
    plan = folder / 'plan.json'
    config = {'schema': 1, 'outputRoot': str(data), 'inputs': inputs, 'steps': steps}
    baseline_pointer = root / 'validation/latest-webview-benchmark-copy.txt'
    if host == 'webview' and baseline_pointer.exists():
        baseline = json.loads(Path(baseline_pointer.read_text(encoding='utf-8')).read_text(encoding='utf-8'))
        config.update(nativeExecutable=baseline['executable'], requireInternalStartup=True)
    plan.write_text(json.dumps(config), encoding='utf-8')
    command = [str(root / 'build/Release/Release/PrismPhotoStudio.exe'), '--benchmark-plan', str(plan)] if host == 'native' else ['node', str(root / 'scripts/benchmark-webview.cjs'), str(plan)]
    samples = []
    temporary = folder / 'temporary'
    temporary.mkdir()
    host_env = {**env, 'TEMP': str(temporary), 'TMP': str(temporary)}
    print(host, folder, flush=True)
    with (folder / 'stdout.log').open('wb') as stdout, (folder / 'stderr.log').open('wb') as stderr:
        process = subprocess.Popen(command, env=host_env, stdout=stdout, stderr=stderr, creationflags=subprocess.CREATE_NO_WINDOW)
        (folder / 'process.json').write_text(json.dumps({'pid': process.pid, 'command': command}), encoding='utf-8')
        started = time.monotonic()
        while process.poll() is None:
            samples.append({'seconds': time.monotonic() - started, **memory.sample(process.pid, host == 'webview')})
            if time.monotonic() - started > 230:
                # Only the process created above is owned here. The JS wrapper closes its own host.
                process.terminate()
                raise TimeoutError(str(folder))
            time.sleep(.2)
    (folder / 'memory.json').write_text(json.dumps(samples), encoding='utf-8')
    assert process.returncode == 0, (folder / 'stderr.log').read_text(encoding='utf-8', errors='replace')
    report = json.loads((data / 'result.json').read_text(encoding='utf-8'))
    assert report['passed'] and report['complete'] and len(report['results']) == len(steps), report
    for row in report['results']:
        if row['op'] not in ('viewport', 'curveSelect', 'curveMove', 'effectPreview', 'save', 'export'):
            continue
        assert (row['viewportWidth'], row['viewportHeight']) == (800, 600), row
    assert not list(temporary.iterdir()), 'Owned temporary files remain after exit'
    reports.append({'host': host, 'passed': True, 'steps': len(steps), 'memorySamples': len(samples)})
for entry in inputs.values():
    assert hashlib.sha256(Path(entry['path']).read_bytes()).hexdigest() == entry['sha256']
(out / 'summary.json').write_text(json.dumps({'passed': True, 'scope': 'Calibration only; startup transport and formal 7/30 sampling are unfinished.', 'hosts': reports}, indent=2), encoding='utf-8')
print(out, flush=True)
