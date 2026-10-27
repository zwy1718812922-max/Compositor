"""Refresh resources for the checked-in UI vectors without redrawing artwork."""
from pathlib import Path
root = Path(__file__).resolve().parents[1] / "src/ui"
resources = ['<RCC><qresource prefix="/editor/icons">']
for icon in sorted((root / "icons").glob("*.svg")):
    resources.append(f'<file alias="{icon.name}">icons/{icon.name}</file>')
resources.append('</qresource></RCC>')
(root / "editor-icons.qrc").write_text("\n".join(resources) + "\n", encoding="utf-8")
print("Refreshed icon resource index; vector artwork preserved.")
