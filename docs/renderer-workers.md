# Renderer workers

Windows x64 build: `build/cpp26/zandronum.exe`.

`r_threaded_render` defaults to **true**, is archived, and can be changed at
runtime. `false` selects serial drawing/sorting. The independent
`net_threaded_output` setting remains **true** by default; its implementation
is unchanged. Runtime compatibility remains `3.3-alpha-r260112-1855`.

## What runs concurrently

* Software: large horizontal floor/ceiling planes (at least 65,536 covered
  pixels and 128 columns). The owner maps spans and resolves immutable texture,
  colormap and blend-table inputs. Up to three helpers plus the owner rasterize
  disjoint row intervals, joining before any other plane, sprite, portal or
  camera can reuse the framebuffer or texture data. Opaque, masked, translucent
  and additive span modes are supported. Small planes, slopes, walls, fuzz,
  voxels and other legacy drawers retain their existing implementation. A
  texture that aliases the destination canvas (including a camera seeing its
  own camera texture) also retains serial read-after-write ordering.
* OpenGL: independent opaque/masked lists are sorted concurrently when their
  combined size reaches 2,048 items and more than one list has work. Each list
  retains its existing qsort and a thread-local comparator context. Multipass
  sorts remain after the base/light passes.
* OpenGL sprite-only leaves of the translucent sorting tree: groups of at
  least 1,024 sprites use captured integer depth/index keys. Four sorted chunks
  are merged on the owner. Both sprite-order compatibility modes are retained.
  Duplicate keys and integer ranges where the legacy comparison could overflow
  fall back to original qsort, preserving ambiguous legacy ordering. Wall/plane
  partitioning, clipping, shared SortNodes and linked-list updates remain serial.
* OpenGL API calls, context ownership and GPU submission remain on their
  existing thread. This is **partial CPU renderer parallelization**, not a
  fully parallel renderer or game loop. The legacy Polymost code in this tree
  is a debug wireframe/solid-polygon path and is unchanged.

All dispatches join synchronously. No renderer jobs cross frame boundaries,
map transitions or destruction. Worker exceptions are collected and rethrown
on the owner after joining; the pool itself rejects non-owner dispatch.
No actor ticking, RNG, protocol or packet payload changes are included.

## Measured results, 2026-09-26

Ryzen 9 7950X, RTX 4090, existing clang-cl 23.1.2 Release C++26 toolchain.
Each run uses an isolated copy of the supplied player INI, explicitly **1920 ×
1080**, windowed, VSync off, FPS cap off, sound/autoload disabled. The original
INI is unchanged. Runtime output confirms the framebuffer dimensions.

Four paired runs per case alternate serial/threaded order, discard 60 warmup
frames, and measure 1,200 frames. Numbers are means of the four run means.
Raw records are in `docs/benchmarks/renderer-*.jsonl`.

| Scene | Serial RenderView | Threaded RenderView | Time reduction |
| --- | ---: | ---: | ---: |
| Software, Oku MAP01 starting view, no monsters | 1.4132 ms | 1.2885 ms | 8.8% |
| OpenGL, Oku MAP01 sprite-heavy view, frozen monsters | 0.7267 ms | 0.6238 ms | 14.2% |

The OpenGL test modifies only player-one start coordinates in a temporary copy
of the supplied PWAD: `(-10000, 6000)`, angle `0`. The original WAD is untouched.
The level is frozen after startup, and every measured frame has exactly 1,675
sort items, including a 1,600-sprite leaf. The software view dispatches five
planes / 633,517 pixels per frame. These scenes exercise different work and
their numbers should not be compared to each other.

