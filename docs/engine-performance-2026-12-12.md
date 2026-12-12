# Engine performance measurements, December 12, 2026

The baseline was the archived Windows x64 executable from `4812c72`. These
results compare it directly with the combined changes in this revision. The
machine used a Ryzen 9 7950X and RTX 4090. Both binaries used the C++26 Release
configuration with clang-cl 23.1.2, /O2, /MT and /fp:precise.

## Results

Each row uses the median of three runs per build, alternating which build
went first. Timing reductions use 1 - new/old. FPS gains use new/old - 1.
[Individual measurements, file order and input commands](benchmarks/engine-performance-2026-12-12.json)
include the range of results. Timings cover the engine's thinker loop, which
runs actors and scripts. They exclude rendering and most network and server
work. The simulation clock stays at 35 Hz.

| Workload | Activated | Mean ms/tick before | After | Less time | p95 ms before / after |
| --- | ---: | ---: | ---: | ---: | ---: |
| Server NUTS MAP01 | 10,617 | 10.506 | 8.622 | 17.9% | 17.047 / 14.467 |
| Server SF227 | 10,738 | 17.602 | 14.192 | 19.4% | 33.016 / 25.345 |
| Single player NUTS MAP01 | 10,606 | 30.149 | 22.781 | 24.4% | 55.233 / 42.630 |
| Single player SF227 | 10,607 | 19.944 | 18.763 | 5.9% | 70.704 / 65.830 |
| Single player Oku MAP01 | 23,216 | 17.777 | 14.840 | 16.5% | 36.363 / 29.110 |

| Live Vulkan gameplay at 1920 x 1080 | FPS before (range) | FPS after (range) | Gain | p95 frame ms before / after |
| --- | ---: | ---: | ---: | ---: |
| NUTS corner flight | 4.187 (3.797-4.264) | 9.441 (9.170-9.514) | 125.5% | 1111.96 / 426.25 |
| SF227 | 24.492 (20.842-24.499) | 35.741 (28.354-36.557) | 45.9% | 99.82 / 85.83 |

The frame interval includes simulation, submission and presentation. The
renderer-only mean fell from 28.60 to 24.30 ms on NUTS and 6.68 to 5.47 ms
on SF227. Several simulation ticks can run between frames when the engine
falls behind. NUTS still has long stalls. These are short, live fights with
different frame counts and some variation in input timing. They do not predict
other maps, hardware, multiplayer client FPS or overall CPU utilization.

## Workloads

- Private dedicated server with broadcasts disabled, a local baseline client
  at 640 x 480 capped at 35 FPS, audio off and 490 measured ticks. One player
  joined each run. The server activated all living monsters with a SeeState
  using `-mtbench +mt_bench_aggro 1 +mt_bench_tics 490`.
- Single player used isolated INI copies, FMOD active with per-process output
  muted, seed 12345 and 350 ticks at a 35 FPS cap using
  `tools/benchmark-engine-ticks.py`. NUTS and SF227 used Vulkan after 105
  warm-up ticks. Oku used windowed OpenGL with no tick warm-up. SF227 had
  718 living actors without a SeeState in single player and 738-739 on the
  server. These could not be activated through the benchmark.
- `tools/benchmark-vulkan-gameplay.py` measured uncapped single-player frame
  intervals for 15 seconds after 140 warm-up ticks and two warm-up frames.
  Vsync and profiling were off. NUTS used the existing corner-start fixture
  and flight, downward view and firing commands. SF227 used the existing
  Lexicon and Complex Doom mod stack. No mod assets were modified.

## Changes and checks

- Actor searches track 64 visited slots with a mask. Draws for duplicates
  and empty slots still consume the same random values. x64 SFMT uses unaligned
  SSE2 operations without changing the state layout. `tools/test-player-search-completion.cpp`
  passed 670,000 checks. Compiling `tools/test-sfmt-stream.cpp` with each
  revision's SFMT implementation produced the same SHA-256 over 579,770,368
  bytes across 512 seed cases. Hash the binary stream without text conversion.
- ACS indexes the first matching script after directory sorting and name
  remapping. Event dispatch skips modules without event handlers. A diagnostic
  build compared each resolved module and script pointer and event order to
  the old scans. `tools/test-acs-script-index.py` exercises legacy duplicates,
  multiple modules, missing scripts and reloading into MAP02.
- Each 64-unit map cell stores a common starting node for exact BSP traversal.
  The grid skips a split only if both extreme corners have the same result
  and coordinate arithmetic stays in range. Separate trees get separate
  grids. The cap is 8 MiB per tree on x64. Startup cost was outside the
  measured interval. More than 25 million in-game comparisons agreed with
  root traversal. `tools/make-point-grid-test.py` generated a further
  10,268,724 passing checks with edge and extreme coordinates.
- Static-seed checks agreed on all 350 monster-state hashes and selected RNG
  sums for SF227, Oku and stationary NUTS. With live scripted NUTS flight,
  the hashes matched but some intermediate RNG sums varied even between
  runs of the baseline executable. Replaying one recorded flight through
  `-timedemo` on both builds matched all 350 hashes and sums. These checks
  cover selected fields, not the full game state.
- Vulkan reuses adjacent identical shader parameter bytes and avoids redundant
  texture and target lookups. The draw list retains primitive order and state
  boundaries. In a separate frozen NUTS diagnostic run the last profile samples
  showed about 22.85 MB versus 1.06 MB of parameters per frame. All 14 Vulkan
  checks passed, including AMD and NVIDIA validation runs and 1x/4x legacy
  rendering. The installed third-party overlay layers reported older API versions.
- The reference build identified itself as `3.3-alpha-r260925-2352` revision
  `0bf8926534b3`. All 694 game archive entries matched. The reference client
  joined this server, and software, OpenGL and Vulkan clients joined the
  reference server. All four authenticated the level and received snapshots
  on local Doom II MAP01. `tools/benchmark-network.py --count 1000 --reconfigure`
  produced byte-identical packets in order with packet workers off and on.
  Protocol byte 91, mod data, gameplay order and worker settings are unchanged.
