"""Extract and exercise a native candidate without running its installer."""
import base64
import ctypes
from ctypes import wintypes
import datetime
import hashlib
import io
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import struct
import subprocess
import sys
import time
import zipfile
from PIL import Image

root=Path(__file__).resolve().parents[1]
candidate=Path(sys.argv[1]).resolve()
package=json.loads((candidate/'package.json').read_text(encoding='utf-8'))
out=root/'validation'/('package-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
out.mkdir()
isolated=Path(os.environ['TEMP'])/'Compositor-qt-validation'/out.name
isolated.mkdir(parents=True)
node=shutil.which('node')
assert node,'The optional MCP verification requires the existing Node executable'
env=os.environ.copy()
env['PATH']=os.environ['WINDIR']+'/System32;'+os.environ['WINDIR']
for name in ('QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','QML2_IMPORT_PATH','QT_QPA_PLATFORM','COMPOSITOR_AUTOMATION_PIPE','COMPOSITOR_AUTOMATION_TOKEN','COMPOSITOR_PROFILE'):
    env.pop(name,None)
env.update({'TEMP':str(isolated),'TMP':str(isolated)})

def digest(file):
    with Path(file).open('rb') as stream:return hashlib.file_digest(stream,'sha256').hexdigest()

def execute(name,args,environment=env,timeout=90):
    args=list(map(str,args))
    if Path(args[0]).stem.lower()=='powershell':args[-1]='[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false);'+args[-1]
    result=subprocess.run(args,cwd=isolated,env=environment,capture_output=True,timeout=timeout,creationflags=subprocess.CREATE_NO_WINDOW)
    (out/(name+'.stdout.log')).write_bytes(result.stdout)
    (out/(name+'.stderr.log')).write_bytes(result.stderr)
    assert result.returncode==0,name+': '+result.stderr.decode('utf-8','replace')[-1000:]
    return result.stdout

def checked_unpack_zip(archive,destination):
    with zipfile.ZipFile(archive) as source:
        for member in source.namelist():
            assert (destination/member).resolve().is_relative_to(destination.resolve()),'Archive traversal'
        source.extractall(destination)

def modules(pid):
    kernel=ctypes.WinDLL('kernel32',use_last_error=True)
    psapi=ctypes.WinDLL('psapi',use_last_error=True)
    kernel.OpenProcess.restype=wintypes.HANDLE
    kernel.CloseHandle.argtypes=[wintypes.HANDLE]
    psapi.EnumProcessModulesEx.argtypes=[wintypes.HANDLE,ctypes.POINTER(wintypes.HMODULE),wintypes.DWORD,ctypes.POINTER(wintypes.DWORD),wintypes.DWORD]
    psapi.GetModuleFileNameExW.argtypes=[wintypes.HANDLE,wintypes.HMODULE,wintypes.LPWSTR,wintypes.DWORD]
    handle=kernel.OpenProcess(0x410,False,pid)
    assert handle,'Cannot inspect owned native process'
    try:
        array=(wintypes.HMODULE*1024)();size=wintypes.DWORD()
        assert psapi.EnumProcessModulesEx(handle,array,ctypes.sizeof(array),ctypes.byref(size),3)
        assert size.value<=ctypes.sizeof(array)
        result=[]
        for module in array[:size.value//ctypes.sizeof(wintypes.HMODULE)]:
            buffer=ctypes.create_unicode_buffer(32768)
            assert psapi.GetModuleFileNameExW(handle,module,buffer,len(buffer))
            result.append(buffer.value)
        return result
    finally:kernel.CloseHandle(handle)

def pe(file):
    data=file.read_bytes();offset=struct.unpack_from('<I',data,0x3c)[0]
    assert data[offset:offset+4]==b'PE\0\0'
    machine,count=struct.unpack_from('<HH',data,offset+4)
    optional_size=struct.unpack_from('<H',data,offset+20)[0]
    assert machine==0x8664,'Native payload contains a non-x64 PE: '+str(file)
    optional=offset+24;assert struct.unpack_from('<H',data,optional)[0]==0x20b
    sections=[]
    for index in range(count):
        position=optional+optional_size+40*index
        virtual_size,virtual_address,raw_size,raw=struct.unpack_from('<IIII',data,position+8)
        sections.append((virtual_address,max(virtual_size,raw_size),raw))
    def rva(value):
        for address,size,raw in sections:
            if address<=value<address+size:return raw+value-address
        return value
    address=struct.unpack_from('<I',data,optional+112+8)[0]
    imports=[]
    if address:
        position=rva(address)
        while any(data[position:position+20]):
            name=rva(struct.unpack_from('<I',data,position+12)[0]);imports.append(data[name:data.index(b'\0',name)].decode('ascii'));position+=20
    return {'machine':'x64','imports':imports}

summary={'passed':False,'installed':False,'candidate':str(candidate),'isolatedRoot':str(isolated),'scope':'Candidate extraction, actual native runtime, unchanged legacy input, atomic roundtrip/render, packaged optional MCP, loaded modules and PE imports; not full feature/performance acceptance.'}
legacy=Path(os.environ['LOCALAPPDATA'])/'Programs/CompositorZH-Lite'
formal=next(legacy.glob('Compositor*.exe'),legacy/'Compositor.exe')
before_formal=digest(formal) if formal.is_file() else None
print(out,flush=True)
try:
    for artifact in package['artifacts']:assert digest(candidate/artifact['name'])==artifact['sha256']
    portable=next(candidate.glob('*.zip'));checked_unpack_zip(portable,isolated/'portable')
    payload=isolated/'portable/Compositor-Native'
    receipt=json.loads((payload/'payload-manifest.json').read_text(encoding='utf-8'))
    for entry in receipt['files']:assert digest(payload/entry['path'])==entry['sha256'],entry['path']
    seven=root/'.tools/package-verification/7zip-26.05/7z.exe'
    installer=next(candidate.glob('*Setup.exe'))
    execute('extract-installer',[seven,'x',installer,'-o'+str(isolated/'installer'),'-y'])
    for entry in receipt['files']:assert digest(isolated/'installer'/entry['path'])==entry['sha256'],'Installer differs: '+entry['path']
    assert digest(isolated/'installer/payload-manifest.json')==digest(payload/'payload-manifest.json')
    exe=payload/'PrismPhotoStudio.exe'
    assert digest(exe)==receipt['executableSHA256']
    skia=json.loads((payload/'source/skia-native-lock.json').read_text(encoding='utf-8'))
    assert digest(payload/'libSkiaSharp.dll')==skia['runtimeSHA256']
    for notice in ('SkiaSharp-MIT.txt','Skia-BSD.txt','THIRD-PARTY-NOTICES.txt'):
        assert (payload/'licenses/Skia'/notice).stat().st_size>100
    diagnostics=json.loads(execute('diagnostics',[exe,'--diagnostics']).decode('utf-8'))
    assert diagnostics['version']==package['version'] and diagnostics['platform']=='windows'
    assert diagnostics['chineseQtTranslations']
    assert 'CompositorNative' in diagnostics['defaultProfile']
    summary['diagnostics']=diagnostics
    version_script='(Get-Item -LiteralPath '+"'"+str(exe).replace("'","''")+"'"+').VersionInfo | Select-Object FileVersion,ProductVersion | ConvertTo-Json -Compress'
    versions=json.loads(execute('version',['powershell','-NoProfile','-Command',version_script]).decode('utf-8-sig'))
    assert versions['ProductVersion']==package['version'] and versions['FileVersion']==package['version']+'.0'
    summary['peVersion']=versions
    pe_files={f.relative_to(payload).as_posix():pe(f) for f in payload.rglob('*') if f.suffix.lower() in ('.exe','.dll')}
    for file,info in pe_files.items():assert not re.search('webview2|webengine|electron|chrome_elf|libcef',' '.join(info['imports']),re.I),file
    (out/'pe-dependencies.json').write_text(json.dumps(pe_files,indent=2),encoding='utf-8')

    fixture=root/'validation/compat-20261026-155106/v15.ccomp'
    original=fixture.read_bytes();source=isolated/'source.ccomp';source.write_bytes(original)
    execute('roundtrip',[exe,'--roundtrip',source,'--output',isolated/'roundtrip.ccompx'])
    execute('legacy-export',[exe,'--roundtrip',isolated/'roundtrip.ccompx','--output',isolated/'roundtrip.ccomp','--legacy'])
    old=json.loads(original);new=json.loads((isolated/'roundtrip.ccomp').read_text(encoding='utf-8'))
    assert new['version']==15 and new['width']==old['width'] and new['height']==old['height']
    def pixels(encoded):
        with Image.open(io.BytesIO(base64.b64decode(encoded.split(',',1)[1]))) as image:return image.convert('RGBA').tobytes()
    for a,b in zip(old['layers'],new['layers'],strict=True):
        for key,value in a.items():
            if key=='data':assert pixels(b[key])==pixels(value)
            elif key=='mask':
                for field,parameter in value.items():assert (pixels(b[key][field])==pixels(parameter) if field=='data' else b[key][field]==parameter)
            else:assert b[key]==value,(key,b.get(key),value)
    execute('render',[exe,'--render',isolated/'roundtrip.ccompx','--output',isolated/'output.png'])
    with Image.open(isolated/'output.png') as image:assert image.size==(128,96);assert image.getbbox()
    assert fixture.read_bytes()==original and source.read_bytes()==original

    # Exercise the actual shipped launcher, including its Qt --profile argument.
    profile=isolated/'launcher-profile'
    started=subprocess.Popen([node,str(payload/'automation/mcp/launch.mjs'),'--profile',str(profile)],cwd=payload,env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,creationflags=subprocess.CREATE_NO_WINDOW)
    config_bytes,errors=started.communicate(timeout=45)
    assert started.returncode==0,errors.decode('utf-8','replace')
    config=json.loads(config_bytes)['mcpServers']['compositor'];assert Path(config['args'][0]).is_relative_to(payload)
    query=f"Get-CimInstance Win32_Process -Filter 'ParentProcessId = {started.pid}' | Select-Object ProcessId,ExecutablePath,CommandLine | ConvertTo-Json -Compress"
    children=json.loads(execute('launcher-child',['powershell','-NoProfile','-Command',query]).decode('utf-8-sig'))
    children=children if isinstance(children,list) else [children]
    children=[child for child in children if child['ExecutablePath'] and Path(child['ExecutablePath']).resolve()==exe.resolve() and str(profile) in child['CommandLine']]
    assert len(children)==1,'Cannot establish launcher-owned native PID'
    child=children[0];pid=child['ProcessId']
    (out/'owned-host.json').write_text(json.dumps({'pid':pid,'executable':str(exe),'profile':str(profile),'arguments':child['CommandLine'],'token':'redacted'},indent=2),encoding='utf-8')
    handle=None
    try:
        assert profile.is_dir(),'Launcher did not create its isolated profile'
        loaded=modules(pid);(out/'loaded-modules.json').write_text(json.dumps(loaded,indent=2),encoding='utf-8')
        for name in loaded:
            assert not re.search('webview2|webengine|electron|chrome_elf|libcef',Path(name).name,re.I)
            resolved=Path(name).resolve()
            assert resolved.is_relative_to(payload) or resolved.is_relative_to(Path(os.environ['WINDIR']).resolve()),'Runtime loaded a non-package dependency: '+name
        assert any(Path(name).name.lower()=='qwindows.dll' for name in loaded)
        assert any(Path(name).name.lower()=='qt6widgets.dll' for name in loaded)
        assert any(Path(name).name.lower()=='libskiasharp.dll' for name in loaded)
        assert not any(Path(name).name.lower() in ('clr.dll','coreclr.dll','mscoree.dll') for name in loaded)
        client_env=env|config['env']
        execute('mcp',[node,root/'scripts/verify-automation.mjs',out/'mcp-results.json',payload/'automation/mcp'],client_env)
        summary['mcp']=json.loads((out/'mcp-results.json').read_text(encoding='utf-8'))
    finally:
        kernel=ctypes.WinDLL('kernel32',use_last_error=True);kernel.OpenProcess.restype=wintypes.HANDLE;kernel.TerminateProcess.argtypes=[wintypes.HANDLE,wintypes.UINT];kernel.CloseHandle.argtypes=[wintypes.HANDLE]
        handle=kernel.OpenProcess(0x100001,False,pid)
        if handle:
            kernel.TerminateProcess(handle,0);kernel.WaitForSingleObject.argtypes=[wintypes.HANDLE,wintypes.DWORD];kernel.WaitForSingleObject(handle,10000);kernel.CloseHandle(handle)
    assert before_formal==(digest(formal) if formal.is_file() else None),'Formal application changed'
    summary.update({'passed':True,'payloadFilesVerified':len(receipt['files']),'peFiles':len(pe_files),'installerExtractedNotExecuted':True,'formalApplicationUnchanged':True})
except Exception as error:
    summary['error']=str(error)
    raise
finally:
    (out/'summary.json').write_text(json.dumps(summary,indent=2),encoding='utf-8')
print(json.dumps({'passed':True,'evidence':str(out)}),flush=True)
