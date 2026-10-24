# Windows project format v15: shape paints and expanded gradients

Windows 0.10.0 writes v15 and reads versions 1–14. The macOS `.comp` format and `ProjectManifest.current` are unchanged.

Ordinary shapes may add:

- `strokeAlign`: `inside`, `center` or `outside`. Missing means center. Open lines always use centered strokes.
- `lineJoin`: `round`, `miter` or `bevel`. Missing means round. Miter joins use a limit of 10. Render bounds and rasterization include the transformed stroke extent, including miter allowance.
- `paint`: a fill definition with `kind` (`none`, `solid`, `gradient`, `pattern`), `color` (`#rrggbb`) and `opacity` (0–1). The legacy `fill` remains a color/none fallback. Missing `paint` preserves the legacy fill.

Paints may retain inactive settings when switching kinds. `gradient` follows v14 gradient geometry, except its start/end coordinates are fractions of shape width/height. The gradient therefore follows shape resizing. `pattern` is `checker`, `dots`, `stripes` or `image`; `color2` supplies the secondary RGB color; `scale` is 1–1000 percent; `offsetX`/`offsetY` are local pixel offsets within ±100000. Image patterns require a PNG `data` URL with dimensions at most 512×512. Larger imported images are resized at import. Pattern pixels are decoded in both the main renderer and background worker. The stroke stays a solid color, with its existing dash controls.

Gradients additionally support `angle`, `reflected` and `diamond` alongside `linear` and `radial`. Given the endpoint vector, let `u` be projection from the start divided by its length and `v` the perpendicular distance divided by that length. Reflected uses `abs(u)`, diamond uses `abs(u)+abs(v)`, and angle uses `atan2(v,u)/(2π)` wrapped into [0,1). Existing linear and radial behavior remains unchanged. New optional boolean `reverse` reverses effective stops, and `useOpacity: false` ignores per-stop opacity without discarding it. These apply to fill and gradient-overlay records.

All added fields/types require v15. Invalid paint data, alignment, joins and gradient toggles are rejected. Loading/selecting older shapes does not add new fields. Shape dimensions/placement follow the drawing gesture; explicit appearance edits are stored by kind under `compositor.shapeTools.v1`. `compositor.shapeColors.v1` retains up to 16 recent colors. Gradient defaults remain under `compositor.gradient.v1`, now including reverse/opacity toggles. Selection, opening projects, canceled dialogs and canceled numeric drags do not overwrite confirmed defaults. Resetting property defaults clears the shape toolbar defaults as well.

Top and property controls update the same shape data. Multi-selection changes eligible ordinary shapes in one history transaction; a locked selected shape prevents the change. Mixed values are indicated in the toolbar. Shape-fill dialogs preview selected shapes and restore them before commit/cancel, allowing one undo record on confirmation.

PNG/JPEG flatten shapes and gradients. PSD keeps separate rendered shape layers; continue editing vector/paint parameters in `.ccomp`. Gradient-overlay effects exchange supported five-type color/opacity stops, with existing approximation warnings for unsupported independent opacity positions or midpoints. No claim of lossless Photoshop descriptor exchange is made.
