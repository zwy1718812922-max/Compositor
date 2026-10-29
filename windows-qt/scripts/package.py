"""Build an isolated native candidate; never run its installer or commit Git."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import zipfile

root=Path(__file__).resolve().parents[1]
workspace=root.parent
version=re.search(r'project\(CompositorNative VERSION ([0-9.]+)',(root/'CMakeLists.txt').read_text(encoding='utf-8')).group(1)
run=root/'dist'/('candidate-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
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
shutil.copy2(exe,payload/exe.name)
skia=json.loads((root/'third_party/skia-native-lock.json').read_text(encoding='utf-8'))
skia_dll=exe.parent/'libSkiaSharp.dll'
if digest(skia_dll)!=skia['runtimeSHA256']:raise RuntimeError('Built native Skia runtime checksum mismatch')
shutil.copy2(skia_dll,payload/skia_dll.name)
command('windeployqt',[root/'.tools/bin/windeployqt.exe','--release','--no-translations','--no-compiler-runtime','--no-opengl-sw','--dir',payload,payload/exe.name])
(payload/'qt.conf').write_text('[Paths]\nPrefix=.\nPlugins=.\nTranslations=translations\n',encoding='utf-8')
(payload/'translations').mkdir(exist_ok=True)
shutil.copy2(root/'.tools/translations/qtbase_zh_CN.qm',payload/'translations/qtbase_zh_CN.qm')

vswhere=Path(os.environ.get('ProgramFiles(x86)','C:/Program Files (x86)'))/'Microsoft Visual Studio/Installer/vswhere.exe'
vs=Path(command('vswhere',[vswhere,'-latest','-products','*','-requires','Microsoft.VisualStudio.Component.VC.Tools.x86.x64','-property','installationPath']).decode('utf-8-sig').strip())
crt_versions=sorted((vs/'VC/Redist/MSVC').glob('[0-9]*/x64/Microsoft.VC145.CRT'),key=lambda p:tuple(map(int,p.parts[-3].split('.'))))
if not crt_versions:raise RuntimeError('Release CRT distribution directory is missing')
crt=crt_versions[-1]
crt_records=[]
for f in sorted(crt.glob('*.dll')):
    shutil.copy2(f,payload/f.name)
    crt_records.append({'name':f.name,'source':str(f),'sha256':digest(f)})

copy_tree(root/'licenses',payload/'licenses')
shutil.copy2(root/'licenses/Compositor-MIT.txt',payload/'LICENSE.txt')
(payload/'licenses/MSVC/runtime-files.json').write_text(json.dumps(crt_records,indent=2),encoding='utf-8')
copy_tree(root/'ai',payload/'ai')
copy_tree(root/'docs',payload/'docs')
shutil.copytree(root/'automation',payload/'automation',ignore=shutil.ignore_patterns('node_modules','__pycache__'))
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
names=command('git-native-sources',['git','-C',workspace,'ls-files','--cached','--others','--exclude-standard','-z','--','windows-qt']).decode('utf-8').split('\0')
names=sorted(set(filter(None,names))|{'LICENSE','NATIVE_CPP_QT_MIGRATION.md','DEVELOPMENT_CONTEXT.md','docs/native-qt-rollback.md'})
with zipfile.ZipFile(sources/'Compositor-native-source.zip','x',zipfile.ZIP_DEFLATED) as archive:
    for name in names:
        file=(workspace/name).resolve()
        if not file.is_relative_to(workspace):raise RuntimeError('Source is outside the worktree')
        archive.write(file,name)

(payload/'运行界面预览.cmd').write_text('@echo off\nchcp 65001 >nul\nstart "" "%~dp0PrismPhotoStudio.exe" --profile "%~dp0PreviewProfile"\n',encoding='utf-8')
evidence_pointer=root/'validation/latest-dialog-ui.txt'
if evidence_pointer.is_file():
    evidence=Path(evidence_pointer.read_text(encoding='utf-8').strip())
    if (evidence/'UI示例.ccompx').is_file():
        (payload/'examples').mkdir()
        shutil.copy2(evidence/'UI示例.ccompx',payload/'examples/UI示例.ccompx')
(payload/'PACKAGE-STATUS.txt').write_text('Prism Photo Studio '+version+' native UI update\nSee docs/UI-RESTORATION-RESULT.md for scope, actual GUI evidence and remaining platform limits.\nArtifact verification is recorded beside the ZIP and Setup after packaging.\nThe packager does not install, change file associations, migrate profiles, commit or push.\n',encoding='utf-8')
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
