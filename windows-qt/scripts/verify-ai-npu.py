"""Exercise actual NPU selection and the reported CPU fallback using existing assets."""
import base64
import datetime
import hashlib
import io
import json
import os
from pathlib import Path
import subprocess
from PIL import Image

root = Path(__file__).resolve().parents[1]
out = root / "validation" / ("ai-npu-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
out.mkdir(parents=True)
ai = Path(os.environ.get("COMPOSITOR_AI_ROOT", str(Path(os.environ["LOCALAPPDATA"]) / "CompositorZH/AI")))
assert hashlib.sha256((ai / "models/u2netp.onnx").read_bytes()).hexdigest() == "309c8469258dda742793dce0ebea8e6dd393174f89934733ecc8b14c76f4ddd8"
portrait = json.loads((root / "tests/fixtures/beauty-input-oracle.json").read_text(encoding="utf-8"))["png"]
job = {"task": "infer", "model": "u2netp", "npu": True, "image": portrait}
(out / "input.json").write_text(json.dumps(job), encoding="utf-8")
env = os.environ.copy()
env["PATH"] = str(root / ".tools/bin") + os.pathsep + env["PATH"]
exe = root / "build/Release/Release/ai_fixture.exe"
print(out, flush=True)
with (out / "process.log").open("w", encoding="utf-8") as log:
    process = subprocess.run([str(exe), str(ai), str(root / "ai"), str(out / "input.json"), str(out / "result.json"), str(out / "cache")], env=env, stdout=log, stderr=subprocess.STDOUT, timeout=1200)
assert process.returncode == 0, process.returncode
result = json.loads((out / "result.json").read_text(encoding="utf-8"))
assert result["device"] in ("CPU", "NPU")
assert result["device"] == "NPU" or result["fallback"]
assert any(result["device"] in device for device in result["executionDevices"])
mask = Image.open(io.BytesIO(base64.b64decode(result["mask"].split(",")[1])))
source = Image.open(io.BytesIO(base64.b64decode(portrait.split(",")[1])))
assert mask.size == source.size
assert mask.getextrema()[0][0] < mask.getextrema()[0][1]
summary = {"passed": True, "device": result["device"], "executionDevices": result["executionDevices"], "fallback": result["fallback"], "inferenceMs": result["inferenceMs"], "executableSHA256": hashlib.sha256(exe.read_bytes()).hexdigest(), "scope": "Real NPU request. A CPU fallback is recorded as fallback, not as successful NPU inference."}
(out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
print(json.dumps(summary), flush=True)
