# Engine hot-path performance — 2026-10-04

## Scope and retained changes

All four requested areas were investigated against `2902016`, using fresh detailed
profiles, normal-build stack sampling, GitNexus navigation and source inspection.
The useful changes in this pass are:

- **ACS script startup:** store up to 20 local variables inside `DLevelScript`,
  with the original heap allocation for larger scripts. Share the default
  `SmallFont` string using existing `FString` copy-on-write behavior. Short event
  scripts avoid two allocations; bytecode execution and callback order stay the
  same. This reduces work inside actor actions that dispatch ACS callbacks.
- **Vulkan scene preparation:** remember each texture's sampler with the complete
  five-field key, and the last pipeline with the complete 31-field key. State
  changes still fall back to the original caches. Retain resources once per
  unique frame descriptor, instead of repeating shared ownership updates for
  every draw batch. Draw order, transitions, binding validation and frame fences
  stay in place.

The direct actor-duration experiment (checking state flags before the skill
queries) passed its differential check but did not improve game timings. The
collision experiment (128 instead of 32 visited-actor hash buckets) also did not
improve timings. Both production experiments and the new actor-duration fixture
were removed. The benchmark evidence is preserved below.

Inventory lookup did not emerge as a significant exclusive hotspot. No persistent
inventory cache was added: callbacks can mutate ownership and destroy actors.
Gameplay BSP point queries remain a possible future investigation, but a reusable
cache would need explicit map-lifetime invalidation and evidence of sufficient
reuse. The existing reuse of the checked movement sector remains in place.

The ACS change is shared by software, OpenGL, Vulkan and dedicated-server
execution. The Vulkan changes only affect Vulkan. Software/OpenGL FPS and
dedicated-server speedup percentages were not measured in this pass.

No new workers were added. Actor/world/RNG execution remains serialized; existing
network compression/transmission workers are preserved. No mods, wire formats or
runtime compatibility string (`3.3-alpha-r260112-1855`) were changed. Vulkan remains
optional, and OpenGL remains the default.

## Measurements

Median of three per-run means; ranges are in parentheses:

| Fixed-tick thinker workload | Before, ms | After, ms | Reduction |
| --- | ---: | ---: | ---: |
| NUTS + BYOC/runes | 34.015 (33.652-34.231) | 29.515 (29.260-29.561) | 13.2% |
| SF227 mod stack | 20.387 (20.199-20.454) | 20.162 (20.155-20.183) | 1.1%; no demonstrated gain |

NUTS p95 thinker time fell from a median 72.183 ms to 53.817 ms (25.4%).
The earlier ACS-only pilot also reduced NUTS thinker time by about 12%, while
showing no clear SF227 gain. Rendering-only changes do not explain that result.

| Full-frame Vulkan workload | Before FPS | After FPS | Observed median change |
| --- | ---: | ---: | ---: |
| Active NUTS corner fight | 0.797 (0.783-0.830) | 1.085 (1.065-1.146) | +36.1% |
| Active SF227 | 21.700 (21.443-22.724) | 23.321 (22.352-24.987) | +7.5% |
| Stock Doom II MAP01 | 2351.863 (2347.895-2362.074) | 2504.179 (2473.945-2518.145) | +6.5% |
| NUTS engine freeze reference | 34.740 (33.787-34.789) | 37.096 (34.997-37.505) | +6.8% |

The active NUTS runs contain only 8-12 frames each. The percentage looks large
because the starting FPS is very low; the practical improvement is about 0.29 FPS.
SF227 ranges overlap and its individual pair gains vary, so its 7.5% median is
preliminary rather than a precise expectation. MAP01 and the rendering-heavy
reference support retaining the Vulkan changes. No additive or cumulative
percentage across these metrics is claimed.

These are workload-specific results, not an application-wide speedup. The active
NUTS fight remains extremely slow. Its short FPS runs contain very few frames and
are live fights rather than identical frame replays, so small percentages are not
precise. Freeze mode is a rendering-heavy reference, **not simulation-free**:
actors exempt from time freeze and inventory effects can still execute.

[Raw runs, activation evidence, verification digests, binary/config hashes and
rejected experiments](benchmarks/engine-hot-path-performance-2026-10-04.json).

### Method

Ryzen 9 7950X / RTX 4090; Clang 23.1.2 Windows x64 Release, C++26 mode, `/O2`,
`/fp:precise`. Three interleaved baseline/candidate pairs per final workload.
Each child uses an isolated copy of the user's INI at 1920x1080. Audio executes
normally; a Windows audio-session helper mutes only the child process output.
The user's INI remains byte-identical to the pre-test copy.

Simulation measurements cover 350 fixed game ticks with a 35-FPS cap. Hash
verification is a separate run; profiling and verification are disabled for
performance runs. FPS runs use Vulkan, uncapped output, VSync off, and no profiling
or validation. No compiler, indexer, profiler or other game runs concurrently.
NUTS uses the same corner-flight fixture, God/Fly and gunfire setup as the earlier
investigation. All 10,606 eligible monsters activate. SF227 activates 10,607;
718 actors without a SeeState are reported separately rather than silently counted
as activated. Map01 uses stock Doom II as a lighter control.

