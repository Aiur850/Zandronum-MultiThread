# Shared engine query optimization results — 2026-10-04

## Outcome

All three candidates were implemented and measured. **The tagged-sector teleport
search is retained.** The ACS name cache and gameplay BSP point cache were removed,
including their declarations, invalidation code, comments and source test cases.
Existing network/render workers, sound optimizations, Vulkan support, actor order
and January compatibility settings remain intact.

This change reduces serial work. It introduces no worker threads or protocol changes.
It can benefit either client or server when executing the affected teleport search;
it does not establish an overall FPS gain on NUTS or SF227.

## Retained: one pass for tagged teleport destinations

`SelectTeleDest(0, tag)` previously restarted the complete thinker scan for each
matching sector until it found a destination. It now scans once, preserving the
lowest sector index and the first destination in that sector. An immediate return
when the first tagged sector is encountered preserves the common fast case.
Destinations with a null sector are skipped safely. The TID-based selection,
random-number consumption, fallback destinations and compatibility branch are
byte-for-byte unchanged.

`P_InitTagLists` builds sector chains in ascending index order; the source audit
found no other writers to `firsttag`/`nexttag`. The existing thinker iterator still
controls actor, subclass, stat-list and fresh-thinker order. No persistent actor
index, borrowed pointer cache, or modification to a gameplay mod is involved.

### In-game controlled workload

A generated UDMF fixture has 50 sectors sharing a tag, 10,000 MapSpots, and a
teleport destination only in the last tagged sector. An ENTER script executes
eight no-fog teleport searches each tick. Three interleaved baseline/candidate
pairs measured 140 ticks each after warmup, using the normal release executable:

| Pair | Baseline mean thinker time | Selected mean thinker time |
| --- | ---: | ---: |
| 1 | 28.495 ms | 1.462 ms |
| 2 | 28.248 ms | 1.549 ms |
| 3 | 28.568 ms | 1.498 ms |

The median of run means fell **28.495 → 1.498 ms**, approximately **94.7% less
thinker time (19× throughput for this workload)**. This is a deliberately targeted
stress case, not an estimate for the whole application or ordinary maps.

The extracted-source fixture independently confirms actor visits fall from 500,000
to 10,000 per query in the 50-sector case. Its optimized standalone timings are
about 50× faster for that query. One-sector searches do the same number of visits.
The standalone actor container is mocked; the in-game measurement above supplies
the actual-engine evidence.

## Rejected candidates

Each pair used the same workload and settings, with alternating executable order.
Numbers below are averages of run mean thinker times; positive percentages mean
less time. These small changes do not establish a useful overall improvement.

| Candidate | NUTS | SF227 | Decision |
| --- | ---: | ---: | --- |
| Compiled ACS string-to-name cache | 1.28% slower, 3 pairs | 1.05% faster, 3 pairs | Removed |
| Exact-coordinate gameplay BSP cache | 0.71% slower, 2 pairs | 0.51% faster, 2 pairs; inconsistent pair results | Removed |

The ACS experiment cached only positive names from immutable compiled strings,
bypassed dynamic string IDs, and did not cache failed lookups. It passed 1,609
isolated ASan/UBSan checks but did not justify its complexity. Mutable texture
results were not cached.

The BSP experiment cached only the subsector pointer and cleared on level teardown.
It passed 100,150 isolated checks, including exact hits, live sector properties and
same-address map replacement, but did not show a useful repeatable gain. Its entire
production change is absent from the final diff.

The initial teleport SF227 pilot also did not establish a general improvement:
run means were 20.897/20.421/20.238 ms before and 20.137/22.591/20.259 ms after.
The controlled teleport workload is the retention evidence, not this noisy pilot.

## Behavior and compatibility checks

- 52,000 randomized extracted-source teleport comparisons passed, including
  negative/no-match tags, differing sector/actor priorities, reordered actors,
  changed destination membership and null-sector actors.
- The null-sector regression produced an UndefinedBehaviorSanitizer failure in the
  first candidate, then passed with the final guard. Final checks used Clang 23,
  C++26 mode, AddressSanitizer and UndefinedBehaviorSanitizer with assertions on.
