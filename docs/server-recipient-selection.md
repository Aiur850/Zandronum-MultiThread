# Server recipient selection

## Change

`ClientIterator::incremntCurrentTillValid` now jumps directly to the requested slot for `SVCF_ONLYTHISCLIENT`. Broadcast iteration uses the live `playeringame` array to skip empty slots before calling the existing eligibility predicate. Occupied slots still go through `SERVER_IsValidClient`, skip/only flags, connection-type filters, and the full-update/authentication filter. Recipients remain in ascending slot order.

There is no recipient cache, new worker, or protocol change. Each increment observes current occupancy and eligibility; nested sends use independent iterators. The source predicate only reads bounds, `playeringame`, and `pSkullBot`, so skipping calls for empty slots does not skip a side effect. Buffer writes, flushes, command encoding, chat/privacy filters, and packet sequencing are unchanged. The packet compression/transmission worker remains enabled by default. Runtime compatibility remains `3.3-alpha-r260112-1855`.

## Measurements

Compared with commit `209cda6` on the Ryzen 9 7950X, Windows x64 Release, clang-cl 23.1.2 in C++26 mode. The focused fixture extracts the actual old/current iterator definitions, models client state, and counts calls to a non-inlined validity predicate. Median of three passes, 500,000 commands per case:

| Recipient workload | Baseline ns/command | Updated ns/command |
| --- | ---: | ---: |
| Broadcast, no occupied slots | 73.19 | 2.19 |
| Broadcast, one occupied slot | 84.21 | 3.09 |
| Broadcast, eight occupied slots | 87.83 | 26.03 |
| Broadcast, 32 alternating occupied slots | 80.99 | 94.95 |
| Broadcast, all 64 occupied slots | 74.72 | 72.64 |
| Targeted command, one occupied slot | 73.79 | 1.10 |

This measures recipient selection with fixture instrumentation, not packet transmission or total engine performance. It is not uniformly faster: the alternating 32-slot case adds about 14 ns per command. Targeted commands need at most one validity check instead of scanning all 64 slots plus the end sentinel. A one-client broadcast similarly drops from 65 validity checks to one. No timing or counting instrumentation was added to the production path.

Real-server runs used Oku `MAP01`, seed 12345, 175 ticks, and an official January client. All **23,241** living monsters were activated, with `missing=0` in all 16 runs. Four runs per build and packet-worker setting were collected, including a reverse-order repeat:

| Packet output | Baseline median mean thinker time | Updated | Observation |
| --- | ---: | ---: | --- |
| Worker enabled (normal default) | 38.5145 ms | 38.6045 ms | 0.23% higher; no demonstrated whole-tick benefit |
| Worker disabled | 40.0935 ms | 39.1700 ms | 2.30% lower, with overlapping run ranges |

The reverse-order worker-enabled pair was 38.339 ms baseline versus 38.335 ms updated. The small sample and variation do **not** establish an overall server speedup. This change retains a bounded reduction in recipient-selection work, particularly for sparse servers and directed updates; it does not promise an FPS improvement. The server benchmark uses isolated configs and its existing 35-FPS January client. The separate compatibility checks use a copy of the user's INI at 1920x1080.

## Validation and review

- GitNexus query/context/impact mapped the iterator helper to its constructor and increment operator (LOW risk). Constructor call resolution was UNKNOWN; source inspection covered all iterator uses in `netcommand.cpp` and `sv_commands.cpp`, including nested targeted sends, health visibility, voice/chat restrictions, communication rules, and RCON CVar synchronization. Empty graph process lists were not treated as proof of no callers. The typed index receipt matched baseline `209cda6`; stale MCP prose incorrectly reported an older commit count.
- Source inspection confirmed owner-thread eligibility checks and immutable packet-worker inputs. This change introduces no shared state or asynchronous execution.
- Windows C++26 differential fixture: **142,848** scenarios plus maximum unsigned target. All 32 flag combinations, valid/invalid targets, empty/full/random occupancy, bots, connection types, authentication/game states, mutations between increments, nested sends, and exact recipient order passed against the old implementation.
- The same extracted fixture passed Linux ASan/UBSan. It models client records rather than linking the complete engine; the actual Windows engine build and runtime checks complement it.
- Official January client joined the updated server; updated software and OpenGL clients joined the official January server. All authenticated and received snapshots at 1920x1080. Software validation checked 48,193,300 plane pixels and 93,000,900 wall pixels.
- Existing packet-worker regression: 1,000 byte-identical packets in order, including codec reconfiguration and orderly shutdown. This is a packet-worker regression, not a capture comparison of full gameplay sessions.
- Windows x64 Release engine build succeeded. The actual `netcommand.cpp` compile command and AMD64 PE machine value are recorded with the results. Personal INI SHA-256 remained `912ab01e6976010760d351161a4252b52741bfc9fc60133ca284432daf787ef6`.

Raw results: [server-recipient-selection.json](benchmarks/server-recipient-selection.json).

Reproduce the fixture with `python tools/make-recipient-test.py`, then compile `build/tests/recipient-test.cpp` with assertions enabled and run it. Use `tools/benchmark-monsters.py` for server timings, `tools/test-renderer-compatibility.py` for January interoperability, and `tools/benchmark-network.py --count 1000 --reconfigure` for the packet regression, with the executable/IWAD/PWAD/INI arguments described by each script.

## Remaining candidates

1. Repeated spatial/BSP lookups during movement, while retaining serialized actor execution and exact collision/callback order.
2. OpenGL draw-call and state-change overhead, while keeping OpenGL context access on its owning thread.

These remain unimplemented candidates for profiling and safety analysis; no speedup is assumed.
