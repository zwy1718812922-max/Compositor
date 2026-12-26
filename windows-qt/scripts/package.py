"""Build an isolated native candidate; never run its installer or commit Git."""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import zipfile
from native_runtime import stage_runtime

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--include-private-source',action='store_true',help='Include committed application source archive for internal archival')
parser.add_argument('--output-root',type=Path,help='Parent directory for a new isolated candidate folder')
args=parser.parse_args()

root=Path(__file__).resolve().parents[1]
workspace=root.parent
version=re.search(r'project\(CompositorNative VERSION ([0-9.]+)',(root/'CMakeLists.txt').read_text(encoding='utf-8')).group(1)
run=(args.output_root.resolve() if args.output_root else root/'dist')/('candidate-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
run.mkdir(parents=True)
payload=run/'Compositor-Native'
payload.mkdir()
env=os.environ.copy()
env['PATH']=str(root/'.tools/bin')+os.pathsep+env['PATH']

def digest(file):
    with Path(file).open('rb') as stream:return hashlib.file_digest(stream,'sha256').hexdigest()

def command(label,args):
    result=subprocess.run(list(map(str,args)),env=env,capture_output=True,creationflags=subprocess.CREATE_NO_WINDOW)
    (run/(label+'.stdout.log')).write_bytes(result.stdout)
    (run/(label+'.stderr.log')).write_bytes(result.stderr)
    if result.returncode:raise RuntimeError(label+' failed: '+result.stderr.decode('utf-8','replace')[-1500:])
    return result.stdout

def copy_tree(source,target):
    shutil.copytree(source,target,ignore=shutil.ignore_patterns('__pycache__','*.pyc','.cache'))

def record_files(directory):
    return [{'path':f.relative_to(directory).as_posix(),'bytes':f.stat().st_size,'sha256':digest(f)} for f in sorted(directory.rglob('*')) if f.is_file()]

def nsis(value):
    return str(value).replace('$','$$').replace('"','$\\"')

exe=root/'build/Release/Release/PrismPhotoStudio.exe'
if not exe.is_file():raise RuntimeError('Build Release before packaging')
(run/'source-manifest.json').write_text(json.dumps(record_files(root/'src'),indent=2),encoding='utf-8')
crt_records=stage_runtime(exe,payload,root,run)

copy_tree(root/'licenses',payload/'licenses')
shutil.copy2(root/'licenses/Compositor-MIT.txt',payload/'LICENSE.txt')
(payload/'licenses/MSVC/runtime-files.json').write_text(json.dumps([{k:v for k,v in item.items() if k!='source'} for item in crt_records],indent=2),encoding='utf-8')
shutil.copytree(root/'ai',payload/'ai',ignore=shutil.ignore_patterns('__pycache__','*.pyc','.cache','migration-source.json'))
(payload/'docs').mkdir()
for doc in ('windows-format-v19.md','windows-format-v20.md','windows-format-v21.md','windows-format-v22.md','windows-format-v23.md'):
    shutil.copy2(workspace/'docs'/doc,payload/'docs'/doc)
guide=(root/'docs/native-user-guide.md').read_text(encoding='utf-8')
guide=guide.replace('../../docs/windows-format-v23.md','windows-format-v23.md')
guide=guide.replace('../../docs/windows-format-v22.md','windows-format-v22.md')
guide=guide.replace('../../docs/windows-format-v21.md','windows-format-v21.md')
guide=guide.replace('(CURRENT_NATIVE_STATUS.md)','(https://github.com/zwy1718812922-max/Compositor/blob/windows-v'+version+'/windows-qt/docs/CURRENT_NATIVE_STATUS.md)')
guide=guide.replace('(feature-matrix.md)','(https://github.com/zwy1718812922-max/Compositor/blob/windows-v'+version+'/windows-qt/docs/feature-matrix.md)')
(payload/'docs/native-user-guide.md').write_text(guide,encoding='utf-8')
(payload/'docs/使用说明.txt').write_text('Prism Photo Studio '+version+'\n关闭程序后可覆盖安装已有原生版。用户工程与配置保存在程序目录之外。\n空格拖动平移画布，Alt+滚轮缩放。可选MCP自动化需Node.js。\n',encoding='utf-8')
shutil.copytree(root/'automation',payload/'automation',ignore=shutil.ignore_patterns('node_modules','__pycache__'))
(payload/'docs/compositor-mcp-ai-guide.md').write_text((root/'docs/compositor-mcp-ai-guide.md').read_text(encoding='utf-8').replace('产品0.12.0','产品'+version).replace('v16读写','v19/v20/v21/v22/v23读写'),encoding='utf-8')
# Copy the existing frozen companion dependencies, never link the package to a
# development directory or install the old application's dependency tree.
dependencies=Path(os.environ.get('COMPOSITOR_MCP_DEPENDENCIES',str(workspace.parent/'Compositor/windows/mcp/node_modules')))
lock=json.loads((root/'automation/mcp/package.json').read_text(encoding='utf-8'))['dependencies']
for name,expected in lock.items():
    package=json.loads((dependencies/name/'package.json').read_text(encoding='utf-8'))
    if package['version']!=expected:raise RuntimeError('Companion dependency identity differs: '+name)
copy_tree(dependencies,payload/'automation/mcp/node_modules')

sources=payload/'source'
sources.mkdir()
for entry in json.loads((root/'third_party/qt-corresponding-source-lock.json').read_text(encoding='utf-8')):
    archive=root/'.tools/license-sources'/entry['archive']
    if digest(archive)!=entry['sha256']:raise RuntimeError('Qt corresponding source checksum mismatch')
    shutil.copy2(archive,sources/archive.name)
copy_tree(root/'.tools/sbom',sources/'qt-sdk-sbom')
copy_tree(root/'.tools/mkspecs',sources/'qt-sdk-mkspecs')
for name in ('qt-corresponding-source-lock.json','qt-sdk-lock.json','skia-native-lock.json'):
    shutil.copy2(root/'third_party'/name,sources/name)
copy_tree(root/'third_party/qtads',sources/'qtads')
if args.include_private_source:
    command('git-native-sources',['git','-C',workspace,'archive','--format=zip','--output',sources/'Compositor-native-source.zip','HEAD','--','windows-qt','LICENSE'])

(payload/'运行界面预览.cmd').write_text('@echo off\nchcp 65001 >nul\nstart "" "%~dp0PrismPhotoStudio.exe" --profile "%~dp0PreviewProfile"\n',encoding='utf-8')
(payload/'PACKAGE-STATUS.txt').write_text('Prism Photo Studio '+version+' Windows x64 installer\nApplication source archive and internal development documents are excluded by default.\nThird-party licenses and corresponding library sources are included.\n',encoding='utf-8')
notice=payload/'licenses/THIRD_PARTY_NOTICES.md'
if notice.is_file():
    text=notice.read_text(encoding='utf-8').replace('E:/Compositor-qt/windows-qt/third_party/qtads','source/qtads').replace('(kept once, not copied into every preview)','(included in this installer)')
    notice.write_text(text,encoding='utf-8')
receipt={'product':'CompositorNative','version':version,'state':'candidate_unverified','executableSHA256':digest(payload/exe.name),'files':record_files(payload)}
(payload/'payload-manifest.json').write_text(json.dumps(receipt,indent=2),encoding='utf-8')
files=record_files(payload)
if any(re.search(r'webview2|webengine|electron|chrome_elf|libcef',f['path'],re.I) for f in files if f['path'].lower().endswith(('.exe','.dll','.pak'))):raise RuntimeError('A browser runtime entered the payload')

# Uninstall only exact payload files. Unknown files and external user profiles
# are preserved; remove directories only when empty.
install=[]
previous=None
for f in files:
    relative=Path(f['path'])
    directory=relative.parent.as_posix().replace('/','\\')
    if directory!=previous:
        install.append('SetOutPath "$INSTDIR'+('\\'+nsis(directory) if directory!='.' else '')+'"')
        previous=directory
    install.append('File "'+nsis(payload/relative)+'"')
uninstall=['Delete "$INSTDIR\\'+nsis(f['path'].replace('/','\\'))+'"' for f in files]
directories=sorted({parent for f in files for parent in Path(f['path']).parents if str(parent)!='.'},key=lambda p:(-len(p.parts),str(p)))
uninstall+=['RMDir "$INSTDIR\\'+nsis(str(p))+'"' for p in directories]
install_file,uninstall_file=run/'install-payload.nsh',run/'uninstall-payload.nsh'
install_file.write_text('\n'.join(install)+'\n',encoding='utf-8-sig')
uninstall_file.write_text('\n'.join(uninstall)+'\n',encoding='utf-8-sig')
compiler_candidates=sorted((Path(os.environ['LOCALAPPDATA'])/'electron-builder/Cache').glob('nsis-*/**/Bin/makensis.exe'))
for extra in (root/'validation/github-release-0.18.22/nsis/Bin/makensis.exe',Path(shutil.which('makensis') or '')):
    if extra.name and extra.is_file():compiler_candidates.append(extra)
if not compiler_candidates:raise RuntimeError('Existing NSIS compiler missing; no system installation attempted')
setup=run/('PrismPhotoStudio-'+version+'-x64-Native-Setup.exe')
command('nsis',[compiler_candidates[-1],'/INPUTCHARSET','UTF8','/DVERSION='+version,'/DSETUP_PATH='+str(setup),'/DPAYLOAD_DIR='+str(payload),'/DPAYLOAD_INSTALL='+str(install_file),'/DPAYLOAD_UNINSTALL='+str(uninstall_file),root/'scripts/installer.nsi'])
portable=run/('PrismPhotoStudio-'+version+'-x64-Native.zip')
with zipfile.ZipFile(portable,'x',zipfile.ZIP_DEFLATED) as archive:
    for f in files:archive.write(payload/f['path'],payload.name+'/'+f['path'])
artifacts=[{'name':file.name,'bytes':file.stat().st_size,'sha256':digest(file)} for file in (portable,setup)]
(run/'SHA256SUMS.txt').write_text(''.join(f"{f['sha256']}  {f['name']}\n" for f in artifacts),encoding='ascii')
(run/'package.json').write_text(json.dumps({'version':version,'state':'candidate_unverified','payload':str(payload),'artifacts':artifacts,'installed':False,'scope':'Artifacts built; isolated runtime and installer extraction still required. Full migration acceptance remains separate.'},indent=2),encoding='utf-8')
print(run,flush=True)
