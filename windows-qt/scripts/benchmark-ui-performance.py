"""Frozen same-machine UI samples. GUI runs are serial; no installation or user files."""
import argparse
import datetime
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import platform
import re
import subprocess
import time

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--scope', choices=('startup', 'interactive', 'files', 'all'), default='all')
parser.add_argument('--calibrate-files', action='store_true', help='One pair only; never counts as formal seven-sample acceptance')
parser.add_argument('--file-pairs', type=int, choices=(3,7), default=7, help='Predeclare file pairs; three is the reduced raw-sample protocol, without P95 claims')
arguments = parser.parse_args()
if arguments.calibrate_files and arguments.scope != 'files':
    parser.error('--calibrate-files requires --scope files')
stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
out = root / 'validation' / ('ui-performance-' + stamp)
out.mkdir()
data_root = Path(os.environ['LOCALAPPDATA']) / 'Temp/Compositor-qt-evidence' / out.name
data_root.mkdir()
baseline = json.loads(Path((root / 'validation/latest-webview-benchmark-copy.txt').read_text(encoding='utf-8')).read_text(encoding='utf-8'))
native = root / 'build/Release/Release/PrismPhotoStudio.exe'
spec = importlib.util.spec_from_file_location('memory_samples', root / 'scripts/windows-process-samples.py')
memory = importlib.util.module_from_spec(spec)
spec.loader.exec_module(memory)


def digest(file):
    with Path(file).open('rb') as handle:
        return hashlib.file_digest(handle, 'sha256').hexdigest()


files = {
    'curve': root / 'tests/fixtures/performance/curve-1024.ccomp',
    'effects': root / 'tests/fixtures/performance/text-shapes-effects.ccomp',
    'eight': root / 'validation/lifecycle-gui-20261027-093411/data/input.ccompx',
    'largeProject': root / 'validation/capacity-lifecycle-20261027-061629/data/96mp.ccompx',
    'largePng': root / 'validation/capacity-lifecycle-20261027-061629/data/96mp-input.png',
}
inputs = {key: {'path': str(file), 'sha256': digest(file)} for key, file in files.items()}
identity = {'nativeExecutable': str(native), 'nativeSha256': digest(native),
            'oldExecutable': baseline['executable'], 'oldSha256': digest(baseline['executable']),
            'baselineIdentity': baseline, 'inputs': inputs, 'platform': platform.platform(),
            'scope': arguments.scope, 'calibrationOnly': arguments.calibrate_files, 'filePairs': arguments.file_pairs, 'dataRoot': str(data_root),
            'sourceManifest': [{'path': file.relative_to(root).as_posix(), 'sha256': digest(file)} for file in sorted((root / 'src').rglob('*')) if file.is_file()],
            'qtRuntime': {name: digest(root / '.tools/bin' / (name + '.dll')) for name in ('Qt6Core', 'Qt6Gui', 'Qt6Widgets', 'Qt6Network', 'Qt6Concurrent', 'Qt6OpenGL', 'Qt6OpenGLWidgets')}}
(out / 'identity.json').write_text(json.dumps(identity, ensure_ascii=False, indent=2), encoding='utf-8')
hardware_command = '[pscustomobject]@{OS=(Get-CimInstance Win32_OperatingSystem|Select-Object Caption,Version,BuildNumber);CPU=(Get-CimInstance Win32_Processor|Select-Object Name,NumberOfCores,NumberOfLogicalProcessors);RAM=(Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory;GPU=(Get-CimInstance Win32_VideoController|Select-Object Name,DriverVersion,DriverDate)}|ConvertTo-Json -Depth 5'
hardware = subprocess.run(['powershell', '-NoProfile', '-Command', hardware_command], capture_output=True, check=True)
(out / 'hardware.json').write_bytes(hardware.stdout)
env = os.environ.copy()
env.update(PATH=str(root / '.tools/bin') + os.pathsep + env['PATH'], QT_QPA_PLATFORM='windows', QT_SCALE_FACTOR='1')


