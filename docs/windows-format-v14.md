# Windows project format v14: editable gradients

New Windows saves use version 14. Versions 1–13 remain readable. The macOS `.comp` schema and `ProjectManifest.current` are unchanged.

Gradient fill layers may store an optional `fill.gradient` record:

```json
{
  "type": "linear",
  "stops": [
    { "position": 0, "color": "#ff0000", "opacity": 1 },
    { "position": 0.5, "color": "#00ff00", "opacity": 0.7 },
    { "position": 1, "color": "#00ff00", "opacity": 0 }
  ],
  "start": { "x": 100, "y": 200 },
  "end": { "x": 500, "y": 200 }
}
```

- `type` is `linear` or `radial`.
- `stops` contains 2–32 entries in nondecreasing position order. Position and opacity are finite values from 0 to 1. Color is a six-digit RGB hex string. Equal positions are valid hard transitions.
- `start` and `end` are layer-local points with finite coordinates within ±100000. Their distance must be at least 0.000001 pixels. Linear gradients project onto this segment. Radial gradients use `start` as center and the segment length as radius. Endpoint colors extend outside the segment/radius.
- Node opacity multiplies layer opacity. Transparent presets retain the foreground RGB in both endpoints to avoid a dark fringe. The CPU effect sampler interpolates premultiplied color and opacity.

The existing `fill.color`, `fill.color2`, `fill.angle`, `fill.scale` and `fill.pattern` fields remain present for validation and compatibility. `fill.gradient` takes precedence when present and is allowed only for `kind: "gradient"`. Old fills without the field retain their original two-color renderer and appearance. Selecting an old fill does not mutate it; an explicit gradient edit upgrades it in one undo step.

`styles.gradientOverlay.gradient` uses the same type and stops without `start` or `end`. Existing effect angle, scale, reverse, blend and overall opacity continue to apply. Both new gradient fields require v14; older-version files containing them are rejected.

The G tool creates an editable fill layer. A document selection becomes a compact linked mask with an outside default of black. Gradients applied directly to an existing mask paint its pixels and participate in ordinary document undo. Control handles and editing previews are never saved or exported. Image resizing scales gradient placement with the layer's local geometry.

Creation defaults live outside projects under `compositor.gradient.v1`: `{gradient: {type, stops}, opacity}`. They exclude control-point placement. Explicit confirmed edits persist, while selection, opening a project, preview and cancel do not replace them. The existing persistent user profile retains these settings across restarts and installation updates.

PNG/JPEG flatten gradients. PSD exports bake new gradient fills into individual pixel layers to preserve their appearance; `.ccomp` preserves full editability. Supported linear/radial gradient-overlay effects export all matching color/opacity stops. PSD imports can approximate independent opacity locations or nonstandard midpoint settings and report that limitation; this is not a lossless exchange of all Photoshop gradient descriptors.
