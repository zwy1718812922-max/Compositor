# Shape paints, toolbars and stroke bounds (2026-10-23)


## 2026-10-24: Real source and independent-layer capacity

Both hosts pass the real 12000x8000 RGB24-noise PNG workflow, full exported RGBA hash, and close cleanup. Native's final 64 MiB read LRU also passed a separate 96MP I/O rerun. Both hosts reached exactly 2 GiB of disk page files and 512 MiB resident source bytes: 24 independent 4096x4096 sources completed; source 25 was refused without changing retained data. Verified cross-page samples, failed edits, release/retry, injected I/O failure and cancellation. Separate three-layer 4096x2304 real UI projects save/reopen and export every layer with exact hashes. High-entropy 96MP project encoding above 128 MiB is safely refused; this is not full large-project persistence or real-time performance. OS peaks and raw timings are reported separately. 173 model, 6 MCP, 37 UI tests, 20 targeted host suites and both strict pixel matrices pass. Opaque import is exact; alpha import retains the established alpha=0/premult<=2 criterion (observed <1). No installation/dependency update. Evidence: validation/architecture-upgrade/capacity-20261024; details: ../docs/windows-raster-capacity-validation.md.

## 2026-10-24: P3–P5 source, scheduling and streaming work

171 model tests and 6 MCP tests pass. The related 37 UI tests pass after disk-page integration. The final 20 targeted host suites pass, including disk-backed editing and cross-document close safety. Both hosts pass strict reference checks for 81 color/ICC cases with 27 PNGs and 96 non-solid cases with 32 PNGs. The local software exits for P3–P5 are complete; capacity and hardware limits below remain explicit. Evidence: validation/architecture-upgrade/p3-p5-final-20261024; details: ../docs/windows-p3-p5-execution.md.

Sources above 8 Mi pixels use immutable 512-pixel pages and COW history. Both hosts implement disk paging with a 192 MiB residency target, a process-wide 2 GiB physical-store quota, SHA256, durable dual copies, replica repair and RAM preservation on failed writes. Dense 4096x2304 forced-disk lifecycle checks passed 20 cycles per host, with managed sources/tasks and host page files released after each close. Cold synchronous reads cost latency and may increase OS peaks; they are not a general performance win. Crash cleanup covers temporary owned caches, not recovery of unsaved projects. High-entropy 96MP source capacity, other hardware and P6 remain unverified/unimplemented as documented. No installation or dependency update.

## 2026-10-24: Explicitly authorized MCP-host installation

After the user's explicit installation request, backed up the previous installation and ZIP/Setup, installed the current native build with exit 0, and verified 243 runtime files against ZIP SHA256 hashes. Repeated the full nine-tool MCP verification against the installed executable using an isolated profile and self-created projects: all checks passed, no page errors. Preserved the normal WebView2 profile and external AI directory; did not terminate user processes. Evidence: validation/mcp-first-20261024/install-20261024-035245. The companion remains in the workspace and uses existing Node.js; launch.mjs now accepts --executable for the installed host. Client settings were not changed; normal desktop startup keeps MCP off.

## 2026-10-24: Local MCP automation and AI guide

Native WebView2 and Electron both passed actual SDK client → stdio MCP process → named pipe → renderer/history transactions. Nine tools and compositor://guide support document/layer queries, bounded PNG previews, document activation/creation, batched text/shape/property editing, undo and redo. Verified exact retry replay, revision/inactive/busy/input guards, whole-batch validation, real mid-batch linked-mask failure rollback, no-change history behavior, ordinary UI save, wrong token and unknown-method rejection. Evidence: validation/mcp-first-20261024, including source/build hashes, PNGs, saved projects and per-host JSON. 155 existing model tests, 6 MCP tests, 24 serial interaction/filter/GPU tests passed; new companion dependencies have zero known npm audit findings. Two stale UI selectors were updated for the existing auxiliary panel and collapsed text quick-actions/transform sections; original failure traces retained. Native development build updated; no packaging, installation or client settings changes. Node.js 20+ required for the separate companion; MCP save/export/import/long-task cancellation and brand-specific client setup remain outside this first version. See ../docs/compositor-mcp-ai-guide.md and ../docs/windows-mcp-implementation.md.

## 2026-10-24: P0 baseline and diagnostics completed

Current post-refactor baseline: both hosts, three sizes, ordinary/complex fixtures, six paths; 720 measured timing samples, 216 warmups and 72 cache-cold samples, plus startup, process-tree memory traces, 48 short-render memory bursts, cancellation and 16384/16385 capacity checks. Each host passed 20 core lifecycle and 20 real file-open/edit/discard-close UI cycles with zero managed bytes after close and unchanged input files. 155 model tests passed. Raw CSV/JSON/process traces and calibration failures are retained. This is not reconstructed pre-upgrade performance or proof that all optimization targets passed. No product source/build/package/install changes. Evidence: validation/architecture-upgrade/p0-completion-20261024-024240; reports: ../docs/windows-p0-completion.md and ../docs/windows-p0-known-issues.md.

## 2026-10-24: Shape and overlay PNG grid coverage

Both hosts passed 10 shape-gradient/pattern and overlay scenes under three encoding parameter sets. Parameter-dependent cases dropped from 6/10 to zero; default hashes remain unchanged. 153 models, 14 GPU/filter interactions and the previous 12-scene grid suite passed. No package or installation. Evidence: validation/architecture-upgrade/png-paints-20261024; details: ../docs/windows-png-paint-coverage.md.

## 2026-10-24: PNG document render grid independent of encoding parameters

Both hosts passed 12 larger non-solid scenes with three encoding parameter sets. Previously 10/12 scenes depended on encoding size; now all parameter sets match, and default output hashes remain unchanged. 152 models, 14 filter/GPU interaction tests, both hosts' 81-case/27-PNG prior matrices, boundary/cancellation/retry checks passed. Only source and development build updated; no package or installation, per explicit user instruction. Evidence: validation/architecture-upgrade/png-grid-20261024; details: ../docs/windows-png-render-grid.md.

## 2026-10-24: Bounded single-tile non-solid PNG compositing

Both hosts' 32 small-tile PNG cases now match their full-frame references exactly (12 previously differed); all other fields in the 96-case matrix remain unchanged. Boundary 512/513, cancellation, injected failure/retry and resource cleanup checks passed. 150 models, 14 filter/GPU interaction tests and both hosts' 81-case/27-PNG previous strict matrix hashes passed. Installed 241 files match ZIP hashes; previous install/packages preserved. A retained composite adds at most 512x512 nominal RGBA pixels (1 MiB), plus existing caches/bands; larger documents keep the previous path. Evidence: validation/architecture-upgrade/png-single-tile-20261024; details: ../docs/windows-png-single-tile.md.

## 2026-10-24: Non-solid transformed fill edge matrix

Both hosts passed strict stored-reference checks for 96 gradient/pattern scenes, including rotation/skew/flip, masks/shadows and three scales. Worker and 32 full-frame PNG references match Canvas exactly; renderBounds exterior alpha count is zero. Small-tile PNG differs in 12/32 cases (maximum alpha 1, premultiplied color 1.482353/255); actual WebGL2 maximum differences are alpha 1/color 2.294118/255. These differences remain recorded, not declared fixed. Managed release bytes/page errors are zero. Evidence: validation/architecture-upgrade/nonsolid-edges-20261024; details: ../docs/windows-render-nonsolid-edges.md. Runtime/build/install unchanged.

## 2026-10-24: ICC synchronous/asynchronous loading races

150 model tests (including two new independent transform-handle tests), 14 filter/GPU interaction tests, real LCMS race/lifecycle checks, and both hosts' 81-case/27-PNG strict hash matrices passed. Twelve concurrent owners now hold 24 live transforms and release all of them. Installed 241 files match ZIP SHA256. Old installed validation profiles were archived after a long-path backup failure; build and installed runtime no longer contain validation directories. Evidence: validation/architecture-upgrade/icc-races-20261024; details: ../docs/windows-icc-races.md.

## 2026-10-24: Review fixes and ICC ownership

148 model tests, 14 filter/GPU interaction tests, both hosts' 81-scene/27-PNG strict reference matrices and cache review regressions passed. ICC lifecycle checks cover shared owners, last-owner disposal, borrowed-reference reconstruction, bounded idle configurations, close during initialization and failure retry. Evidence: validation/architecture-upgrade/icc-lifecycle-20261024. Installed runtime matches all 241 ZIP hashes; previous install/packages preserved. Validation host now resolves relative profile folders to absolute paths to keep test files out of build output.

## 2026-10-24: P3 integer artboard pixel-operation clipping

148 model tests and 22 advanced/filter/GPU Playwright tests passed. Both hosts passed 48 independent references covering adjustments, pass-through/opacity groups and nested artboards, plus 16 PNGs, patch/dirty rendering and subsequent sibling/root-adjustment scope. All 48 pre-change cases modified pixels outside the board; final main/Worker/PNG/reference differences and outside changes are zero.

The previous 81-scene/27-PNG path hashes remain unchanged on each host. Original 12-solid/48-artboard references and cache/dirty/GPU failure/loss/recovery checks passed; managed release bytes/page errors are zero. Existing RGB quantization and complex ICC/group differences remain documented. Evidence: `validation/architecture-upgrade/p3-artboard-20261024-003627`; details: `../docs/windows-artboard-pixel-clipping.md`.

Installed with exit 0; all 241 ZIP runtime files match installed SHA256. Previous installation/packages backed up, profile/external AI preserved, formal application left closed. Record: `validation/architecture-upgrade/p3-artboard-20261024-003627/install-20261024-004109/installed-package.json`.

## 2026-10-23: P3 procedural gradient evaluation and lookup reuse

148 model tests, 14 filter/GPU Playwright tests and original gradient UI/export suites on both hosts passed. Each host preserves all pre-change hashes for 30 new gradient cases and 10 PNGs, plus every path hash in the previous 81-scene/27-PNG matrix. Thirteen lookup reuse/invalidation/eviction states and cache/dirty/GPU failure/recovery checks passed; released managed bytes/page errors are zero.

For a 192x128 fill in a 1024x768 viewport (3 warmups/10 measurements), Native angle-gradient P50 improves 109.5 to 6.6 ms and Electron 87 to 6.5 ms. Sampling evaluates 25545 pixels instead of 786432; pattern canvas extent remains unchanged to preserve pixel phase. No whole-app performance or process-peak claim. Evidence: `validation/architecture-upgrade/p3-gradient-20261023-232154`; details: `../docs/windows-procedural-gradient-optimization.md`.

Installed with exit 0; all 241 ZIP runtime files match installed SHA256. Previous installation/packages backed up; user settings/external AI preserved; formal app left closed. Record: `validation/architecture-upgrade/p3-gradient-20261023-232154/install-20261023-233524/installed-package.json`.

## 2026-10-23: P3 mutable filter cache boundaries

144 model tests and all 14 filter/GPU Playwright scenarios passed. Both hosts passed 15 cached/fresh comparisons, mutable LUT main/Worker/PNG parity, a 512 KiB soft-budget eviction case, and 140 parameter changes across prefix-cache rollover. The pre-change main/PNG error reached 102; final differences are zero. Equivalent parameters reuse tiles. All 81 matrix scene path hashes and 27 PNG hashes per host remain unchanged from the previous accepted build. Cache/dirty/GPU failure/loss/restoration checks passed; release bytes/page errors are zero.

Exact mutable-LUT validation adds 6,591,064 snapshot bytes for the 65-level fixture and 0.6–1.6 ms warm-path P50; this is an explicit correctness cost, not a performance claim. Evidence: `validation/architecture-upgrade/p3-cache-20261023-224236`; details: `../docs/windows-filter-cache-boundaries.md`. Formal update must wait while the user application is running.

After the user saved/closed and requested installation, the update completed with exit 0; all 239 ZIP runtime files match installed SHA256. Previous installation/packages backed up; profile/external AI preserved; formal application left closed. Record: `validation/architecture-upgrade/p3-cache-20261023-224236/install-20261023-225444/installed-package.json`.

## 2026-10-23: P3 fractional coverage and artboard clipping

141 model tests and all 22 advanced/filter/GPU Playwright tests passed. Both hosts passed 12 solid coverage cases, 48 independent artboard references, the expanded 81-case matrix and cache/dirty/GPU failure/loss/restoration checks. Solid repeated-frame alpha is stable; analytic alpha/premultiplied errors are below 1/255. All 48 main-thread artboard references match exactly; cross-context quantization is reported separately.

