"""Pinned source dependencies; no downloaded third-party DLLs or system changes."""
import hashlib
import json
from pathlib import Path
import tarfile
import urllib.request

ROOT=Path(__file__).resolve().parents[1]
TOOLS=ROOT/'.tools'
SOURCES=TOOLS/'sources';SOURCES.mkdir(parents=True,exist_ok=True)
PACKAGES=[
 {'name':'LittleCMS','version':'2.19.1','url':'https://github.com/mm2/Little-CMS/releases/download/lcms2.19.1/lcms2-2.19.1.tar.gz','sha256':'bfc54f7bab59fbc921012014a8032e4cba4abd46db47d46b76416a8c0b2815c8','license':'MIT'},
 {'name':'zlib','version':'1.3.2','url':'https://zlib.net/zlib-1.3.2.tar.gz','sha256':'bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16','license':'Zlib'},
]
for package in PACKAGES:
 archive=TOOLS/package['url'].split('/')[-1]
 if not archive.exists() or hashlib.sha256(archive.read_bytes()).hexdigest()!=package['sha256']:
  print('Fetching '+package['name'],flush=True)
  urls=[package['url']]
  if package['name']=='zlib':urls+=['https://zlib.net/fossils/zlib-1.3.2.tar.gz','https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz']
  for url in urls:
   try:
    request=urllib.request.Request(url,headers={'User-Agent':'Compositor-native-build'})
    with urllib.request.urlopen(request,timeout=30) as response,archive.open('wb') as output:
     while chunk:=response.read(1024*1024):output.write(chunk)
    break
   except Exception as error:print('Download source failed: '+type(error).__name__,flush=True)
  else:raise RuntimeError('All official source download URLs failed')
 if hashlib.sha256(archive.read_bytes()).hexdigest()!=package['sha256']:raise RuntimeError('Source archive SHA256 mismatch')
 marker=archive.with_suffix(archive.suffix+'.extracted')
 if not marker.exists():
  with tarfile.open(archive) as source:source.extractall(SOURCES,filter='data')
  marker.write_text(package['sha256'],encoding='ascii')
 print('Verified '+package['name']+' '+package['version'],flush=True)
(ROOT/'third_party/native-source-lock.json').write_text(json.dumps(PACKAGES,indent=2),encoding='utf-8')