def step(op, **values):
    return {'op': op, **values}


def sample_steps(op, label, **extra):
    return [step(op, label=label, warmup=i < 5, **{key: value(i) if callable(value) else value for key, value in extra.items()}) for i in range(35)]


curve_steps = [step('open', input='curve'), step('tool', value='penControl'),
               step('viewport', width=800, height=600), step('actualSize'), step('center'),
               step('curveSelect', point=[650, 540])] + sample_steps('curveMove', 'curve-1024', delta=lambda i: 1 if i % 2 == 0 else -1)
effect_steps = [step('open', input='effects'), step('tool', value='hand'),
                step('viewport', width=800, height=600), step('actualSize'), step('center'), step('stylesOpen')]
effect_steps += sample_steps('effectPreview', 'effect-preview', value=lambda i: 9 if i % 2 == 0 else 11)
effect_steps += [step('stylesClose')]
pan_steps = [step('open', input='eight'), step('tool', value='hand'),
             step('viewport', width=800, height=600), step('actualSize'), step('center')]
pan_steps += sample_steps('pan', 'pan', delta=lambda i: [8, 4] if i % 2 == 0 else [-8, -4])
pan_steps += sample_steps('zoom', 'zoom', angle=lambda i: 120 if i % 2 == 0 else -120)


def file_steps():
    result = [step('open', input='largeProject'), step('tool', value='hand'), step('viewport', width=800, height=600), step('actualSize'), step('center', point=[6000,4000])]
    for warmup in (True, False):
        result += [step('import', input='largePng', label='import-96mp', warmup=warmup), step('undo')]
    for op, label, suffix in [('save', 'save-96mp', '.ccompx'), ('export', 'export-96mp', '.png')]:
        for warmup in (True, False):
            result.append(step(op, output=('warmup' if warmup else 'sample') + '-' + op + suffix, label=label, warmup=warmup))
    return result


schedule = []
if arguments.scope in ('startup', 'all'):
    for index in range(7):
        for host in ('webview', 'native') if index % 2 == 0 else ('native', 'webview'):
            schedule.append((f'startup-{index}-{host}', host, [step('startup', label='startup', warmup=False), step('editProof')], {}))
if arguments.scope in ('interactive', 'all'):
    for name, steps, hosts, keys in [('curve', curve_steps, ('webview', 'native'), ('curve',)),
                                    ('effect', effect_steps, ('native', 'webview'), ('effects',)),
                                    ('pan-zoom', pan_steps, ('webview', 'native'), ('eight',))]:
        for host in hosts:
            schedule.append((name + '-' + host, host, steps, {key: inputs[key] for key in keys}))
if arguments.scope in ('files', 'all'):
    for index in range(1 if arguments.calibrate_files else arguments.file_pairs):
        for host in ('native', 'webview') if arguments.calibrate_files else (('webview', 'native') if index % 2 == 0 else ('native', 'webview')):
            schedule.append((f'files-{index}-{host}', host, file_steps(), {key: inputs[key] for key in ('largeProject', 'largePng')}))
(out / 'protocol.json').write_text(json.dumps({'schema': 1, 'thresholds': {'p50Ratio': 1.25, 'p50Ms': 50, 'p95Ratio': 1.5, 'p95Ms': 100},
    'quantiles': 'Linear interpolation at (n-1)*p; startup sample 0 separate, remaining 6; all raw values retained.',
    'startup': 'Kernel process creation to internal UI-ready epoch; subsequent real edit and undo prove usability. Old home vs native initial blank is recorded, not hidden. Old observer uses startup-hidden plus two animation frames, native uses current GL frameSwapped.',
    'temporaryOwnership': 'Native and all editor storage must be empty. Separately record only CRX3 runtime BITS files inside a directory naming an observed old msedgewebview2.exe PID; preserve bytes/SHA and flag the baseline residue. Unknown residuals fail. First unclassified failure retained; formal file group restarts in full.',
    'memory': '200ms sampled sums of product process trees; historical per-process peaks also retained. Old Node test controller excluded; no claim that sampled peaks bound all transients.',
    'fileEndpoint': 'Actual file-dialog acceptance/command invocation to atomic output and task drain; readability confirmation included; full independent pixel verification is outside latency.',
    'inputs': inputs, 'schedule': [{'name': name, 'host': host, 'steps': steps} for name, host, steps, _ in schedule]}, ensure_ascii=False, indent=2), encoding='utf-8')