Supported solid-background GPU comparisons improve from alpha 44 / premultiplied 31.929 to alpha 2 / premultiplied 2.6. Of 81 matrix scenes, 56 retain all path hashes; changes are limited to fractional solid fills and corrected artboards. Only the artboard PNG changes among 27 exports. Managed/GPU bytes return to zero and page errors are zero. Evidence: `validation/architecture-upgrade/p3-edges-20261023T134716`; details and remaining P3 limits: `../docs/windows-render-edges.md`.

Installed successfully: 238 ZIP runtime files match installed SHA256, previous program/packages backed up, profile/external AI preserved, formal application left closed. Record: `validation/architecture-upgrade/p3-edges-20261023T134716/install-20261023-220351/installed-package.json`.

## 2026-10-23: P3 shared color policy and expanded references

138 model tests passed. Native/Electron each passed 81 pre/post render comparisons and 27 PNG comparisons; except two intentional average-filter edge fixes, all existing path hashes remain unchanged. Disabled ICC proof now matches RGB proxy Worker output; real SWOP ICC/alpha swatches match an independent transform exactly. Each host retains 69/81 exact main/Worker and 23/27 exact PNG/full-frame cases; other differences are preserved and documented.

All 14 targeted GPU/filter Playwright scenarios passed across the initial 13 successes and one rerun after replacing a stale v11 assertion with the existing format constant. Both hosts passed cache/dirty propagation and GPU failure/loss/restoration checks. Managed bytes and GPU textures return to zero. Evidence: `validation/architecture-upgrade/p3-color-20261023-212459`.

P3 remains open: existing fractional bottom-right GPU/Canvas coverage reaches alpha 44 / premultiplied 31.929, and complex group/ICC edges retain smaller differences. See `../docs/windows-render-color-policy.md`; no blanket tolerance increase, new hardware claim or format change.

Installed successfully: all 237 ZIP runtime files match installed SHA256. Previous installation/packages backed up; user profile/external AI preserved, formal application left closed. Record: `validation/architecture-upgrade/p3-color-20261023-212459/install-20261023-213906/installed-package.json`.

## 2026-10-23: P3 render plan, shared bounds and surface context

135 model tests and 11 targeted Playwright tests passed. Native/Electron each retain all 33 pre-change CPU/GPU pixel hashes and bounds. Cache reuse/invalidation, clipping/backdrop dirty propagation, Worker parity, GPU execution failure/context loss/restoration and managed-resource release checks passed. Existing shape, gradient, gesture and transform suites passed on both hosts. P3 full color/filter/hardware matrix remains pending.

Installed successfully: 236 ZIP runtime files match installed SHA256; previous program/packages backed up, user profile/external AI preserved, formal app left closed. Evidence: `validation/architecture-upgrade/p3-plan-20261023-204821`.

## 2026-10-23: parameter drag fixes and initial P3 rendering contract

125 model tests passed. Both hosts passed parameter drag, history, curve, shape and gradient checks; three zoom levels of main-thread/Worker previews match exactly and release managed bytes to zero. Width scrubs coalesce per frame and defer layer-list rebuild; curve degree fields use 12 CSS pixels per integer step. Focused gradient opacity survives background refresh. P3 RenderRequest/geometry is started; RenderPlan and remaining phase acceptance are pending.

Installed successfully, all 233 runtime files match ZIP SHA256; previous application/packages backed up, user settings/external AI preserved. Formal app left closed for manual testing. Evidence: `validation/parameter-drag/20261023-202407`.

## 2026-10-23: P1/P2 architecture build installed for manual testing

Installer exit 0; all 231 ZIP runtime files match installed SHA256. Previous installation and packages backed up; user settings and external AI preserved. Accepted build reused; functional tests were not rerun. Formal app remains closed for user manual testing. Evidence: `validation/architecture-upgrade/p1-p2-completion/install-20261023-140209/installed-package.json`.

- Windows v15 with legacy v1–v14 reading; shape fill modes, normalized gradient geometry, pattern assets, stroke alignment/joins and expanded gradient types/toggles. macOS schema unchanged.
- 24 model/format/curve checks passed. Electron/native shape UI checks passed: 18 stroke extent cases (maximum preview premultiplied difference 2.659), multi-edit, imported pattern, nested picker/cancel, numeric cancel/default preservation, five gradient pixels, restart and editable reopen. Final native also verified creation defaults. Actual PNG difference ≤3/255; PSD composite 0. No page errors.
- Existing gradient regressions passed on both hosts; final native curve regression/export passed. No unrelated suites or global input. Independent stroke masking fixed the earlier worker compound-clip export discrepancy; failed diagnostics retained as history.
- Installed 2026-10-23T00:42:12.6488711+08:00, exit0, 214 ZIP files matched SHA256. Setup 1,125,573 bytes / `a2ac9830bfa45934913b79e3ef8dd696c4f9398912954f7d33d81684ec0e0d23`; ZIP 1,353,483 bytes / `f2537d5f89e6202cb746c1042399343e2252efa3e70b7eb9c3efdb95c1353eff`. Formal app remained closed after installation. Evidence and exact backup in `validation/shape-tools/REPORT.md` and `installed-package.json`.
- Large-scene performance for procedural angle/reflected/diamond gradients has no new benchmark. PSD shapes/gradient fills are rendered layers; retain .ccomp for parameter edits. Previous screen-input validation limits remain in force. User settings/external AI preserved; no dependency install, user-process termination, commit or push.

# Editable gradients (2026-10-22)

- First-stage scope: editable fill geometry, 2–32 color/opacity nodes, linear/radial types, foreground-to-transparent preset and persistent confirmed defaults. Fill dialog and gradient-overlay effect share the editor. New Windows saves use v14; legacy v1–v13 remains readable without mutation on selection. macOS schema unchanged.
- Gradient/project/curve model checks: **21 passed**. `verify-gradients.cjs` passed on Electron and native WebView2 using isolated profiles and test-owned documents, including cancellation/undo, nested color picker, affine endpoint placement, image resize, compact selection masks, mask painting/undo, cross-editor defaults, restart and editable reopen.
- Preview comparison: maximum premultiplied channel differences **1.6942** (linear), **1.8040** (radial). Large 12000×8000 fixture at a 640×480 viewport retained **1,264,896** render-surface bytes. Actual PNG export maximum difference **2**; PSD composite **0**. Source fixtures unchanged, no page errors. New gradient fills in PSD are baked pixel layers; retain `.ccomp` for editing. Supported gradient-overlay effects exchange color/alpha nodes, with explicit approximation warnings for unsupported independent opacity positions/midpoints.
- Related native regressions passed: eyedropper **126** exact original-grid samples, difference **0**, nested picker/curve colors and restart settings; curve interactions, transforms and PNG/PSD export. No global-screen input tests or unrelated full suites. A concurrent two-host UI attempt failed a mask assertion; serial reruns passed. Run these focus-sensitive UI scripts sequentially.
- Build/package/install completed **2026-10-22T20:20:59.9351824+08:00**, installer exit **0**, **211** archive files matched installed SHA256. Setup **1,117,683 bytes**, SHA256 `21a1d52dcb7a9ccb61b0f3f8ed7462183db617d5522a82c24e59bb10d3d42d2c`; ZIP **1,338,412 bytes**, SHA256 `45dee11dfaf3f3c919d58d318ad95f63459f5f26b36aa99b8f26df437e1de690`. Exact backup/install records and evidence: `validation/gradients/installed-package.json` and `REPORT.md`.
- Formal app was closed before installation and was not launched after installation; no user profile changes, dependency installs, user-process termination, commit or push. Previous full-screen eyedropper validation limits remain as documented below.

# Full-screen eyedropper (2026-10-22)

- Toolbar and color-picker screen sampling added; foreground/Alt-background, single screen pixel, cancel preservation and picker transactions. Native uses one capture per display, frozen-screen overlays and local loupe redraw; Electron uses a temporary transparent desktop-sized host. No schema changes (Windows v13).
- Native development and Electron screen scripts each completed successfully with a known external-window **#4A91D3**, Alt background, Esc/command abort, picker candidate preservation/cancel restoration and background commit. Existing eyedropper regressions passed on both hosts, including 126 exact sampling comparisons per host with maximum difference 0.
- **Installed global-input automation did not pass.** Recorded cursor positions departed from the fixture target and selected other colors; later native reruns also had input interference. This has not been isolated or ruled out with exclusive desktop access. Success reports are historical successful runs, not a claim of stable installed-screen validation. No further global-input tests were attempted; user manual verification is pending. Real input scripts require exclusive mouse/keyboard access. No multi-monitor/mixed-DPI/HDR/ICC coverage claim.
- Final build/package succeeded; installed at **2026-10-22T17:56:31.5738769+08:00**, exit 0, all **207** ZIP files matched installed SHA256. Setup **1,111,350 bytes**, SHA256 `c45982159bc41308420d806a999ab57dc7f0cf8b829a9c08174bea34a6b11cff`; ZIP **1,325,453 bytes**, SHA256 `4efde5fa785e3984c8b0b7a83c8603821a2ec51b12a04fc74bae400fc428aebe`. Exact backup/report: `validation/screen-eyedropper/installed-package.json`; behavior, passing/failing evidence and limits: `validation/screen-eyedropper/REPORT.md`.
- Final installation was not launched afterward. User settings, files and AI assets preserved; no user process terminated, dependency install, unrelated suite, commit or push.

# Eyedropper movement performance fix (2026-10-22)

- Reproduced trailing debounce starvation (0 updates during 48 moving frames) and repeated full effect work beyond the previous 16 MiB retained-cache cap. Animation-frame scheduling, small display previews for visible composite motion, native nearby pixel caches and a shared-budget 64 MiB effect cap fix these paths. Click/release/copy remain exact; display approximations are labeled in the UI.
- Same-machine installed comparison: moving updates **0/48 → 47/48** in both plain and large-gradient-effect scenes; effect-scene stop-to-update **1701 → 16.6 ms**. Nearby warm exact sampling maximum **1639.3 → 1.3 ms**. Cold exact effect computation still takes approximately **981 ms**; current/current-and-below first reads and evicted/oversize effects may wait. Visible-composite motion bypasses this work.
- `verify-eyedropper.cjs` and `benchmark-eyedropper.cjs` passed for Electron, native development package and installed native app, all with isolated profiles. Per host: 126 exact sampling comparisons, maximum premultiplied difference 0; new nearby-cache reuse/invalidation and zoomed precise copy/commit checks passed. Existing interaction/restart regressions passed; no page errors or source fixture edits. Clipboard capture is mocked; OS permission prompts are not validated.
- Build/package succeeded; installed at 17:17:12 +08:00 after verifying the formal app was closed, installer exit 0, **205** installed files matched archive SHA256. Setup **1,107,519 bytes**, SHA256 `43a297053063f433fa443304970ac245cc0cc0b98ea43aa9f6f3f26bf7f3e432`; ZIP **1,320,214 bytes**, SHA256 `005332ccf290e6be822571ad354b60378efcbba557089bb5a114605abd82d7a1`. Backup and exact evidence in `validation/eyedropper-performance/installed-package.json` and `REPORT.md`.
- No saved-format changes (Windows v13), dependency installs, unrelated suites, user-setting changes, user-process termination, commit or push. Earlier records below describe previous builds.

# Eyedropper targeted verification (2026-10-22)

User explicitly requested testing after the earlier no-test delivery. `node scripts/verify-eyedropper.cjs --electron` and the installed native equivalent (using `COMPOSITOR_NATIVE_EXECUTABLE`) both **passed**, each with an isolated profile and test-owned documents.

