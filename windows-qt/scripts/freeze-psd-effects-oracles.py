"""Freeze independent original PSD binaries and ag-psd definitions for offline core tests."""
import base64
import hashlib
import json
from pathlib import Path
import sys

root = Path(__file__).resolve().parents[1]
evidence = Path(sys.argv[1])
out = root / "tests/fixtures/psd-effects-oracles.json"
if out.exists():
    raise RuntimeError("Original PSD references are immutable")
cases = []
for name in json.loads((evidence / "cases.json").read_text(encoding="utf-8")):
    data = (evidence / (name + ".psd")).read_bytes()
    cases.append({"name": name, "input": base64.b64encode(data).decode("ascii"), "inputSHA256": hashlib.sha256(data).hexdigest(), "effects": json.loads((evidence / (name + ".expected-effects.json")).read_text(encoding="utf-8"))})
assert len(cases) == 14
sources = {}
for file in (Path("E:/Compositor/windows/node_modules/ag-psd/dist/descriptor.js"), Path("E:/Compositor/windows/psd.cjs"), Path("E:/Compositor/windows/psd-effects.cjs")):
    sources[str(file)] = hashlib.sha256(file.read_bytes()).hexdigest()
out.write_text(json.dumps({"agPsdVersion": "31.0.3", "sources": sources, "cases": cases}, separators=(",", ":")), encoding="utf-8")
print(json.dumps({"cases": len(cases), "fixtureSHA256": hashlib.sha256(out.read_bytes()).hexdigest()}))
