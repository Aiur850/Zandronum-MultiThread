# ACS event dispatch investigation — 2026-10-03

## Retained change

Each ACS module builds an ordered list of event-script indices after its script
directory has finished sorting and remapping names. Event dispatch visits that
list instead of scanning every script. Other script types retain the original
scan. The callback body, live client/server flag checks, module order, duplicate
handling, and synchronous execution remain unchanged. The list is module-owned,
immutable during dispatch, and rebuilt on module load; savegame serialization
still writes the same module variables and arrays.

No mod files, actor order, network commands or worker settings changed. This is
a serialized engine optimization, not additional multithreading. Compatibility
remains `3.3-alpha-r260112-1855`.

## Measurements

Baseline `f1961e8` already includes the CVAR lookup optimization. Same Windows x64
release C++26 build, clang-cl 23.1.2, Ryzen 9 7950X. Three interleaved pairs using
Oku MAP01, unchanged BYOC and Multi Runes, copies of the user's INI, 1920×1080
OpenGL, RNG seed 12345, 700 ticks, all 23,216 living monsters activated.
Profiling was disabled; no compiler or indexer ran during the measurements.

| Median of three runs | Baseline | Candidate |
| --- | ---: | ---: |
| Mean thinker time | 22.269 ms | 22.337 ms |
| 95th percentile | 48.954 ms | 49.312 ms |
| Largest tick | 571.680 ms | 525.581 ms |

The largest tick improved by 46.099 ms (8.1%). Baseline maxima were
570.602–572.303 ms; candidate maxima were 521.903–528.657 ms. Mean and p95 results
do not demonstrate an improvement (their medians were 0.3% and 0.7% higher).
Retained for the repeatable reduction in the mass-event spike, not as a claim of
faster ordinary actor ticking or higher overall FPS. This controlled workload
does not replay the user's multiplayer session.

Run summaries: [measurement data](benchmarks/acs-event-dispatch-results.json).
Reproduce with `tools/benchmark-cvar-lookup.py`, passing the pre-change binary
as `--baseline` and the new binary as `--candidate`; see its `--help`.

## Validation and limits

- All six runs had identical sequences of 700 selected monster-state/RNG hashes.
  These hashes do not cover every part of game state.
- Extracted production old/new dispatch bodies passed 76,800 differential cases
  in native clang-cl C++26 and Linux g++ C++23 with ASan/UBSan: empty tables,
  duplicate numbers, handler order, non-event types, live compatibility flags,
  server forwarding, immediate/deferred execution, and nested events.
  Surrounding engine services are stubbed in this harness.
- Official January 3.3 client connected to the candidate server with packet
  workers both off and on; all 23,241 monsters activated in that workload.
- Source inspection confirms script types are assigned during directory loading,
  and name remapping/resorting completes before the index is built. No cached
  client-side decisions are introduced.

Generate the native test with `python tools/make-event-dispatch-test.py`, then
compile `build/event-dispatch-test.cpp` using `/O2 /EHsc /std:c++latest` with
assertions enabled. The baseline body is extracted from Git commit `f1961e8`.

GitNexus class impact was CRITICAL: 48 direct dependents, 51 total, two modules,
no indexed execution processes. Constructor and dispatch method impacts were
UNKNOWN; source review confirmed `StaticLoadModule` and
`StaticStartTypedScripts` callers omitted by those method walks. The graph was
used for navigation, not to establish C++ behavior or safety.

## Other candidates

Replacing `ACS_IsEventScript(script)` with the currently executing script's
metadata is not equivalent in general: the existing lookup searches modules
by script number, and overlapping numbers/names can resolve differently.
That shortcut was not implemented.

The remaining broad actor state/carry hotspots and `LashZapSpinner` operations
mutate shared world state. This investigation does not establish another safe
worker opportunity or a specific removable operation. A new multiplayer profile
after the CVAR and event-index changes should guide the next investigation;
there is no evidence that the engine is fully optimized.
