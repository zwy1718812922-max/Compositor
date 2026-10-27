"""Freeze enums from the baseline's MIT ag-psd adapter; generation is build independent."""
import hashlib
import json
from pathlib import Path
import re

source = Path("E:/Compositor/windows/node_modules/ag-psd/dist/descriptor.js")
text = source.read_text(encoding="utf-8")
names = {"BlnM", "BESl", "bvlT", "BESs", "BETE", "IGSr", "GrdT", "gradientInterpolationMethodType", "ClrS", "FStl", "FrFl"}
enums = {}
pattern = r"exports\.(\w+) = \(0, helpers_1.createEnum\)\('([^']+)', '([^']+)', \{(.*?)\n\}\);"
for name, kind, fallback, body in re.findall(pattern, text, re.S):
    if name not in names:
        continue
    values = {quoted or plain: value for quoted, plain, value in re.findall(r"(?:'([^']*)'|(\w+)):\s*'([^']*)'", body)}
    enums[name] = {"type": kind, "default": fallback, "values": values}
assert set(enums) == names
out = Path(__file__).resolve().parents[1] / "src/interop/generated/psd-effect-enums.h"
out.parent.mkdir(exist_ok=True)
if out.exists():
    raise RuntimeError("Enums already frozen; preserve the original source identity")
digest = hashlib.sha256(source.read_bytes()).hexdigest()
out.write_text("// Generated from the baseline MIT ag-psd descriptor.js; SHA256 " + digest + "\n#pragma once\ninline constexpr char PsdEffectEnums[] = R\"ENUMS(" + json.dumps(enums, separators=(",", ":")) + ")ENUMS\";\n", encoding="utf-8")
print(json.dumps({"sourceSHA256": digest, "enums": len(enums)}))
