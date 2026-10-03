# UDP receive queue and reliable packet recovery

Baseline: `d4cf8fa`. Implemented October 3, 2026, using the measured September 20 fixes in `C:/Codex/Zandronum-3.3/docs/packet-performance-2026-09-20.md` as a reference. No mod code changes.

## Retained changes

- Shared socket allocation requests a 4 MiB `SO_RCVBUF` when the queried buffer is smaller. This covers the primary client/server socket and optional LAN discovery socket. An already larger buffer is preserved. Query failure skips adjustment; rejection or OS clamping keeps the usable socket. There is no additional per-packet work.
- The client's existing 2,048-entry reliable receive ring now uses an unsigned index with explicit wrap at `PACKET_BUFFER_SIZE`. Previously its BYTE index wrapped at 256 despite the larger arrays. Wire sequence numbers, headers, recovery limits and request cadence are unchanged.
- Packet-loss HUD text counts actually absent packets and is constructed once per request batch, rather than once per missing packet. Recovery request bytes and accounting stay unchanged for equivalent retained data.

4 MiB is a bounded, evidence-backed request, not a universal optimum. It buys time for delayed reads; it cannot make sustained processing overload disappear or recover loss elsewhere on the network. The kernel may allocate/account memory differently on other systems. Client and server sockets are shared across peers, so this is not a separate 4 MiB request for each connected player.

## Validation

The extracted production allocator, compiled with native clang-cl 23.1.2 in C++26 mode, reproduced **448 lost -> 0 lost** in each of three local 512 x 1,024-byte datagram bursts with reads delayed until after sending. Windows reported **65,536 -> 4,194,304 bytes**. Payloads and sequence uniqueness were checked. Twelve combinations cover small/equal/larger existing buffers, query failure and set failure; failed socket creation also preserves the original error path. The mock tests validate control flow, while the burst tests exercise actual Winsock.

The extracted packet receive/recovery bodies reduced a 600-packet gap scenario from **345 retransmission requests to 1**, then drained through sequence 600. They also passed 10,000 ordered/duplicate arrivals, 1,000 randomized recovery traces, unreliable framing and the unchanged unrecoverable-window boundary. Native C++26 and Linux GCC C++23 ASan/UBSan runs passed. Fixtures stub surrounding game/UI services; they do not establish exhaustive mod coverage.

Full Windows x64 normal and actor-detail builds succeeded. The 1,000-packet worker reconfiguration test preserved exact bytes/order and shut down cleanly. The installed January `3.3-alpha-r260112-1855` client joined this server and completed the 175-tic MAP01 smoke with all 23,241 monsters activated, once with network workers off and once on. These runs establish compatibility smoke coverage, not an actor or FPS speedup. Runtime compatibility string and protocol acceptance code are unchanged.

Results: [udp-receive-recovery-results.json](benchmarks/udp-receive-recovery-results.json).

Reproduce the isolated tests:

1. `python tools/make-udp-receive-buffer-test.py`
2. In an x64 Visual Studio environment: `clang-cl /O2 /EHsc /std:c++latest build/udp-receive-buffer-test.cpp /Fe:build/udp-receive-buffer-test.exe /link ws2_32.lib`, then run that executable.
3. `python tools/make-packet-recovery-test.py`
4. `clang-cl /O2 /EHsc /std:c++latest build/packet-recovery-test.cpp /Fe:build/packet-recovery-test.exe`, then run it.

Both generators pin the unmodified baseline to `d4cf8fa` and extract candidate bodies from the current source. Assertions must remain enabled.

## Review of other September reports

| Earlier change | Decision for this pass |
| --- | --- |
| Statistics refresh per packet | Already removed in `d4cf8fa`; periodic refresh retained. |
| Targeted `ClientIterator` lookup | Already implemented here, including live eligibility checks. |
| Collision iterator inline storage | Current tree already uses 64 inline entries, larger than the earlier 32. The old `DynHash(0)` constructor remains a possible independent allocation optimization. |
| Unlimited Pain Elemental spawn count | Still present: default negative limit scans all thinkers. Strong next candidate; earlier 26-29% samples and combined pass timing justify investigation, not an isolated speedup claim here. |
| Prediction searching for absent `DPusher` thinkers | Still present. Strong next candidate; requires lifetime/save-load checks and a current client profile. |
| Scoreboard text/visibility caching | Still clears/reassigns labels; separate from statistics. Candidate for measured UI work reduction with window recreation/invalidation checks. |
| Player-search visited-count, movement recipient list, thinker type cache | Not imported. Earlier results were small or combined; require current individual benchmarks and state/order checks. |
| Sight intercept heap and packet stack scratch | Not imported. Need current workload evidence and scratch/worker ownership review. Earlier shared-machine whole-game timing was not decisive. |
| GL presentation and sprite-light spatial lookup | Not imported. Earlier arena FPS evidence was invalidated by packet starvation; NUTS evidence warrants a separate current-client rendering investigation. |
| Bear-trap livepatch work | Not imported: custom mod/livepatch scope, not this engine-only change. |
| Prefetch hints and dynamic-light BSP reuse | Rejected in the earlier reports themselves; not imported. |

The broader review is triage, not a claim that these candidates are implemented or all would improve this build. Existing packet workers and renderer workers remain enabled as before; actor ticking remains serialized.

## Graph/source review

GitNexus index receipt matched baseline `d4cf8fa` and analyzer 1.6.12/schema 4 with no incomplete reasons. Symbol impact for the allocator returned UNKNOWN/no resolved callers; both client function names were unresolved, as was file-level caller reach. Source confirmation found allocator use in `NETWORK_Construct`, packet-header processing in the client receive loop, and missing-packet requests in the game tick. These graph gaps were not treated as zero impact. Compiler diagnostics and extracted/runtime tests provide the relevant semantic checks.
