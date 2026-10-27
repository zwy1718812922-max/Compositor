"""Verify the shipped bootstrap in a disposable root with local checksum-pinned archives."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import zipfile
import http.server
import threading
import time

root = Path(__file__).resolve().parents[1]
out = root / "validation" / ("ai-bootstrap-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
out.mkdir(parents=True)
scripts = out / "scripts"
scripts.mkdir()
shutil.copyfile(root / "ai/install.ps1", scripts / "install.ps1")
archive = out / "python.zip"
with zipfile.ZipFile(archive, "w") as package:
    package.writestr("python.exe", b"Isolated extraction fixture, not an executable")
    package.writestr("python312.zip", b"Isolated bootstrap fixture")
manifest = {"python": {"url": archive.as_uri(), "sha256": hashlib.sha256(archive.read_bytes()).hexdigest()}, "wheels": []}
job = out / "input.json"
job.write_text('{"task":"install"}', encoding="utf-8")
env = os.environ.copy()
env["PATH"] = str(root / ".tools/bin") + os.pathsep + env["PATH"]
exe = root / "build/Release/Release/ai_fixture.exe"
cancel_archive = out / "cancel.zip"
with zipfile.ZipFile(cancel_archive, "w", compression=zipfile.ZIP_STORED) as package:
    package.writestr("python.exe", b"Isolated extraction fixture, not an executable")
    package.writestr("padding.bin", bytes(range(256)) * 8192)
class SlowDownload(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Length", str(cancel_archive.stat().st_size))
        self.end_headers()
        try:
            with cancel_archive.open("rb") as source:
                while chunk := source.read(32768):
                    self.wfile.write(chunk)
                    self.wfile.flush()
                    time.sleep(.02)
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            pass
    def log_message(self, *args):
        pass
server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), SlowDownload)
server.daemon_threads = True
threading.Thread(target=server.serve_forever, daemon=True).start()
cases = []
for name in ("valid", "replace-runtime", "bad-checksum", "cancel-download"):
    valid = name in ("valid", "replace-runtime")
    target = out / name
    target.mkdir()
    (target / "models").mkdir()
    marker = target / "models/existing-user-model.txt"
    marker.write_text("Preserve existing model data", encoding="utf-8")
    original = marker.read_bytes()
    asset = json.loads(json.dumps(manifest))
    if name == "bad-checksum":
        asset["python"]["sha256"] = "0" * 64
    if name != "valid":
        (target / "runtime").mkdir()
        (target / "runtime/python.exe").write_bytes(b"Preserve existing runtime on failure")
    if name == "cancel-download":
        asset["python"] = {"url": "http://127.0.0.1:" + str(server.server_port) + "/cancel.zip", "sha256": hashlib.sha256(cancel_archive.read_bytes()).hexdigest()}
    job.write_text(json.dumps({"task": "install", **({"fixtureCancelProgress": 5} if name == "cancel-download" else {})}), encoding="utf-8")
    (scripts / "runtime.json").write_text(json.dumps(asset), encoding="utf-8")
    output = out / (name + "-result.json")
    with (out / (name + ".log")).open("w", encoding="utf-8") as log:
        result = subprocess.run([str(exe), str(target), str(scripts), str(job), str(output), str(out / "cache")], env=env, stdout=log, stderr=subprocess.STDOUT, timeout=60)
    assert (result.returncode == 0) == valid
    assert marker.read_bytes() == original
    assert not list(target.glob("install-*")), "Owned staging should be cleaned after ordinary completion/failure"
    assert not list(target.glob(".prepare-*")), "Native-owned staging remains after worker termination"
    if valid:
        receipt = json.loads(output.read_text(encoding="utf-8"))
        assert receipt["installed"]
        if name == "replace-runtime":
            previous = Path(receipt["previousComponents"]) / "runtime/python.exe"
            assert previous.read_bytes() == b"Preserve existing runtime on failure"
        assert (target / "runtime/python.exe").read_bytes() == b"Isolated extraction fixture, not an executable"
        assert "Lib\\site-packages" in (target / "runtime/python312._pth").read_text(encoding="ascii")
    else:
        assert (target / "runtime/python.exe").read_bytes() == b"Preserve existing runtime on failure"
        assert not output.exists()
    cases.append({"name": name, "passed": True, "exitCode": result.returncode})
server.shutdown()
server.server_close()
summary = {"passed": True, "cases": cases, "scriptSHA256": hashlib.sha256((scripts / "install.ps1").read_bytes()).hexdigest(), "scope": "Actual native process bridge and PowerShell bootstrap with local fixture archives. Only a local slow HTTP download for hard-cancel verification; no production installation or claim of fresh full-model conversion."}
(out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
print(out)
print(json.dumps(summary))
