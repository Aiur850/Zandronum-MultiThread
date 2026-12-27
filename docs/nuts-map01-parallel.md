# NUTS MAP01 performance after 0561106

This comparison starts at 056110625e7a7be7a8c696cbb2d40a33868fdffe, which already included the [first set of heavy-map changes](nuts-map01-performance.md). The numbers below describe the additional changes only.

## What can run independently

| Area | Work moved or reduced | Ordering and fallback |
| --- | --- | --- |
| Effects | Workers advance predicted positions for independent effects and resolve map geometry in batches. | Live inputs must match. The game thread updates sector lists and actor state at the actor's turn. |
| Projectiles | Fast projectiles can check a whole group of short moves for possible contacts, stopping at the next trail callback. | The game thread checks the live blockmap and every gameplay subsector. Uncertain paths, rippers, possible impacts, water, slopes and 3D floors use normal steps. |
| DECORATE | Workers evaluate batches of known scale and fade expressions. Constant non-final fades can avoid action dispatch. | Validate inputs before applying a result. Keep scripted or random inputs, final fades, network authority checks and other state actions in order. |
| Monster sight | Workers build a summed-area table of occupied blocks at level load. A sight query can skip a block walk if its entire rectangle is empty. | Keep target choices, RNG, REJECT and final height checks live. Use the normal walk for uncertain cases and maps with polyobjects. |
| ACS | Index kill scripts in their original order, cache string references with invalidation on writes and loads, and scan large groups of suspended scripts in parallel. | The game thread follows script links, marks the pool, runs script instructions and handles overflow with a full scan. |
| Drawing | Copy sprite and particle bounds for workers to project and test against the view. Avoid draining pending Vulkan draws on first texture upload. | Preserve sorted order, including ties. Keep material and graphics state on the render owner. Replacements still flush. Fall back when the view changes. |

The shared pool uses up to three background workers plus the caller. Batches join before their results are consumed. This extends the existing overlap of Vulkan submission and simulation. It does not make arbitrary actor actions, ACS bytecode or the entire renderer independent of the game thread. The changes add no fields to packets or saves. The tests used the existing rendering settings and no additional particle or actor reductions.

## Offline comparison

The machine used a Ryzen 9 7950X, RTX 4090, clang-cl 23.1.2 and x64 Release builds. Settings were Vulkan at 1920 x 1080 with VSync, dynamic lights and FMOD active. The test processes were muted and adaptive particle reduction was off. Both builds used the same timing harness. The 26-file Infinity Gods setup substituted NUTS MAP01 for the Lexicon maps and omitted Multi Runes and Anti Lag. The harness used seed 12345, god mode, flight, a shot at tic 78 and repeated movement. At tic 144 all 10,524 monsters with chase states were directed at the player. Another 2,739 monster-flagged objects had no chase state.

Each run measured 136 updates, tics 250 through 385 inclusive. Elapsed time runs from the end of the previous thinker pass through the end of the last pass. FPS counts completed displays in that interval. Display time covers the display call and its setup. It is not isolated GPU time. Each run had 32,409,290 thinker calls.

| Run | Elapsed, s | Thinkers, ms/update | Displays | FPS | Display, ms | Longest frame, ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Before 1 | 13.137 | 79.89 | 7 | 0.533 | 262.21 | 2018 |
| Before 2 | 12.840 | 77.62 | 7 | 0.545 | 265.32 | 1980 |
| Before 3 | 13.122 | 79.39 | 7 | 0.533 | 272.92 | 1985 |
| Before 4, interleaved | 12.885 | 79.13 | 7 | 0.543 | 242.17 | 1954 |
| After 1 | 12.212 | 75.25 | 8 | 0.655 | 193.18 | 1756 |
| After 2 | 12.658 | 78.47 | 8 | 0.632 | 194.58 | 1729 |
| After 3 | 12.944 | 78.54 | 9 | 0.695 | 200.71 | 1973 |

Medians across all runs give 0.538 to 0.655 FPS (+21.7%), 263.76 to 194.58 ms per display (-26.2%) and 1.983 to 1.756 seconds for the longest frame (-11.4%). Updates per second rose from 10.46 to 10.74 (+2.7%). Mean thinker time per update went from 79.26 to 78.47 ms (-1.0%), within run variation. The small number of completed frames makes FPS sensitive to timing boundaries. The fight remains below one FPS and well below 35 simulation updates per second. These results do not establish a general game speedup or isolate the contribution of each individual change.

## Multiplayer

Two live loopback runs per build used the 26-file configuration. In bursts of at least 1,000 ACS string collections per update, total measured collection time divided by collection count fell from 8.76 to 7.10 microseconds (-18.9%, 26,882 versus 25,400 collections). The time per kill dispatch in those bursts, including scripts, fell from 59.33 to 52.30 microseconds (-11.8%, 13,461 versus 12,804 calls). The busiest update in each run had 4,603 and 4,392 kill events before, 3,401 and 2,988 after. The differing event counts prevent a direct comparison of whole-update times. All four servers reached the existing 65,535 network ID limit. These runs cannot measure sustained live multiplayer FPS.

A separate 28-file recorded client demo replayed tics 111 through 124 with 3,964,898 thinker calls per run. Per-run mean thinker times were 137.55, 132.37 and 134.61 ms before, 129.90, 131.48 and 135.65 ms after. The 2.3% median reduction overlaps run variation. The recording ends with the original server disconnect.

## Checks

* Offline positions, health, random sequences and thinker counts agreed. One unmodified baseline run briefly differed in two sampled monster hashes. With drawing forced to the same ticks, all 277,821 monster records matched byte for byte across the two builds.
* Separate validation runs compared over 8.65 million projectile steps to ordinary movement, 732,000 clear sight rectangles to block lists, 6.79 million fades and 2.58 million scale/fade transitions to ordinary states, and over 15,600 ACS cache checks to fresh scans. Replay validation caught a client-authority guard that needed to include client demos. The corrected replay completed the recorded sequence.
* The regression fixtures cover imported ACS variables and arrays, delayed tags, overflow, map reloads, kill dispatch order, blocked and clear movement, sight rectangles and sprite geometry. Run `tools/test-acs-string-roots.py`, `tools/test-open-missile.py`, `tools/test-position-candidates.py`, `tools/test-local-effects.py` and `tools/test-empty-block-relink.py` with Python and `--asan` in a clang-cl x64 shell. Run `tools/test-sight-lines.py` and `tools/test-visual-updates.py` with Python. `tools/make-event-dispatch-test.py` generates the C++ dispatch fixture.
* Both installed x64 executables report `3.3-alpha-r260925-2352` and upstream revision `0bf8926534b3`. Loopback joins on Doom II MAP01 worked with a stock client and new server, then with the roles reversed. Software and OpenGL exchanged saves with the previous build and resumed four delayed scripts. The Vulkan profiling executable wrote an actor profile.
* These checks cannot establish equivalence for all maps and mods. Local game assets, recordings, instrumented binaries and per-run logs are excluded from the repository.
