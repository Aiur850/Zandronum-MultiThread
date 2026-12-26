# SF227 targeting and Vulkan CPU time

Baseline `6fe880c`. Windows x64 Release, clang-cl, RTX 4090. The runtime version remains
`3.3-alpha-r260925-2352`. No changes to packets, actor tick order, assets or default settings.

## Monster searches

`P_LookForPlayers` runs on the authoritative server and in single player.
It still stops early on multiplayer clients. The new code takes a current
64-slot occupancy mask and checks up to four already-generated SFMT words at
a time. It advances a whole group only when no eligible slot occurs and
some unvisited slots will remain. It handles a potential match or the last
unvisited slot one word at a time. Visibility, targeting and any nested
random calls remain serial. The next search step takes a fresh occupancy
mask, excluding the dummy player. The generator, seed and saved state are
unchanged.

A private SF227 server with one moving, firing player reached 10,171 targeted
monsters in the sampled ticks. A diagnostic build alternated the original
and grouped slot selection in the same session, changing parity by tick.
Across 1,488 ticks the original averaged 172.5 ns over 4,862,345 selections
and the grouped version averaged 100.3 ns over 4,862,373 selections. The
difference projects to **0.47 ms per tick** if used throughout. This includes
timer overhead and measures just slot selection. The difference is not a
measurement of total server throughput. Isolated tests with many occupied
slots showed smaller savings or slight regressions, including a successful
eight-player lookup at about 22 ns versus 18 ns. The live test used one player.

## Vulkan

Keep pointers to the current program and the textures bound on each unit.
Map entries have stable addresses. Deletion flushes pending work and clears
bindings before erasing entries. Sampler state changes invalidate the cached
sampler, while earlier draws retain their handles. The pipeline lookup has
the same 31 exact components, stored as 32-bit values. Fixed-function uniform
locations are resolved on linking.

The existing matrix revision now accompanies each parameter block. Within a
draw list, equal nonzero revisions imply identical matrix bytes. Clip planes,
alpha and uniforms still compare byte for byte, and changed or missing
revisions compare the whole block. Draw order, texture page indices, GPU
layout and frame ownership remain unchanged.

With the binding changes present in both paths, randomly alternating full
and revision-aware checks on 18.8 million calls to `DrawList::Append` gave
91.5 and 71.6 ns per call respectively, including timing overhead. The
revision check won all 94 blocks of 200,000 draws. The first two replays
with only the binding and pipeline changes averaged 147.8 and 139.4 FPS
against 135.8 and 135.2 FPS. The dense section was mixed in that comparison.

## Client replay

Used the same local modded SF227 client demo, uncapped windowed Vulkan at
1920x1080, dynamic lights on, extra sprite redraw off. FMOD ran with the test
process muted. The replay and mods are local test inputs. The timing runs
used matching per-frame probes and a 37-second frame benchmark after warmup.
Dense fight covers ticks 825-999. The low is the slowest rolling second
during ticks 100-1299. All six runs visited 46,315,016 regular and 2,819,466
fresh thinkers in that interval.

| Run | FPS | Dense FPS | Dense p95 frame ms | Slowest second FPS |
| --- | ---: | ---: | ---: | ---: |
| Baseline 1 | 135.79 | 51.99 | 31.88 | 37.26 |
| Baseline 2 | 135.17 | 54.36 | 30.05 | 38.36 |
| Baseline 3 | 137.29 | 52.84 | 32.55 | 39.39 |
| Updated 1 | 138.92 | 56.61 | 30.25 | 8.83 |
| Updated 2 | 156.24 | 58.84 | 30.35 | 42.25 |
| Updated 3 | 157.52 | 59.45 | 30.15 | 42.86 |

Median run FPS rose **15.1%** overall and **11.4%** in the dense fight.
Median dense draw time fell from 6.96 to 6.41 ms per frame. The first
updated run stalled around ticks 590-621. Some frames ran five simulation
ticks and spent over 140 ms in game logic. This did not repeat. The cause
is unresolved and a minimum frame rate cannot be inferred from these runs.

For a more representative comparison the actual Release executables
ran the same benchmark without the extra probes in old/new/new/old order.
The two old runs averaged 137.78 and 141.43 FPS. The updated runs averaged
144.20 and 152.97 FPS. Mean run FPS rose **6.4%** from 139.6 to 148.6.
Mean renderer time fell from 2.83 to 2.70 ms and the mean of run p95 frame
times fell from 21.65 to 21.20 ms. Prefer the release comparison for this
workload. Probe overhead and machine load can affect the result. Neither
estimate applies to all maps or renderers.

Testing an additional shortcut for `SetOrigin` showed only 10.5% eligible
positions, with 461 ns versus 459 ns across 2.92 million calls. It was dropped.

## Checks

* Compile `tools/test-player-slot-stream.cpp` with `src/sfmt/SFMT.cpp` and
  `src` on the include path. Optimized and AddressSanitizer runs each matched
  96,768 searches, 386,986 selections including resumed searches, and 50
  following words per search. Test cases include changing occupancy, nested
  calls, all single occupied slots, empty and full masks, and 0-20 initial
  draws. Windows x64 exercised the SSE2 path.
* The Vulkan draw list, legacy (normal and MSAA), scene and device checks
  passed. An instrumented fixed-time replay checked four-vertex strip
  parameter bytes against the original shader inputs and matched all 11
  reference RGBA captures exactly. Validation reported older overlay layer
  versions. The negative tests intentionally provoke worker and flat-fan errors.
* `tools/test-renderer-compatibility.py` verified authentication and snapshot
  receipt against the official September build in both directions, with the
  updated client using software, OpenGL and Vulkan.