- Each host: **126** original-grid sampling comparisons covering all area sizes, alpha/edges, groups/masks/clipping/adjustments and gradient/pattern/shadow/bevel effects; maximum premultiplied RGBA difference from full-resolution Canvas composition **0**.
- 12000×8000 document: a requested 51×51 sample returned a 51×51 output. Current-mask gray sampling passed.
- UI: all layer scopes and sample sizes, empty/outside rejection, Alt background sampling, drag/release/Esc/pointercancel/blur, zoom accuracy, preview toggle, temporary Alt sampling without painting or undo entries, real curve color picker commit/cancel, canvas sample return/commit/undo/Esc and restart settings passed.
- Original fixture bytes remained unchanged; no page errors. Sampling-only operations preserved serialized layer contents exactly. After separate color-edit undo/reopen, Canvas reconstruction introduced an existing maximum **0.501961** premultiplied channel rounding difference on low-alpha fixture pixels (below 1), with unchanged metadata and shape fields; this is separate from the zero-error sampling comparison.
- System screen sampling, real clipboard permission interaction and external monitor/ICC environments were not automated. No unrelated full suite was run.
- Application code was unchanged. No rebuild or reinstallation required. Test-owned instances exited. Reports/screenshots: `validation/eyedropper-tests/`; summary `validation/eyedropper-tests/REPORT.md`.

# Eyedropper enhancement (2026-10-22)

- User chose complete common controls: sample size, layer scope and color feedback. Implemented point/3/5/11/31/51-pixel area sampling; visible/current/current-and-below scopes; alpha-weighted average RGB; original document-grid sampling; loupe, old/new swatches, HEX/RGB/alpha/coordinates, HEX copy and persistent preview/settings.
- Supports drag sampling, Alt background sampling in the eyedropper, temporary Alt foreground sampling from brush/eraser, cancel restoration, shared canvas sampling from the color picker and optional existing system EyeDropper access. Canvas sampling reopens the original picker without ending its color transaction.
- Added `src/color-sampler.js`, `eyedropper.js`, `eyedropper.css`; scoped integrations in `app.js`, `index.html`, `color-picker.js`, `pen.js`. `editor.js` recognizes a private sampling-only region flag for bounded surface caching; effects retain their existing full boundaries. No saved-format changes.
- **No automated or functional tests were run, and no app UI was launched, per user request.** Static review, JavaScript syntax checks and native build/package succeeded. Earlier test reports describe earlier builds; they do not validate this feature. Manual instructions and behavior limits: `EYEDROPPER.md`.
- Installed at **2026-10-22 05:29:39 +08:00**, after checking the official process was absent. Installer exit code **0**; all **205** archived files match installed SHA256 hashes. Backup: `validation/eyedropper/install-backup-20261022-052936/CompositorZH-Lite`; report: `validation/eyedropper/installed-package.json`. User settings preserved; user will verify behavior.
- Current Setup **1,106,569 bytes**, SHA256 `2ede0fc72d638096f80c508af074c0ddb746439e550e45c25db63f12668c7741`; ZIP **1,318,995 bytes**, SHA256 `c422fe92a4fb6e42d1a3a56f093b3d53a4722a21e1df71318868343e28da686f`.

# Curve color update fix (2026-10-22)

- User reported that choosing a curve color had no effect. Static inspection identified the modal guard in `pen.js`: picker preview and final change events were rejected while `color-dialog` remained open.
- The picker now identifies its target. Only the curve color update can pass its own picker modal guard. Curve color transactions defer creation-default persistence until commit and restore draft/default state on cancel; existing project rollback and single-transaction history are retained. Unchanged color events are ignored.
- Painted curve overlays no longer cover the actual stroke with a blue guide. Path-only mode retains its blue guide; native point/control-polygon editing hints remain.
- **No functional or automated tests were run, and the official app was not launched, per user request.** JavaScript syntax checks, static review and the native build completed. Earlier test results below describe the previous build, not this fix.
- Updated installation on 2026-10-22 at 05:12:50 +08:00 after checking the official process was absent. Exit code 0; all **202** archived files matched installed SHA256 hashes. Backup: `validation/curve-color/install-backup-20261022-051246/CompositorZH-Lite`; report: `validation/curve-color/installed-package.json`.
- Setup **1,102,995 bytes**, SHA256 `366db66b41da0fa4711bc2fd734a10e7202db3df1c53a1d22d8a4dd3535d82b6`; ZIP **1,312,560 bytes**, SHA256 `33881add815353b8de3e62dc827ce3a6e7600de915db9c77d3e59d1deb25de72`. User settings preserved; manual verification is left to the user.

# 验证记录

## 2026-10-15：Rhino 式曲线钢笔、1–11 阶与描边样式（已安装）

- `node --test tests/curves.test.cjs tests/project.test.cjs`：11 项通过。曲线测试覆盖内插点约束、控制多边形、周期接缝、真实曲线包围盒、1–11 阶的开放/闭合曲线、高阶细分误差、端点/虚线/路径不绘制，以及 v12 校验、旧版本拒绝新增路径和非法输入。
- `node scripts/verify-curves.cjs --electron`、WebView2 和设置 `COMPOSITOR_NATIVE_EXECUTABLE` 后的正式安装版均通过。验证连续布点/预览、Backspace 和 Ctrl+Z 单次撤点、Enter/右键完成、Esc 取消、F10/F11、点拖动取消/pointercancel/撤销重做、插删点、多点微移撤销、闭合/尖角与续画。
- 界面验证 1/3/5/11 阶的设置/生效/保存、点数不足提示及非法阶数拒绝；旋转、非等比缩放、翻转后节点仍按文档坐标移动，属性尺寸调整及锁定保护通过。完整 1–11 阶数值测试由模型测试覆盖。
- 圆头与直角的真实像素断言通过；虚线线段与间隙真实像素通过；仅路径样式不产生输出像素。实际宿主分块 PNG 导出与直接 Canvas 参考的预乘 RGBA 差异为 0；分层 PSD 按标准非惰性解码后，预乘 RGBA 最大差异约 1.278，超过 2 的通道数 0，图层数保持。
- PSD 合成对比使用 `ag-psd.readPsd(..., {useImageData:true})`，因为本轮定位到既有 `readPsdPreview` 的惰性 `getCompositeImageData` 解码未传递透明合成状态，保留了 PSD 白色 matte。该既有预览读取问题没有在本轮扩大修改；导出文件标准解码正常，PSD 曲线仍按像素图层保存。
- `.ccomp` v12 重启重开后曲线数据、阶数、样式保持可编辑；读取旧 v1–v11，原验证文件字节不变，页面错误 0。原有图层面板结构未重排，未运行无关面板、滤镜、美颜或全套性能测试。
- 21:50 检查正式程序未运行后备份并静默更新，退出 0；201 个运行文件 SHA256 与 ZIP 一致，用户配置和外置 AI 保留。安装器 1098104 字节，ZIP 1302173 字节，校验文件已更新。
- 证据：`validation/curves/{electron-result,native-result,installed-result,package,install,installed-files}.json`，同目录预览/虚线/重开截图及 PNG/PSD 实际导出。旧安装 `install-backup-20261015-215049`，旧包 `previous-package/`；操作说明 `PEN_TOOL.md`，格式说明 `../docs/windows-format-v12.md`。

## 2026-10-15：五项面板管理完善（已安装）

- `node --test tests/panel-management.test.cjs`：3 项通过，覆盖旧布局默认值/新增字段校验、工作区序列化、布局签名、期望矩形不被视口适配改写及停靠优先级。
- `node scripts/verify-panel-management.cjs`、`--electron` 和设置 `COMPOSITOR_NATIVE_EXECUTABLE` 后的正式安装版均通过。覆盖四类固定尺寸拖动的 Esc/pointercancel 恢复、拖动中不写存储、色板/画笔拖动重排/固定标签组合、键盘切换、分离取消、右键菜单、整组停靠和混合组归位。
- 命名工作区的修改标记、恢复、重命名及同名拒绝、删除取消/确认、导入导出、固定标签组重启恢复通过。900×620 视口适配后，最后布局和命名模板保留期望尺寸；小视口保存/导出/导入后恢复大视口尺寸通过，包括固定侧栏和辅助栏宽度。此项使用 CDP 视口适配，没有据此声明真实多屏/DPI 全覆盖。
- 原 `verify-panel-return.cjs`、`verify-panel-docking.cjs` 和 `verify-panel-structure.cjs` 的两宿主定向回归通过；原有宽接收区、Ctrl、浮动标题优先级、参考线、辅助面板预览几何、旧工作区导入和画布/固定栏结构保持。
- 页面错误 0，图层面板节点身份和内部内容保持，验证项目字节不变。未重跑图片圆角编辑、滤镜、美颜或整套测试；`.ccomp` 仍为 v11。操作与可选布局字段见 `PANEL_LAYOUT.md`。
- 14:09 用户确认保存关闭后更新正式安装，退出 0；197 个运行文件与 ZIP SHA256 一致，用户配置与外置 AI 未更改。安装包 1086257 字节，ZIP 1282594 字节，校验和已更新。
- 证据：`validation/panel-management/{electron-result,native-result,installed-result,package,install,installed-files}.json`，同目录停靠预览、固定标签和重启恢复截图。旧安装备份在 `install-backup-20261015-140927`，旧包在 `previous-package/`。

## 当前开发版 — 导入图片圆角，2026-10-14

- 遵循用户“只测试这一项”的要求，仅运行 `scripts/native-image-corners.cjs`，未运行滤镜、美颜或全仓库测试。真实 WebView2 PNG 导入、角部悬停显示/移开隐藏、拖动四角同步、Alt 单角、Esc 取消、撤销/重做、保存重开和原像素保持通过；旋转后手柄位置与圆角跟随尺寸调整通过。
- 仅针对圆角的渲染/导出检查：新源格覆盖度实现的 CPU/GPU 差 0，PNG 分块/预览逐像素差 0；圆角位置 Alpha 0、图片中心 255、原图角 255，圆角外不能命中图片；PSD 烘焙保持圆角且去掉重复半径字段。页面错误 0。证据 `validation/image-corners/result.json`、`hover.png`、`rounded.png`，截图已目视检查。
- `.ccomp` 新保存 v11，读取 v1–v10，见 [v11 图片圆角](../docs/windows-format-v11.md)。原 PNG 与现有蒙版保留，源坐标半径字段可再次编辑。新模块 `image-corners.js` / `image-corner-model.mjs` / `rounded-image-renderer.js`；源块按可见范围和缩小层级计算，加入共享软预算并随文档释放。
- `npm run dist:lite` 完成并替换正式安装，安装退出 0，191 个运行文件与 ZIP SHA256 一致。安装版仅做此功能的只读复查，已保存圆角读取/悬停显隐/实际像素 0/255 通过，验证源文件字节保持、无页面错误。证据 `installed.json`、`installed.png`、`installed-files.json`、`install.json`（同一目录）。备份 `install-backup-20261014-172617`；安装包 1076707 字节、ZIP 1267967 字节，SHA256SUMS 已更新，用户配置、外置 AI 与源项目保留，未提交/推送。

## 当前开发版 — 第二步完整模型本地美颜，2026-10-14

- 原模型 SHA256 下载校验及四个完整网络严格加载通过；FP32 OpenVINO 转换完成。原皮肤分割的 `tf_crop_and_resize` 不受 OpenVINO 支持，改用 ONNX Runtime CPU 执行原始图。真实 ModelScope 人像样本检测、修肤、瑕疵检测/修补通过；没有使用年龄模型或轻量网络。模型来源和许可证见 `ai/BEAUTY_MODELS.md`。
- `tests/beauty.test.cjs` 两项通过：透明度、零蒙版、人脸开关、局部去痘范围，v10/v9 格式边界及错误缓存。仅补跑四个共享滤镜模型/格式测试；没有运行全仓库或图层面板测试。
- `scripts/native-beauty.cjs` 真实 WebView2 验收通过：双人检测、分别运行完整模型和设置不同参数；原 PNG 保持，v10 保存/重开，无模型重算即可调节；框选去痘和取消当前 AI 任务不改已保存项目。样本中 Alpha 变化 0、人脸 ROI 外变化 0；局部/整幅差 0、分块 PNG 差 0、PSD 烘焙差 0。JPEG 全幅准备能合成不透明底色；未声称有损 JPEG 文件逐像素相同。关闭文档登记资源 0，页面错误 0。证据 `validation/beauty/native/result.json`、`window.png`、`result.png`；目视发现并修复裁切边缘硬边后定向复测。
- 额外编辑路径定向检查 `validation/beauty/editor-smoke.cjs` 通过：打开/确认预加载模型缓存，素材命中正常，源修订后同步合成无缺缓存异常，跨 Worker 克隆的紧凑缓存标识保持；关闭登记资源 0。图层命中只计算 Alpha，美颜不改变该通道。缓存签名排除 PNG 正文，避免拖动时逐帧序列化图片。
- Electron 定向检查 `validation/beauty/electron-check.cjs` 通过：真实完整人脸检测桥接、参数重置保留缓存、预设不含人物/图片，连续 12 次调节接受最后值 31，主线程继续 30 个 RAF，页面错误 0。证据 `electron-result.json`。
- 原图对比、100% 局部预览、滤镜开关/排序/强度沿用统一窗口；图层面板布局保留。美颜缓存 PNG 和逐人参数保存在 `.ccomp` v10，读取 v1–v9；PSD/PNG/JPEG 烘焙。参数记忆/预设仅保存控制值。单人 ROI 4M 像素、每个美颜滤镜缓存 16M 像素上限；活跃模型输入属于软预算中不可临时淘汰的资源，关闭滤镜/文档明确释放。模型分析以保留的原素材为输入，源像素修改后需重新计算。
- `npm run dist:lite` 已完成，安装包 1073630 字节、ZIP 1262616 字节；ZIP 完整性通过且排除 Python 字节码缓存，模型单独下载约 470.4 MiB，不进主包。SHA256SUMS 已更新。用户确认保存关闭后，正式安装替换完成，退出码 0，188 个运行文件 SHA256 与最终 ZIP 一致；旧程序备份 `validation/beauty/install-backup-20261014-163012`。
- 正式 WebView2 安装版的针对性检查通过：读取保存的美颜缓存，预览 Alpha 255，命中/同步合成/确认/合并可用，释放登记资源 0，页面错误 0。仅复查安装和相关编辑路径，未重复整套 AI 推理或其他功能测试。证据 `validation/beauty/install.json`、`installed-files.json`、`installed-smoke.json`、`editor-window.png`；外置 AI、用户配置和源文件保留，未提交/推送。

