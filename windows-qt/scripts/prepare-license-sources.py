"""Collect official sources and verify SDK source-file checksums, with explicit metadata differences."""
import hashlib
import json
from pathlib import Path
import re
import tarfile
import urllib.request

root=Path(__file__).resolve().parents[1]
cache=root/'.tools/license-sources'
cache.mkdir(parents=True,exist_ok=True)
records=[]
lock=root/'third_party/qt-corresponding-source-lock.json'
expected_sources={item['module']:item for item in json.loads(lock.read_text(encoding='utf-8'))} if lock.exists() else {}
for module in ('qtbase','qtsvg','qtimageformats','qttranslations'):
    name=module+"-everywhere-src-6.11.3.tar.xz"
    url="https://download.qt.io/official_releases/qt/6.11/6.11.3/submodules/"+name
    archive=cache/name
    if not archive.exists():
        print("Downloading official source "+module,flush=True)
        temporary=archive.with_suffix(archive.suffix+".partial")
        with urllib.request.urlopen(url,timeout=60) as response,temporary.open("wb") as output:
            while block:=response.read(1024*1024):output.write(block)
        temporary.replace(archive)
    with archive.open('rb') as data:checksum=hashlib.file_digest(data,'sha256').hexdigest()
    if module in expected_sources and checksum!=expected_sources[module]['sha256']:raise RuntimeError('Pinned corresponding source archive checksum mismatch: '+module)
    sbom=root/".tools/sbom"/(module+"-6.11.3.spdx")
    text=sbom.read_text(encoding="utf-8")
    match=re.search(r"PackageDownloadLocation: git://[^\s]+@([0-9a-f]{40})",text)
    commit=match.group(1) if match else None
    source_sbom=root/".tools/sbom"/(module+"-6.11.3.source.spdx")
    checksums={}
    if source_sbom.exists():
        checksums={name.replace(chr(92),"/").removeprefix("./"):digest for name,digest in re.findall(r"FileName: (.+)\nSPDXID: .+\nFileChecksum: SHA1: ([0-9a-f]+)",source_sbom.read_text(encoding="utf-8"))}
    audit={"exactFiles":0,"lineEndingOnlyFiles":0,"metadataDifferences":[],"exportOmittedGitMetadata":[]}
    seen=set()
    copied=[]
    with tarfile.open(archive,'r:xz') as source:
        tags=[member for member in source.getmembers() if member.name.endswith('/.tag')]
        tag=source.extractfile(tags[0]).read().decode('ascii').strip() if len(tags)==1 else None
        for member in source.getmembers():
            relative=Path(*Path(member.name).parts[1:])
            if member.isfile() and relative.as_posix() in checksums:
                name=relative.as_posix();seen.add(name);data=source.extractfile(member).read();expected=checksums[name]
                if hashlib.sha1(data).hexdigest()==expected:audit["exactFiles"]+=1
                elif b"\0" not in data and hashlib.sha1(data.replace(b"\r\n",b"\n").replace(b"\n",b"\r\n")).hexdigest()==expected:audit["lineEndingOnlyFiles"]+=1
                elif name==".tag":audit["metadataDifferences"].append(name)
                else:raise RuntimeError("Library source differs from SDK source SBOM: "+module+"/"+name)
            if not member.isfile() or not relative.parts or relative.parts[0]!='LICENSES':continue
            destination=root/'licenses/Qt'/module/relative
            destination.parent.mkdir(parents=True,exist_ok=True)
            data=source.extractfile(member).read()
            if destination.exists() and destination.read_bytes()!=data:raise RuntimeError('Existing license text changed: '+str(destination))
            destination.write_bytes(data)
            copied.append(str(destination.relative_to(root)))
    missing=sorted(set(checksums)-seen)
    if any(Path(name).name not in (".gitignore",".gitattributes") for name in missing):raise RuntimeError("Source archive omits SDK files: "+str(missing))
    audit["exportOmittedGitMetadata"]=missing
    audit["hasOfficialSdkSourceChecksums"]=bool(checksums)
    record={'module':module,'version':'6.11.3','url':url,'archive':archive.name,'sha256':checksum,'bytes':archive.stat().st_size,'sdkSbomCommit':commit,'archiveCommit':tag,'sourceFileAudit':audit,'licenses':copied}
    records.append(record)
    print('Verified official source files '+module+' '+json.dumps(audit),flush=True)
(root/'third_party/qt-corresponding-source-lock.json').write_text(json.dumps(records,indent=2),encoding='utf-8')
print('Corresponding sources verified; no Qt runtime reinstallation.',flush=True)