- All 350 sampled monster-state and RNG checkpoints matched the original build on
  both NUTS and SF227. This checks the recorded fields and seeds, not every possible
  mod interaction. NUTS activated 10,606 monsters; SF227 activated 10,607, with 718
  actors lacking a SeeState and therefore not artificially activated.
- January client → new server and software/OpenGL/Vulkan new client → January
  server all authenticated and received a snapshot. All tests used 1920×1080.
- Network regression: 1,000 serial/worker packets matched in bytes and order,
  including worker reconfiguration and orderly shutdown.
- Personal INI remains byte-identical to the saved baseline. Tests use copies,
  with sound/music processing enabled and Windows output muted per test process.

The initial interoperability harness timed out after a successful snapshot because
the installed January x64 executable lacked `fmodex64.dll`, leaving no audio session
to mute. The passing rerun used an isolated copy of that executable and its assets
with the available x64 FMOD dependency; the installed January directory was not
changed. This was a test-environment issue, not a protocol failure.

## Renderer smoke comparisons and existing benchmark limitation

All six uncapped 1920x1080 Doom II MAP01 runs without screenshot capture exited
normally. One five-second pair per renderer measured software 720.380 to 718.228,
OpenGL 1657.166 to 1626.976, and Vulkan 2437.250 to 2427.905 FPS. These short smoke
comparisons do not establish a performance change, and MAP01 does not exercise
the targeted repeated tagged-sector search.

The original screenshot-enabled software benchmark failed on **both baseline and
selected builds**, after recording and capturing its frame, with `Framebuffer must
have exactly 1 lock to be updated`. Stack sampling found `ShowErrorPane` waiting
for input. Source inspection found `R_EndRenderMeasure` calls `M_ScreenShot` before
the software frame has finished. This existing benchmark capture issue is not
fixed in this narrowly scoped change. The successful reruns remove only
`-renderbench-capture` from otherwise matching recorded arguments; they still
require normal exit, muted enabled audio, monster activation and both timing
records. The original failed runs remain in the local evidence, not counted as
passing comparisons. No general screenshot failure outside that benchmark path
was established.

## Reproduction and evidence

Baseline source: `663e646021c55ea868a5915337b4b5742c6bcd77`.
Windows x64 release builds use the existing Clang 23 C++26 build configuration.
The compatibility string remains `3.3-alpha-r260112-1855`.

- `python tools/test-shared-engine-queries.py` extracts baseline/current teleport
  code into `build/tests/shared-teleport-test.cpp`. Compile with assertions enabled,
  e.g. Clang `-std=c++2c -O1 -g -fsanitize=address,undefined` in the VS x64 environment.
  Put Clang's Windows sanitizer runtime directory on PATH to run it.
- `python tools/make-teleport-search-fixture.py` writes the controlled WAD and
  argument template under `build/tests` using the local trusted NUTS template.
- Feed that template to `tools/benchmark-engine-ticks.py`, with the baseline and
  selected executables, copied INI, mute helper, `--runs 3 --tics 140`.
- Regular map comparisons use `build/engine-stacks-{nuts,sf227}/0-2/args.json`,
  `--tics 350`; `--verify` enables the separate state/RNG comparisons.

Raw run evidence, source/config hashes and decisions are in
[the benchmark data](benchmarks/shared-engine-query-performance-2026-10-04.json).
Local logs and exact argv/config copies reside under `build/shared-*`, including
`shared-teleport-fixture`, `shared-final-checks`, `shared-compatibility.log`,
`shared-network.log` and `shared-selected-query-checks.log`. Renderer FPS smoke
comparisons are separate from the targeted performance claim.

## GitNexus and source review

GitNexus query/context/impact/PDG navigation informed the work. Shared-header
experiments had CRITICAL impact and their consumers were rebuilt; those header
changes were subsequently removed. The retained `SelectTeleDest` impact is LOW,
with `EV_Teleport` as the direct caller. Prototype/definition separation caused
some cache-helper and BSP queries to report UNKNOWN; source searches confirmed
callers instead of treating zero graph edges as proof of safety. The analyzer's
flow enumeration is bounded, so absence from its 187 reported flows is not proof
of absence from the program. Current source, compiler diagnostics, the compilation
database and runtime comparisons govern the conclusions above.
