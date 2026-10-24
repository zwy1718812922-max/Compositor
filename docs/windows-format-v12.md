# Windows project format v12: editable curves

New Windows saves use version 12; versions 1–11 remain readable. The macOS `.comp` format and `ProjectManifest.current` are unchanged.

A curve is a `shape` layer with `shape.kind: "path"`. Its standard layer transform, visibility, opacity, masks, hierarchy, clipping and effects use existing layer fields. Path data is rejected in a project labeled v11 or earlier.

| Shape field | Meaning |
| --- | --- |
| `mode` | `interpolate` or `control` |
| `degree` | Integer requested polynomial degree, 1–11; default 3 |
| `points` | Ordered local `{x, y}` input locations, 2–1024, finite coordinates within ±100000 |
| `closed` | Boolean; a closed curve requires at least three input points |
| `closure` | `smooth` for a periodic spline or `sharp` for clamped closure |
| `width`, `height` | Local bounds including stroke padding; finite, positive and at most 16384 |
| `fill` | `none`; this version draws curve strokes only |
| `stroke` | Six-digit hexadecimal RGB color |
| `strokeWidth` | 0.1–500 local pixels |
| `pathStyle` | `solid`, `dash` or `path` |
| `lineCap` | `round` or `butt`; closed curves have no open endpoint caps |
| `dashLength`, `dashGap` | 0.1–10000 local pixels |

Do not repeat the first input point to close a curve. Consecutive input points must be at least 0.0001 local pixels apart. Geometry is compiled during project validation, before the editor replaces the current document.

Control curves use clamped uniform unit-weight B-splines; smooth closure uses a periodic uniform basis. Interpolation solves a spline through the input locations, with chord-length parameters and averaged knots for open/clamped curves and periodic uniform parameters for smooth closure. Sharp closure appends an internal copy of the first input point for evaluation only. Effective degree is `min(degree, storedPointCount - 1)` for either mode or closure. The requested degree remains saved so adding points activates the higher degree. Degree 1 produces a polyline, including at its closed seam.

Degrees up to 3 convert exactly into cubic drawing spans. Higher degrees use adaptive cubic spans, testing seven interior parameter locations against a 0.0001 local-pixel threshold, with bounded subdivision (16 levels, 65536 spans). These spans are derived cache data, not serialized. Rendering, path overlays, stroke hit testing and export use the shared geometry module. The original input points and requested degree remain editable.

Bounds use cubic extrema and half-width stroke padding, not the control polygon hull. Reframing changes local points and layer translation together, preserving document positions. Nonuniform scale normalization also scales the input points.

`pathStyle: "path"` paints no fill or stroke. It remains an editable project layer and is visible as an editing overlay when selected for point editing. It contributes no visible pixels to PNG, JPEG or PSD export. Visible curves are baked to pixel layers in PSD, as with existing shape layers; PSD does not retain these spline construction parameters. Project history and `.ccomp` retain them.

Creation defaults live separately under `compositor.curves.v1` and contain only degree and appearance fields, never curve points or placements.
