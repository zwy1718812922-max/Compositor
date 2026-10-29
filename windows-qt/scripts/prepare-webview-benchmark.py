"""Copy the frozen old payload into new evidence storage and add a readiness observer."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil

root = Path(__file__).resolve().parents[1]
source = Path('E:/Compositor/windows/dist/lite-unpacked')
folder = root / 'validation' / ('webview-baseline-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
assert not folder.exists()
payload = folder / 'payload'
shutil.copytree(source, payload, ignore=shutil.ignore_patterns('__pycache__', '*.pyc'))
manifest = []
for file in sorted(source.rglob('*')):
    if not file.is_file():
        continue
    relative = file.relative_to(source)
    if '__pycache__' in relative.parts or file.suffix == '.pyc':
        continue
    original = hashlib.file_digest(file.open('rb'), 'sha256').hexdigest()
    copied = hashlib.file_digest((payload / relative).open('rb'), 'sha256').hexdigest()
    assert original == copied
    manifest.append({'path': relative.as_posix(), 'sha256': original, 'bytes': file.stat().st_size})
observer = r"""// Test-only startup observation; it does not replace any editor operation.
(()=>{let observed=false;
 const check=()=>{const splash=document.getElementById('startup-screen');
  if(observed||!splash||!splash.hidden||document.body.getAttribute('aria-busy')==='true')return;
  observed=true;const hiddenEpochMs=performance.timeOrigin+performance.now();
  requestAnimationFrame(()=>requestAnimationFrame(()=>{window.__uiBenchmarkReady={hiddenEpochMs,readyEpochMs:performance.timeOrigin+performance.now(),dpr:devicePixelRatio};}));watch.disconnect();};
 const watch=new MutationObserver(check);watch.observe(document,{subtree:true,childList:true,attributes:true});check();})();
"""
script = payload / 'src/benchmark-ready-observer.js'
script.write_text(observer, encoding='utf-8')
index = payload / 'src/index.html'
original = index.read_bytes()
marker = b'<script type="module" src="app.js"></script>'
assert original.count(marker) == 1
index.write_bytes(original.replace(marker, b'<script src="benchmark-ready-observer.js"></script>\r\n  ' + marker))
report = {'schema': 1, 'source': str(source), 'payload': str(payload),
          'executable': str(next(payload.glob('Compositor*.exe'))), 'sourceFiles': manifest,
          'changes': [{'path': 'src/index.html', 'before': hashlib.sha256(original).hexdigest(),
                       'after': hashlib.sha256(index.read_bytes()).hexdigest()},
                      {'path': 'src/benchmark-ready-observer.js', 'sha256': hashlib.sha256(script.read_bytes()).hexdigest()}],
          'scope': 'Executable, DLLs and editor modules unchanged; only an extra document-ready observer in a private copy. No installation.'}
(folder / 'identity.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
(root / 'validation/latest-webview-benchmark-copy.txt').write_text(str(folder / 'identity.json'), encoding='utf-8')
print(folder, flush=True)
