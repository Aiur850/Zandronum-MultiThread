# Serial actor optimization

Actor ticks, RNG calls, collision callbacks and fresh-thinker processing remain serial and retain their order.

## Collision storage

`FBlockThingsIterator` now holds 64 duplicate-detection entries inline instead of 10. The hash algorithm, traversal, compatibility checks and dynamic overflow fallback are unchanged. Each iterator owns its storage, including nested collision queries.

On Oku MAP01, 23,216 single-player monsters were activated simultaneously with seed 12345. A 175-tick profile recorded 7,537,866 collision calls, 33,283,300 hash insertions and 529,225 overflow events with the original capacity. Capacity 64 reduced overflow events to zero. Inclusive collision time was about 1.83 seconds; sight time was about 4.8 milliseconds. Instrumentation affects timing, so these totals identify workload distribution, not a speedup.

Four alternating pairs without detailed profiling measured median mean thinker time of 17.0875 ms (capacity 10) versus 16.916 ms (capacity 64): approximately 1.0% less time. This is a small result on one workload, not a general FPS claim. Both sides contained the same inactive instrumentation. Compare the final build with the uninstrumented prior binary before making a whole-build performance claim.

## Validation

- Extracted original/current iterator code returned identical actor sequences for empty and crowded lists, duplicate actors, dynamic overflow, out-of-map bounds, center-only compatibility mode, and interleaved nested iterators. ASan and UBSan passed.
- All 175 per-tick monster state hashes matched between capacity 10 and 64; the selected RNG checksum also matched. Two unchanged optimized runs reproduced these results.
- The checksum includes monster position, velocity, angle, health, sprite/frame/tics, flags, movement counters and target position. It is not a complete savegame or every RNG's state. Nonmonster movement fields were excluded after unchanged runs showed they were unsuitable for deterministic comparison.
- Windows x64 Release uses clang-cl 23.1.2, `-std:c++latest`, `/O2`, `/fp:precise`, confirmed in `build/cpp26/compile_commands.json`.

## Sight

The reject-matrix sector-index calculation is now inside the matrix-present branch. Visibility RNG and all geometry checks retain their sequence. No sight cache or actor worker was introduced; the measured sight cost does not justify those risks on this workload. No separate measurable speedup is claimed for this small change.

## Reproduction

Run `python tools/benchmark-actors.py --help` for the isolated 1920x1080 harness. Supply the build executable, original INI, Doom II IWAD and Oku WAD. `--profile` enables detailed timing/counters; `--extra +mt_bench_verify 1` prints state evidence. Neither is enabled during ordinary play. Keep validation separate from performance measurements.

`python tools/make-collision-reference-test.py` generates the standalone original/current source test under `build/tests`.

## Final comparison against the original build

After the remaining renderer/texture/profiling changes, four alternating non-profiled single-player runs against the original 8dec1bf executable measured medians of 17.0895 ms/tick before and 16.9480 ms/tick after, about 0.8% less thinker time. All 23,216 living monsters were activated. This comparison includes the cost of inactive instrumentation checks; the improvement is small and subject to run-to-run noise. It is not a large actor-AI speedup. Raw runs: [final-actor-comparison.json](benchmarks/final-actor-comparison.json).
