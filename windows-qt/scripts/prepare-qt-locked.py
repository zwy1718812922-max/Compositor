"""Prepare the exact Qt SDK recorded in qt-sdk-lock.json, without a system installer."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import subprocess
import urllib.parse
import urllib.request

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--tools-root', type=Path, default=root / '.tools')
args = parser.parse_args()
tools = args.tools_root.resolve()
tools.mkdir(parents=True, exist_ok=True)
records = json.loads((root / 'third_party/qt-sdk-lock.json').read_text(encoding='utf-8'))
if len(records) != 4:
    raise RuntimeError('Expected the four locked Qt SDK archives')
for entry in records:
    name = Path(urllib.parse.urlparse(entry['url']).path).name.removeprefix(entry['version'])
    target = tools / name
    if not target.is_file() or hashlib.sha256(target.read_bytes()).hexdigest() != entry['sha256']:
        partial = target.with_suffix('.download')
        request = urllib.request.Request(entry['url'], headers={'User-Agent': 'Compositor-native-build'})
        print('Downloading ' + name, flush=True)
        with urllib.request.urlopen(request, timeout=120) as response, partial.open('wb') as output:
            while chunk := response.read(1024 * 1024):
                output.write(chunk)
        if hashlib.sha256(partial.read_bytes()).hexdigest() != entry['sha256']:
            raise RuntimeError('Qt SDK SHA256 mismatch: ' + name)
        partial.replace(target)
    marker = tools / (name + '.extracted')
    if not marker.is_file() or marker.read_text(encoding='ascii').strip() != entry['sha256']:
        members = subprocess.check_output(['tar', '-tf', str(target)], text=True).splitlines()
        for member in members:
            path = PurePosixPath(member.replace('\\', '/'))
            if path.is_absolute() or '..' in path.parts or ':' in member:
                raise RuntimeError('Unsafe Qt SDK archive member')
        subprocess.run(['tar', '-xf', str(target), '-C', str(tools)], check=True)
        marker.write_text(entry['sha256'], encoding='ascii')
    print('Verified ' + name, flush=True)
for required in ('lib/cmake/Qt6/Qt6Config.cmake', 'bin/Qt6Core.dll', 'bin/windeployqt.exe', 'translations/qtbase_zh_CN.qm'):
    if not (tools / required).is_file():
        raise RuntimeError('Qt SDK is incomplete: ' + required)
(tools / 'qt-download-lock.json').write_text(json.dumps(records, indent=2), encoding='utf-8')