measurements = {}
completed = []


def run(name, host, steps, selected_inputs):
    folder = out / name
    folder.mkdir()
    temporary = data_root / (name + '-temporary')
    temporary.mkdir()
    data = data_root / name
    plan = {'schema': 1, 'outputRoot': str(data), 'inputs': selected_inputs, 'steps': steps}
    if host == 'webview':
        plan.update(nativeExecutable=baseline['executable'], requireInternalStartup=True)
    plan_path = folder / 'plan.json'
    plan_path.write_text(json.dumps(plan), encoding='utf-8')
    command = [str(native), '--benchmark-plan', str(plan_path)] if host == 'native' else ['node', str(root / 'scripts/benchmark-webview.cjs'), str(plan_path)]
    samples = []
    disk_samples = []
    last_disk_sample = -1
    print(name, flush=True)
    with (folder / 'stdout.log').open('wb') as stdout, (folder / 'stderr.log').open('wb') as stderr:
        process = subprocess.Popen(command, env={**env, 'TEMP': str(temporary), 'TMP': str(temporary)}, stdout=stdout, stderr=stderr, creationflags=subprocess.CREATE_NO_WINDOW)
        (folder / 'process.json').write_text(json.dumps({'pid': process.pid, 'command': command}), encoding='utf-8')
        started = time.monotonic()
        while process.poll() is None:
            samples.append({'seconds': time.monotonic() - started, **memory.sample(process.pid, host == 'webview')})
            if time.monotonic() - started - last_disk_sample >= 1:
                last_disk_sample = time.monotonic() - started
                total = 0
                for base in (data, temporary):
                    for directory, _, names in os.walk(base):
                        for filename in names:
                            try:
                                total += os.stat(os.path.join(directory, filename)).st_size
                            except (FileNotFoundError, PermissionError):
                                pass
                disk_samples.append({'seconds': last_disk_sample, 'ownedOutputAndProfileAndTemporaryBytes': total})
            if time.monotonic() - started > 900:
                # Retain exact owned PID/command evidence for diagnosis rather than killing unrelated windows.
                raise TimeoutError(name + ': ' + str(process.pid))
            time.sleep(.2)
    (folder / 'memory.json').write_text(json.dumps(samples), encoding='utf-8')
    (folder / 'disk.json').write_text(json.dumps(disk_samples), encoding='utf-8')
    report = json.loads((data / 'result.json').read_text(encoding='utf-8'))
    assert process.returncode == 0 and report['passed'] and report['complete'], report
    assert len(report['results']) == len(steps), report
    residuals = []
    remaining = list(temporary.iterdir())
    if remaining:
        observed_browsers = {row['pid'] for sample in samples for row in sample['processes'] if row['executable'] == 'msedgewebview2.exe'}
        for directory in remaining:
            match = re.fullmatch(r'msedgeedge_BITS_(\d+)_\d+', directory.name)
            assert host == 'webview' and directory.is_dir() and match and int(match[1]) in observed_browsers, 'Unreleased editor temporary path: ' + str(directory)
            for file in directory.rglob('*'):
                if not file.is_file():
                    continue
                with file.open('rb') as handle:
                    header = handle.read(8)
                assert header == b'Cr24\x03\x00\x00\x00', 'Unexpected baseline runtime residual: ' + str(file)
                residuals.append({'path': str(file), 'bytes': file.stat().st_size, 'sha256': digest(file), 'ownerBrowserPid': int(match[1]), 'formatHeader': header.hex()})
        assert residuals, 'Unexpected empty runtime temporary directory'
    (folder / 'post-exit-temporary.json').write_text(json.dumps({'nativeEditorRequiredEmpty': True, 'baselineWebViewCrxResidues': residuals, 'note': 'Retained and reported; not a native-editor cleanup pass. Only CRX3 files attributed to an observed baseline browser PID are classified separately.'}, indent=2), encoding='utf-8')
    for row in report['results']:
        if row['op'] in ('curveMove', 'effectPreview', 'pan', 'zoom', 'import', 'save', 'export'):
            assert (row['viewportWidth'], row['viewportHeight']) == (800, 600), row
            if '96mp' in row.get('label',''):
                assert abs(row['zoom']-1)<1e-8 and abs(row['centerWorldX']-6000)<.01 and abs(row['centerWorldY']-4000)<.01, 'Different file benchmark camera: '+str(row)
        if not row.get('label') or row.get('warmup'):
            continue
        value = row['ms']
        if row['op'] == 'startup':
            births = [entry['createdEpochMs'] for sample in samples for entry in sample['processes'] if entry['pid'] in sample['rootPids'] and entry.get('createdEpochMs')]
            assert births and not row.get('transportIncluded', False)
            value = row['readyEpochMs'] - min(births)
            assert 0 < value < 60000, (value, row)
        measurements.setdefault(row['label'], {}).setdefault(host, []).append(value)
    completed.append({'name': name, 'host': host, 'data': str(data), 'passed': True})
    (out / 'progress.json').write_text(json.dumps({'completed': completed, 'measurements': measurements}, indent=2), encoding='utf-8')