## 当前开发版 — 可编辑滤镜系统①②③④，2026-10-14

- `tests/filters.test.cjs` 4 项通过：v9/v8 格式与参数校验、3D LUT 采样/域/文件错误、多点/通道曲线与 PSD 控制点、USM/高反差/中值核。
- `tests/filters.spec.cjs` 6 项通过：滤镜与旋转/蒙版/投影/混合组分块导出，全局滤镜坐标与局部/全幅一致，透明边缘及前段缓存复用，窗口操作/预设/保存重开/再次编辑/撤销，曲线/LUT 项目保存和 PNG 对照，大素材最新请求/界面响应/关闭释放。证据 `validation/filters/electron-verified.log`；未运行全仓库或其他功能测试。
- 补充定点图像检查 `validation/filters/review/check.cjs`：非等比缩放零半径滤镜与原图差 0；16384×64 来源可烘焙 PSD、滤镜数据不重复应用、原图保持；平均滤镜在原透明区域产生的有效像素可合成和命中，释放后登记 0。
- 原生 `scripts/native-filters.cjs` 通过：实际 v9 保存、原 PNG 保留、重开修改/撤销；8192×1024 素材连续调参仅返回最新 1 个，主线程继续 RAF，可见预览 480×320，登记资源约 43.7 MiB。高斯 GPU 浮点样本与 CPU 差 0，带硬阈值 USM 链走 CPU、对照差 0，PNG/100% 样本差 0；关闭最后文档资源登记 0，无页面错误。证据 `validation/filters/native-verified.log`、`native/result.json`。本轮原生样本为 RGB。
- 最终安装退出码 0，171 个运行文件与构建 SHA256 一致；安装版只做启动、读取已保存参数、原图文件保持、预览实际像素与截图核对，未重跑整个引擎验收。曾发现预览临时图层缺少旋转字段导致空白，修复后安装版像素为 `[153,114,133,255]`，截图目视正常。证据 `installed-smoke.json`、`installed-window.png`、`installed-files.json`、`install.json`（同一目录）。
- 安装包 1073651 字节、ZIP 1255717 字节，SHA256SUMS 已更新；旧版备份 `validation/filters/install-backup-20261014-125117`。新项目 v9 读取旧版本，滤镜栈编辑信息保存在 `.ccomp`；PSD 烘焙这些滤镜，原素材和 JPEG/PSD 最终输出尚未分页化。详情 [v9 格式](../docs/windows-format-v9.md)。

## 当前开发版 — 应用图标，2026-10-14

- 用户原图保留透明通道和构图；ICO 包含 16/24/32/48/64/128/256 尺寸，界面 PNG 为 512×512。小尺寸图标和安装版启动页目视检查通过。
- `npm run dist:lite` 成功；安装器退出码 0，163 个安装运行文件 SHA256 与构建一致。正式程序、安装器、卸载器的 32×32 嵌入图标逐像素匹配新 ICO；桌面/开始菜单快捷方式目标正确，已通知 Windows 刷新图标。
- 正式安装版 WebView2 定向检查：标题栏 23×23、启动图标 70×70，图片加载成功，透明底色、无旧边框、无反色滤镜、无页面错误。证据 `validation/icon/result.json`、`installed-files.json`、`shortcuts.json`、`installed-startup.png`、`icon-sizes.png`；脚本 `validation/icon/check-icon.cjs`。只检查图标，没有重复引擎测试。
- 安装包 1058021 字节、ZIP 1228371 字节，SHA256SUMS 已更新；旧安装备份 `validation/icon/install-backup-20261014-114302`。

## 当前开发版 — 第二阶段④⑤GPU 与大图分块，2026-10-14

18 个唯一相关 Electron 场景通过；仅验证改动涉及的路径，没有全仓库测试、重装依赖或重做性能基线。

- `tests/gpu-tiles.spec.cjs`：8 个场景。30 组混合/缩放/透明边缘对照；16 类调整的参数/透明度对照；可见纹理、平移复用、缩小层级且原图无 CPU 像素读取；高斯/方框 GPU 与整幅 CPU 及表面模糊回退对照；流式 PNG 阴影/羽化蒙版/曲线全图对照；真实上下文丢失/恢复；跨 GPU 块渐变与 CMYK/ICC 分块 PNG；帧缓冲失败清理全部半成品并回退、恢复。
- `tests/local-redraw.spec.cjs`：3 个场景，保留 ROI、区外不变、阴影/蒙版/组/剪贴/采样相位及内容缓存失效。
- `tests/performance.spec.cjs`：3 个场景，后台与同步合成对照、预算淘汰、关闭文档释放资源。
- `tests/windows-seven.spec.cjs`：2 个场景，实际专用模糊预览/取消/确认/撤销，以及 CMYK/ICC/分层 PSD。
- `tests/editor.spec.cjs`：2 个场景，实际文字/透明度/PNG/JPEG 导出，纸张/300 DPI 元数据导出。

记录 `validation/gpu-tiles/targeted-final.log`（13 个通过，半透明 CMYK 渐变的直通 RGB 严格 2 级断言失败）；`cmyk-final.log` 以与其他透明边缘测试一致的预乘通道指标验收，通过补齐第 14 项；`allocation-fallback.log` 第 15 项；`image-export-ui.log`、`export-ui-fixed.log` 和 `export-ui.log` 的对应成功场景补齐第 16–18 项。半透明 CMYK 渐变直通 RGB 最大差 4，预乘通道不超过 3、Alpha 不超过 1；没有通过忽略透明边缘来放过错误。普通 RGB 混合边缘 Alpha 不超过 2、预乘通道不超过 3；16 类调整直通 RGBA 差不超过 2。旧测试的栅格化判断更新为当前“形状…”标签；文字编辑使用现有菜单命令，避免点击被折叠面板中的控件。没有修改产品面板。

初次 GPU 模糊发现位图上下方向不一致，已纠正；上下文恢复过早的验证改为等候事件处理完成。真实 PSD 缩小时通用 mip 与原采样相位不一致，已采用对齐条件及原 Canvas 采样表面；重新对照最大差 1。后台 PNG 离屏目标缺少 style/dataset 已修复，实际宿主导出通过。以上失败均先定位再针对修复，没有扩大无关测试。

`npm run dist:lite` 成功，正式安装版 `scripts/native-gpu-tiles.cjs` 通过：

- 实际 Intel Graphics / D3D11，`software:false`；WebGL2 最大纹理 16384，浮点滤镜可用。
- 16384² 画布 5%/100% 视口与 CPU 最大 RGBA 差 1/0；真实只读 3508×4961、36 层 PSD 使用 WebGL2，最大差 1。
- 16384×512 PNG 分为 256 块，单次渲染目标 35088 像素（另有 16384×64 行带暂存），导出时主线程继续 11 个 RAF；源画布未创建 16384² RGBA 输出表面。
- 实际 8192×1024 高斯模糊使用 GPU，确认、撤销/重做和真实 PNG 导出通过；输出 712914 字节，512/1024 边界及透明边缘与原 CPU 模糊局部参考差不超过 2；300 DPI pHYs 为 `[11811,11811,1]`。
- 实际上下文丢失时自动回退 Canvas，颜色 `[18,52,86,255]` 正确，恢复后返回 WebGL2；关闭文档后登记缓存 0，无页面错误。

安装退出码 0，162 个文件与最终构建 SHA-256 相同；EXE 775896 字节、ZIP 948779 字节，SHA256SUMS 已更新。备份 `validation/gpu-tiles/install-backup-20261014-064939`；安装/哈希/原生证据分别为 `install.json`、`installed-files.json`、`native/result.json`、`installed-native-final.log`（同一 gpu-tiles 目录）。没有结束用户进程或改写源 PSD、配置、外置 AI。

限制：涉及背景的复杂穿透组、剪贴和 CMYK 校样回退 Canvas/ICC；文字/旋转/FX/蒙版/部分缩小需先缓存 Canvas 内容。表面/径向/动感/平均模糊有 CPU 或全局采样路径；JPEG/PSD 编码仍需全幅资源，源素材与已应用滤镜的最终像素表面尚未分页化。PNG 的最终压缩 Blob/base64 仍保留完整编码文件。512 MiB 是可回收资源软预算，不能当作进程/源图/GPU 总内存硬上限；单边仍为 16384。旧蒙版应用严格 PNG 等式问题沿用③的记录。

## 当前开发版 — 第一阶段③后台计算与内存管理，2026-10-14

14 个唯一相关 Electron 场景通过，没有全仓库测试或重装依赖：

- `tests/background-memory.spec.cjs`：5 个场景。自动使已发送到 Worker 的旧请求失效并关闭输出位图、最新排队参数、前台优先、关闭旧缓存时重试新文档任务；像素调整仅传原图和复杂选区，与合成请求独立；分散编辑只读取两个 256×256 块，删除回到基图的差异，确认调整共享撤销基图；临时表面/数组复用和回收、后台新缓存优先淘汰、蒙版参数不复制像素；未知页面状态消息不抛主进程异常。
- `tests/local-redraw.spec.cjs`：3 个场景。修改后的缓存淘汰/表面清理仍保持局部区域分配、完整视口对照、阴影/蒙版边缘、区外不变、缓存复用与内容/采样相位失效。
- `tests/editor.spec.cjs`：3 个场景。绘画/橡皮擦/撤销，变换图层的矩形选区填充/绘画/清除，真实图像调整预览/取消/选区灰度/保存状态/单步撤销重做。
- `tests/performance.spec.cjs`：3 个场景。Worker 与同步合成对照（文字/FX/蒙版/剪贴/CMYK/撤销像素更新）、统一预算淘汰、关闭文档后台资源释放。

记录：`validation/stage3/targeted-final.log`（8）、`ui.log`（6）；`inflight.log` 加强同一场景的在途请求及位图关闭核对。最终 Worker 缓存额度还扣除目标/复杂选区表面，像素调整清理旧合成缓存；蒙版替换/删除清空生成表面。

额外旧蒙版全流程在“应用蒙版前后完整 PNG 必须相同”的断言失败，不计入上述通过数。定向对照已安装②与当前模块，两者均出现 220 个边缘字节、最大 1 级的重采样差异：`validation/stage3/mask-baseline.json`；本轮没有修改蒙版应用的烘焙/采样路径。其他蒙版元数据及局部渲染验证通过。首次尝试导航至安装目录的基线测试被正常来源防护拒绝，触发用户截图的主进程异常；该临时测试已移除，随后在受信任页面仅导入对应模块比较，并修正非法状态事件的未捕获异常。

