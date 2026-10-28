# Brush components shipped with Compositor

| Component | Pinned source | License | Distribution |
| --- | --- | --- | --- |
| libmypaint | https://github.com/mypaint/libmypaint/tree/v1.6.1 | ISC | Compiled brush dynamics and surface API |
| fastapprox | Headers included in the above release | BSD-3-Clause | Compiled math helpers |
| rng-double | Included in the above release | Public domain | Random generator |
| json-c | https://github.com/json-c/json-c/tree/json-c-0.18-20240915 | MIT | Statically linked JSON library |
| MyPaint brush settings | https://github.com/mypaint/mypaint-brushes/tree/v2.0.2/brushes/classic | CC0-1.0 | 22 .myb preset files listed in src/brushes/catalog.json |

License texts: libmypaint-ISC.txt, libmypaint-fastapprox-BSD.txt, json-c-MIT.txt,
mypaint-brushes-licenses.txt. Public-domain attribution is also retained in the rng-double source.

The MyPaint brush package's GPL build scripts and externally licensed preview images are not shipped.
All visible brush previews are generated using the Compositor adapter. Preset settings may be adjusted
by the adapter, and are not represented as pixel-identical reproductions of MyPaint rendering.
Krita and Procreate application code, trademarks, and bundled brush assets are not incorporated.
