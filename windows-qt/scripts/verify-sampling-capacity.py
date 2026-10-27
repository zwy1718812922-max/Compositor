"""Verify tiled 96MP sampling against the former whole-image Qt path."""
import ctypes
from ctypes import wintypes
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess
import time

root = Path(__file__).resolve().parents[1]
baseline = root / "validation/capacity-20261026-141537/data"
source = baseline / "96mp-export.png"
if not source.is_file():
    raise SystemExit("The existing independently verified 96MP baseline export is required")
out = root / "validation" / ("sampling-capacity-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
out.mkdir()
env = os.environ.copy()
env["PATH"] = str(root / ".tools/bin") + os.pathsep + env["PATH"]
binary = root / "build/Release/Release/sampling_capacity_fixture.exe"


class Counters(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD)] + [
        (name, ctypes.c_size_t) for name in ("PeakWorkingSetSize", "WorkingSetSize",
        "QuotaPeakPagedPoolUsage", "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage",
        "QuotaNonPagedPoolUsage", "PagefileUsage", "PeakPagefileUsage")]


def run(name, arguments):
    peak = 0
    with (out / (name + ".stdout.txt")).open("wb") as stdout, (out / (name + ".stderr.txt")).open("wb") as stderr:
        process = subprocess.Popen([str(binary), *arguments], env=env, stdout=stdout,
                                   stderr=stderr, creationflags=subprocess.CREATE_NO_WINDOW)
        start = time.monotonic()
        try:
            while process.poll() is None:
                counters = Counters()
                counters.cb = ctypes.sizeof(counters)
                if ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(process._handle)), ctypes.byref(counters), counters.cb):
                    peak = max(peak, counters.PeakWorkingSetSize)
                if time.monotonic() - start > 180:
                    raise RuntimeError("96MP sampling fixture timed out")
                time.sleep(.1)
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
        if process.returncode:
            raise RuntimeError((out / (name + ".stderr.txt")).read_text(encoding="utf-8", errors="replace"))
    return peak


original_hash = hashlib.sha256(source.read_bytes()).hexdigest()
tiled_peak = run("tiled", ["--tiled", str(out / "tiled")])
reference_peak = run("reference", ["--reference", str(source), str(out / "reference")])
tiled = json.loads((out / "tiled/report.json").read_text(encoding="utf-8"))
expected_source = json.loads((baseline / "results.json").read_text(encoding="utf-8"))["sourceRgbaSha256"]
assert tiled["sourceRgbaSha256"] == expected_source, "96MP sources differ"
assert tiled["residentBytes"] <= tiled["residentLimit"], "Resident page budget exceeded"
check = r"""
(async()=>{
 const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict'),crypto=require('node:crypto');
 const {PNG}=require('E:/Compositor/windows/node_modules/pngjs'),out=process.argv[2];
 const read=p=>new Promise((resolve,reject)=>fs.createReadStream(p).pipe(new PNG()).on('parsed',function(){resolve(this)}).on('error',reject));
 const a=await read(path.join(out,'tiled/preview.png')),b=await read(path.join(out,'reference/preview.png'));
 assert.equal(a.width,b.width);assert.equal(a.height,b.height);let alpha=0,color=0;
 for(let i=0;i<a.data.length;i+=4){alpha=Math.max(alpha,Math.abs(a.data[i+3]-b.data[i+3]));for(let c=0;c<3;c++)color=Math.max(color,Math.abs(a.data[i+c]*a.data[i+3]/255-b.data[i+c]*b.data[i+3]/255));}
 assert(alpha<=1,'Alpha mismatch '+alpha);assert(color<=2,'Premultiplied mismatch '+color);
 const {colorSelection}=await import('file:///E:/Compositor/windows/src/selection-model.mjs');
 const mask=colorSelection(new Uint8ClampedArray(a.data),a.width,a.height,[{x:400,y:300}],32,true);
 const maskSha=crypto.createHash('sha256').update(mask).digest('hex'),report=JSON.parse(fs.readFileSync(path.join(out,'tiled/report.json')));assert.equal(maskSha,report.sampleMaskSha256);
 let left=12000,top=8000,right=0,bottom=0;
 for(let y=0;y<a.height;y++)for(let x=0;x<a.width;x++)if(mask[y*a.width+x]>=128){left=Math.min(left,Math.max(0,Math.floor(x*12000/a.width-.5)+1));top=Math.min(top,Math.max(0,Math.floor(y*8000/a.height-.5)+1));right=Math.max(right,Math.min(12000,Math.floor((x+1)*12000/a.width-.5)+1));bottom=Math.max(bottom,Math.min(8000,Math.floor((y+1)*8000/a.height-.5)+1));}
 assert.deepEqual(report.selectedBounds,{x:left,y:top,width:right-left,height:bottom-top});
 fs.writeFileSync(path.join(out,'independent.json'),JSON.stringify({passed:true,decoder:'unchanged pngjs',alphaMax:alpha,premultipliedMax:color,sampleMaskSha256:maskSha,selectedBounds:report.selectedBounds}));
})().catch(e=>{console.error(e);process.exitCode=1});
"""
(out / "independent.cjs").write_text(check, encoding="utf-8")
result = subprocess.run(["node", str(out / "independent.cjs"), str(out)], capture_output=True,
                        creationflags=subprocess.CREATE_NO_WINDOW, timeout=60)
(out / "independent.stdout.txt").write_bytes(result.stdout)
(out / "independent.stderr.txt").write_bytes(result.stderr)
if result.returncode:
    raise RuntimeError(result.stderr.decode("utf-8", "replace"))
assert hashlib.sha256(source.read_bytes()).hexdigest() == original_hash, "Baseline export changed"
summary = {"passed": True, "tiled": tiled, "tiledPeakWorkingSetBytes": tiled_peak,
           "wholeImageReferencePeakWorkingSetBytes": reference_peak,
           "baselineFileSHA256": original_hash,
           "scope": "Single native 96MP sampling/color-selection capacity run; not full application or old/new performance acceptance."}
(out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
print(out)
print(json.dumps(summary, indent=2))