`npm run dist:lite` 成功。原生 WebView2 构建及正式安装版 `scripts/native-background-memory.cjs` 通过：4096² 连续 20 个像素调整和 10 个调整层预览各仅最新请求返回位图；调整层计算期间主线程继续 52 个 RAF，真实参数输入最大 0.5 ms；取消恢复原图、确认/撤销重做、预览显示尺寸稳定、关闭文档登记资源 0，无页面错误。登记资源 0 只表示受管缓存已释放，整个进程/源图/GPU 不受 512 MiB 软预算完整约束。

正式安装退出码 0，157 个安装文件与构建文件 SHA-256 一致；EXE 767473 字节，ZIP 936504 字节，SHA256SUMS 更新。旧安装备份 `validation/stage3/install-backup-20261014-054052`。记录 `validation/stage3/install.json`、`installed-files.json`、`native/result.json`、`installed-native-final.log`。没有结束用户进程、修改源项目或用户配置、外置 AI。

## 当前开发版 — 第一阶段②真正局部重绘，2026-10-14

脏区域按上一帧/当前帧的素材、效果及有 FX 的祖先组范围计算，只分配该区域的合成表面。局部补片使用全局视口像素坐标；图层/组内容缓存可复用整数显示像素平移，子像素相位和内容/样式/蒙版变化失效。所有交互和清晰预览共用视口网格及位图尺寸计算；松开后缓存最终可见像素，取消恢复按下前快照。Alt 步进滑轨默认隐藏，按住显示，松开/失焦隐藏。

9 个相关 Electron 场景通过，没有全仓库测试。新增 `tests/local-redraw.spec.cjs` 覆盖真实 ROI 分配、阴影/描边/羽化/蒙版组/剪贴/穿透调整组、完整视口对照、缓存复用与内容替换失效；70% 透明背景、37.5%+125% DPI、100%、200% DPI 的按下/移动/松开/取消一致性、区外字节不变、轨迹不累计。相关旧用例覆盖拖动/多选、实际手柄/旋转/蒙版、Worker 对照与 Alt 滑轨。

轻量构建及正式安装版 `scripts/native-local-redraw.cjs` 通过：只读真实 3508×4961、36 层 PSD，移动 `JOKER_二郎巡江fx`。可见 333882 像素，每帧合成 21164 / 20020 / 18900；每帧区外差异 0，按下/松开/清晰缓存完成的画面差异 0，取消恢复，Alt 显隐/失焦隐藏正确，无页面错误。记录 `validation/local-redraw/result.json`，当前指向正式安装目录。

`npm run dist:lite` 成功，EXE 765808 字节，ZIP 933999 字节。用户确认保存并关闭后已替换正式安装，退出码 0，156 个构建文件与安装文件 SHA-256 一致。备份 `validation/local-redraw/install-backup-20261014-050058`，安装记录同目录 `install.json`、`installed-files.json`。保留用户配置、项目和外置 AI。仅运行必要的安装版定向验证。

## 当前开发版 — 最小缩放与步进，2026-10-14

先复现大画布缩小过程中两种显示几何，再修复导航预览与后台视口的物理尺寸/裁剪范围不一致，以及缩放到下限后仍重复刷新的问题。移动工具“对齐吸附”右侧新增 1%–20% 的 Alt 滚轮步进滑轨，默认 5%，本机记忆，不创建像素撤销快照。

只验证 3 个相关 Electron 场景：`tests/zoom.spec.cjs` 的最小缩放及滑轨用例，加 `tests/windows-nine.spec.cjs` 的滚轮/抓手用例。覆盖缩放期间几何稳定、到最小后画面和渲染序号保持、步进位置/幅度、鼠标锚点、行单位、设置保留及普通滚轮平移。没有全仓库测试。

正式安装版 `scripts/native-zoom.cjs` 通过：真实 Alt+滚轮默认单格约 1.05，16384² 画布缩至 5% 的预览始终为 820×799，到下限后 8 次滚轮保持画面及序号；关闭重启同一隔离配置后步进保留 3%，无页面错误。证据 `validation/zoom-step/result.json`。

已替换安装，156 个安装文件与构建哈希一致。最新 EXE 765504 字节、ZIP 933184 字节，SHA256SUMS 更新。备份 `validation/zoom-step/install-backup-20261014-035342`，安装记录同目录 `install.json`、`installed-files.json`。用户配置、外置 AI、源项目保留。

## 当前开发版 — 大画布预览修复，2026-10-14

大于 8M 像素的文档使用显示分辨率的视口清晰预览，缩略图使用独立低分辨率全貌，避免预览分配完整超大合成位图。3 个相关 Electron 用例通过，覆盖 16384×16384 的视口分配、100% 单像素、2× DPI、平移后旧结果失效、缩略图完整内容、释放资源。没有运行全仓库测试。

`scripts/native-large-canvas.cjs` 在最终安装版 WebView2 通过：真实 3508×4961、36 层排版 PSD 放大画布到 16384×16384，图层数量及所选素材几何保留，100% 显示、撤销/重做正常，关闭后登记资源 0，无页面错误。拟合视图位图 820×799，100% 位图 1010×799。宽 17717 的超限设置被拒绝且原尺寸保持。用户原文件和高度未知，此结果不是对其原始崩溃的精确复现。记录及截图：`validation/large-canvas/result.json`、`resized.png`。

修复版已替换正式安装，156 个构建文件哈希一致。安装包 764910 字节、ZIP 932794 字节；旧程序备份 `validation/large-canvas/install-backup-20261014-034117`。安装记录及文件校验：同目录 `install.json`、`installed-files.json`。保留用户配置、项目和外置 AI。

## 当前开发版 — 引擎优化第一阶段，2026-10-14

20 个相关 Electron 用例及最终原生 WebView2 定向验证通过。覆盖局部重绘与完整合成对照、静止像素、FX/羽化蒙版/剪贴/调整层/CMYK、请求合并与取消、像素块撤销共享、关闭与切换、尺寸替换。原生调整预览验证最新参数、取消恢复、位图尺寸稳定、撤销/重做及关闭后的资源清理，无页面错误。没有运行全仓库测试。

真实 3508×4961、36 层 PSD 原生对比：第一次拖动更新 152.4→39.5 ms，拖动更新中位数 16.1→10.6 ms，拖动帧间隔 P95 150→33.3 ms，检查点与 100 ms 持续采样所见最大进程工作集 2.99→2.31 GiB。工作集相加包含共享页，结果仅代表本机样本。详细范围、限制和证据见 `ENGINE_OPTIMIZATION.md`。

`npm run build:lite` 成功。原生结果：`validation/stage1/native/result.json`。性能记录：`validation/performance/stage1-baseline-measured-ui.json`、`stage1-measured-ui.json`。随后按用户要求重新打包并覆盖现有轻量版安装，156 个安装文件与构建产物的 SHA-256 一致，桌面快捷方式指向安装目录，已安装程序通过定向原生验证，无页面错误。安装包 764867 字节，ZIP 932511 字节；旧程序已备份，用户配置、外置 AI 和项目保留。记录：`validation/stage1/install.json`、`installed-files.json`、`installed-native.json`。

## 当前开发版 — 首选项

“编辑 → 首选项…”及 Ctrl+K 可从主页进入。定向 Electron UI 用例 `tests/preferences.spec.cjs` 验证取消不保存、保存后画布背景和透明网格生效、对齐吸附联动、撤销步数限制、最近项目显示数量、重启恢复和恢复默认。原生 WebView2 用例 `tests/preferences-native.cjs` 验证菜单入口、保存、重启恢复及 Ctrl+K。运行 `npm run build:lite` 后在本机通过；使用隔离配置，没有改动正式安装或用户项目。此项尚未发布为安装包。

## 0.10.0 — 2026-10-11

33 个 Node 单元场景及 71 个打包 Electron UI 场景验证通过，共 104 个唯一场景。全量 UI 结果见 validation/ten/packaged-ui-final.json：70 个通过，最后新增的偏好设置用例因选中蒙版后属性标签隐藏而失败；将测试的宽高链接操作放在添加蒙版前，定向复测通过（defaults-final.json）。最后修正图像显示 CSS 后，17 个相关场景重新通过（preview-and-defaults-final.json），无跳过或重试。已有 AI 用例使用本机安装目录，验证 CPU 推理及 NPU 开关/回退，不据此宣称实际 NPU 硬件执行。

新增覆盖：三角形逐顶点圆角、光标方向、填充描边并排及面板边界；非等比椭圆变换后水平/垂直描边像素同宽、几何保持可编辑及撤销；七种段落模式、分段末行及中英文间距；实际退出并重启软件后的参数记忆；取消拾色器不改变默认值；像素层/蒙版默认参数及宽高链接；Alt 加号复制画板内容、一次撤销、改变范围保留源内容；旧预览缓存迁移与文件变化更新。数据层另使用 120 层、17 张真实 2000×2000 PNG 验证超过原累计像素门槛的项目仍可校验。

预览颜色根因：src/styles.css 原全局 img 规则包含 invert(.84)，正确的缩略图数据在主页显示时也被反色。已将反色限定到 icons 路径并令最近项目图片 filter:none。此前仅比较内部合成/导出或 PNG 数据不能发现这一显示缺陷。本次同时检查真实宿主截图、DOM 最终滤镜及预览像素。实际 PSD 的内置合成图独立提取到 validation/ten/psd-composite.png，已对照显示外观。

正式 WebView2 安装版通过 scripts/native-ten.cjs，启动到界面就绪约 744.86 ms，无页面错误。真实展板 3508×4961 的主页缩略图与按其 PSD 内置合成生成的 240×150 参考像素最大通道差为 0，共 36000 像素；显示滤镜为 none，实际截图为 validation/native-ten/recent-actual-psd.png。每个测试使用独立用户配置，不更改用户的原始 PSD 或正式偏好数据。

同一 113,716,805 字节、36 节点 PSD 在正式安装版执行 40 次连续 Alt 滚轮往返：滚轮处理 P50 0.1 ms / P95 0.2 ms，帧间隔 P95 16.8 ms、最大 33.3 ms，无超过脚本 33.5 ms 阈值的帧。结果见 validation/zoom/v0.10.0-installed/result.json；这些是本机实测，不是所有电脑/PSD 的速度保证。

正式安装为 0.10.0，144 个程序文件与发布目录逐文件 SHA-256 一致；u2net.onnx 和 u2netp.onnx 的校验在更新前后不变。运行中更新防护复测退出码 2，文件未被覆盖。安装记录见 validation/ten/installed.json。

发布：安装 EXE 734504 字节，ZIP 886516 字节，校验文件 dist/Compositor-ZH-0.10.0-SHA256SUMS.txt。AI 运行时及模型仍在程序外。保存格式见 [v8](../docs/windows-format-v8.md)，实际资源边界与 PSD 交换差异见 FORMAT.md。

## 0.9.0 — 2026-10-11

29 项 Node 校验及 64 项打包 Electron 桌面交互检查通过，共 **93 项**，没有跳过或重试。已安装的真实 U²-Net 组件参加 CPU、NPU 开关/CPU 回退和蒙版应用检查。最后调整属性字段顺序为 W/X、H/Y，并将字体名称、样式和字号/行距按参考布局排列；该改动的 4 项相关检查复测通过。

新增检查覆盖原始分辨率导航、滚轮平移/Alt 缩放/空格抓手、可编辑圆角和单步撤销、移动工具双击文字全选、段落字段、颜色预览/取消/确定、画板背景、内容跟随移动、调整边界保留源几何、保存重开、删除及撤销、分别导出的背景/尺寸、PSD 画板元数据、最近项目完整 FX 颜色，以及无重新采样的物理尺寸和非等比后台缩放。旧像素编辑场景显式栅格化新形状以继续验证绘画、滤镜与蒙版；视口采样按照世界坐标转换，不再假设显示画布的物理尺寸等于文档尺寸。

同一原始 113,716,805 字节、3508 × 4961、36 节点 PSD 在 WebView2 中经真实 Alt＋滚轮测试。普通滚轮现用于平移。用户 PSD 只读，参考导出写入 validation 目录。

| 测量 | 20 次放大再 20 次缩小 | 连续 22 次放大到 100% |
| --- | ---: | ---: |
| 滚轮处理 P50 | 0.1 ms | 0.1 ms |
| 滚轮处理 P95 | 0.2 ms | 0.2 ms |
| 帧间隔 P95 | 16.8 ms | 16.7 ms |
| 最大帧间隔 | 33.3 ms | 16.8 ms |
| 超过 33.5 ms 的帧 | 0 | 0 |

