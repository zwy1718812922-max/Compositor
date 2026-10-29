"""Update one local runnable directory. Never create ZIPs or installers."""
from pathlib import Path
import hashlib
import json
import os
import shutil
import subprocess

root = Path(__file__).resolve().parents[1]
target = root / "run" / "Compositor-Native"
target.mkdir(parents=True, exist_ok=True)
env = os.environ.copy()
env["PATH"] = str(root / ".tools/bin") + os.pathsep + env["PATH"]

def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()

def copy(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists() and digest(source) == digest(destination):
        return
    temporary = destination.with_name(destination.name + ".updating")
    shutil.copy2(source, temporary)
    os.replace(temporary, destination)

def tree(source, destination):
    for path in source.rglob("*"):
        if path.is_file() and "__pycache__" not in path.parts and "node_modules" not in path.parts and path.suffix != ".pyc":
            copy(path, destination / path.relative_to(source))

exe = root / "build/Release/Release/PrismPhotoStudio.exe"
copy(exe, target / exe.name)
copy(exe.parent / "libSkiaSharp.dll", target / "libSkiaSharp.dll")
copy(exe.parent / "qtadvanceddocking-qt6.dll", target / "qtadvanceddocking-qt6.dll")
# Qt is reused across runs. windeployqt copies missing or changed runtime files.
result = subprocess.run([str(root / ".tools/bin/windeployqt.exe"), "--release", "--no-translations", "--no-compiler-runtime", "--no-opengl-sw", "--dir", str(target), str(target / exe.name)], env=env, capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
(target.parent / "deploy-runtime.log").write_bytes(result.stdout + result.stderr)
result.check_returncode()
(target / "qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=.\nTranslations=translations\n", encoding="utf-8")
copy(root / ".tools/translations/qtbase_zh_CN.qm", target / "translations/qtbase_zh_CN.qm")
vswhere = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
vs = Path(subprocess.check_output([str(vswhere), "-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], creationflags=subprocess.CREATE_NO_WINDOW).decode("utf-8-sig").strip())
versions = sorted((vs / "VC/Redist/MSVC").glob("[0-9]*/x64/Microsoft.VC145.CRT"), key=lambda p: tuple(map(int, p.parts[-3].split("."))))
if not versions:
    raise RuntimeError("Existing MSVC runtime not found")
for path in versions[-1].glob("*.dll"):
    copy(path, target / path.name)
for directory in ("ai", "docs", "licenses", "automation"):
    tree(root / directory, target / directory)
copy(root / "licenses/Compositor-MIT.txt", target / "LICENSE.txt")
copy(root.parent / "docs/windows-format-v17.md", target / "docs/windows-format-v17.md")
copy(root.parent / "docs/windows-format-v18.md", target / "docs/windows-format-v18.md")
copy(root.parent / "docs/windows-format-v19.md", target / "docs/windows-format-v19.md")
# The local companion shares its already-installed dependencies; no npm install.
dependencies = root.parent.parent / "Compositor/windows/mcp/node_modules"
link = target / "automation/mcp/node_modules"
if dependencies.is_dir() and not link.exists():
    subprocess.run(["cmd", "/c", "mklink", "/J", str(link), str(dependencies)], check=True, capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
(target / "启动界面.cmd").write_text('@echo off\nchcp 65001 >nul\nstart "" "%~dp0PrismPhotoStudio.exe" --profile "%~dp0PreviewProfile"\n', encoding="utf-8")
(target / "LOCAL-PREVIEW.txt").write_text("本机运行目录，后续构建原位更新。使用“启动界面.cmd”启动隔离配置。\n未生成 ZIP/Setup，未安装，不改变文件关联或用户项目。\nAI 模型按已有按需准备流程使用；自动化 companion 共用既有 node_modules。\nQt 对应源码保留在工作区 windows-qt/.tools/license-sources，不重复复制。\n", encoding="utf-8")
receipt = {"executable": str(target / exe.name), "sha256": digest(target / exe.name), "format": "local-directory", "installer": False, "archive": False}
shortcut_env = env.copy()
shortcut_env["COMPOSITOR_PREVIEW_DIR"] = str(target)
subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", r'''
$preview = $env:COMPOSITOR_PREVIEW_DIR
$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut((Join-Path $preview 'Prism Photo Studio.lnk'))
$shortcut.TargetPath = Join-Path $preview 'PrismPhotoStudio.exe'
$shortcut.Arguments = '--profile "' + (Join-Path $preview 'PreviewProfile') + '"'
$shortcut.WorkingDirectory = $preview
$shortcut.IconLocation = $shortcut.TargetPath + ',0'
$shortcut.Save()
'''], env=shortcut_env, check=True, capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
(target.parent / "preview-manifest.json").write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding="utf-8")
print(json.dumps(receipt, ensure_ascii=False))
