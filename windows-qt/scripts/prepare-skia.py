"""Fetch the pinned native Skia C ABI, without installing .NET or changing the system."""
import hashlib
import json
from pathlib import Path
import urllib.request
import zipfile

root = Path(__file__).resolve().parents[1]
lock = json.loads((root / 'third_party/skia-native-lock.json').read_text(encoding='utf-8'))
destination = root / '.tools' / ('skia-native-' + lock['version'])
destination.mkdir(parents=True, exist_ok=True)

def fetch(path, url, expected):
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        path.parent.mkdir(parents=True, exist_ok=True)
        request = urllib.request.Request(url, headers={'User-Agent': 'Compositor-native-build'})
        with urllib.request.urlopen(request, timeout=60) as response:
            data = response.read()
        if hashlib.sha256(data).hexdigest() != expected:
            raise RuntimeError('Skia dependency checksum mismatch: ' + path.name)
        path.write_bytes(data)

archive = destination / 'native.nupkg'
fetch(archive, lock['packageURL'], lock['packageSHA256'])
with zipfile.ZipFile(archive) as package:
    for source, target in [('runtimes/win-x64/native/libSkiaSharp.dll', 'libSkiaSharp.dll'),
                           ('LICENSE.txt', 'SkiaSharp-MIT.txt'),
                           ('THIRD-PARTY-NOTICES.txt', 'THIRD-PARTY-NOTICES.txt')]:
        (destination / target).write_bytes(package.read(source))
assert hashlib.sha256((destination / 'libSkiaSharp.dll').read_bytes()).hexdigest() == lock['runtimeSHA256']
for entry in lock['headers']:
    fetch(destination / entry['path'], entry['url'], entry['sha256'])
print('Verified native Skia C ABI ' + lock['version'], flush=True)
