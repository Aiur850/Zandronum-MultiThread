# NUTS MAP01 performance and compatibility

The comparison uses Windows x64 Release builds from `d3bf77a` and the changes in this commit. Both target `3.3-alpha-r260925-2352`. No network command, message layout, network ID range, mod, archive or save format changed.

## What changed

* A client-only, non-interacting effect can reuse a verified pair of DECORATE actions. It must be a zero-tic scale change based on its own X scale and a constant, followed by a one-tic constant fade back to the same state. The engine checks the resolved expressions and state links. It keeps the actor and its turn in the list. The final fade, any scripted or random argument, frame changes and light associations use ordinary state handling. Nothing thins the trails.
* Immediate ACS events can reuse up to 4,096 tagged values from the unchanged suffix of the script list. Execution of a cached script, nesting, list changes and serialization invalidate reuse. The executing script, stacks and level data remain live. Every mark checks the current pool bounds. SSE2 can skip groups of 16 untagged words. Pool allocation and collection timing stay unchanged.
* The owner records predicted positions and radii without retaining actors. For at least 2,048 queries the existing worker pool prepares static line bounds and gameplay and rendering BSP leaves before the next thinker pass. The owner checks actual inputs, sector, live flags, heights and contacts. Stale or uncertain results fall back to regular processing. Large blockmap searches grow a private visited set while preserving first encounter order. Movement jobs have separate `move_batch`, `move_consume` and `move_wait` profile metrics.
* When four or more updates are pending, single-player and client loops can return to presentation between whole updates. After an initial 150 ms budget the loop allows six times the preceding non-simulation interval, clamped to 110–1,600 ms. One expensive update can exceed this target. Pending commands stay in the ring. Server ticking, demos, duplicate tics and normal steady play keep the prior scheduling.

## Measurements

The local test used Clang 23.1.2, Vulkan at 1920 × 1080 on an RTX 4090, dynamic lights, VSync, FMOD active and the test processes muted. Adaptive particle thinning was off. The 26-file Infinity Gods setup used `nuts.wad` MAP01 in place of the Lexicon maps and omitted Multi Runes and Anti Lag. A diagnostic harness used seed 12345, god mode, flight, a handgun shot and repeated movement commands. At tic 144 it directed all 10,524 monsters with chase states at the player. The remaining 2,739 monster-flagged objects had no chase state.

Each offline run covered tics 250–385 inclusive, with exactly 32,409,290 calls to Tick. Elapsed time runs from the end of the preceding thinker pass to the end of the final pass. FPS counts completed displays in the same interval. Three runs per build used the same instrumentation. Values below are medians, including the median of the three longest frame times.

| Offline measurement | Before | After | Change |
| --- | ---: | ---: | ---: |
| Time for 136 updates | 14.926 s | 13.721 s | 8.1% less |
| Updates per second | 9.11 | 9.91 | 8.8% more |
| Mean thinker time per update | 97.37 ms | 83.90 ms | 13.8% less |
| Completed displays | 4 | 7 | 3 more |
| FPS during overload | 0.268 | 0.510 | 90.4% more |
| Longest frame | 3.811 s | 2.021 s | 47.0% shorter |

Only four frames completed in each baseline run, compared with seven, seven and eight in the new runs. The FPS percentage is sensitive to interval boundaries and includes a change in when the game draws. The result remains below one FPS. The CPU still has to process around 238,000 thinkers per update in order. These numbers do not predict performance on a typical map.

Two private loopback server runs per build also activated all chase-capable monsters. Across bursts with at least 1,000 string collections in one tic, collection time fell from 46.95 to 8.99 microseconds per collection (80.9% less). These totals cover 27,459 baseline and 26,893 new collections. The two largest collection bursts per build, one per run, contained 4,210 and 4,386 kill events before, 4,378 and 4,211 after. Their mean thinker time fell from 738 to 309 ms (58.1% less). Timing of joins and deaths varies in live games. The server eventually reached the existing 65,535 network ID limit in both builds, even without the two optional mods. No sustained live-client FPS estimate is possible from those runs.

For a separate client comparison, a recorded multiplayer demo with all 28 files replayed the same active tics 111–124 and 3,964,898 thinker calls. Median thinker time across three runs per build was 142.17 versus 141.58 ms per update. The 0.4% difference is within observed variation. Demo playback excludes the catch-up change.

## Verification

* The three final offline runs matched the reference player position, pitch, health, RNG, actor counts and sampled monster checksums across their common intervals. A separate comparison with controlled frame boundaries matched 277,821 monster records across 21 samples. During development, two monsters briefly had different target coordinates at two samples. The original build also showed this variation when drawing at different points. These tests cannot establish equivalence for every mod.
* Development checks compared over five million optimized visual steps with normal state transitions, over 14,000 cached script scans with fresh scans, and prepared movement results with synchronous queries. The worker pool performed work off the owner thread. Validation runs were excluded from timed comparisons. No individual speedup is attributed to threading alone.
* Windows loopback joins with the stock release succeeded in both directions on Doom II MAP01. Software and OpenGL tests exchanged saves with the prior build and resumed four delayed scripts. Vulkan wrote a detailed profile.
* Run `tools/test-acs-string-roots.py`, `tools/test-position-candidates.py`, `tools/test-open-missile.py`, `tools/test-local-effects.py` and `tools/test-empty-block-relink.py` with Python and `--asan` in a clang-cl x64 environment. The additional worker and profiler tests are in `tests/render_workers_test.cpp` and `tests/play_profile_test.cpp`. Private game assets, instrumented binaries and recordings are excluded.
