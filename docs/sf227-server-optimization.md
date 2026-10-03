# SF227 server investigation (2026-10-03)

## Workload and limits

Input capture: `20261003T171551Z-29844-1-server-session.jsonl`, baseline
commit `16ecf45`. Private Windows x64 server and local client, full recorded WAD
order, copied user INIs, no mod edits, no public advertising. Server benchmark
activates all living monsters that have a SeeState and grants its player God mode.
About 10,738 were activated; about 738 other living objects had no SeeState.
This deliberately stresses the map and is **not an exact replay of firing a gun**.
The supporting client is capped at 35 FPS at 640x480 to reduce rendering contention;
these are server thinker measurements, not 1920x1080 client FPS measurements.

The initial 2,100-tick stress run averaged 34.493 ms of thinker work, p95 68.815 ms.
A separate 20-second stack capture collected 1,275 wall-time samples on the actual
simulation thread. It includes brief suspension/sampler overhead and is not a CPU
utilization measurement. Player search and its random generator dominated;
state-owner lookup, collision, teleport destination iteration, ACS texture lookup,
and synchronous console messages also appeared. This justified two bounded edits.

## Changes and correctness

1. `P_LookForPlayers`: replace repeated 64-entry completion scans with a count of
   slots not yet visited. Decrement only after the duplicate-visit guard. Preserve
   every random draw, visit order, LastLookPlayerNumber update, visibility check,
   invisibility test, target assignment, and fallback. A native C++26 replay model
   compared 670,000 cases (every single eligible slot, no eligible slots, all slots,
   and random subsets) with identical visit order, draw counts, and results.
   Isolated bookkeeping timing: 151.737 ms reference, 97.859 ms counter. This model
   does not execute all of the engine's visibility/action code.
2. `SERVERCOMMANDS_SetThingFrame`: use the existing ancestor-chain state-owner
   search first, then the unchanged registry-wide search on a miss. Each class's
   owned state array is separately allocated; inherited states resolve to the
   owning ancestor. No persistent cache or invalidation mechanism is added.
   A diagnostic binary compared both real lookups on 40,000 SF227 frame updates:
   no mismatches, no fallback in that workload. Alternating lookup timing order
   yielded 29.229730 us reference versus 0.046633 us candidate. These tiny scoped
   measurements include timer overhead and do not imply an equivalent whole-game
   speedup. The cross-class fallback is retained, but was not exercised by this run.

Packet type, owner, state offset, recipients, action-call flag, ordering and January
compatibility string are unchanged. Actor simulation remains serialized. Existing
network workers remain enabled. No new worker was justified by these findings:
player searches consume shared RNG state and inspect live actors, while the improved
owner lookup is too short to be a promising dispatched task.

## Measurements

Final mean thinker time across runs: **31.285 ms baseline, 23.362 ms candidate**
(**25.32% less time**). Individual paired reductions ranged from 8.6% to 38.3%.
Per-run p95: baseline 68.376 / 68.392 / 54.262 ms; candidate
38.706 / 47.330 / 48.575 ms. This is a server-work reduction, not a client FPS claim.

See `benchmarks/sf227-server-results.json` for complete per-run benchmark lines,
stack samples, hashes and timing summaries. Final A/B runs use three interleaved
pairs of 700 ticks, with no concurrent indexing, compilation or stack sampler.
Mods can spawn differently between runs; fixed rngseed does not constitute a
bit-identical network replay. Preliminary counter-only runs overlapped indexing
and are retained separately, not used for the final improvement claim.

The timeout reported in the original play session is not explained conclusively
by that server-only capture. The optimized simulation can still have ticks above
the 28.57 ms budget. These results do not establish that every hitch or timeout is
fixed. Packet-backlog telemetry and a simultaneous client capture would be needed
to attribute any remaining disconnect precisely.

## Verification and reproduction

- `tools/test-player-search-completion.cpp`: native C++26 model and microbenchmark.
- `tools/make-state-owner-probe.py`: generates a temporary real-engine audit unit.
  Compile with the sv_commands.cpp entry from compile_commands.json, replacing
  only that unit in a diagnostic link. Never ship this binary; rebuild the original
  object and ensure `OWNER_AUDIT` is absent from both delivered executables.
- `tools/benchmark-profile-server.py`: reusable private-server interleaved harness;
  supply baseline/candidate, INI, capture, WAD directory, runs and tics.
- January interoperability: `tools/test-renderer-compatibility.py`.
- Normal/detail x64 delivery and profiler smoke: `build/event-delivery-smoke.py`.

GitNexus impact: player search LOW (three direct call groups in chase/look actions).
Frame-update impact UNKNOWN: the graph did not resolve this symbol, so source
references (~60 call sites), guards, ownership allocation and the real-engine
lookup audit provided the verification. UNKNOWN was not treated as an all-clear.
Clang-cl compilation and compile_commands.json are authoritative for the build.

Final validation: official January client/new server and new client/January server
passed (software and OpenGL client checks at 1920x1080). An additional 2,100-tick
SF227 candidate stress run completed in about 60 seconds, mean thinker 25.586 ms,
p95 48.193 ms, max 66.687 ms. No timeout was observed in that private test.
