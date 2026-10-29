"""Compare native PSD layer baking with the frozen original preparePsd output."""
import datetime
import json
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
baseline = Path("E:/Compositor/windows")
out = root / "validation" / ("psd-baked-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
out.mkdir(parents=True)
env = os.environ.copy()
env["PATH"] = str(root / ".tools/bin") + os.pathsep + env["PATH"]
env["QT_QPA_PLATFORM"] = "offscreen"
fixture = root / "tests/fixtures/psd-baked-oracles.json"
cases = json.loads(fixture.read_text(encoding="utf-8"))["cases"]
checker = r"""
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');const [base,fixture,out]=process.argv.slice(2);const ag=require(path.join(base,'node_modules/ag-psd'));const {PNG}=require(path.join(base,'node_modules/pngjs'));const {writePsdDocument}=require(path.join(base,'psd.cjs'));const reports=[];
function compare(a,b,label){assert.equal(a.width,b.width,label+' width');assert.equal(a.height,b.height,label+' height');let color=0,alpha=0;for(let i=0;i<a.data.length;i+=4){alpha=Math.max(alpha,Math.abs(a.data[i+3]-b.data[i+3]));for(let c=0;c<3;c++)color=Math.max(color,Math.abs(Math.round(a.data[i+c]*a.data[i+3]/255)-Math.round(b.data[i+c]*b.data[i+3]/255)));}assert.ok(alpha<=1,label+' alpha '+alpha);assert.ok(color<=2,label+' premultiplied color '+color);return {alpha,color};}
for(const item of JSON.parse(fs.readFileSync(fixture)).cases){const expectedBuffer=writePsdDocument(item.prepared,item.composite),expected=ag.readPsd(expectedBuffer,{useImageData:true,skipThumbnail:true}),native=ag.readPsd(fs.readFileSync(path.join(out,item.name+'.psd')),{useImageData:true,skipThumbnail:true});fs.writeFileSync(path.join(out,item.name+'.old.psd'),expectedBuffer);assert.equal(native.children.length,1);assert.equal(native.children[0].left,expected.children[0].left);assert.equal(native.children[0].top,expected.children[0].top);assert.deepEqual(native.children[0].effects,expected.children[0].effects);assert.equal(native.children[0].fillOpacity,expected.children[0].fillOpacity);reports.push({name:item.name,layer:compare(native.children[0].imageData,expected.children[0].imageData,item.name+' layer'),merged:compare(native.imageData,expected.imageData,item.name+' merged')});}
fs.writeFileSync(path.join(out,'independent.json'),JSON.stringify(reports,null,2));
"""
print(out, flush=True)
try:
    for case in cases:
        name = case["name"]
        (out / (name + ".ccomp")).write_text(json.dumps(case["project"]), encoding="utf-8")
        result = subprocess.run([str(root / "build/Release/Release/PrismPhotoStudio.exe"), "--export-psd", str(out / (name + ".ccomp")), "--output", str(out / (name + ".psd"))], env=env, capture_output=True, timeout=120, creationflags=subprocess.CREATE_NO_WINDOW)
        (out / (name + ".stdout.log")).write_bytes(result.stdout)
        (out / (name + ".stderr.log")).write_bytes(result.stderr)
        if result.returncode:
            raise RuntimeError(name + " native export failed")
    (out / "check.cjs").write_text(checker, encoding="utf-8")
    result = subprocess.run(["node", str(out / "check.cjs"), str(baseline), str(fixture), str(out)], env=env, capture_output=True, timeout=120, creationflags=subprocess.CREATE_NO_WINDOW)
    (out / "independent.stdout.log").write_bytes(result.stdout)
    (out / "independent.stderr.log").write_bytes(result.stderr)
    if result.returncode:
        raise RuntimeError(result.stderr.decode("utf-8", "replace")[-2000:])
    summary = {"passed": True, "cases": len(cases), "scope": "Original preparePsd baking, native PSD export, and independent PSD layer/merged pixel decoding; fixed premultiplied <=2 and alpha <=1."}
    (out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps(summary))
except Exception as error:
    (out / "summary.json").write_text(json.dumps({"passed": False, "error": str(error)}), encoding="utf-8")
    raise
