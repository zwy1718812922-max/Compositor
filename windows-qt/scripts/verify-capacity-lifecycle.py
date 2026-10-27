"""Actual 96MP import/edit/file lifecycle and independent-source paging boundaries."""
import ctypes
from ctypes import wintypes
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time

root = Path(__file__).resolve().parents[1]
out = root / "validation" / ("capacity-lifecycle-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
out.mkdir(parents=True)
cache = Path(os.environ["TEMP"]) / "Compositor-qt-validation" / out.name
cache.mkdir(parents=True)
env = os.environ.copy()
env["PATH"] = str(root / ".tools/bin") + os.pathsep + env["PATH"]
env["TEMP"] = env["TMP"] = str(cache)
exe = root / "build/Release/Release/capacity_lifecycle_fixture.exe"
identity = [{"path": str(file.relative_to(root)), "sha256": hashlib.sha256(file.read_bytes()).hexdigest()} for directory in ("src", "tests", "scripts") for file in sorted((root / directory).rglob("*")) if file.is_file() and "__pycache__" not in file.parts]
(out / "source-manifest.json").write_text(json.dumps({"files": identity, "executableSha256": hashlib.sha256(exe.read_bytes()).hexdigest()}, indent=2), encoding="utf-8")

class Counters(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD)] + [(name, ctypes.c_size_t) for name in ("PeakWorkingSetSize", "WorkingSetSize", "QuotaPeakPagedPoolUsage", "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage", "QuotaNonPagedPoolUsage", "PagefileUsage", "PeakPagefileUsage")]

def native_stage(name, arguments):
    start = time.monotonic()
    print("Running " + name, flush=True)
    with (out / (name + ".stdout.log")).open("wb") as stdout, (out / (name + ".stderr.log")).open("wb") as stderr:
        process = subprocess.Popen([str(exe), *map(str, arguments)], env=env, stdout=stdout, stderr=stderr, creationflags=subprocess.CREATE_NO_WINDOW)
        (out / (name + "-process.json")).write_text(json.dumps({"pid": process.pid, "executable": str(exe), "arguments": list(map(str, arguments)), "temporaryCacheRoot": str(cache)}, indent=2), encoding="utf-8")
        peak = 0
        try:
            while process.poll() is None:
                value = Counters()
                value.cb = ctypes.sizeof(value)
                if ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(process._handle)), ctypes.byref(value), value.cb):
                    peak = max(peak, value.PeakWorkingSetSize)
                if time.monotonic() - start > 1200:
                    raise RuntimeError(name + " exceeded 1200 seconds")
                time.sleep(.25)
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
        if process.returncode:
            raise RuntimeError(name + ": " + (out / (name + ".stderr.log")).read_text(encoding="utf-8", errors="replace")[-1600:])
    return {"nativePeakWorkingSetBytes": peak, "wallSeconds": time.monotonic() - start}

checker = r"""
(async()=>{
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');const out=process.argv[2],base='E:/Compositor/windows';const {PNG}=require(path.join(base,'node_modules/pngjs'));const {readContainer}=require(path.join(base,'project-container.cjs'));const report=JSON.parse(fs.readFileSync(path.join(out,'results.json')));const hash=bytes=>crypto.createHash('sha256').update(bytes).digest('hex');
const decode=file=>new Promise((resolve,reject)=>fs.createReadStream(path.join(out,file)).pipe(new PNG()).on('parsed',function(){resolve(this)}).on('error',reject));
let input=await decode('96mp-input.png');assert.equal(input.width,12000);assert.equal(input.height,8000);assert.equal(hash(input.data),report.sourceRgbaSha256);
const [x,y,width,height]=report.selection;for(let yy=y;yy<y+height;yy++)for(let xx=x;xx<x+width;xx++)input.data.set([17,93,201,255],(yy*input.width+xx)*4);const editedHash=hash(input.data);assert.equal(editedHash,report.editedRgbaSha256);
// The immutable lookup was produced by actual unchanged applyEffects and Canvas.
// Algebraic simplification changes floating point half-way cases before Uint8ClampedArray rounding.
const oracle=JSON.parse(fs.readFileSync(process.argv[3]));for(const [file,expected] of Object.entries(oracle.sources))assert.equal(hash(fs.readFileSync(path.join(base,'src',file))),expected);
const values=input.data;for(let i=0;i<values.length;i+=4)for(let channel=0;channel<3;channel++)values[i+channel]=oracle.rgbaLookup[values[i+channel]*4+channel];const effectsHash=hash(values);assert.equal(effectsHash,report.effectsRgbaSha256);input=null;
for(const [file,expected] of [['96mp-export.png',editedHash],['96mp-effects-export.png',effectsHash]]){const image=await decode(file);assert.equal(image.width,12000);assert.equal(image.height,8000);assert.equal(hash(image.data),expected);}
for(const file of ['96mp.ccompx','96mp-effects.ccompx']){const container=await readContainer(path.join(out,file));try{await container.verifyAll();assert.equal(container.project.width,12000);assert.equal(container.project.height,8000);if(file.includes('effects'))assert.equal(container.project.layers.find(l=>l.id===container.project.activeId).styles.colorOverlay.opacity,.25);}finally{await container.close();}}
fs.writeFileSync(path.join(process.argv[4],'independent.json'),JSON.stringify({passed:true,decoder:'unchanged pngjs and original v16 container reader; immutable actual old applyEffects channel lookup',pixelsPerImage:96000000,editedHash,effectsHash},null,2));
})().catch(error=>{console.error(error);process.exitCode=1});
"""

print(out, flush=True)
try:
    summary = {"temporaryCacheRoot": str(cache)}
    if "--multi-only" not in sys.argv:
        data = Path(sys.argv[sys.argv.index("--check-existing") + 1]).resolve() if "--check-existing" in sys.argv else out / "data"
        summary["lifecycle"] = {"reusedNativeEvidence": str(data)} if "--check-existing" in sys.argv else native_stage("lifecycle", [data])
        (out / "independent.cjs").write_text(checker, encoding="utf-8")
        result = subprocess.run(["node", "--max-old-space-size=4096", str(out / "independent.cjs"), str(data), str(root / "tests/fixtures/capacity-overlay-oracle.json"), str(out)], env=env, capture_output=True, timeout=300, creationflags=subprocess.CREATE_NO_WINDOW)
        (out / "independent.stdout.log").write_bytes(result.stdout)
        (out / "independent.stderr.log").write_bytes(result.stderr)
        if result.returncode:
            raise RuntimeError(result.stderr.decode("utf-8", "replace")[-2000:])
        summary["lifecycle"]["report"] = json.loads((data / "results.json").read_text(encoding="utf-8"))
    if "--skip-multi" not in sys.argv:
        summary["multipleSources"] = native_stage("multiple-sources", [out / "multiple-sources", "--multi"])
        summary["multipleSources"]["report"] = json.loads((out / "multiple-sources/results.json").read_text(encoding="utf-8"))
    summary["passed"] = True
    summary["scope"] = "Correctness/capacity samples with full pixel checks; not an old/new P50/P95 performance comparison. Peak working set covers each native process separately."
    (out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps({"passed": True, "evidence": str(out), "stages": [name for name in ("lifecycle", "multipleSources") if name in summary]}), flush=True)
except Exception as error:
    summary.update({"passed": False, "error": str(error), "temporaryCacheRoot": str(cache)})
    (out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    raise
