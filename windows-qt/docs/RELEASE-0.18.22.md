# Prism Photo Studio 0.18.22

Dragging a material and immediately scrolling could leave the old canvas visible while full-source rebuilding and viewport requests repeatedly displaced one another. Continuous zoom-out could also discard every completed viewport because newer input had already exceeded its bounds.

- Publish a complete sharp viewport and its camera together as soon as it advances toward the requested zoom. Retain a settled sharp frame when the full source arrives, so the stationary view does not resample again.
- Keep post-move source preparation running during wheel input, reuse native surfaces for bounded damage, and preserve linked-mask transforms during pure translation. Full-resolution source pixels and the existing full mip rebuild remain authoritative.
- Cache selection geometry between camera-only paints, crop transparent layer intermediates without changing blend order. Reuse byte-identical uniform raster regions through the original sampling path. Batch adjacent display-page reads and isolate thumbnail reads from the canvas working set.
- Retire old spilled display pages on a background worker to avoid file cleanup blocking wheel events. Existing page and workspace limits remain in effect.

Validation uses the read-only 8000 × 4500 FROST X PSD at a 2142 × 848 viewport, with 100 wheel inputs at 8 ms intervals, direction changes, and a second burst immediately after moving N01. The previous single-step checks did not cover this interaction. Both the common 8% comparison and the user's 19% setting are exercised; event-plus-paint timings are not a hardware-independent frame-rate guarantee.

Targeted checks cover compositing pixel references, linked masks, incremental source versus fresh full composition, stationary drag pixels, settled fractional zoom at 1×/2× DPI, transform selection/undo, cancellation, and an isolated installed-runtime save/reopen round trip. Local detailed results are in `windows-qt/validation/wheel-0.18.22/`; final reports supersede exploratory measurements. Native project format remains v19.

On this machine, the common 8% fresh-wheel mean fell from 57.08 ms to 7.28 ms. At the user's 19% setting, the post-move burst averaged 6.63 ms (p95 10.16 ms, maximum 14.44 ms) for input plus painting. The longest unchanged-camera interval while another zoom was requested was 62.20 ms; this is separate from paint cost and is not a claim of zero remaining latency. All final targets were reached. The baseline displayed the old visual in all 100 post-move samples; the final user-step run had 4 initial old-visual samples while the first current sharp frame was prepared.