100% 视口的 806,990 个像素逐通道对照完整分辨率 PNG 渲染，**最大通道误差 0**，没有使用低分辨率概览代替源内容。导航每帧绘制原始合成中的可见区域，内容更新在后台生成新的完整合成。缓存按字节数限制到 288 MiB；首次完整合成仍有准备成本。像素图像超过 100% 不能产生额外源细节。上述性能只代表本机文件和轨迹。

复现脚本 scripts/benchmark-zoom.cjs 新增 COMPOSITOR_VERIFY_CLARITY=1，配合 COMPOSITOR_BENCH_MOTION=in 验证清晰度；结果位于忽略的 validation/zoom/v0.9.0-native 和 v0.9.0-native-in。所有宿主 UI 测试串行执行。格式、运行方式和 Photoshop 交换边界见 [v7](../docs/windows-format-v7.md)。

正式安装更新为 0.9.0，**143 个程序文件哈希与发布目录一致**，原有 AI 模型校验保持一致。运行中更新保护复测返回退出码 2，程序和桥接文件没有被覆盖。正式安装使用独立测试配置通过 scripts/native-nine.cjs，覆盖形状、圆角、属性、真实拾色器/撤销、多画板、PNG 分别导出、PSD 画板组、图像大小、滚轮和空格抓手，未产生页面错误；该次启动到界面就绪为 719.97 ms。用户原有项目、最近列表、布局和 AI 目录保留。

| 发布文件 | 字节数 |
| --- | ---: |
| 0.9.0 轻量安装 EXE | 729,556 |
| 0.9.0 轻量 ZIP | 878,198 |

校验值位于 dist/Compositor-ZH-0.9.0-SHA256SUMS.txt。完整测试数据、清晰度参考和正式宿主截图保存在本机 validation 下；程序不打包 AI 运行时及模型。

## 0.8.0 — 2026-10-10

25 项 Node 校验及 54 项真实 Electron 界面检查通过，共 **79 项**。界面检查使用打包的 `dist/win-unpacked/Compositor 中文版.exe`；真实 U²-Net CPU/NPU 检查使用已经安装的正式 AI 目录。新增覆盖 Ctrl+J 选区像素及透明度、变换和蒙版、空选区、实际 Ctrl+Z / Ctrl+Y、笔尖快捷键及文字输入保护、Shift 范围与多选复制、复制剪贴图层后移动副本保留原叠放关系、画布文字及颜色记忆、段落框 8 个手柄与单步撤销、属性字段对齐、面板拖动/调整/停靠/主页隐藏/布局记忆、浮动图层右键菜单、连续缩放和透明预览不重复叠加。

后台 OffscreenCanvas 与同步渲染逐像素比较，最大通道误差不超过 2。场景包含中文文字、FX、羽化蒙版、剪贴关系、半透明组、图案填充、ICC CMYK 校样、像素变更、删除再恢复图层、替换蒙版及重启后台线程。后台只传输新增或变化的位图，过期结果不会覆盖新操作，切换项目会释放旧文档后台资源。源图像和 `.ccomp` 磁盘格式不变，仍为 v6。

性能使用同一原始 113,716,805 字节 PSD、3508 × 4961、36 节点展板，在 Windows 11 / Intel Core Ultra 7 270K Plus 上通过真实 WebView2 和鼠标滚轮测试。20 次放大再 20 次缩小，回到约 14% 的适合窗口视图：

| 测量 | 0.7.2 | 0.8.0 |
| --- | ---: | ---: |
| 滚轮处理中位数 | 248.4 ms | 0.1 ms |
| 滚轮处理 P95 | 415.8 ms | 0.2 ms |
| 动画帧间隔 P95 | 283.5 ms | 16.8 ms |
| 超过 33.5 ms 的帧 | 40 | 0 |
| 主画布合成或更新次数 | 40 | 1 |

另测 22 次单向放大，第一次到 100% 的视口显示：连续动作与停止后的清晰更新，帧间隔 P95 和最大值均约 16.8 ms，未出现超过 33.5 ms 的帧。曾仅使用缓存加延迟同步重绘的候选版本，在首次 100% 显示时出现 233.4 ms 长帧；最终将 FX 和校样合成放入后台线程后消除该测试中的长帧。清晰更新在停止约 120 ms 后开始，后台完成前保持缓存预览。此记录只代表本机、该文件和这两条缩放轨迹，不保证所有设备、内容和缩放位置的帧率。

复现：`scripts/benchmark-zoom.cjs`，设置 `COMPOSITOR_VERIFY_PSD`、`COMPOSITOR_NATIVE_EXECUTABLE`、`COMPOSITOR_BENCH_LABEL`；`COMPOSITOR_BENCH_MOTION` 可为 `roundtrip`（默认）、`in` 或 `out`。逐次滚轮事件在捕获/冒泡两端计时，动画帧通过 requestAnimationFrame 记录，统计包含结束后的清晰更新；主画布计数包含最终发布后台像素。报告在忽略的 `validation/zoom`。两个桌面宿主的鼠标检查应串行执行，避免系统输入互相干扰。首次并行运行出现两项坐标检查失败，串行完整复测通过；剪贴板备份检查同时修复了空 MIME 列表导致的测试异常，实际 PNG 复制粘贴复测通过。

正式安装目录已更新到 0.8.0，127 个程序文件与发布包逐一哈希一致，正式 AI 模型校验值保留。运行中更新保护返回退出码 2，程序与资源未被更改。正式安装的 WebView2 通过绘画、变换、文字、蒙版、FX、保存、分层 PSD 导出重开、吸附、填充、字体、标尺、多文档、模糊、CMYK、CPU/NPU 抠图及新增编辑操作；用户展板恢复 36 节点、4 个组、9 个可编辑文字层与 15 个 FX 图层。源 PSD 只读。真实 UI 预览为本机 `interaction-preview.png`，脚本 `native-eight.cjs` 随完整冒烟检查生成。

| 发布文件 | 字节数 |
| --- | ---: |
| 0.8.0 轻量安装 EXE | 709,346 |
| 0.8.0 轻量 ZIP | 843,478 |

校验值位于 `dist/Compositor-ZH-0.8.0-SHA256SUMS.txt`。浮动面板和画布位于应用内部，多文档仍为标签切换，未提供独立系统文档窗口。

## 0.7.2 — 2026-10-10

在用户正式安装目录复现 PSD 打开失败：旧版宿主返回 `data`（Base64），新版资源却请求不存在的 `url`，实际请求为 `https://compositor.local/src/undefined`，随后清理中的 `split` 再次报错。新旧文件不一致通过 EXE 哈希及实际返回结构确认。

25 项 Node 校验通过，其中 4 项新增检查覆盖旧传输兼容、新二进制通道及资源释放、保留原始读取错误和缺少接口的中文提示。复制实际旧安装到隔离目录，替换修复后的桥接资源，用户原始 113.7 MB PSD 经旧宿主真实打开成功；新版发布 EXE 同样恢复 36 节点、4 组、9 可编辑文字与 15 FX，二进制读取约 1.20 秒。两次均完整进入编辑工作区，无页面错误和失败请求。

安装器在运行中的隔离程序上拒绝更新，退出码为 2，EXE 与资源哈希未变化。正式目录已完整升级到 0.7.2，安装后的 EXE 与发布文件哈希一致；实际安装程序通过完整 WebView2 冒烟检查，包括绘画、变换、文字、蒙版、FX、保存、分层 PSD 导出重开、吸附、填充、字体、标尺、多文档、模糊、CMYK PSD、CPU/NPU 抠图及用户展板恢复。源 PSD 只读，正式 AI 目录保留。

可复现脚本：`scripts/verify-psd-open.cjs`（COMPOSITOR_VERIFY_PSD / COMPOSITOR_NATIVE_EXECUTABLE）、`scripts/verify-native-update.ps1`、`scripts/native-smoke.cjs`。项目磁盘格式仍为 v6。

最终正式安装版使用原有 WebView2 用户配置目录再次通过同一 PSD 打开流程，读取约 1.23 秒；无需清空用户配置或重新安装 AI。

| 发布文件 | 字节数 |
| --- | ---: |
| 0.7.2 轻量安装 EXE | 701,608 |
| 0.7.2 轻量 ZIP | 830,065 |

校验值位于 `dist/Compositor-ZH-0.7.2-SHA256SUMS.txt`。

## 0.7.1 — 2026-10-10

21 项 Node 校验、43 项真实 Electron 界面检查通过，共 **64 项**（包含单独启用正式 AI 目录后执行的真实 CPU/NPU 检查）。新增覆盖 PSD 直接像素与独立 PNG 解码逐字节一致、临时传输不能直接保存、复杂文件的合成预览、蒙版/剪贴/组透明度、移动和像素修改后的缓存失效、同尺寸蒙版替换、删除样式/填充透明度及文字外观缓存后的刷新、100% 大画布单像素精度、独立撤销快照及完整尺寸保存。局部蒙版自动选择在变换、浓度和默认色组合下与完整蒙版逐点一致。

性能基准使用用户提供的原始 113,716,805 字节展板 PSD，只读源文件。机器为 Windows 11 / Intel Core Ultra 7 270K Plus；3508 × 4961，36 个节点、4 个组、9 个可编辑文字层、15 个 FX 图层。固定 800 像素高预览测试：

| 操作 | 0.7.0 | 0.7.1 |
| --- | ---: | ---: |
| 宿主读取、解析并交付图层 | 8021.8 ms | 1306.4 ms |
| 图层转成编辑画布 | 611.5 ms | 43.4 ms |
| 首次合成 | 2978.1 ms | 251.3 ms |
| 移动一个带 FX 图层，6 次 | 2536.6–2608.5 ms/次 | 13.7–19.2 ms/次 |
| 纯色变化，6 次 | 2540.3–2585.8 ms/次 | 4.9–5.5 ms/次 |

0.7.1 每帧读取一个输出像素，等待浏览器完成实际绘制后计时。旧版的 FX 像素计算已强制等待读取，但基线未添加末尾额外读取；结果用于对比正常缩放下的交互延迟，不表示完整分辨率导出的耗时。原始图层未缩小。基准脚本为 `scripts/benchmark-performance.cjs`，数据保存到忽略的 `validation/performance`；设置 `COMPOSITOR_VERIFY_PSD`、`COMPOSITOR_BENCH_LABEL` 可复现，`COMPOSITOR_BENCH_UI=1` 同时验证实际界面。

真实 WebView2 界面完整打开约 1573.8 ms；真实鼠标连续拖动处理约 6.7–25.0 ms，开始 18.2 ms、结束 31.3 ms；纯色输入约 5.0–7.3 ms。保存到测试目录后仍为 36 节点、4 组、9 文字层及原始文档尺寸，源 PSD 未改写。缓存首次建立、放大/移动视口、较重 FX 或更大文件仍可能需要额外时间。

PSD 由现有解码器直接读取像素和受支持元数据，未使用 Photoshop 引擎，也不保证未知 PSD 记录的无损重写；工作文件仍保存为 `.ccomp`，分层 PSD 通过导出生成。磁盘格式继续为 v6。

最终轻量安装包执行了隔离安装、安装后的实际 WebView2 EXE 编辑/保存/PSD 导出和重开、Windows 剪贴板及卸载验证。正式 AI 目录中真实 CPU/NPU 蒙版与对象选区推理通过；用户展板再次恢复 36 节点、4 组、9 文字、15 FX。卸载保留额外用户文件，恢复原剪贴板。安装后的主页启动约 632 ms。

| 发布文件 | 大小（字节） |
| --- | ---: |
| 0.7.1 轻量安装 EXE | 701,192 |
| 0.7.1 轻量 ZIP | 829,802 |
| 解压应用文件（118 个） | 2,222,406 |

校验值位于 `dist/Compositor-ZH-0.7.1-SHA256SUMS.txt`。系统运行时和按需 AI 组件未打入基础安装包。

最终打包 Electron EXE 另通过 4 项检查：三项性能/正确性回归，以及真实 CMYK 分层 PSD 重开。最终轻量 EXE 再测完整打开约 1.43 秒，鼠标拖动约 6.4–23.6 ms、纯色约 4.4–8.0 ms；逐帧基准读取约 1.43 秒。两轮数据包含测试时后台负载差异，不能作为其他电脑的速度保证。

