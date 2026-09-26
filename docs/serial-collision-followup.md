# Further serialized collision optimization

Baseline: `9553726`, after removal of the OpenGL lighting worker. This change keeps actor ticking, collision callbacks, network decisions and RNG use serial.

## Changes

- `FBlockThingsIterator::Next` folds address bits 8-12 into the existing 32-bucket hash. The previous `(address >> 3) % 32` concentrates aligned allocations in fewer buckets. Hashing only locates the visited-actor entry: actors still return in block-list encounter order, and pointer equality still determines duplicates. Inline/dynamic storage, reset behavior, center-only compatibility and block traversal remain unchanged.
- `PIT_CheckThing` rejects self before reading flags, radius and coordinates. The displaced checks are side-effect-free scalar reads and arithmetic. Self already returned before all gameplay callbacks and writes. Non-self candidates take the original checks in their original order.

No actor flags, global visited stamps, spatial caches, new workers or protocol fields are introduced.

## Measurements

All single-player runs used Oku MAP01 with all 23,216 living monsters activated (`missing=0`), seed 12345, temporary copies of the user's INI at 1920x1080, and a 35 FPS cap. These are thinker timings, not overall FPS.

| Comparison | Baseline median | New median | Observed reduction |
|---|---:|---:|---:|
| Six alternating 175-tick runs per build | 17.0435 ms | 16.9360 ms | 0.63% |
| Three alternating 350-tick runs per build | 18.5020 ms | 18.4240 ms | 0.42% |

The hash-only candidate measured 16.9830 ms in the first group; the combined candidate was slightly better. Run order rotated across all three builds in the first group. These small desktop-benchmark differences remain subject to timing noise and workload variation; no large or universal speedup is claimed. They are additional measurements against the already optimized baseline and must not simply be added to earlier percentages.

The separate instrumented 175-tick run recorded 33,283,300 hash insertions and zero dynamic spills in each build. Probe counts fell from 10,609,034 to about 7,850,000 (about 26% fewer). Allocation addresses vary between processes, so the probe count is not itself a deterministic gameplay property. Instrumented timings were not used for speedup estimates.

## Correctness and source evidence

- All 175 per-tic monster-state hashes and selected RNG checks matched baseline, hash-only and combined builds. This is a monster-state check, not a whole-engine state proof.
- The existing extracted old/current iterator fixture covers duplicates, overflow, bounds, center-only behavior and nested iterators. Traversal results matched.
- `tools/make-collision-filter-test.py` extracts the actual original/current pre-callback filters and checks 200,000 cases, including self and non-self, relevant flag combinations, coordinates/radii, and the exact mocked unblock/species callback sequence.
- Both fixtures passed Windows clang-cl C++26 compilation/execution and Linux ASan/UBSan.
- GitNexus context/impact/PDG guided the review. The iterator's incoming graph edges were UNKNOWN; the collision loop in `P_CheckPosition` and path traversal were confirmed in source. The bounded PDG query was not treated as exhaustive. Compile commands retain `/O2`, `/fp:precise`, and C++26 mode.

Raw profiles and paired runs: [serial-collision-followup.json](benchmarks/serial-collision-followup.json). Reproduce with `tools/benchmark-actors.py` against the baseline/current executable, adding `--profile --extra +mt_bench_verify 1` for the separate instrumented equality run. Use `--tics 350` for the longer timing run.

The server completed both packet-worker modes with all 23,241 living Oku monsters activated. The official January client joined the new server; new software and OpenGL clients joined the official January server and received authenticated snapshots. These runs check interoperability and activation, not a separate server performance claim.
