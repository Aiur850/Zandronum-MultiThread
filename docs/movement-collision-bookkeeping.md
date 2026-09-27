# Serialized movement and collision bookkeeping

Baseline: `b306fa3`, Windows x64 Release, clang-cl 23.1.2, C++26 mode. Work remains on `engine-performance-workers` in Zandronum-MultiThread.

## Changes

1. `P_CreateSecNodeList` remembers the last sector pair added by an intersecting line **within that call only**. Later lines with that same pair cannot add another sector or change either linked list, so their redundant geometry and list searches are skipped. The final center-sector insertion is also skipped when that sector was already marked. The initial clearing pass, first insertion order, node recycling, deletion order, iterator traversal and blockmap links are unchanged. No cache survives the call.
2. `P_CheckUnblock` returns false before walking class ancestry when both player-unblocking options are disabled. Null actors still return false; enabled options retain their former class/team checks and order. `IsKindOf`/`IsAncestorOf` were checked in source: they only read class ancestry.
3. `P_AproxDistance` now has its definition in its existing header, allowing normal compiler inlining. Its integer calculation is byte-for-byte identical to the baseline body. No approximation, rounding or caller expression was changed. Object disassembly confirms that the two helper calls formerly present in `PIT_CheckThing` are gone.

Actor ticking, collision callbacks and world mutation remain serial. January network compatibility and all existing packet/rendering workers are retained. This work changes no protocol commands or assets.

## Safety evidence

- GitNexus query/context/impact guided navigation. `P_CheckUnblock` was HIGH risk (collision, vertical overlap, floor pushing); the distance helper's header declaration was CRITICAL (46 direct graph callers across AI, collision, bots, projectiles and rendering). The implementation node had UNKNOWN impact because the graph resolved calls to the declaration instead. Source searches found additional macro-generated callers. No empty graph result was treated as safety evidence.
- The index commit/runner receipts and CLI status were checked before the edit batches. The MCP prose incorrectly reported 14 commits behind while the typed receipt and CLI both named the current HEAD; freshness decisions used the typed receipts and content status.
- The sector routine's missing graph caller was confirmed in `AActor::LinkToWorld`. Skipping repeated pairs does not skip any iterator `Next()` call, change its duplicate markers, or execute callbacks. The unchanged bounding-box/line-side checks only calculate geometry.
- An extracted-production fixture compared **30,000** successive relinks against the baseline, including changing line/sector arrangements, one-sided lines, repeated pairs, radius changes and multiple actors. Actor-list order, sector-list order, node identities, visited values and allocation/free event order matched. It also checked **256** unblocking combinations, including nulls, actor class, team relationship and both option flags.
- A separate fixture requires exact original/new distance-helper body equality and checks **1,263,177** values against the original and a wider-integer arithmetic oracle. Inputs cover signs, ties, small values, random representable sums and large-axis boundaries. It does not redefine legacy arithmetic outside its defined integer domain.
- Both fixtures passed Windows C++26 Release compilation with assertions enabled and Linux ASan/UBSan execution.
- On Oku MAP01, all **23,216** living single-player monsters were activated. The final build matched all **175** baseline per-tick monster-state and selected-RNG traces. These traces cover the recorded fields, not every byte of engine state.
- The explicit profile checked **1,224,334** reused movement sectors against fresh BSP queries without a mismatch. Across **1,224,446** sector rebuilds, it saw **3,103,851** candidate lines and skipped **85,934** repeated sector pairs (about 2.77%). These counters/timers run only in the explicit profiling benchmark; timings from profiled runs are not used for speedup claims.

## Performance

Single-player tests use isolated copies of the personal INI at **1920x1080**, windowed OpenGL, 35 FPS, seed 12345, all monsters activated, and 175 measured ticks. No profiling or state hashing runs inside performance measurements. Hardware is Ryzen 9 7950X / RTX 4090.

The initial sector-cache/unblocking-only candidate had four runs per build: median per-run mean thinker time **16.5445 -> 16.5530 ms**. That did not establish a speedup.

The final candidate, including the inline distance helper, had six alternating runs per build in repeated old/new/new/old order:

| Metric | Baseline | Updated |
| --- | ---: | ---: |
| Median of per-run mean thinker time | 16.6350 ms | 16.6895 ms |
| Run range | 16.588-16.916 ms | 16.567-16.997 ms |

The final median is **0.33% higher**, with overlapping run ranges. This does **not** establish an overall single-player performance gain. The changes eliminate specific redundant operations, but that does not imply a measurable FPS improvement on this workload. In the instrumented run, sector rebuilding took only 58.678 ms across 175 ticks, including timer overhead, which limits the potential benefit of optimizing it.

Dedicated-server tests activated all **23,241** living monsters with an official January client connected. They used temporary server/client configs, no public broadcasting, seed 12345 and a 35-FPS client cap. They do not use the personal client INI. Each build had three runs with the packet worker disabled and six with it enabled:

| Packet worker | Baseline median thinker time | Updated | Observation |
| --- | ---: | ---: | --- |
| Disabled | 37.829 ms | 37.261 ms | 1.50% lower; only three samples and overlapping ranges |
| Enabled (default) | 37.387 ms | 37.4865 ms | 0.27% higher; overlapping ranges |

The first three enabled-worker runs appeared 2.55% faster, but repeating in reversed build order did not confirm that gain. Baseline enabled-worker runs ranged from 37.050 to 37.757 ms; updated runs from 36.354 to 37.843 ms. **No consistent default-server speedup is established either.** The serial-packet result should not be generalized to the default configuration or added to other historical percentages.

## Final build and interoperability

- The Windows engine rebuild passed and the executable's PE machine is AMD64 (`0x8664`). Actual compile commands for the changed engine translation units use `-std:c++latest`, `/O2` and `/fp:precise`.
- Official January client to new server, and new software/OpenGL clients to January server, received authenticated snapshots. These compatibility clients ran at 1920x1080.
- Software validation matched 48,193,300 plane pixels and 93,000,900 wall pixels. The packet-worker regression matched all 1,000 packet byte strings in order through codec reconfiguration and orderly shutdown.
- Compatibility remains `3.3-alpha-r260112-1855`. The three PK3 archives match all 693/499/70 baseline entries. The personal INI SHA256 remains `912ab01e6976010760d351161a4252b52741bfc9fc60133ca284432daf787ef6`.
- Existing compiler warnings in legacy code remain; there were no build errors. This validation covers the stated fixtures, maps and connection scenarios, not a playthrough of every supported mod or game.

## Reproduce

- `python tools/make-movement-bookkeeping-test.py` and `python tools/make-distance-inline-test.py` generate the standalone C++ fixtures in `build/tests`. Compile with assertions enabled and run them; the same files support ASan/UBSan.
- `tools/benchmark-actors.py` accepts `--exe`, `--ini`, `--iwad`, `--pwad`, `--runs` and `--tics`. For correctness only, add `--profile --extra +mt_bench_verify 1`.
- `tools/benchmark-monsters.py` uses the official January client and tests both packet-worker settings. Use isolated runs without other compilation/indexing or game instances for timing.
- `tools/test-renderer-compatibility.py` checks January interoperability in both directions; `tools/benchmark-network.py --count 1000 --reconfigure` checks packet bytes, ordering and shutdown.

Raw measurements and final validation: [movement-collision-bookkeeping.json](benchmarks/movement-collision-bookkeeping.json).
