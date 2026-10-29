"""Check preserved PSD FX definitions with the existing independent ag-psd adapter."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
baseline = Path("E:/Compositor/windows")
out = root / "validation" / ("psd-effects-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
out.mkdir(parents=True)
env = os.environ.copy()
env["PATH"] = str(root / ".tools/bin") + os.pathsep + env["PATH"]
env["QT_QPA_PLATFORM"] = "offscreen"
native = root / "build/Release/Release/PrismPhotoStudio.exe"

generator = r"""
const fs=require('node:fs'),path=require('node:path');const [base,out]=process.argv.slice(2);
const ag=require(path.join(base,'node_modules/ag-psd'));ag.initializeCanvas(()=>{throw Error('No browser canvas')},(width,height)=>({width,height,data:new Uint8ClampedArray(width*height*4)}));
const {readPsdDocument}=require(path.join(base,'psd.cjs'));
const pixels={width:24,height:20,data:new Uint8ClampedArray(24*20*4)};for(let i=0;i<pixels.data.length;i+=4)pixels.data.set([150,80,50,180],i);
const shadow={enabled:true,present:true,showInDialog:true,blendMode:'multiply',opacity:.63,color:{r:31,g:57,b:83},size:{units:'Points',value:3},distance:{units:'Millimeters',value:1.2},choke:{units:'Pixels',value:2},angle:123,useGlobalLight:true,antialiased:false,noise:.17,layerConceals:false,contour:{name:'Custom shadow',curve:[{x:0,y:0},{x:91,y:177},{x:255,y:255}]}};
const gradient={type:'solid',name:'Independent stops',smoothness:.75,colorStops:[{location:0,midpoint:.3,color:{r:21,g:88,b:190}},{location:.4,midpoint:.6,color:{r:190,g:35,b:99}},{location:1,midpoint:.5,color:{r:240,g:200,b:40}}],opacityStops:[{location:0,midpoint:.4,opacity:.2},{location:.7,midpoint:.7,opacity:.8},{location:1,midpoint:.5,opacity:1}]};
const cases=[
 ['shadow-details',{scale:.75,dropShadow:[shadow]}],
 ['shadow-hsb-color',{dropShadow:[{...shadow,color:{h:.83,s:.75,b:.61},blendMode:'color burn',distance:{units:'Centimeters',value:.07}}]}],
 ['overlay-cmyk-color',{solidFill:[{enabled:true,blendMode:'normal',opacity:.8,color:{c:70,m:20,y:50,k:12}}]}],
 ['overlay-float-color',{solidFill:[{enabled:true,blendMode:'normal',opacity:.8,color:{fr:.21,fg:.61,fb:.4}}]}],
 ['overlay-gray-color',{solidFill:[{enabled:true,blendMode:'normal',opacity:.8,color:{k:42}}]}],
 ['shadow-multiple',{scale:1.4,dropShadow:[{...shadow,enabled:false},{...shadow,angle:41,opacity:.4},{...shadow,angle:-91,opacity:.8}]}],
 ['gradient-stops',{gradientOverlay:[{enabled:true,present:true,showInDialog:true,blendMode:'overlay',opacity:.7,angle:27,type:'diamond',reverse:true,align:false,dither:true,scale:.82,offset:{x:.12,y:-.3},gradient}]}],
 ['gradient-noise',{gradientOverlay:[{enabled:true,blendMode:'normal',opacity:.8,type:'angle',angle:17,gradient:{type:'noise',name:'Noise',roughness:.7,colorModel:'rgb',randomSeed:2749,restrictColors:true,addTransparency:true,min:[0,.2,.1,0],max:[1,.8,.9,1]}}]}],
 ['stroke-gradient',{stroke:[{enabled:true,present:true,showInDialog:true,overprint:true,position:'center',fillType:'gradient',blendMode:'screen',opacity:.7,size:{units:'Pixels',value:8},color:{r:21,g:40,b:61},gradient:{type:'solid',style:'reflected',angle:31,scale:.9,align:false,reverse:true,dither:true,offset:{x:.1,y:-.2},...gradient}}]}],
 ['stroke-pattern',{stroke:[{enabled:true,position:'outside',fillType:'pattern',blendMode:'multiply',opacity:.6,size:{units:'Pixels',value:5},pattern:{name:'External',id:'pattern-asset-123',scale:1.2,link:true,phase:{x:11,y:17}}}]}],
 ['pattern-overlay',{patternOverlay:{enabled:true,present:true,showInDialog:true,blendMode:'overlay',opacity:.64,angle:23,scale:1.25,align:true,phase:{x:11,y:19},pattern:{name:'External pattern',id:'pattern-asset-456'}}}],
 ['bevel-details',{bevel:{enabled:true,present:true,showInDialog:true,style:'pillow emboss',technique:'chisel hard',strength:2.5,direction:'down',size:{units:'Pixels',value:9},angle:117,altitude:41,highlightBlendMode:'overlay',shadowBlendMode:'soft light',highlightColor:{r:245,g:220,b:180},shadowColor:{r:11,g:27,b:43},highlightOpacity:.71,shadowOpacity:.62,soften:{units:'Pixels',value:2},useGlobalLight:false,useTexture:true,useShape:true,antialiasGloss:true,contour:{name:'Ring',curve:[{x:0,y:0},{x:127,y:255},{x:255,y:0}]}}}],
 ['glow-details',{innerGlow:{...shadow,blendMode:'screen',technique:'precise',source:'center',range:.73,jitter:.12},outerGlow:{...shadow,blendMode:'screen',technique:'softer',range:.65,jitter:.23}}],
 ['satin-details',{satin:{...shadow,invert:false,contour:{name:'Satin curve',curve:[{x:0,y:0},{x:91,y:177},{x:255,y:255}]}}}]
];
for(const [name,effects] of cases){const buffer=ag.writePsdBuffer({width:48,height:40,bitsPerChannel:8,colorMode:3,imageData:{width:48,height:40,data:new Uint8ClampedArray(48*40*4)},children:[{name,left:4,top:7,imageData:pixels,effects}]},{noBackground:true,trimImageData:false});fs.writeFileSync(path.join(out,name+'.psd'),buffer);const parsed=ag.readPsd(buffer,{skipLayerImageData:true,skipCompositeImageData:true});fs.writeFileSync(path.join(out,name+'.expected-effects.json'),JSON.stringify(parsed.children[0].effects));fs.writeFileSync(path.join(out,name+'.expected-project.json'),JSON.stringify(readPsdDocument(buffer).project));}
fs.writeFileSync(path.join(out,'cases.json'),JSON.stringify(cases.map(x=>x[0])));
"""
reader = r"""
const fs=require('node:fs'),path=require('node:path');const [base,input,output]=process.argv.slice(2);const ag=require(path.join(base,'node_modules/ag-psd'));const p=ag.readPsd(fs.readFileSync(input),{skipLayerImageData:true,skipCompositeImageData:true});fs.writeFileSync(output,JSON.stringify(p.children[0].effects));
"""
prepare_edits = r"""
const fs=require('node:fs'),path=require('node:path');const [base,input,prefix]=process.argv.slice(2);const ag=require(path.join(base,'node_modules/ag-psd'));ag.initializeCanvas(()=>{throw Error('No browser canvas')},(width,height)=>({width,height,data:new Uint8ClampedArray(width*height*4)}));const {exportEffects}=require(path.join(base,'psd-effects.cjs'));const original=JSON.parse(fs.readFileSync(input,'utf8'));
for(const mode of ['modified','disabled']){const project=structuredClone(original),layer=project.layers[0];if(mode==='modified'){layer.stylesModified=true;const kind=Object.keys(layer.styles||{})[0];if(kind){layer.styles[kind].opacity=.37;if(layer.styles[kind].gradient)layer.styles[kind].gradient.reverse=true;}}else layer.stylesEnabled=false;fs.writeFileSync(prefix+'.'+mode+'.ccomp',JSON.stringify(project));const effects=exportEffects(layer);const buffer=ag.writePsdBuffer({width:48,height:40,children:[{name:'Edited',imageData:{width:24,height:20,data:new Uint8ClampedArray(24*20*4)},effects}]},{noBackground:true,trimImageData:false});const parsed=ag.readPsd(buffer,{skipLayerImageData:true,skipCompositeImageData:true});fs.writeFileSync(prefix+'.'+mode+'.expected.json',JSON.stringify(parsed.children[0].effects));}
"""

def run(command, name):
    result = subprocess.run([str(arg) for arg in command], env=env, capture_output=True, timeout=120, creationflags=subprocess.CREATE_NO_WINDOW)
    (out / (name + ".stdout.log")).write_bytes(result.stdout)
    (out / (name + ".stderr.log")).write_bytes(result.stderr)
    if result.returncode:
        raise RuntimeError(name + ": " + result.stderr.decode("utf-8", "replace")[-1000:])

def differences(expected, actual, location=""):
    if isinstance(expected, dict):
        if not isinstance(actual, dict):
            return [location + ": expected object"]
        result = [location + "." + key + ": missing" for key in expected.keys() - actual.keys()]
        result += [location + "." + key + ": unexpected" for key in actual.keys() - expected.keys()]
        for key in expected.keys() & actual.keys():
            result += differences(expected[key], actual[key], location + "." + key)
        return result
    if isinstance(expected, list):
        if not isinstance(actual, list) or len(expected) != len(actual):
            return [location + ": array length mismatch"]
        return sum((differences(a, b, location + f"[{i}]") for i, (a, b) in enumerate(zip(expected, actual))), [])
    if isinstance(expected, (float, int)) and not isinstance(expected, bool) and isinstance(actual, (float, int)) and abs(expected - actual) <= 1e-8:
        return []
    return [] if expected == actual else [location + f": {expected!r} != {actual!r}"]

print(out, flush=True)
try:
    (out / "generate.cjs").write_text(generator, encoding="utf-8")
    (out / "read.cjs").write_text(reader, encoding="utf-8")
    (out / "prepare-edits.cjs").write_text(prepare_edits, encoding="utf-8")
    run(["node", out / "generate.cjs", baseline, out], "generate")
    if "--generate-only" in sys.argv:
        raise SystemExit(0)
    reports = []
    for name in json.loads((out / "cases.json").read_text()):
        run([native, "--import-psd", out / (name + ".psd"), "--output", out / (name + ".ccompx")], name + "-import")
        run([native, "--roundtrip", out / (name + ".ccompx"), "--legacy", "--output", out / (name + ".native.ccomp")], name + "-legacy")
        run([native, "--export-psd", out / (name + ".ccompx"), "--output", out / (name + ".native.psd")], name + "-export")
        run(["node", out / "read.cjs", baseline, out / (name + ".native.psd"), out / (name + ".actual-effects.json")], name + "-independent-read")
        expected = json.loads((out / (name + ".expected-effects.json")).read_text())
        project = json.loads((out / (name + ".native.ccomp")).read_text(encoding="utf-8-sig"))
        actual = json.loads((out / (name + ".actual-effects.json")).read_text())
        report = {"name": name, "importDifferences": differences(expected, project["layers"][0].get("psdEffects")), "exportDifferences": differences(expected, actual), "inputSHA256": hashlib.sha256((out / (name + ".psd")).read_bytes()).hexdigest()}
        run(["node", out / "prepare-edits.cjs", baseline, out / (name + ".native.ccomp"), out / name], name + "-prepare-edits")
        for mode in ("modified", "disabled"):
            stem = name + "." + mode
            run([native, "--export-psd", out / (stem + ".ccomp"), "--output", out / (stem + ".psd")], stem + "-export")
            run(["node", out / "read.cjs", baseline, out / (stem + ".psd"), out / (stem + ".actual.json")], stem + "-independent-read")
            report[mode + "Differences"] = differences(json.loads((out / (stem + ".expected.json")).read_text()), json.loads((out / (stem + ".actual.json")).read_text()))
        reports.append(report)
    passed = all(not row[key] for row in reports for key in ("importDifferences", "exportDifferences", "modifiedDifferences", "disabledDifferences"))
    summary = {"passed": passed, "cases": reports, "scope": "Full preserved FX definitions, with original ag-psd as independent parser; approximation of editor previews is separate."}
    (out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps({"passed": passed, "cases": len(reports)}), flush=True)
    raise SystemExit(0 if passed else 1)
except Exception as error:
    (out / "summary.json").write_text(json.dumps({"passed": False, "error": str(error)}), encoding="utf-8")
    raise
