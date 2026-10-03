# NUTS client rendering and collision optimization

## Capture and diagnosis

User capture: `build/cpp26/profiles/20261003T153026Z-23956-1-my-session.jsonl`, build `f9236a2`, October 3, 2026. It records an 89.19-second **server** session with NUTS, BYOC 3.0 beta test 6a and Multi Runes 2.5.6. It contains no client render timings. Most five-second intervals still completed about 175 game ticks. Thinkers consumed 29.72 s of the 29.83 s measured game-tick time; maximum tick was 277.10 ms. That capture establishes simulation hitches but cannot explain sustained client FPS below 1.

Automated private server/client captures reproduced slow client rendering at the user's 1920x1080 OpenGL settings. Each controlled run authenticated the client, activated all 10,617 monsters (`missing=0`), preserved the INI's VSync and lighting settings, and saved a final client profile on normal exit. The test uses a temporary INI, windowed mode, no sound/autoload, and a stationary invulnerable target. It does not reproduce the exact user camera, weapon or sub-1-FPS episode. An isolated sprite-lighting-off diagnostic reduced mean render time to 10.85 ms, identifying sprite lighting as a major cost. This setting change is **not** in the delivered configuration.

## Retained implementation

1. **Ordered sprite-light spatial lookup.** For subsectors containing more than 64 light nodes, build a conservative XY cell lookup once per synchronous rendered view. Merge cell candidates and oversized/invalid-radius fallback lights in original list order. Evaluate the same distance, color, self/side, subtractive and desaturation code. Small light lists and calls outside a view scope use direct traversal. Cache pointers are cleared between main views, camera textures and save pictures. Ported from the earlier September implementation after confirming this tree's original function matched its baseline exactly. No lighting worker, altered light count, reduced effects or presentation change.
2. **Avoid empty collision allocations.** Three `FBlockThingsIterator` constructors now default-construct the overflow TArray instead of calling its allocating zero-capacity constructor. Inline storage, overflow growth, encounter order and gameplay callbacks remain unchanged.

Existing packet/compression and renderer workers remain. Actor simulation remains serialized. Mod files, saved user INI, network fields and January compatibility string are unchanged.

## Measurements

Client/server run order: baseline 1, lighting-off diagnostic, candidate 1, candidate 2, baseline 2. Both candidate runs kept full sprite lighting enabled. The private server always used the saved `f9236a2` executable, isolating client changes from server performance changes.

| Run | Mean render_view | Rendered views / captured second | Max render_view |
| --- | ---: | ---: | ---: |
| Baseline 1 | 107.38 ms | 6.81 | 254.85 ms |
| Candidate 1 | 14.88 ms | 23.34 | 67.29 ms |
| Candidate 2 | 13.86 ms | 27.76 | 57.36 ms |
| Baseline 2 | 116.40 ms | 5.66 | 401.05 ms |

Mean render cost fell about **86-88%** in these comparisons. Observed rendering increased from roughly **6-7 to 23-28 views/second**. This is a repeatable large improvement in the tested scene, not a universal FPS multiplier, minimum-FPS claim or promise of 60 FPS. Capture-wide rates include connection/startup. Server combat, packet timing, knockback and camera trajectories vary; these are not deterministic rendered-frame replays. Scoped timings include CPU/driver work and do not measure GPU execution directly. The initial logging failure and port-conflict trial are excluded.

Three interleaved 700-tic NUTS/BYOC/Multi Runes single-player pairs measured the collision-only candidate before adding the lighting lookup. Mean thinker timings were baseline `[31.777, 31.615, 31.832]` ms and candidate `[31.426, 30.808, 30.926]` ms. Median reduction: **31.777 -> 30.926 ms (2.68%)**. All six runs activated 10,617 monsters and had identical 700-tic selected monster-state/RNG traces. This is a small thinker improvement, not a separate whole-game FPS percentage; it must not be added to the rendering percentage.

## Correctness and checks

- 360,000 extracted original/current sprite-light comparisons are bitwise identical in RGB and return value, with both light lists, threshold boundaries, dormant/self/line-side filtering, subtractive lights, desaturation, wrapped coordinates, moved/resized lights between views, and zero/negative/large/infinite/NaN radii.
- Additional nested-scope and out-of-scope queries match the original and confirm cache clearing/reactivation.
- Windows clang-cl 23.1.2 C++26 `/O2 /fp:precise` tests pass. Linux ASan/UBSan pass with `-fwrapv` for the original engine's signed fixed-point subtraction. This flag is a sanitizer-fixture accommodation, not a new production compiler option.
- Extracted collision iterators use the real TArray. The candidate performs no empty heap allocation; baseline performs one. Traversal matches for empty/small/overflow lists, duplicates, bounds, center-only checks and nested iterators; native and ASan/UBSan tests pass.
- Source confirms pure radius reads and synchronous view boundaries. No new concurrent mutation or OpenGL worker is introduced. Fixture coverage is not exhaustive mod/portal visual equivalence.

- The January 3.3 client joined and completed NUTS activation with packet workers off/on. The 1,000-packet reconfiguration test preserved bytes/order and clean shutdown. Server profile stop/restart and normal software/OpenGL client exits passed. These are correctness checks, not extra timing comparisons.

Raw summaries, capture paths/hashes and state-trace hashes: [nuts-client-performance.json](benchmarks/nuts-client-performance.json).

## Reproduction

`python tools/make-sprite-light-test.py` generates `build/sprite-light-test.cpp`; compile in an x64 Visual Studio environment using `clang-cl /O2 /fp:precise /EHsc /std:c++latest /Isrc build/sprite-light-test.cpp`, then run it with assertions enabled.

`python tools/make-collision-allocation-test.py` generates `build/tests/collision_allocation_test.cpp`; compile with the same compiler/options and `/Isrc`. Both tests pin the original code to `f9236a2`.

`tools/profile-nuts-client.py` runs the controlled client capture and preserves the resulting logs/profiles under a new `build/nuts-client-capture-*` directory. It requires the local IWAD/WAD paths and a saved `build/cpp26/zandronum-nuts-baseline.exe` from `f9236a2`. Set `NUTS_CLIENT_EXE` to the candidate executable; leave it unset for baseline. `NUTS_NO_SPRITE_LIGHTS=1` is the diagnostic-only override. The server binds private port 16676 and does not announce itself. Run serially with no other benchmark or hosted game on that port. Only processes launched by the harness are closed. Client captures are normally finalized; the private server is terminated after the client exits.

## GitNexus and plan execution

Plan: [NUTS sprite-light lookup](plans/2026-10-03-gitnexus-plan-nuts-sprite-light-lookup.md). Typed receipts and CLI status verified the selected repo and runner (1.6.12/schema 4), despite the MCP's unrelated stale-default-repo prose. Named GL impacts were UNKNOWN/unresolved; source references confirmed sprite/decal callers and main/save/camera view callers. PDG `out` flow identifies initialization, ordered sums and desaturation. Collision iterator impact was CRITICAL; edits are confined to its overflow-array constructors.

The atomic plan writer failed on WSL rename semantics. Per prior user authorization, the plan was saved by exclusive Windows creation, byte-verified and read through the descriptor-backed helper. Its failed writer left a temporary identical plan file, explaining the global dirty digest drift; cited source manifests matched. That scratch file was verified and removed. The plan-only commit changed no implementation evidence.