try:
    for entry in schedule:
        run(*entry)
    for value in inputs.values():
        assert digest(value['path']) == value['sha256'], value
except Exception as error:
    (out / 'failure.json').write_text(json.dumps({'error': repr(error), 'completed': completed}, indent=2), encoding='utf-8')
    raise


def quantile(values, fraction):
    values = sorted(values)
    at = (len(values) - 1) * fraction
    lower = int(at)
    return values[lower] + (values[min(lower + 1, len(values) - 1)] - values[lower]) * (at - lower)


statistics = {}
warnings = []
for label, hosts in measurements.items():
    statistics[label] = {}
    for host, values in hosts.items():
        expected = 1 if arguments.calibrate_files else (7 if label == 'startup' else arguments.file_pairs if '96mp' in label else 30)
        assert len(values) == expected, (label, host, len(values))
        selected = values[1:] if label == 'startup' else values
        statistics[label][host] = {'rawMs': values, 'firstMs': values[0], 'p50': quantile(selected, .5), 'p95': quantile(selected, .95) if len(selected)>=5 else None, 'maximumMs': max(selected), 'sampleCount': len(selected)}
    old, new = statistics[label]['webview'], statistics[label]['native']
    for key, ratio, milliseconds in [('p50', 1.25, 50), ('p95', 1.5, 100)]:
        metric = 'maximumMs' if key=='p95' and new[key] is None else key
        if new[metric] > old[metric] * ratio and new[metric] - old[metric] > milliseconds:
            warnings.append({'operation': label, 'metric': metric, 'oldMs': old[metric], 'nativeMs': new[metric]})
(out / 'summary.json').write_text(json.dumps({'passedSampling': True, 'formalAcceptance': not arguments.calibrate_files, 'regressionWarnings': warnings, 'statistics': statistics,
    'scope': arguments.scope, 'filePairs': arguments.file_pairs, 'smallSamplePolicy': 'Below five samples: raw values and median, P95=null; same 1.5x/100ms tail warning applied to observed maxima.', 'independentOutputVerification': 'Pending outside timing; this report alone does not close full migration or capacity acceptance.',
    'completed': completed}, indent=2), encoding='utf-8')
print(out, flush=True)
print(json.dumps({'regressionWarnings': warnings, 'statistics': {label: {host: {key: value[key] for key in ('p50', 'p95')} | {'count': len(value['rawMs'])} for host, value in hosts.items()} for label, hosts in statistics.items()}}, indent=2), flush=True)
