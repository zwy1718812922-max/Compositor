"""Run native AI dialogs against existing local models, without installing anything."""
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
if configuration not in ("Release", "Debug"):
    raise SystemExit("Configuration must be Release or Debug")
executable = root / "build" / configuration / configuration / "ai_gui_tests.exe"
out = root / "validation" / ("ai-gui-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
out.mkdir(parents=True)
env = os.environ.copy()
env["PATH"] = str(root / ".tools/bin") + os.pathsep + env["PATH"]
env["COMPOSITOR_TEST_EVIDENCE"] = str(out)
print(out, flush=True)
command = [str(executable), "-platform", "windows", "-o", str(out / "gui.xml") + ",junitxml"]
with (out / "commands.log").open("w", encoding="utf-8") as log:
    log.write(json.dumps(command) + "\n")
    log.flush()
    result = subprocess.run(command, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=600)
passed = result.returncode == 0
cases = []
if (out / "gui.xml").exists():
    for case in ET.parse(out / "gui.xml").iter("testcase"):
        state = "failed" if case.find("failure") is not None or case.find("error") is not None else "skipped" if case.find("skipped") is not None else "passed"
        cases.append({"name": case.get("name"), "result": state, "seconds": case.get("time")})
        passed = passed and state == "passed"
passed = passed and bool(cases)
summary = {"passed": passed, "configuration": configuration, "exitCode": result.returncode,
           "executableSHA256": hashlib.sha256(executable.read_bytes()).hexdigest(), "cases": cases,
           "scope": "Real Windows Qt dialog interactions and existing AI models; isolated test profile. No model installation or production profile modification."}
(out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
print(json.dumps(summary), flush=True)
raise SystemExit(0 if passed else 1)
