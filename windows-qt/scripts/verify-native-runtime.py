"""Verify a staged or installed app with system PATH and an isolated, synthetic project."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import re
import struct
import subprocess
from native_runtime import digest, stage_runtime

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output', required=True, type=Path)
parser.add_argument('--installed', type=Path, help='Verify this executable without copying or changing its installation')
args = parser.parse_args()
out = args.output.resolve()
out.mkdir(parents=True, exist_ok=True)
version = re.search(r'project\(CompositorNative VERSION ([0-9.]+)', (root / 'CMakeLists.txt').read_text(encoding='utf-8')).group(1)
executable = args.installed.resolve() if args.installed else out / 'runtime/PrismPhotoStudio.exe'
report = {'passed': False, 'complete': False, 'version': version, 'executable': str(executable), 'installedVerification': bool(args.installed)}
env = {key: value for key, value in os.environ.items() if not key.upper().startswith('COMPOSITOR_') and key not in ('QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH', 'QML2_IMPORT_PATH')}
env.update(PATH=os.environ['WINDIR'] + '/System32;' + os.environ['WINDIR'], QT_QPA_PLATFORM='windows', QT_SCALE_FACTOR='1')
ctypes.windll.kernel32.SetErrorMode(0x8003)


def execute(name, arguments, timeout=180):
    result = subprocess.run([str(executable), *map(str, arguments)], cwd=out, env=env, capture_output=True, timeout=timeout, creationflags=subprocess.CREATE_NO_WINDOW)
    (out / (name + '.stdout.txt')).write_bytes(result.stdout)
    (out / (name + '.stderr.txt')).write_bytes(result.stderr)
    if result.returncode:
        raise RuntimeError(name + ' failed: ' + hex(result.returncode & 0xffffffff))
    return result.stdout


def benchmark(name, source, steps):
    plan = {'schema': 1, 'outputRoot': str(out / name), 'inputs': {'input': {'path': str(source), 'sha256': digest(source)}}, 'steps': steps}
    path = out / (name + '-plan.json')
    path.write_text(json.dumps(plan), encoding='utf-8')
    execute(name, ['--benchmark-plan', path])
    result = json.loads((out / name / 'result.json').read_text(encoding='utf-8'))
    if not result['passed'] or not result['complete'] or len(result['results']) != len(steps):
        raise RuntimeError('Incomplete runtime benchmark: ' + name)
    return result


try:
    if not args.installed:
        stage_runtime(root / 'build/Release/Release/PrismPhotoStudio.exe', executable.parent, root, out)
    diagnostics = json.loads(execute('diagnostics', ['--diagnostics', '--profile', out / 'diagnostic-profile']))
    if diagnostics['version'] != version or not diagnostics['chineseQtTranslations']:
        raise RuntimeError('Runtime version or translations do not match the build')
    # A small original BMP requires no Python imaging dependencies or user artwork.
    width, height = 320, 240
    pixels = bytes(value for y in range(height) for x in range(width) for value in ((x * 3 + y) % 256, (y * 5) % 256, (x + y * 2) % 256))
    bitmap = struct.pack('<2sIHHI', b'BM', 54 + len(pixels), 0, 0, 54) + struct.pack('<IiiHHIIiiII', 40, width, height, 1, 24, 0, len(pixels), 2835, 2835, 0, 0) + pixels
    source = out / 'synthetic.bmp'
    source.write_bytes(bitmap)
    source_hash = digest(source)
    first = benchmark('edit-save', source, [{'op': 'startup'}, {'op': 'open', 'input': 'input'}, {'op': 'editProof'}, {'op': 'save', 'output': 'saved.ccompx'}])
    saved = out / 'edit-save/saved.ccompx'
    second = benchmark('reopen', saved, [{'op': 'startup'}, {'op': 'open', 'input': 'input'}, {'op': 'editProof'}])
    roundtrip = out / 'roundtrip.ccompx'
    execute('roundtrip', ['--roundtrip', saved, '--output', roundtrip, '--profile', out / 'cli-profile'])
    execute('render-saved', ['--render', saved, '--output', out / 'saved.png', '--profile', out / 'cli-profile'])
    execute('render-roundtrip', ['--render', roundtrip, '--output', out / 'roundtrip.png', '--profile', out / 'cli-profile'])
    if digest(out / 'saved.png') != digest(out / 'roundtrip.png') or digest(source) != source_hash:
        raise RuntimeError('Saved/reopened image differs or the source was modified')
    report.update(passed=True, complete=True, diagnostics=diagnostics, executableSHA256=digest(executable), qtadsSHA256=digest(executable.parent / 'qtadvanceddocking-qt6.dll'), sourceSHA256=source_hash, renderSHA256=digest(out / 'saved.png'), editSave=first['passed'], reopen=second['passed'], systemPathOnly=True)
except Exception as error:
    report['error'] = str(error)
    raise
finally:
    (out / 'summary.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps(report, ensure_ascii=False), flush=True)
