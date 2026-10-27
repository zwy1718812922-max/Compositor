"""Exercise native GL composition and real Qt window presentation serially."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
configuration = sys.argv[1] if len(sys.argv) > 1 else "Release"
if configuration not in ("Debug", "Release"):
    raise SystemExit("Expected Debug or Release")
out = root / "validation" / ("gpu-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
out.mkdir(parents=True)
env = os.environ.copy()
env["PATH"] = str(root / ".tools/bin") + os.pathsep + env["PATH"]
env["QT_QPA_PLATFORM"] = "windows"
env["COMPOSITOR_TEST_EVIDENCE"] = str(out)
env.pop("COMPOSITOR_DISABLE_GPU", None)
cases = []
for name, binary, scale, arguments in (
    ("gpu_fixture", "gpu_fixture", "1", [str(out)]),
    ("gpu_gui_tests", "gpu_gui_tests", "1", ["-o", str(out / "gui.xml") + ",junitxml"]),
    ("gpu_gui_tests_dpi150", "gpu_gui_tests", "1.5", ["-o", str(out / "gui-dpi150.xml") + ",junitxml"]),
):
    env["QT_SCALE_FACTOR"] = scale
    executable = root / "build" / configuration / configuration / (binary + ".exe")
    run = subprocess.run([str(executable), *arguments], env=env, capture_output=True,
                         timeout=120, creationflags=subprocess.CREATE_NO_WINDOW)
    (out / (name + ".stdout.txt")).write_bytes(run.stdout)
    (out / (name + ".stderr.txt")).write_bytes(run.stderr)
    cases.append({"name": name, "exitCode": run.returncode,
                  "executableSHA256": hashlib.sha256(executable.read_bytes()).hexdigest()})
report = json.loads((out / "report.json").read_text(encoding="utf-8"))
guis = [ET.parse(out / name).getroot() for name in ("gui.xml", "gui-dpi150.xml")]
passed = (all(case["exitCode"] == 0 for case in cases) and report.get("passed") is True
          and all(int(gui.get(key, "0")) == 0 for gui in guis for key in ("failures", "errors", "skipped")))
summary = {"passed": passed, "configuration": configuration, "cases": cases,
           "scope": "Native flat raster composition and actual Windows GL widgets; full editor parity remains incomplete."}
(out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
identities = [{"path": str(path.relative_to(root)),
               "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}
              for directory in ("src", "tests", "scripts")
              for path in sorted((root / directory).rglob("*")) if path.is_file()]
(out / "source-manifest.json").write_text(json.dumps(identities, indent=2), encoding="utf-8")
print(out)
print(json.dumps(summary, indent=2))
raise SystemExit(0 if passed else 1)
