# libmypaint 1.6.1
Source: https://github.com/mypaint/libmypaint/tree/v1.6.1
License: ISC; fastapprox headers BSD-3-Clause; rng-double public domain.
Only brush dynamics, surface API and necessary support sources are compiled.
Generated setting headers are reproduced with generate.py and brushsettings.json.
Local adaptations: CMakeLists.txt; config.h (no GLib); mypaint-config.h includes the supplied GLib compatibility header. The JSON parser is json-c 0.18 (MIT).
The Compositor adapter supplies its own transformed, selection-aware surface and stroke-opacity composition. No Krita/MyPaint application code is incorporated.
