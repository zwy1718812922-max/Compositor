"""Compare all native 96MP export pixels with the frozen, unchanged old CPU result."""
import datetime
import hashlib
import json
from pathlib import Path
import sys
import numpy as np
from PIL import Image

root = Path(__file__).resolve().parents[1]
native_evidence = Path(sys.argv[1]).resolve()
old_evidence = root / 'validation/filter-capacity-old-2026-10-27T08-26-33-888Z'
old = json.loads((old_evidence / 'summary.json').read_text(encoding='utf-8'))
native = json.loads((native_evidence / 'summary.json').read_text(encoding='utf-8'))
original = json.loads((Path(old['nativeEvidence']) / 'summary.json').read_text(encoding='utf-8'))
assert old['passed'] and native['passed']
assert native['inputSHA256'] == original['inputSHA256']
assert native['native']['sourceRgbaSha256'] == old['inputRgbaSHA256']
def stack(report):
    return [{key: value for key, value in f.items() if key != 'id'} for f in report['native']['stack']]
assert stack(native) == stack(original), 'Frozen reference requires identical filter parameters'
reference = Path(old['dataRoot']) / 'old-output.rgba'
with reference.open('rb') as stream:
    assert hashlib.file_digest(stream, 'sha256').hexdigest() == old['oldRgbaSHA256']
out = root / 'validation' / ('filter-capacity-frozen-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
out.mkdir()
report = {'passed': False, 'nativeEvidence': str(native_evidence), 'oldEvidence': str(old_evidence),
          'oldRgbaSHA256': old['oldRgbaSHA256'], 'scope': 'All 96MP pixels; independent Pillow decoder and frozen actual old software reference. No latency/performance claim.'}
try:
    expected = np.memmap(reference, dtype=np.uint8, mode='r', shape=(8000, 12000, 4))
    Image.MAX_IMAGE_PIXELS = 100000000
    with Image.open(Path(native['dataRoot']) / 'filtered.png') as encoded:
        assert encoded.size == (12000, 8000)
        actual = np.asarray(encoded.convert('RGBA'))
    digest = hashlib.sha256()
    maximum_alpha = maximum_rgb = outside = 0
    first = []
    for y in range(0, 8000, 128):
        a, b = actual[y:y+128], expected[y:y+128]
        digest.update(a.tobytes())
        alpha = np.abs(a[:, :, 3].astype(np.int16) - b[:, :, 3].astype(np.int16))
        ap = (a[:, :, :3].astype(np.uint16) * a[:, :, 3:4] + 127) // 255
        bp = (b[:, :, :3].astype(np.uint16) * b[:, :, 3:4] + 127) // 255
        rgb = np.abs(ap.astype(np.int16) - bp.astype(np.int16)).max(axis=2)
        maximum_alpha = max(maximum_alpha, int(alpha.max()))
        maximum_rgb = max(maximum_rgb, int(rgb.max()))
        bad = (alpha > 1) | (rgb > 2)
        outside += int(bad.sum())
        if len(first) < 10:
            for yy, x in np.argwhere(bad)[:10-len(first)]:
                first.append({'x': int(x), 'y': y+int(yy), 'alpha': int(alpha[yy, x]), 'premultipliedRgb': int(rgb[yy, x])})
    report.update(pixels=96000000, maximumAlpha=maximum_alpha, maximumPremultipliedRgb=maximum_rgb,
                  outsideTolerance=outside, first=first, nativeRgbaSHA256=digest.hexdigest())
    assert not outside, 'Native export differs from frozen old CPU reference'
    report['passed'] = True
finally:
    (out / 'summary.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
print(json.dumps({'passed': True, 'evidence': str(out), 'alpha': maximum_alpha, 'premultipliedRgb': maximum_rgb}), flush=True)
