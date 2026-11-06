# Qt native verification

`.github/workflows/windows-native.yml` runs on changes to `windows-qt/**`, pull requests and manual dispatch. The older `windows.yml` workflow remains scoped to the older Windows implementation.

The native job uses the Windows Server 2025 / Visual Studio 2026 runner and Python 3.14. It prepares Qt 6.11.3, Skia, LittleCMS and zlib from checked-in locks, builds every native target, then runs all 22 suites serially. Missing executables, incomplete runs, zero-test reports and nonzero exits fail verification. Optional external samples, AI models and child-only test entry points are reported explicitly as skips. AI models are never installed automatically.

The ephemeral runner provisions the Chinese font and desktop size required by the GUI fixtures. A pinned Mesa llvmpipe build supplies desktop OpenGL in virtual machines. It exercises the same OpenGL renderer and pixel assertions; its timing is not a hardware GPU performance claim. The DLL is passed by `QT_OPENGL_DLL` only and is never copied into release payloads.

Runtime verification stages the same EXE, Skia, QtADS, Qt plugins, translations and CRT files used by `package.py`. With PATH restricted to Windows directories, it opens a synthetic image, paints and undoes, saves a native project, reopens it and compares rendered output after another roundtrip. `--installed` performs the same read-only installation check with a separate profile and output directory.

Local commands (existing dependencies are reused):

```powershell
./windows-qt/scripts/build.ps1
python windows-qt/scripts/verify-native-suite.py --output windows-qt/validation/local/suites
python windows-qt/scripts/verify-native-runtime.py --output windows-qt/validation/local/runtime
```

CI logs and JUnit/JSON reports are uploaded even when a step fails. Large lifecycle project copies and runtime binaries are not uploaded. The workflow neither publishes a release nor changes branch protection. Activating the workflow on GitHub requires pushing its commit; a local successful run is not represented as a hosted Actions run.

The three additional suites are `project_stream_tests` (PNG formats, bounded decoding, cancellation and shared assets), `storage_fault_tests` (atomic saves, save/close interleavings and recovery failures) and `psd_roundtrip_tests` (editable text, masks, groups, effects and shared smart objects). All three are also registered with CTest. For a focused local change, select only the affected suites with repeated `--suite` arguments or pass named QtTest cases directly to an executable. The 0.18.14 local verification did not repeat the full suite.

`scripts/verify-project-loading.py --baseline <old-exe> --candidate <new-exe> --output <new-directory>` provides an optional paired 4K, 8K multilayer and 16K measurement. It uses synthetic projects and separate profiles, samples process memory, and independently verifies saved RGBA hashes. This longer measurement is deliberately outside the default CI test run. Run it without competing builds or GUI tests; single-machine timing is evidence for those samples only.

Runner reference: https://github.com/actions/runner-images/blob/main/images/windows/Windows2025-VS2026-Readme.md

OpenGL loader reference: https://doc.qt.io/qt-6/windows-graphics.html

`alpha_blur_tests` adds exact one-channel versus RGBA blur equivalence, including boundaries and cancellation. It is registered with both CTest and the native suite runner.
