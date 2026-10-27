"""Actual 96MP native filter lifecycle; all large artifacts stay in a new C root."""
import ctypes
from ctypes import wintypes
import datetime,hashlib,json,os,subprocess,sys,time
from pathlib import Path
root=Path(__file__).resolve().parents[1]
source=Path(sys.argv[1]).resolve()
name='filter-capacity-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
out=root/'validation'/name;out.mkdir()
large=Path('C:/Compositor-qt-validation')/name;large.mkdir(parents=True)
cache=large/'temporary';cache.mkdir()
def digest(path):
 with path.open('rb') as stream:return hashlib.file_digest(stream,'sha256').hexdigest()
before=digest(source)
assert before=='9d6ff6f21949548ea41d8041ac6104cf11ee0259812afdbf9b8a640065faddce','Use the protected generated capacity project'
binary=root/'build/Release/Release/filter_capacity_fixture.exe'
identity=[{'path':str(p.relative_to(root)),'sha256':digest(p)} for folder in ['src','tests','scripts'] for p in sorted((root/folder).rglob('*')) if p.is_file() and '__pycache__' not in p.parts]
(out/'source-manifest.json').write_text(json.dumps({'files':identity,'binarySHA256':digest(binary),'cmakeSHA256':digest(root/'CMakeLists.txt')},indent=2),encoding='utf-8')
env=os.environ.copy();env.update(PATH=str(root/'.tools/bin')+os.pathsep+env['PATH'],QT_QPA_PLATFORM='offscreen',TEMP=str(cache),TMP=str(cache))
class Counters(ctypes.Structure):
 _fields_=[('cb',wintypes.DWORD),('PageFaultCount',wintypes.DWORD)]+[(n,ctypes.c_size_t) for n in ['PeakWorkingSetSize','WorkingSetSize','QuotaPeakPagedPoolUsage','QuotaPagedPoolUsage','QuotaPeakNonPagedPoolUsage','QuotaNonPagedPoolUsage','PagefileUsage','PeakPagefileUsage']]
summary={'passed':False,'inputSHA256':before,'dataRoot':str(large/'data'),'temporaryRoot':str(cache),'scope':'Real native 96MP editable filter UI/cancel/save/reopen/full export/source preservation and release. Independent export pixels must be verified separately; no fair performance claim.'}
print(out,flush=True);print(large,flush=True)
try:
 command=[str(binary),str(source),str(large/'data')];start=time.monotonic();peak=0
 with (out/'stdout.log').open('wb') as stdout,(out/'stderr.log').open('wb') as stderr:
  process=subprocess.Popen(command,env=env,stdout=stdout,stderr=stderr,creationflags=subprocess.CREATE_NO_WINDOW)
  (out/'process.json').write_text(json.dumps({'pid':process.pid,'command':command,'sha256':digest(binary)},indent=2),encoding='utf-8')
  try:
   while process.poll() is None:
    counters=Counters();counters.cb=ctypes.sizeof(counters)
    if ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(process._handle)),ctypes.byref(counters),counters.cb):peak=max(peak,counters.PeakWorkingSetSize)
    if time.monotonic()-start>1800:raise TimeoutError('Filter capacity exceeded 1800 seconds')
    time.sleep(.25)
  finally:
   if process.poll() is None:process.terminate();process.wait(timeout=15)
  assert process.returncode==0,(out/'stderr.log').read_text(encoding='utf-8',errors='replace')
 report=json.loads((large/'data/results.json').read_text(encoding='utf-8'));assert report['passed'] and report['releasedPages']==0 and report['cancelExtraPages']>0
 assert report['sourceRgbaSha256']=='988e72b2d57c05a338ba3e8a542475806b2b6d74a2387d3224a537e6daa345a3'
 assert digest(source)==before==report['inputFileSha256']
 assert not list(cache.iterdir()),'Owned temporary files remain'
 summary.update(passed=True,native=report,peakWorkingSetBytes=peak,wallSeconds=time.monotonic()-start)
except Exception as error:
 summary['error']=str(error);raise
finally:
 (out/'summary.json').write_text(json.dumps(summary,indent=2),encoding='utf-8')
print(json.dumps({'passed':True,'evidence':str(out),'data':str(large/'data')}),flush=True)
