# Vulkan frame overlap, sprite ordering and movement

## Using the build

The multiplayer compatibility string stays at `3.3-alpha-r260925-2352`.
The new `vk_frame_overlap` setting defaults to true. Set it to false in the
console to compare with synchronous presentation while keeping the other
optimizations. It only takes effect in Vulkan gameplay with
`r_threaded_render` and `gl_draw_sync` enabled. The choice of renderer,
sound settings, mod files and network protocol are unchanged.

## Frame ownership

* Each eligible sprite list already holds resolved positions, materials and
  depth for the current view. The renderer resolves billboard flags and copies
  the view and rotation before starting jobs. During the job, workers read
  fixed coordinates and a model marker from the frozen list and write
  disjoint quad slots. The renderer joins them before changing the list.
  Models stay in the ordered stream. Byte-wise stable sorting of visible
  slots uses the original compatibility tie order. If a model leaves a
  different projection, the renderer rebuilds the entire remaining order,
  including earlier rejects, and tests visibility at draw time.
* The game thread records the view and all dynamic state. After the last
  texture unbind, a single worker can take exclusive ownership of the
  completed Vulkan draw list, its resource tables and the device. It records
  the remaining commands, submits, presents and prepares the next frame
  slot. The request and completion events transfer ownership. The next
  frame boundary or earlier graphics operation waits for completion, with
  sent Windows messages serviced during the wait. Readbacks, texture
  changes and shutdown cannot race the worker. Scene resources remain
  referenced through fence retirement. A failed worker start falls back to
  synchronous operation. Failed submissions are never retried.
* Simulation, input, audio and packet processing can run during that interval.
  The worker never walks a live map or calls actor code. There is at most
  one outstanding CPU handoff. The two existing GPU slots are unchanged.
  The engine still needs a new view from the game thread for each frame,
  so it cannot interpolate a fresh display during a long simulation stall.
  A full second world snapshot and speculative actor ticks remain outside
  this implementation. In a play profile, `present:vulkan_previous_frame`
  measures the wait at display entry. Use the whole frame interval to
  compare performance.
* OpenGL and Vulkan reuse ordered, front-facing segment projections while
  camera X/Y stays fixed. The cache is cleared on level changes. Portal
  views, polyobject maps, undiscovered subsectors and capacity overflow
  use the normal traversal. Occlusion, materials, door and plane heights,
  light and visibility decisions are evaluated live.
* Client and server movement reuse the destination subsector and existing
  links only when one static line-free block and a single sector contact
  suffice. Block and sector iteration order and the visit stamp match normal
  relinking. Uncertain cases retain the full path. No callbacks, actor
  ticks, RNG draws or ordered contact tests run speculatively.

## Measurements

Windows x64 Release, clang-cl C++26, RTX 4090, 1920 x 1080, uncapped Vulkan,
VSync off, dynamic lights on, full particle density and FMOD 4.44.64 active.
Only the test process was muted. The baseline is `8ac101d`. Comparison
executables used the same coarse timing probes, excluded from shipping
builds. Timing runs used isolated settings and identical replay input.

The 37-second SF227 multiplayer replay used 31 Nexus Infinity Gods files
and a player firing and flying around the fight. Busy means game ticks
825 through 999. All three runs covered 175 ticks, 8,001,450 existing and
554,794 fresh thinker visits there. The low is the minimum rate over
rolling windows of at least one second after tick 99. The p95 is the
95th percentile of busy frame duration.

| Run in test order | Full FPS | Busy FPS | Busy p95 ms | Low 1 s FPS |
| --- | ---: | ---: | ---: | ---: |
| Updated A | 131.81 | 44.43 | 35.06 | 32.96 |
| Baseline | 114.80 | 35.80 | 46.50 | 26.97 |
| Updated B | 131.85 | 48.01 | 33.52 | 31.15 |

The ratio of mean frame rates gives +14.8% overall, +29.1% in the busy
stretch and +18.9% for the low. Runs overlapping compilation or a second
map load were excluded. Two earlier baseline passes ranged from 29.90 to
36.41 busy FPS. This is a small sample, not a prediction for a different
spawn mix or machine. Simulation alone averaged 17.9 to 18.3 ms per
busy tick in the updated runs. A constant 60 FPS would require each frame
to fit in 16.67 ms, even when the game runs two simulation ticks.

* An earlier isolated toggle comparison with the same instrumented binary
  measured 126.60 to 135.88 full FPS and 43.83 to 50.58 busy FPS with
  frame overlap. The worker began an average 7.5 microseconds after
  publication and ran for 0.68 ms. The frontend waited 0.44 ms on average.
  These are CPU times. Input-to-display latency was not measured.
* At the distant SND15 view without monsters, a 1,028-frame comparison
  measured 115.69 to 124.88 FPS. A separate cache-only trial alternated
  off/on/on/off in 100-frame blocks. After 400 warmup frames, 1,200 frames
  per setting gave 3.221 to 2.997 ms for BSP traversal, 8.009 to 7.816 ms
  for the full interval. Five of six groups favored caching for traversal.
* A private SF227 server randomized old versus new movement relinking per
  move using a separate test generator. Of 19.6 million moves, 32.1% of
  attempts on the new path qualified. Timers on 306,955 old and 307,077
  new moves averaged 166.3 and 162.0 ns including checks and fallback.
  The new path was faster in 71 of 98 blocks of 200,000 moves. The 2.6%
  saving applies only to relinking. There is no measured whole-server gain.

## Checks

* The stock September client authenticated with the updated server. The
  updated software, OpenGL and Vulkan clients authenticated with a stock
  server, received snapshots and rendered 100 frames on Doom II MAP01.
* All 11 fixed-time SF227 RGBA captures matched a baseline. A diagnostic
  forcing the model recovery branch over 1,000 times matched the other
  baseline. The two baseline runs themselves differed at tick 85, for an
  unresolved reason. The other ten images and the fixed-time SND15 capture
  were identical. These checks cover sampled views only.
* Run `tools/test-bsp-projection.py`, `tools/test-empty-block-relink.py --asan`
  and the standalone `tests/sprite_depth_order_test.cpp` test in an x64
  clang-cl environment. Vulkan device, scene and legacy checks cover owner
  exclusion, failure transfer, readback, resize, VSync, shutdown, 1x and 4x
  samples. Driver crashes and end-to-end input latency were not simulated.
