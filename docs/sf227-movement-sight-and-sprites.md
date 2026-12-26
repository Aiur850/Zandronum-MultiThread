# SF227 movement, sight and hardware sprite work

Compared with `894a83a` on Windows x64, Ryzen 9 7950X and RTX 4090.
The game still advertises `3.3-alpha-r260925-2352`. This change leaves
protocol messages, tick order, mods and configuration defaults alone.

## What changed

* For a small position query, reject distant candidates on both axes before
  loading the interaction flags. The probe reads live coordinates and
  radii, uses unsigned subtraction to wrap fixed-point differences and
  widens them before computing magnitudes. A possible hit still restarts
  the ordered block iterator. Callbacks can change subsequent contacts.
* Vertical movement avoids unused gravity, spectator and bounce checks.
  Dry sectors without height references skip an out-of-line call. Dynamic
  non-player spawns reuse their plane heights only inside one in-bounds
  line-free block with no polyobjects on the map and no sector 3D floors.
  Preserve both visit counter increments. Map spawns, occupied blocks,
  boundaries and ambiguous geometry keep their original handling.
* Sight traversal keeps the same-side test in the block loop. The reverse
  test uses the linedef directly with the same fixed-point products.
  Polyobject iteration is skipped on maps without polyobjects. No visibility
  results are cached. Flags, intercept order and visit stamps stay live.
* Vulkan keeps the geometry, depth key and material transparency of eligible
  billboards. For nonpositive sort depth, it resolves lighting and style
  on the owner after the sprite passes projection. Depth is only a hint.
  Fake sectors, per-floor lighting, models, nested views and special alpha
  cases take the immediate path.
* In Vulkan-enabled Windows builds, OpenGL can also use the existing
  parallel projection and stable depth sort on large sprite-only draw lists.
  It checks the stock vertex shader and model transform and snapshots the
  live matrices on the owner. Workers receive copied view data and frozen
  geometry. Model draws recheck the transform. A changed or unsupported
  view restores the remaining order including hidden entries, leaving
  clipping to OpenGL. Mixed geometry, particles and uncertain sort order
  use the existing sorter. Software rendering shares the gameplay changes.

## Component measurements

Temporary diagnostic builds interleaved the old and new paths within the
same run. The client replay and separate private loopback server used modded
SF227 with one moving, firing player. The following mean times include timer
overhead. Calls can overlap in scope. The percentages cannot be added or
applied to total server load.

| Operation | Client ns/call | Server ns/call |
| --- | ---: | ---: |
| Candidate query | 99.28 to 95.39 (-3.9%) | 69.32 to 66.26 (-4.4%) |
| Vertical movement | 26.55 to 23.64 (-11.0%) | 36.31 to 34.51 (-5.0%) |
| Water update | 18.66 to 18.25 (-2.2%) | 23.16 to 22.61 (-2.4%) |
| Spawn | 568.18 to 557.97 (-1.8%) | 757.42 to 735.44 (-2.9%) |
| Sight traversal | Not measured | 169.52 to 156.85 (-7.5%) |

The position test compared four alternatives in 14.7 million client and
29.7 million server queries. The chosen version beat the baseline in 131
of 147 client blocks and 286 of 297 server blocks. An earlier faster
prototype evaluated signed differences for additional actors and was
discarded. Of 10.26 million server sight traces, the new path was faster
in 1,296 of 1,476 sampled ticks. A lighting cache and unrelated changes to
the actor tick loop were within noise and were dropped.

## Rendering and replay measurements

The replay used the same local SF227 demo and mods, uncapped 1920x1080
windowed mode with dynamic lights and FMOD enabled. The client test process
was muted. FPS covers 37 seconds after warmup. The dense interval covers
ticks 825-999. The rolling low covers ticks 100-1299. Captures and private
benchmark binaries stayed outside the tracked files.

### OpenGL

| Instrumented run | FPS | Dense FPS | Dense display ms | Dense p95 frame ms | Slowest second FPS |
| --- | ---: | ---: | ---: | ---: | ---: |
| Previous | 59.74 | 21.92 | 18.79 | 68.16 | 16.99 |
| Updated | 85.67 | 39.15 | 9.88 | 43.72 | 26.40 |

In this paired test FPS rose 43.4% overall and 78.6% in the dense fight.
Both runs processed 8,001,450 regular and 554,794 fresh thinkers in that
fight. The separate fixed-time validation skipped 5,803,723 of 8,710,583
entries before drawing in eligible batches, including turns and models.
This measures one setup. A view with few offscreen actors can benefit less.

### Vulkan

Deferring all eligible sprite appearances reduced individually timed
preparation by 8.3%, but did little for the whole display phase. An
instrumented replay alternated four policies per frame. In two runs the
narrower nonpositive-depth policy saved 2.3% and 1.9% of display time
versus immediate preparation. These are means over paired ten-tick groups
during ticks 100-1299. In the dense fight alone the savings were 3.9%
and 0.8%. Only the narrow policy ships. These CPU timings are separate
from overall FPS.

| Release run in order | FPS | p95 frame ms | Mean render ms |
| --- | ---: | ---: | ---: |
| Previous 1 | 138.94 | 21.99 | 2.799 |
| Updated 1 | 153.02 | 20.93 | 2.596 |
| Updated 2 | 155.74 | 20.94 | 2.545 |
| Previous 2 | 154.26 | 20.92 | 2.583 |

The two-run mean rose from 146.60 to 154.38 FPS (+5.3%). The second
pair differed by only 1.0%. The previous executable varied by more than
the average gain. These timings support a modest improvement at most.
During earlier instrumented trials with broad deferral, both the previous
and trial builds sometimes stalled in simulation at different ticks.
The worst rolling second reached 2.87 and 10.45 FPS respectively. The
stalls did not recur in the next pair. Their cause is unresolved. The
release benchmark reports aggregate timings without per-tick attribution.
No minimum FPS or whole-server speedup is established here.

## Verification

* On x64 clang-cl, run the fixtures below from the repository root. The
  comparison fixtures read earlier revisions from this checkout.
  ```powershell
  python tools/test-position-candidates.py --asan
  python tools/test-line-crossings.py --asan
  python tools/test-open-missile.py --asan
  python tools/test-empty-block-relink.py --asan
  python tools/test-local-effects.py --asan
  python tools/test-actor-setup.py clang-cl --asan
  python tools/test-actor-z.py
  python tools/test-actor-spawn-planes.py
  python tools/test-sight-lines.py
  python tools/test-sprite-appearance.py
  python tools/test-visual-updates.py
  python tools/test-bsp-projection.py
  ```
  The position fixture matched 795,478 ordered callbacks and 266,240
  vertical checks. The sight fixture matched intercept order, early exits
  and stamps over 163,840 traces. Standalone C++ tests
  `tests/sprite_depth_order_test.cpp` and `tests/render_sprite_sort_test.cpp`
  checked both compatibility tie orders and model recovery.
* Fixed-time replay validation with `r_render_validate 1` captured 11
  1920x1080 frames per backend. All captures matched their reference
  outside the status-bar face. Five Vulkan frames and seven OpenGL frames
  differed within its 64x16 eye region. Each different patch also appeared
  in a reference capture at other ticks. The status bar uses random face
  frames. These samples cannot verify every map, mod, shader override
  or driver.
* The September stock client received a snapshot from the updated server.
  Updated software, OpenGL and Vulkan clients each joined a stock server,
  received a snapshot and rendered 100 frames on Doom II MAP01. The
  compatibility script is `tools/test-renderer-compatibility.py`.