These are **RenderView elapsed-time measurements, not total FPS improvements**.
They exclude actor simulation, much of the HUD/presentation work, and do not
measure completed GPU execution separately. The OpenGL change also replaces
large sprite qsorts with typed chunk sorting/merging, so the measured difference
includes an algorithm change as well as threading. A prior four-pair batch
before the final camera-alias guard measured a 7.8% OpenGL reduction; its raw
records are retained in `renderer-opengl-initial.jsonl`. The final batch above
includes a slower serial outlier (0.8209 ms), which raises its mean. Treat the
observed **roughly 8–14% OpenGL renderer-time reduction** as provisional scene
measurements, not a statistical guarantee. GPU-limited, capped or actor-limited
play can show little FPS change.
The small OpenGL starting view does not dispatch workers at all.

## Validation

* Windows x64 C++26 engine compilation and standalone worker/sprite tests.
* Worker lifecycle, zero/one/many jobs, repeated dispatch, exception recovery,
  ownership rejection and exact serial/parallel span equality in all six modes.
* ASan/UBSan and TSan on isolated Linux/WSL worker tests; TSan on sprite sorting
  and nine independent lists using the actual engine qsort callback.
* 9,600 comparisons against span functions extracted directly from unmodified
  `r_draw.cpp`: six modes, 16 texture dimensions, wrapping coordinates, varied
  alpha and one-pixel spans. ASan/UBSan passed with **bounds instrumentation
  disabled for this legacy reference fixture**: the original `RGB32k[0][0][i]`
  deliberately flattens a three-dimensional array. The new kernel takes a
  flat byte pointer. An initial fixture used invalid randomly packed blend
  tables and failed; it was corrected to generate tables using engine formulas.
* Runtime `r_render_validate true` compares worker results with the actual
  original span/qsort functions: 190,055,100 software pixels and 480,000 OpenGL
  sprite entries matched. It also checks software span non-overlap. Validation
  overhead is disabled for performance runs.
* Nine parallel opaque-list contexts matched 90,000 items against serial qsort.
  The real test scene did not meet the opaque-list dispatch threshold; that
  concurrent path has standalone callback coverage rather than a measured
  in-game speedup.
* The network regression still matches 1,000 packets byte-for-byte and in order,
  including codec/mode reconfiguration and orderly engine shutdown.
* Official January client authenticated and received a snapshot from this
  server. This client authenticated and rendered on an official January server
  in both software and OpenGL modes; software pixel validation was active.

Sanitizer coverage is for isolated components, **not the entire engine**. These
checks do not establish exhaustive compatibility with every mod, portal,
3D-floor combination or graphics driver. Serial fallback remains available.

## Reproduce

Build using `tools/build-windows-cpp26.ps1` from an x64 developer shell as in
`windows-cpp26.md`. Standalone C++ tests are `tests/render_workers_test.cpp`
and `tests/render_sprite_sort_test.cpp`; compile with `/EHsc /std:c++latest /O2`.
The two `tools/make-render-*-reference-test.py` scripts generate fixtures under
`build/tests/` from the current engine source.

```powershell
python tools/benchmark-renderer.py --exe build/cpp26/zandronum.exe --ini build/cpp26/zandronum-Aiur850.ini --iwad C:/Codex/wad_pk3_development/doom2.wad --pwad C:/Users/Aiur850/AppData/Local/doomseeker/wads/oku2v31c.wad --renderer 0 --runs 4 --frames 1200
python tools/benchmark-renderer.py --exe build/cpp26/zandronum.exe --ini build/cpp26/zandronum-Aiur850.ini --iwad C:/Codex/wad_pk3_development/doom2.wad --pwad C:/Users/Aiur850/AppData/Local/doomseeker/wads/oku2v31c.wad --renderer 1 --runs 4 --frames 1200 --start -10000 6000 0 --monsters --freeze
```

Add `--validate --runs 1 --frames 300` for correctness checks. Benchmarks require
the explicit `-mtrenderbench` launch switch, supplied by the harness, and use
temporary configs. `--freeze` is an isolated single-player renderer test; it
does not benchmark or activate monster AI. The harness terminates only its own
child processes after collecting results; game GUI close/map-switch automation
is not part of this test.
