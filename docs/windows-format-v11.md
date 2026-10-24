# Windows format v11: editable image corners

Windows 0.10.0 saves `.ccomp` v11 and reads v1–v10. The macOS `.comp` schema and `ProjectManifest.current` are unchanged.

Raster layers may contain `cornerRadii`: four finite source-pixel radii in clockwise order, starting at top left. Each radius is between zero and half the smaller source image dimension. Absence is equivalent to `[0,0,0,0]`; earlier versions reject the new field. The original PNG `data` remains unchanged.

A cached coverage mask clips filtered raster content in layer-local coordinates before existing masks and layer effects. Its transform follows the image, including rotation, reflection and nonuniform scaling. Image resizing scales and clamps the radii to the new source dimensions. Undo, duplication and save/reopen retain these parameters. The mask uses a source-aligned grid and 4×4 subpixel coverage at curved edges, shared by CPU/GPU content surfaces and tiled export. Visible source tiles are cached within 32 MiB per image and the shared soft budget; closing the document releases them. PNG/JPEG and PSD exports bake the visible rounded image; baked PSD rasters omit `cornerRadii` to avoid applying the rounding twice.

In the move tool, an unlocked, visible, single active raster shows a corner handle only when the pointer approaches that corner or its handle. Dragging changes all four radii; Alt changes just the dragged corner. Drag start retains the current radius so clicking a handle does not jump. Escape/pointer cancellation restores the original values and undo state. The editing target must be image pixels, not a layer mask. The rounded clip does not replace or edit a user's existing mask.
