"""Fetch the minimal official Qt SDK into the project, without a system installer."""
import hashlib
import json
from pathlib import Path
import subprocess
import re
import urllib.request
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / '.tools'
BASE = 'https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6113/qt6_6113_msvc2022_64/'
TOOLS.mkdir(exist_ok=True)
with urllib.request.urlopen(BASE + 'Updates.xml', timeout=45) as response:
    metadata = response.read()
(TOOLS / 'Updates.xml').write_bytes(metadata)
packages = ET.fromstring(metadata)
records = []
for package in packages.findall('PackageUpdate'):
    name = package.findtext('Name')
    if name not in ['qt.qt6.6113.win64_msvc2022_64', 'qt.qt6.6113.addons.qtimageformats.win64_msvc2022_64']:
        continue
    version = package.findtext('Version')
    for archive in package.findtext('DownloadableArchives', '').split(','):
        archive = archive.strip()
        if not archive.startswith(('qtbase-', 'qtsvg-', 'qtimageformats-', 'qttranslations-')):
            continue
        url = BASE + name + '/' + version + archive
        target = TOOLS / archive
        with urllib.request.urlopen(url + '.sha1', timeout=45) as response:
            expected = response.read().decode('ascii').split()[0]
        valid = target.exists() and hashlib.sha1(target.read_bytes()).hexdigest() == expected
        if not valid:
            print('Downloading ' + archive, flush=True)
            with urllib.request.urlopen(url + '?mirrorlist', timeout=30) as response:
                mirrors = re.findall(r'href="(https://[^\"]+\.7z)"', response.read().decode())
            for candidate in mirrors[:4] + [url]:
                try:
                    with urllib.request.urlopen(candidate, timeout=45) as response, target.open('wb') as dest:
                        total = 0
                        while chunk := response.read(1024 * 1024):
                            dest.write(chunk)
                            total += len(chunk)
                            if total % (16 * 1024 * 1024) == 0:
                                print(f'  {total // (1024 * 1024)} MiB', flush=True)
                    break
                except Exception as error:
                    print('Mirror failed: ' + type(error).__name__, flush=True)
            else:
                raise RuntimeError('All official Qt mirrors failed')
        data = target.read_bytes()
        if hashlib.sha1(data).hexdigest() != expected:
            raise RuntimeError('Qt archive SHA1 mismatch: ' + archive)
        records.append({'package': name, 'version': version, 'url': url, 'sha1': expected,
                        'sha256': hashlib.sha256(data).hexdigest(), 'bytes': len(data)})
        marker = TOOLS / (archive + '.extracted')
        extracted = not marker.exists()
        if extracted:
            subprocess.run(['tar', '-xf', str(target), '-C', str(TOOLS)], check=True)
            marker.write_text(records[-1]['sha256'], encoding='ascii')
        print(('Verified and extracted new ' if extracted else 'Verified existing ') + archive, flush=True)
(TOOLS / 'qt-download-lock.json').write_text(json.dumps(records, indent=2), encoding='utf-8')
print('Qt SDK preparation complete', flush=True)
