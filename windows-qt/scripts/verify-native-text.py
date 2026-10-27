"""Exercise transformed native text widgets on Windows at two asserted DPR values."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET

root=Path(__file__).resolve().parents[1]
out=root/'validation'/('native-text-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
out.mkdir(parents=True)
exe=root/'build/Release/Release/gui_tests.exe'
tests=['fractionalTextInspectorAndInlineEditing','transformedParagraphHandlesResizeWithinOneEdit','transformedTextEditingPreservesImeAndTransaction','destroyingTextEditorRollsBackOwnedTransaction','textInputConfirmAndCancel','paragraphDragImeAndExistingEdit']
identity=[{'path':str(file.relative_to(root)),'sha256':hashlib.sha256(file.read_bytes()).hexdigest()} for directory in ('src','tests','scripts') for file in sorted((root/directory).rglob('*')) if file.is_file() and '__pycache__' not in file.parts]
(out/'source-manifest.json').write_text(json.dumps({'files':identity,'executableSha256':hashlib.sha256(exe.read_bytes()).hexdigest()},indent=2),encoding='utf-8')
records=[]
for scale in ('1','1.5'):
    evidence=out/('dpr-'+scale)
    evidence.mkdir()
    env=os.environ.copy()
    env['PATH']=str(root/'.tools/bin')+os.pathsep+env['PATH']
    env.update({'QT_QPA_PLATFORM':'windows','QT_SCALE_FACTOR':scale,'QT_SCALE_FACTOR_ROUNDING_POLICY':'PassThrough','COMPOSITOR_EXPECTED_DPR':scale,'COMPOSITOR_TEST_EVIDENCE':str(evidence)})
    env.pop('COMPOSITOR_DISABLE_GPU',None)
    result=subprocess.run([str(exe),*tests,'-platform','windows','-o',str(evidence/'gui.xml')+',junitxml'],env=env,capture_output=True,timeout=90,creationflags=subprocess.CREATE_NO_WINDOW)
    (evidence/'stdout.log').write_bytes(result.stdout)
    (evidence/'stderr.log').write_bytes(result.stderr)
    suite=ET.parse(evidence/'gui.xml').getroot()
    record={'scale':scale,'returnCode':result.returncode,**suite.attrib}
    records.append(record)
    if result.returncode or any(int(suite.get(key,'0')) for key in ('failures','errors','skipped')):
        (out/'summary.json').write_text(json.dumps({'passed':False,'cases':records},indent=2),encoding='utf-8')
        raise RuntimeError('Native text widget failure; inspect '+str(evidence))
(out/'summary.json').write_text(json.dumps({'passed':True,'cases':records,'scope':'Real Windows Qt widgets, asserted DPR1/1.5, transformed caret query, simulated preedit/commit, paragraph handles, undo/save/cancel. This does not verify an actual OS IME candidate window or mixed monitors.'},indent=2),encoding='utf-8')
print(out)
