# Windows project format v13: curve editing and independent dash spacing

New Windows saves use version 13. Versions 1–12 remain readable. The macOS `.comp` schema and `ProjectManifest.current` are unchanged.

The v12 curve fields remain supported. v13 adds these optional shape fields:

| Field | Meaning |
| --- | --- |
| `dashMetric` | `visible` or `path`. Missing means the legacy path-based gap. With `visible` and round caps, the renderer adds `strokeWidth` to the centerline dash gap. |
| `bezierChain` | Boolean for curve shapes. When true, an open, degree-3 control curve stores consecutive cubic spans in a `3n + 1` point array. Adjacent spans share an endpoint. Coincident handle positions are valid. |
| `dashLength`, `dashGap` | For ordinary shapes, an optional pair of finite values from 0.1 to 10000 local pixels. Curve shapes still require both. |
| `lineCap` | For ordinary shapes, optional `round` or `butt`; absent retains the old cap behavior. |

These added fields require version 13. Existing v12 curves without `dashMetric` keep their original appearance, including the original round-cap gap behavior. Older ordinary shapes without the new fields retain width-proportional dash rendering until their stroke settings are edited. Before a width edit, the editor freezes the old absolute lengths. New shapes and curves use independent absolute spacing. Editing a curve's gap opts it into `visible` spacing. The round-cap compensation describes blank distance along the path; tight curvature can affect the shortest distance between visible outlines.

Connection compiles both source curves to cubic spans and transforms the target spans into the active layer's local coordinates. This preserves rotations, anisotropic scales and flips. A separate bridge span connects distinct endpoints; smooth mode aligns its tangents with both curves. Coincident smooth endpoints share a tangent direction. Higher-degree spans retain the existing v12 cubic approximation tolerance. The merged layer retains the active layer's appearance, placement and parent. Connections across parents or involving masks, clipping or enabled effects are rejected before mutation. The target layer is removed only on apply, in the same undo transaction. A joined curve remains editable through its native control points; degree changes, insertion, deletion, closure and continuation convert the controls back to the regular spline model and may change its shape.

Rebuilding fits a control B-spline using sampled least squares, with 2–128 control points and degree 1–11. The point count must exceed the degree. Open endpoints remain fixed. Periodic and sharp closure retain their respective behavior. Preview reports an approximate, bidirectional sampled deviation in document pixels; it is not a guaranteed global error bound. Preview, hover and original-curve reference guides are transient and never saved or exported.

Creation defaults are separate from document data:

- `compositor.curves.v1`: degree, stroke appearance, closure and dash metric; no points or placement.
- `compositor.curvePreferences.v1`: last creation mode, reference-guide toggle and curve-snap toggle.
- `compositor.curveOperations.v1`: last rebuild point count/degree and endpoint/connection mode; no target layer identity.

Selecting or opening a curve does not replace creation defaults. Explicit parameter edits persist; finishing a drawing and moving points do not copy an existing curve's appearance into the defaults. Resetting defaults leaves document geometry intact. These settings live in the existing persistent user profile, outside installation files.