## 0.7.0 — 2026-10-10

20 项 Node 校验和 40 项真实 Electron 界面检查全部通过，共 **60 项**。最终打包 Electron EXE 再通过 8 项针对新增功能和真实 CPU/NPU 的检查。覆盖颜色记忆与重新加载、最近文件记录与重新打开、各文档独立撤销/保存路径、Alt 复制/取消、画布和面板外点击隐藏变换、无遮罩填充、模糊预览取消/应用/单步撤销、魔棒和快速选择的增减及像素裁切，以及 ICC CMYK 文件保存、导出和重开。

最终轻量中文安装包执行了隔离安装、实际 WebView2 EXE 编辑/保存/导出、剪贴板及卸载验证；卸载保留用户额外文件，剪贴板在测试后恢复。正式用户 AI 目录 `C:\Users\17188\AppData\Local\CompositorZH\AI` 已安装运行组件和轻量 U²-Net 模型，SHA-256 符合固定值。真实界面关闭 NPU 使用 CPU，启用使用 Intel AI Boost NPU；对象框选自动推理，输出为不规则选区，清除像素及撤销均通过。AI 组件未打包进基础安装包。

本机最终安装版从进程启动至主页就绪约 **660 ms**；读取 321 个本地字体家族。指定展板 PSD 再次恢复 **36 个节点、4 个组、9 个可编辑文字层、15 个带 FX 的图层**，原文件只读。

CMYK 导出的文件由独立 Python `psd-tools` 解码确认颜色模式 4、五个通道（四种油墨 + 透明度）、图层组、蒙版及合成透明度。独立检查发现并修正合成 alpha 的错误反相。Little CMS 使用系统 ICC；在绿色样本上，第一次预览 RGB 为 105/177/51，8 位 RGB 中间图像再次转成 CMYK 再预览为 119/179/58，说明往返有色差。测试对该样本容许每通道最大 16，不代表任意图像的色差上限。本实现不是 Photoshop 原生 CMYK 分色编辑引擎，限制见 README 与 v6 格式说明。

| 发布文件 | 大小（字节） |
| --- | ---: |
| 0.7.0 轻量安装 EXE | 697,809 |
| 0.7.0 轻量 ZIP | 825,352 |
| 解压应用文件（117 个） | 2,210,156 |

基础安装包约 0.70 MB；AI 运行时、模型、设备编译缓存和系统 WebView2/.NET 不计入这些应用大小。兼容版 Electron 未用于轻量包。生产依赖 `npm audit --omit=dev` 为 0；开发打包依赖有 8 项中等提示，未通过强制升级改变固定工具版本。

真实预览可由 `scripts/native-smoke.cjs` / `native-seven.cjs` 生成，保存在本机 `home-preview.png`、`fill-preview.png`、`cmyk-preview.png` 与 `native-cutout-preview.png`，不提交 Git。测试报告位于 `validation`；最终发布 SHA-256 位于 `dist/Compositor-ZH-0.7.0-SHA256SUMS.txt`。多文档目前为标签工作区，未提供浮动文档窗口；快速选择与模糊算法为近似实现。未验证其他厂商 NPU、16/32 位 PSD、PSB 或原生 CMYK 黑版编辑。

## 0.6.0 — 2026-10-10

17 项 Node 校验与 33 项真实 Electron 编辑器检查通过，共 **50 项**。最终打包的 `dist/win-unpacked/Compositor 中文版.exe` 通过全部 33 项界面检查。新增覆盖默认自由/Shift 等比缩放、完整二维矩阵、旋转文字恢复、参考线轴向吸附、可编辑填充与全部 16 种调整的实际像素变化和原生 PSD 描述、文档关闭保护、本地字体和字形样式、收藏置顶、数字拖动单步撤销与 Esc、画笔/橡皮擦轮廓、标尺单位与参考线保存，以及实际 CPU/NPU 抠图和蒙版撤销。

实际 WebView2 EXE 完成全部旧版与新版功能冒烟检查，读取 **321 个本地字体家族**。中文 NSIS 安装到隔离目录后，使用安装的 EXE 验证这些操作、CPU/NPU 抠图与 Windows 剪贴板；卸载移除程序和注册信息，保留额外用户文件，结束后恢复原剪贴板。最终安装版本机就绪时间约 **697 ms**；其他电脑和首次 WebView2 初始化时间会不同。

用户的 3508 × 4961、约 113.7 MB 展板 PSD 在 0.6.0 轻量版中确认恢复 **36 个节点、4 个组、9 个可编辑文字层、15 个带 FX 的图层**，原文件仅读取。

OpenVINO 2026.0.0 检测到 CPU、GPU、NPU。本机 Intel Core Ultra 7 270K Plus / Intel AI Boost 上，两套 U²-Net 模型均分别实际执行 `CPU` 与 `NPU`，没有回退；轻量模型 CPU/NPU 主体阈值重合率约 99.54%，平均灰度差约 0.70/255。真实界面关闭 NPU 使用 CPU，开启 NPU 显示实际执行设备，结果可预览、修边、应用蒙版及撤销。AI 组件仅安装在 Git 忽略的测试缓存中，正式用户首次使用仍需按界面下载。Intel 以外厂商的 NPU 未接入。

| 发布文件 | 大小（字节） |
| --- | ---: |
| 0.6.0 轻量安装 EXE | 577,627 |
| 0.6.0 轻量 ZIP | 669,622 |
| 解压应用文件（102 个，不含系统运行时及用户数据） | 1,773,274 |

AI 运行时约 101 MB 下载，轻量权重 4,574,861 字节、完整权重 175,997,641 字节，均按需下载，未包含在基础安装包中。固定版本、SHA-256、停止、重试和缓存离线运行的说明见 [AI.zh-CN.md](AI.zh-CN.md)。

复现：`npm test`；设置 `COMPOSITOR_EXECUTABLE` 指向最终 Electron EXE 可验证打包版本。实际抠图测试需将 `COMPOSITOR_AI_ROOT` 指向已安装组件的缓存；`npm run test:lite` 与 `scripts/verify-native-package.ps1` 验证原生 EXE 及安装流程。测试结果和预览在 `validation`、`test-results` 与本机预览文件中，不进入 Git。

项目格式升级为 `.ccomp` v5，兼容 v1–v4；原 macOS 格式未改变。PS 调整算法为近似实现，复杂 PSD 内容的限制见 README；尚未验证其他 NPU 厂商、跨电脑字体、触控笔及多屏组合。

## 0.5.0 — 2026-10-10

12 项 Node 校验与 26 项真实 Electron 编辑器检查通过，共 38 项；同一套检查在最终 0.5.0 已解压 EXE 上通过。新增检查覆盖实际手柄等比缩放、90° 旋转、链接蒙版、Esc 取消与单步撤销；点文字、段落换行、重新编辑与 PSD 原生文字；全部 10 类 FX 的实际像素变化、预览开关、取消、填充 0% 仍显示 FX、样式预设及保存重开；复杂 PSD 保留图层打开；对齐吸附、屏幕容差、相等间距、Alt 绕过、关闭、多选整体、组和链接蒙版、锁定成员及 Esc 恢复；PSD 文字缓存重采样只缩放一次、保存与撤销一致。取消几何变换时参数完整恢复；Canvas 不同渲染路径可能出现极少数边缘通道差 1，测试容许不超过 16 个通道、单通道最大差 1。

真实 WebView2 轻量版完成绘画、手柄缩放、蒙版、画布内中文文字、FX、保存、分层 PSD 导出重开、对齐吸附及 1024 × 720 最小窗口检查。中文 NSIS 安装到隔离测试目录后，用实际安装 EXE 重复功能检查，并验证 Windows 剪贴板 PNG 的透明像素与尺寸；卸载移除程序和注册信息，保留安装目录内的额外用户文件。测试恢复原剪贴板，未更改正式安装。

用户提供的 RGB 8 位 A3 展板（3508 × 4961、约 113.7 MB）通过真实轻量版打开、转换报告保留图层及 .ccomp 保存流程：**36 个节点，4 个图层组，9 个可编辑文字层，15 个带 FX 的图层**。原 PSD 仅读取；验证副本写入被 Git 忽略的 validation 目录。智能对象仍使用独立像素缓存，调整、矢量蒙版和部分高级 FX 尚不能完整编辑；这里的图层恢复不表示完整 Photoshop 等价兼容。

| 发布文件 | 大小（十进制 MB） |
| --- | ---: |
| 轻量安装 EXE | 约 0.55 |
| 轻量 ZIP | 约 0.63 |
| 解压应用文件（不含运行时、用户数据） | 约 1.67 |
| 旧 0.4.0 自解压免安装 EXE | 139.35 |

轻量版复用系统 WebView2 与 .NET Framework，无需携带 Electron 浏览器运行库。startup-benchmark.json 记录同机原始测量：从创建进程到画布/图层面板就绪，CDP 每 100 ms 轮询，每次独立新用户配置，三轮旧版 / 轻量版交替运行。旧版为 13114、13342、12921 ms；轻量版为 727、632、652 ms；中位数分别为 **13114 / 652 ms**。这些是本机测量，包含调试连接开销，不能保证其他电脑相同时间。启动动画由 native/Host.cs 的 WinForms 定时绘制实现，WebView2 准备好后接入同一灰色编辑界面。

复现：npm test、npm run dist:lite、npm run test:lite、powershell -NoProfile -ExecutionPolicy Bypass -File scripts/verify-native-package.ps1、node scripts/benchmark-startup.cjs。实际 PSD 检查通过环境变量 COMPOSITOR_VERIFY_PSD 指定文件。验证记录、预览和测试用户配置均不进入 Git。

独立 psd-tools 解码再次验证 4 个导出样例：缓存合成差值全部为 0，重新合成最大通道差分别为 0、2、3、1，与历史结果一致。

项目格式为 .ccomp v4，兼容 v1/v2/v3。v4 记录 FX、填充、文字排版和 PSD 缓存；原 macOS .comp 与 ProjectManifest.current 未改变。发布包尚未签名；多屏、不同 DPI、触控笔及不同电脑字体环境尚未验证。

## 0.4.0 — 2026-10-10

7 项 Node 文件/PSD 校验测试与 19 项真实 Electron 端到端测试通过，共 26 项；最终已解压 0.4.0 EXE 通过同一套检查。免安装 EXE 的解压、启动、中文菜单、新建预设、真实绘画、图像调整、重采样和蒙版绘画冒烟检查通过。中文 NSIS 安装包已构建，未执行安装/卸载。

新增验证覆盖蒙版黑白绘画及撤销、独立链接移动、浓度、停用、保存重开与应用；图层多选分组、组透明度及显示、整体移动、独立复制蒙版、剪贴关系；组和蒙版参与尺寸操作，默认分组正确选择当前层；局部 PSD 蒙版可扩展并恢复隐藏区域。自动选择按可见像素命中，菜单可通过键盘操作。

真实 PSD 文件经过原生打开/导出/重开链路。复杂内容预览确认和取消保护、RGB 位深、sRGB 配置文件、组层级与数据限制均已校验。导出用第二套独立解码器 psd-tools 检查组、中文名称、剪贴关系、蒙版和重新合成结果：

| 文件 | 图层/组 | 合成预览最大色值差 | 独立重新合成最大色值差 |
| --- | --- | --- | --- |
| core.psd | 4 / 1 | 0 | 0 |
| example.psd | 9 / 1 | 0 | 2 |
| transforms.psd | 4 / 1 | 0 | 3 |
| pass-through.psd（组透明度和组蒙版） | 4 / 1 | 0 | 1 |

差值单位为 8 位通道 0–255，少量差异来自透明度和抗锯齿取整。导出准备阶段示例画面完全一致，旋转像素与文字样例仅 1 个通道差 3。独立重新合成曾发现分层顺序颠倒；已修正，并将检查保留在脚本中，避免只用同一套读写实现验证。

复现附加检查：`node scripts/create-demo.cjs`、`node scripts/verify-psd.cjs`、`python scripts/verify-psd-independent.py`。Python 验证依赖 psd-tools、Pillow 和 numpy，仅用于开发验证，发布程序不需要 Python。结果见 validation/independent-psd.json。界面检查见 design-qa.md，包含 1697 × 927 参考与实际截图的合并比较、局部比较，以及 1024 × 720 最小窗口。

生产依赖检查 `npm audit --omit=dev` 为 0。

