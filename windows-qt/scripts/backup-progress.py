"""Archive native sources outside the worktree without staging or committing."""
import datetime
import hashlib
import json
from pathlib import Path
import subprocess
import zipfile

root = Path(__file__).resolve().parents[2]
destination = root.parent / "Compositor-backups" / ("native-progress-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
destination.mkdir(parents=True)
names = subprocess.check_output(
    ["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z", "--", "windows-qt"], cwd=root
).decode("utf-8").split("\0")
names = sorted(set(name for name in names if name) | {".gitignore", "DEVELOPMENT_CONTEXT.md"})
manifest = []
archive_path = destination / "native-source.zip"
with zipfile.ZipFile(archive_path, "w", zipfile.ZIP_DEFLATED) as archive:
    for name in names:
        source = (root / name).resolve()
        if not source.is_relative_to(root):
            raise RuntimeError("Source is outside the native worktree")
        data = source.read_bytes()
        archive.writestr(name, data)
        manifest.append({"path": name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})
with zipfile.ZipFile(archive_path) as archive:
    for item in manifest:
        if hashlib.sha256(archive.read(item["path"])).hexdigest() != item["sha256"]:
            raise RuntimeError("Archived source checksum mismatch")
(destination / "source-manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
result = {
    "result": "passed",
    "sourceFiles": len(manifest),
    "archiveSHA256": hashlib.sha256(archive_path.read_bytes()).hexdigest(),
    "head": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=root, text=True).strip(),
    "scope": "Native source archive; not a release package. No Git index or refs changed.",
}
(destination / "verification.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
print(destination)
print(json.dumps(result))
