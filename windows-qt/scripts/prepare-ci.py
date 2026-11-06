"""Prepare locked build dependencies and CI-only software OpenGL."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import urllib.request

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--opengl-only', action='store_true', help='Reuse the existing local SDK and native sources')
args = parser.parse_args()
if not args.opengl_only:
    for script in ('prepare-qt-locked.py', 'prepare-native-deps.py', 'prepare-skia.py'):
        subprocess.run([sys.executable, str(root / 'scripts' / script)], check=True)
lock = json.loads((root / 'third_party/ci-opengl-lock.json').read_text(encoding='utf-8'))
destination = root / '.tools/ci-opengl-26.2.6'
destination.mkdir(parents=True, exist_ok=True)
archive = destination / 'opengl.7z'
if not archive.is_file() or hashlib.sha256(archive.read_bytes()).hexdigest() != lock['sha256']:
    with urllib.request.urlopen(lock['url'], timeout=120) as response:
        data = response.read()
    if hashlib.sha256(data).hexdigest() != lock['sha256']:
        raise RuntimeError('CI OpenGL archive checksum mismatch')
    archive.write_bytes(data)
subprocess.run(['tar', '-xf', str(archive), '-C', str(destination)], check=True)
dll = destination / 'opengl32.dll'
if not dll.is_file():
    raise RuntimeError('CI OpenGL runtime is missing')
variables = {'QT_OPENGL': 'software', 'QT_OPENGL_DLL': str(dll.resolve()), 'QT_SCALE_FACTOR': '1'}
if os.environ.get('GITHUB_ENV'):
    with Path(os.environ['GITHUB_ENV']).open('a', encoding='utf-8') as output:
        for key, value in variables.items():
            output.write(key + '=' + value + '\n')
print(json.dumps(variables), flush=True)