Detailed profiler results motivated the investigation but are not performance
measurements: frequent short ACS events incur substantial instrumentation cost.
Normal-build stack samples also include waits and preemption, so they are
navigation evidence rather than precise exclusive CPU percentages.

A separate three-pair Vulkan-only comparison held the ACS and actor-duration
code identical on both sides. Its freeze-reference median rose from 34.965 to
36.917 FPS (5.6%); individual gains varied from 1.6% to 12.0%. The no-benefit actor
duration change was present on both sides of that pilot and is absent from the
final build. These pilot results support the Vulkan group as a whole; they do not
assign a separate percentage to each cache/bookkeeping change.

## Correctness and compatibility

- Baseline and selected builds matched every recorded monster-state hash and
  selected-RNG checksum in 350-tick NUTS and SF227 runs. These are targeted traces,
  not proof for every possible mod or arbitrary full playthrough.
- 63 extracted ACS storage cases passed natively in C++26 mode and under Linux
  AddressSanitizer/UndefinedBehaviorSanitizer. Counts span 0-4096, including the
  inline/heap boundary, initialization/arguments, independent nested instances,
  serialization and restore.
- Actual in-game saves loaded in both directions between baseline and selected
  builds. Delayed scripts retained their values with 1, 20, 21 and 96 locals.
- Fourteen Vulkan check invocations passed: device/draw/batch/presentation/scene
  tests on NVIDIA and AMD, draw-list checks, 212 effect variants, and legacy-adapter
  pixel tests with 1x/4x MSAA. Validation/synchronization checks reported no errors.
  Scene coverage includes exact pixels, descriptor reuse, retired-frame reset and
  resources whose external references are released before submission.
- An official January client joined the new server; new software/OpenGL/Vulkan
  clients joined a January server, authenticated and received snapshots at 1080p.
  The software validation also checked its threaded raster output.
- Private NUTS/BYOC/runes spectator and player joins completed, rendered, captured
  frames and exited normally using the selected Vulkan build.
- Network-worker reconfiguration test: all 1,000 datagrams were byte-identical and
  in the same order as serial transmission; orderly shutdown passed.

Build/test logs are under `build/engine-final-*.log`. The ACS sanitizer result is
supplemental: its mocked fixture does not substitute for the actual game save
checks or the native Windows builds.

Small scripts embed 80 bytes of storage. Large scripts retain heap storage and
also carry the inline capacity; this is a space/time tradeoff, not a measured
memory reduction. Existing marking/locking of local ACS strings still uses the
same `localvars` pointer and count. Serialized local counts and values are
unchanged; invalid negative counts follow the previous allocation path.

Vulkan sampler keys include both filters, both wrap modes and anisotropy bits.
The pipeline fast path compares every existing key field. Each descriptor layout
belongs to a noncopyable ScenePipeline; retaining the first matching binding
keeps its pipeline, image views and samplers alive until frame retirement. Cache
reset remains behind the existing completed-frame fence. No worker reads mutable
actors or issues Vulkan owner-thread operations.

## Reproduction and evidence

Generate the ACS checks with `python tools/make-acs-local-storage-test.py` and
`python tools/make-acs-local-storage-fixture.py`. The first emits a standalone C++
fixture extracted from baseline/current allocation, initialization, destruction
and serialization code. Compile it with assertions enabled; the surrounding
archive/object framework is mocked, so it complements the actual in-game save
checks rather than replacing them.

`tools/benchmark-engine-ticks.py` accepts recorded trusted singleplayer arguments,
`--baseline`, `--candidate`, `--ini`, `--command-template`, `--mute-helper`,
`--output`, `--runs`, `--tics` and optional `--verify`. Each run saves its exact
arguments, copied config and stdout. `tools/benchmark-vulkan-gameplay.py` supplies
the FPS runs. Local evidence resides under:

- `build/engine-final-{verify,ticks}-{nuts,sf227}/`
- `build/engine-final-fps-{case}-{pair}-{baseline,selected}/`
- `build/engine-final-acs-save-check/`
- `build/engine-final-join-{spectator,player}/`
- `build/engine-profile-{nuts,sf227}/` and `build/engine-stacks-{nuts,sf227}/`

The measured selected binary is saved as `build/cpp26/zandronum-engine-selected.exe`.
Final normal/profile binaries are rebuilt after the implementation commit so their
version metadata identifies the committed source.

## Graph and source review

The GitNexus MCP transport was closed; queries, contexts, impact and change
analysis used the installed 1.6.12 CLI/direct backend. The graph rated the script
class/header change CRITICAL (47 direct file consumers), the collision header
experiment CRITICAL (115), and GetTics CRITICAL through SetState. These risks were
reported before edits. All class consumers were rebuilt; unsuccessful experiments
were restored. File-level UNKNOWN results and unresolved C++ virtual calls were
checked against source, including archive dispatch and the Vulkan frame lifecycle.

The index has global flow-enumeration caps and imperfect C++ receiver resolution;
no absent edge was treated as proof of safety. Statement-PDG results did not
reliably identify these macro-heavy engine paths. Compiler diagnostics, source
review, deterministic traces and runtime checks provide the relevant semantic
evidence. The plan is unchanged; deviations are limited to the measured narrow
callees and rejection of changes without benefit.