项目格式为 v3，兼容 v1/v2；PSD 文字转换为像素，`.ccomp` 保留可编辑文字。PSD 不是完整 Photoshop 功能移植，复杂内容需确认预览；安装包未签名，多屏、不同 DPI、触控笔及其他电脑的字体环境尚未验证。


## 0.3.0 — 2026-10-10

4 项 Node 项目校验测试和 12 项真实 Electron 端到端测试通过，共 16 项；源码启动和最终 0.3.0 已解压 EXE 均通过。新增检查覆盖：

- 旋转及移动后的图层上，矩形选区限制填充、画笔和清除范围，锁定图层不被修改。
- 裁剪、居中锚点扩展、等比重采样、分辨率修改及尺寸撤销；文字保持可编辑，保存重开后的合成画面一致。
- 反相和灰度实时预览、取消不改变已保存状态、选区外像素保持原样、应用后单步撤销与重做。
- 选区渐变、含不透明度的向下合并、含混合模式的可见图层合并，合并前后画面一致。
- 中文文字栅格化保留实际笔画范围（包括超出字体 top 基线的顶部笔画），撤销后恢复文字图层。
- Windows 剪贴板选区图片复制及粘贴，使用 Electron 44 的异步 ClipboardItem API；测试结束恢复原剪贴板内容。
- 原有新建窗口、纸张预设、导入导出、中文项目路径、离开前保存保护及最小 1024 × 720 窗口回归检查。

最终免安装 EXE 的独立冒烟测试通过：解压启动、中文新建对话框、14 个打印预设、真实绘画像素、反相调整和图像重采样。已生成中文 NSIS 安装包及 SHA256SUMS.txt。安装/卸载流程仍未在本机执行。

界面预览已检查：preview.png、editing-preview.png 和最小窗口截图。图像调整窗口靠右显示，预览时不遮暗画布颜色。项目格式仍为 v2，未新增保存字段；新功能生成普通像素图层或修改现有尺寸、位置、比例和分辨率。

## 0.2.0 — 2026-10-10

新版新建画布窗口按用户截图实现。源代码验证通过 4 项 Node 文件校验测试和 7 项 Electron 端到端测试（共 11 项），覆盖纸张预设、单位/分辨率换算、方向、预设保存/删除、最近使用、搜索、无效输入、画布创建和分辨率导出。

同一套 11 项测试在最终 0.2.0 已解压 EXE 上通过。0.2.0 免安装 EXE 的解压、启动、新建对话框、14 个打印预设、像素换算和真实绘画冒烟测试也通过。已生成中文 NSIS 安装包和 SHA256SUMS.txt。

另外使用 Pillow 验证导出文件可解码：3508 × 2480 的 PNG 和 JPEG 均保留约 300 ppi。PNG 每米密度是整数，读取结果为 299.9994 ppi；JPEG 为 300 ppi。

设计检查见 design-qa.md；已检查 1080 × 690 对话框和最小 Windows 窗口中的布局。项目保存格式升级为 v2，仍可读取 v1。

以下保留 0.1.0 的原始验证记录。

验证日期：2026-10-09（Asia/Shanghai）

环境：Windows 11 x64，系统版本 10.0.26200，Node.js 24.19.0，Electron 44.7.0。

## 已通过

- 3 项 Node.js 项目文件测试：中文路径保存/覆盖/读回，异常数据不覆盖已有文件，格式及像素限制校验。
- 4 项真实 Electron 端到端测试：实际画笔/擦除像素、撤销/重做、图层可见性与锁定、中文文字、图层复制删除、PNG/JPEG 实际写出、项目重开画面一致性、图片导入与变换、双击重命名、损坏文件保护、取消保存和新项目保存路径隔离。
- 同一套 7 项测试在最终 `dist/win-unpacked/Compositor 中文版.exe` 上通过。
- 免安装 EXE 通过独立 CDP 冒烟测试：自动解压、启动中文界面、实际绘画、退出。
- 已检查 1440 × 960 和最小 1024 × 720 窗口的界面截图。
- 已生成 x64 免安装 EXE、简体中文 NSIS 安装 EXE 和 SHA256 校验文件。

## 复现

```powershell
cd E:\Compositor\windows
npm test
$env:COMPOSITOR_EXECUTABLE = "$PWD\dist\win-unpacked\Compositor 中文版.exe"
npm test
Remove-Item Env:COMPOSITOR_EXECUTABLE
node scripts/portable-smoke.cjs
```

免安装 EXE 会通过 NSIS 启动解压后的进程，不直接使用 Playwright 的 Electron 启动器；专用脚本连接其本地调试端口验证运行。

安装向导已成功构建，但未在本机执行安装/卸载，以免添加系统安装记录与桌面快捷方式。未测试 ARM64、不同 DPI、多屏、触控笔及其他电脑的字体环境。程序未签名；开发打包依赖的 npm audit 有中等风险提示，发布程序无生产 npm 依赖，`npm audit --omit=dev` 为 0。


## 2026-10-14：图片属性与工作区 UI（定向）

- `node scripts/verify-ui-workspaces.cjs`（WebView2）和 `node scripts/verify-ui-workspaces.cjs --electron` 均通过，仅检查本轮新增功能，无页面错误。
- 图片圆角输入/拖动为整数，属性栏链接/单角与多选统一调整、混合值、批量撤销重做及透明度通过；源 PNG 数据保持一致。角旁未增加数字框。
- 属性面板拖出、调整大小、蓝色吸附预览/松开停靠、右图标条、折叠/展开及重启尺寸恢复通过；图层面板内容保持一致。
- 命名保存两个工作区、同名更新、切换、导出当前/全部、导入重名另存/覆盖及错误文件保持原库通过；工作区文件不含源图片或圆角数值。
- 证据：`validation/ui-workspaces/native-result.json`、`electron-result.json` 和同目录窗口/吸附截图；`.ccomp` 保存格式仍为 v11。

- 正式安装更新于 18:19，退出 0；195 个运行文件与 ZIP SHA256 一致。安装版仅只读复查本项属性栏/工作区菜单，源验证项目字节不变、无页面错误；见 `validation/ui-workspaces/installed.json`、`installed-window.png`。安装包 EXE 1081366 字节，ZIP 1275959 字节。


## 2026-10-14：辅助属性面板结构修正（定向）

- `node scripts/verify-panel-structure.cjs` 与 `--electron` 两宿主通过，仅验证布局修正及其工作区保存恢复。
- 确认独立长属性面板在窄图标栏左侧，色板/画笔/图层固定栏在图标栏右侧；展开、收起、调宽、浮出与吸附后画布及固定栏几何不变，图层 DOM 保持一致；面板底部不遮状态栏。
- 蓝色左侧停靠预览、工作区展开/收起切换、旧工作区导入、重启恢复通过。验证项目文件字节不变，无页面错误；未重复圆角编辑、滤镜等测试。
- 证据：`validation/panel-structure/native-result.json`、`electron-result.json`，同目录展开/吸附/恢复窗口截图已目视检查。

- 18:40 正式安装替换退出 0，195 个运行文件 SHA256 与 ZIP 一致。安装版只读结构/截图复查通过，源验证项目不变；见 `validation/panel-structure/installed-result.json`、`installed-expanded.png`。EXE 1081598 字节，ZIP 1276630 字节。


## 2026-10-14：PS 式面板吸附与安装桌面快捷方式（定向）

- `node scripts/verify-panel-docking.cjs` / `--electron` 均通过，仅检查本次交互：边缘吸附与参考线、浮动标签组的合并/切换/分离、Ctrl 暂停吸附/停靠、Esc 恢复、组停靠、辅助面板标题停靠、色板与画笔回原位。
- 工作区和重启恢复分组、活动标签通过；右侧图层 DOM 保持一致，验证项目字节不变，页面错误 0；未重复图片圆角、滤镜、美颜等测试。
- 证据：`validation/panel-docking/native-result.json`、`electron-result.json` 及同目录边缘/预览/标签组/恢复窗口截图。
- 轻量 NSIS 安装/更新自动创建当前用户桌面快捷方式，显式应用图标；Electron 配置 `createDesktopShortcut: always` 按本地 schema 确认，完整 Electron 安装器未重新打包。

- 正式安装更新于 18:56，退出 0，196 个运行文件 SHA256 与 ZIP 一致；安装版只做标题栏停靠预览/标签合并复查通过，无页面错误、验证项目不变。备份旧快捷方式并在缺失状态安装，桌面快捷方式自动重建，目标/工作目录/EXE 图标正确；见 `validation/panel-docking/desktop-shortcut.json`、`install.json`、`installed-result.json`、`installed-group.png`。EXE 1083459 字节，ZIP 1279056 字节。


## 2026-10-15：色板/画笔侧栏归位修复（定向）

- 原版在截图位置（图标栏左侧、色板区域底部）复现无法触发停靠；此前仅测原标题窄条，遗漏自然拖放位置。
- `node scripts/verify-panel-return.cjs` / `--electron` 通过：色板底部归位、画笔侧栏顶部归位、实际归位区域蓝色预览、Ctrl 暂停、点击标签不误停靠、Esc 撤回、侧栏上浮动标题优先合并。
- 归位后固定栏矩形和图层 DOM 与原始一致，验证项目字节不变、页面错误 0；未运行其他功能测试。记录 `validation/panel-return/native-result.json`、`electron-result.json`，同目录截图已查看。
- 新安装包已完成，EXE 1083045 字节、ZIP 1279167 字节；ZIP 校验通过，包内 panels.js 与源码一致，SHA256SUMS 更新。用户确认关闭后，13:47 替换安装退出 0，196 个安装文件 SHA256 与 ZIP 一致。安装版仅复查截图两种归位位置/预览通过，图层与验证项目保持不变、页面错误 0；见同目录 installed-result.json、installed-files.json、install.json。
# Curve editing, spacing, defaults and icon update (2026-10-22)

- Scope: move-tool double-click point editing (including dash gaps and path-only geometry), blue node hover with a fixed screen-space hit radius, endpoint markers, persistent optional pre-drag reference, input-point snapping/Ctrl bypass, independent visible dash spacing, degree preview, rebuild/connection preview and application, persistent creation/operation defaults, original four-node icon styling, and system arrow while drawing.
- `node --test tests/curves.test.cjs tests/project.test.cjs`: **15 passed**. Includes v12 compatibility, v13 field guards, affine-transformed connection geometry, endpoint/tangent behavior and open/closed rebuilds.
- `node scripts/verify-curve-editing.cjs --electron` and native equivalent: passed. Double-click did not mutate document/history; zoomed hover, optional reference cancellation/undo, live degree preview, Shift+P cycling, point snapping/Ctrl bypass, preview/apply/cancel/undo/redo, straight-line spacing, and restart defaults passed. At widths 2/10/30, a requested 12 px round-cap blank gap measured **12/12/12 pixels**.
- Existing `verify-curves.cjs` passed on Electron and native: input/drag/degree/style/closure/transform/lock regressions, project reopen, PNG and layered PSD host export. Native PNG premultiplied difference max **0**; PSD max **1.2785**, no channels above the existing 2-value tolerance. Existing PSD preview limitations remain unchanged.
- Both hosts reported no page errors. Isolated profiles, screenshots, fixtures and JSON reports: `validation/curve-editing/` and `validation/curves/`. User settings and running documents were not touched by tests.
- Native build and NSIS packaging succeeded. Setup: **1,102,816 bytes**, SHA256 `cc85b3dd36c5f584cfb8c40c0525028608aab9f586e5840a6216bbcb1a61f8b2`; ZIP: **1,312,171 bytes**, SHA256 `2d05891ad3be0bce09249a328c19f4e752838ce75c761e8aee785cc8d634ec96`. Previous packages were copied under `validation/curve-editing/previous-package-*`.
- New saves are Windows v13; v1–v12 remain readable. See `PEN_TOOL.md` and `../docs/windows-format-v13.md`. No Mac schema changes, commit or push.
- Installed on 2026-10-22 at 05:07:26 +08:00 after explicit user confirmation and a process check. Installer exit code 0; all **202** archive files matched installed SHA256 hashes. Installation backup: `validation/curve-editing/install-backup-20261022-050722/CompositorZH-Lite`; report: `validation/curve-editing/installed-package.json`. The user then requested to test the installed app themselves; **no post-install functional tests were run**, and the installed app was not launched. Existing user settings were preserved.
