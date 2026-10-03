# Actor and server statistics investigation — 2026-10-03

## Actor state/action processing

The October 3 capture guided inspection of `AActor::Tick`, `SetState`, conveyor
handling and `P_FindFloorPlane`. State/action timings include arbitrary mod
callbacks, collision work and nested ACS; they are not exclusive costs of the
state-transition machinery. Very short sampled phases also include timer bias.

A one-line experiment avoided the player-chunk ancestry walk and skin lookup
when an actor had no player attached. Source inspection established that the
skipped null-player lookup returns -1 without side effects. Three alternating
pairs with Oku MAP01, unchanged BYOC and Multi Runes, all 23,216 living monsters
activated, RNG seed 12345, 700 ticks and a copy of the user's 1920×1080 OpenGL INI
measured median mean thinker times of 22.910 ms before and 22.866 ms after.
That 0.2% difference was within run variation. All six sequences of 700 selected
monster-state/RNG hashes matched, but the optimization was removed for lack of
a demonstrated benefit. No actor implementation or experiment comments remain.

Conveyors already reject zero scroll before floor/water geometry work. The slope
helper already avoids traversing empty 3D-floor lists. Caching across actor
callbacks would require proving that scrolling, floor geometry and actor state
remain unchanged. No conveyor/slope cache or worker was added. A new multiplayer
profile after the retained CVAR/event changes should guide further action-level
investigation; this is not a conclusion that actor processing is fully optimized.

## Retained statistics change

`SERVER_STATISTIC_AddToInboundDataTransfer` and
`SERVER_STATISTIC_AddToOutboundDataTransfer` previously refreshed the Windows
statistics display on every packet. Even with the statistics dialog closed,
that refresh formats and sends the status-bar average-player text. When open,
it also updates twelve statistics labels. These are synchronous Windows calls.
Outbound worker completions account packets on the owner thread, so moving
compression/transmission to a worker did not remove these UI calls.

The two per-packet refresh calls are removed. Every byte counter update remains
unchanged. The existing `SERVER_Tick` refresh runs once per TICRATE game ticks,
normally once per second, after current/peak/average statistics are updated.
Opening the statistics dialog still invokes its immediate refresh. The display
can lag packet totals until the next periodic refresh; packet accounting does
not lag. No worker, new shared data, timer or network/protocol change is added.
This does not resolve pre-existing GUI/game-thread synchronization issues.

## Packet measurements

Baseline `8eee306`, Windows x64 release, clang-cl 23.1.2, C++26 mode, Ryzen 9 7950X.
Three interleaved pairs with the existing loopback benchmark; 1,000 packets per
mode, compression reconfiguration and normal shutdown. No compilation/indexing
ran during measurement. The statistics dialog was not opened by this harness.

| Median per 1,000-packet burst | Before | After |
| --- | ---: | ---: |
| Initially serial: wall time | 29.373 ms | 11.823 ms |
| Initially threaded: wall time | 20.044 ms | 12.416 ms |
| Initially threaded: launch-owner time | 11.875 ms | 5.452 ms |

The initially threaded burst used 38.1% less wall time and 54.1% less measured
launch-owner time. These are packet-burst timings, including waiting; they are
not CPU-only measurements or application-wide FPS improvements. Reconfiguration
temporarily switches the worker off during each initially threaded run. The
serial runs remained serial. Packet payloads, ordering and shutdown all matched
across modes and builds, with aggregate SHA256
`49d2b88d56ffaf2387952783cd1500844ce64ad388e0cbda5f053a652ffa0a7c`.

Raw summaries: [results](benchmarks/actor-server-statistics-results.json).
Reproduce each mode pair with `python tools/benchmark-network.py --exe <exe>
--iwad <doom2.wad> --count 1000 --reconfigure`, alternating baseline/candidate
order across repetitions.

## Checks and limitations

Extracted production accounting bodies passed 20,000 updates with identical
inbound/outbound totals and current counters. The baseline made 20,000 refresh
calls; the candidate made zero, while an explicit periodic refresh still worked.
The native clang-cl C++26 and Linux g++ C++23 ASan/UBSan checks passed. Generate
the harness with `python tools/make-server-statistics-test.py`, then compile
`build/server-statistics-test.cpp` with assertions enabled.

The official January 3.3 client connected to the candidate server with network
workers both off and on; all 23,241 monsters activated in that compatibility
workload. Those runs overlapped indexing and are correctness checks only, not
performance measurements. Compatibility remains `3.3-alpha-r260112-1855`.

An attempted GUI automation harness did not successfully dispatch its console
benchmark command, on the baseline as well as the investigation setup. It is
not counted as a passing open-dialog/uptime test and is not shipped. The open
dialog refresh behavior is established by unchanged source paths, not an
automated end-to-end GUI assertion. No open-dialog speedup is claimed.

GitNexus marked the actor state edit CRITICAL/HIGH with unresolved receiver
edges. That experiment was reverted. Packet-accounting definition impacts were
UNKNOWN; declaration graphs and source confirmed the inbound socket reader and
outbound completion callers. Graph gaps were not treated as evidence of safety.
The retained production diff is restricted to the two accounting functions.
