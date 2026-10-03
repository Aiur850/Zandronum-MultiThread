# Engine CVAR lookup optimization — 2026-10-03

The October 3 server capture identified frequent ACS event handlers reading the
same console variables during combat. Source inspection found that `FindCVar`
walked the complete console-variable list for every such read.

## Retained change

`src/c_cvars.cpp` now has a bounded, allocation-free cache of 256 variable pointers
per thread. ASCII case folding and a mixed hash select a slot; the existing
`stricmp` comparison confirms every hit. Misses use the original list traversal.
Queries requesting a predecessor always use that traversal. Missing variables
are not cached. Values and flags are read from the live variable, preserving ACS
userinfo routing, ignored-variable checks, conversions, and permission checks.

Registration and destruction advance a registry revision. Each thread discards
its entries before using pointers from an older revision. The cache has trivial
static/TLS lifetime and no heap allocation. Registry mutation still requires the
existing serialized access; this does not make concurrent registration/deletion
safe. Simultaneous readers do not write a shared cache.

No mod content, ACS event ordering, actor ordering, network messages, or renderer
algorithms changed. Existing network/render workers remain enabled as before.
Compatibility remains `3.3-alpha-r260112-1855`.

## Measurements

Baseline: `a3fb210`. Windows x64 release, clang-cl 23.1.2, C++26 mode, Ryzen 9 7950X.
Three interleaved baseline/candidate pairs, 700 ticks each, Oku MAP01 with unchanged
BYOC and Multi Runes, copies of the user's INI, 1920×1080 OpenGL, RNG seed 12345.
All 23,216 living monsters activated together. No compilation or indexing ran
during these measured pairs. Profiling disabled for the primary comparison.

| Median across three runs | Baseline | Candidate |
| --- | ---: | ---: |
| Mean thinker time | 24.318 ms | 22.366 ms |
| 95th percentile | 49.247 ms | 49.234 ms |
| Largest tick | 1,860.720 ms | 571.361 ms |

Mean thinker time fell 8.0%; the largest tick fell 69.3%. Most of the benefit in
this workload is the initial mass-spawn/event burst. The nearly unchanged p95
does not establish faster ordinary monster movement or a general 8% FPS gain.
This controlled workload is not a replay of the user's multiplayer recording.

A separate profiled pair recorded 31,230 executions/resumptions of each of four
BYOC connection-event handlers in both builds. Their mean inclusive execution
times fell from 11.3–12.3 microseconds to 0.56–0.61 microseconds. Scripts remained
unchanged. Nested script costs overlap and cannot be added to actor costs.

The isolated lookup benchmark uses the extracted production lookup/lifecycle
bodies, 2,048 additional registry entries, and four repeated names. Results and
the complete game-run summaries are in [the measurement data](benchmarks/cvar-lookup-results.json).
Its lookup-only acceleration is not an application-wide speedup.

## Validation

- All six runs matched the full sequence of 700 recorded monster-state/RNG
  hashes. These hashes cover selected monster fields, not every piece of state.
- Native clang-cl C++26 differential tests cover null/missing/long names, case
  variants, cache collisions, predecessor results, live values, deletion and
  recreation, static construction/destruction, and four concurrent readers.
- Linux g++ C++23 ASan/UBSan passed the same portable extracted-code checks,
  including synchronized mutation between phases with persistent reader threads.
- Official January 3.3 client connected to the new server with packet workers
  both off and on; all 23,241 monsters in that compatibility workload activated.
- 1,000 packets matched in bytes and order with the packet worker off/on,
  including compression reconfiguration and orderly shutdown.
- Server profiling start/stop/restart and software/OpenGL normal shutdown passed.
- User INI, supplied capture, and input WAD/PK3 hashes remained unchanged.

An additional startup-console mutation harness did not establish the intended
command order, so it is not counted as a passing lifecycle test. Lifecycle
coverage above comes from the production bodies extracted into the native and
sanitizer harnesses, plus normal engine startup/shutdown.

## Investigation boundaries

`LashZapSpinner` changes actor states, applies damage, updates angles and gives
inventory. Event dispatch invokes mod callbacks that can affect shared world
state. Moving those operations to workers or skipping handlers would require
additional ordering and semantic proof. This change accelerates their existing
CVAR reads without changing callback execution.

`StartTypedScripts` also scans script tables, and `ACS_IsEventScript` searches for
script metadata. They remain candidates for subsequent measurement; this capture
does not isolate their exclusive costs. Actor carry and state/action phases are
also broad sampled regions, not evidence that any particular call can be removed.

GitNexus impact marked `FindCVar` HIGH (six indexed direct callers, four modules;
no indexed processes), and constructor/destructor impacts UNKNOWN. Source review
confirmed additional ACS/menu/network callers, typed constructors, destruction,
and console cleanup. The graph's empty edges were not treated as proof of safety.

## Reproduce

Generate `build/cvar-lookup-test.cpp` with `python tools/make-cvar-lookup-test.py`;
compile with clang-cl `/O2 /EHsc /std:c++latest` and assertions enabled, then run.
The harness stubs the surrounding console/value interfaces, so it complements
the engine runs rather than replacing them.

Use `tools/benchmark-cvar-lookup.py --baseline <old-exe> --candidate <new-exe>
--ini <ini> --iwad <doom2.wad> --wads <oku.wad> <byoc.pk3> <runes.pk3>` for the
three interleaved pairs. Each run copies binaries, runtime assets and the INI
into its own temporary directory. Add `--profile --runs 1 --tics 350` for the
separate script measurements. Both executable directories need their DLLs and
`zandronum.pk3`.
