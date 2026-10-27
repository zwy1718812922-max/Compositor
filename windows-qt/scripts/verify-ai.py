"""Exercise the native AI process bridge with existing models and isolated caches."""
import base64,datetime,hashlib,io,json,os,subprocess
from pathlib import Path
from PIL import Image
root=Path(__file__).resolve().parents[1]
out=root/'validation'/('ai-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'));out.mkdir(parents=True)
ai=Path(os.environ.get('COMPOSITOR_AI_ROOT',str(Path(os.environ['LOCALAPPDATA'])/'CompositorZH/AI')))
model=ai/'models/u2netp.onnx'
assert hashlib.sha256(model.read_bytes()).hexdigest()=='309c8469258dda742793dce0ebea8e6dd393174f89934733ecc8b14c76f4ddd8','Existing model must be valid; do not silently download'
portrait=Path('E:/Compositor/windows/validation/beauty/portrait.jpg')
image=Image.open(portrait).convert('RGBA');image.thumbnail((512,512));buffer=io.BytesIO();image.save(buffer,format='PNG');encoded='data:image/png;base64,'+base64.b64encode(buffer.getvalue()).decode('ascii')
env=os.environ.copy();env['PATH']=str(root/'.tools/bin')+os.pathsep+env['PATH'];cases=[]
print(out,flush=True)
def run(name,job):
 inp=out/(name+'-input.json');output=out/(name+'-result.json');inp.write_text(json.dumps(job),encoding='utf-8')
 with (out/(name+'.log')).open('w',encoding='utf-8') as log:
  result=subprocess.run([str(root/'build/Release/Release/ai_fixture.exe'),str(ai),str(root/'ai'),str(inp),str(output),str(out/'cache')],env=env,stdout=log,stderr=subprocess.STDOUT,timeout=1200)
 assert result.returncode==0,(name,result.returncode)
 value=json.loads(output.read_text(encoding='utf-8'));cases.append({'task':name,'resultSHA256':hashlib.sha256(output.read_bytes()).hexdigest()});print(name+' passed',flush=True);return value
status=run('status',{'task':'status'});assert status['installed'] and 'CPU' in status['devices']
beauty=run('beauty-status',{'task':'beautyStatus'});assert beauty['ready']
segment=run('segment',{'task':'infer','model':'u2netp','npu':False,'image':encoded});mask=Image.open(io.BytesIO(base64.b64decode(segment['mask'].split(',')[1])));assert mask.size==image.size;assert mask.getextrema()[0][1]>mask.getextrema()[0][0]
faces=run('faces',{'task':'beautyAnalyze','image':encoded});assert faces['faces'],'Existing portrait must detect a real face'
face=faces['faces'][0]
result=run('beauty-infer',{'task':'beautyInfer','image':encoded,'box':face['box'],'landmarks':face['landmarks']})
for key,size in [('blend',(512,512)),('repair',image.size)]:
 data=base64.b64decode(result[key].split(',')[1]);asset=Image.open(io.BytesIO(data));assert asset.size==size;assert asset.mode=='RGBA';(out/(key+'.png')).write_bytes(data)
summary={'passed':True,'cases':cases,'sourcePortraitSHA256':hashlib.sha256(portrait.read_bytes()).hexdigest(),'nativeExecutableSHA256':hashlib.sha256((root/'build/Release/Release/ai_fixture.exe').read_bytes()).hexdigest(),'scope':'Actual existing CPU models via native QProcess. GUI, NPU, cancellation, and editable rendering are separate checks.'}
(out/'summary.json').write_text(json.dumps(summary,indent=2),encoding='utf-8');print(json.dumps(summary),flush=True)
