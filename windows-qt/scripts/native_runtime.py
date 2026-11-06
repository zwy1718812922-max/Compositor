"""Stage only the native application runtime; never install or create an archive."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess


def digest(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def stage_runtime(executable, destination, root, log_directory):
    executable, destination, root = map(Path, (executable, destination, root))
    destination.mkdir(parents=True, exist_ok=True)
    log_directory = Path(log_directory)
    log_directory.mkdir(parents=True, exist_ok=True)
    lock = json.loads((root / 'third_party/skia-native-lock.json').read_text(encoding='utf-8'))
    if digest(executable.parent / 'libSkiaSharp.dll') != lock['runtimeSHA256']:
        raise RuntimeError('Built Skia runtime checksum mismatch')
    for name in (executable.name, 'libSkiaSharp.dll', 'qtadvanceddocking-qt6.dll'):
        shutil.copy2(executable.parent / name, destination / name)
    env = os.environ.copy()
    env['PATH'] = str(root / '.tools/bin') + os.pathsep + env.get('PATH', '')
    result = subprocess.run([str(root / '.tools/bin/windeployqt.exe'), '--release', '--no-translations', '--no-compiler-runtime', '--no-opengl-sw', '--dir', str(destination), str(destination / executable.name)], env=env, capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
    (log_directory / 'windeployqt.txt').write_bytes(result.stdout + result.stderr)
    result.check_returncode()
    (destination / 'qt.conf').write_text('[Paths]\nPrefix=.\nPlugins=.\nTranslations=translations\n', encoding='utf-8')
    (destination / 'translations').mkdir(exist_ok=True)
    shutil.copy2(root / '.tools/translations/qtbase_zh_CN.qm', destination / 'translations/qtbase_zh_CN.qm')
    vswhere = Path(os.environ.get('ProgramFiles(x86)', 'C:/Program Files (x86)')) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    vs = Path(subprocess.check_output([str(vswhere), '-latest', '-products', '*', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath'], creationflags=subprocess.CREATE_NO_WINDOW).decode('utf-8-sig').strip())
    versions = sorted((vs / 'VC/Redist/MSVC').glob('[0-9]*/x64/Microsoft.VC145.CRT'), key=lambda path: tuple(map(int, path.parts[-3].split('.'))))
    if not versions:
        raise RuntimeError('Release CRT distribution directory is missing')
    records = []
    for file in sorted(versions[-1].glob('*.dll')):
        shutil.copy2(file, destination / file.name)
        records.append({'name': file.name, 'source': str(file), 'sha256': digest(file)})
    return records
