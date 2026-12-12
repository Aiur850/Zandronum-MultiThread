# SF227 with Nexus Infinity Gods

## Live fight on Windows x64

Compared with `294001d` in four pairs. Each run used a private dedicated
server and one local client on the same Ryzen 9 7950X / RTX 4090 machine.
Both ends ran the same revision within each run. The numbers describe the
combined upgrade. They do not isolate the gain from upgrading one end.

| Pair in run order | Mean server ms/tick before / after | Client FPS before / after | Client 95th percentile frame ms before / after |
| --- | --- | --- | --- |
| 1, previous first | 16.59 / 14.55 | 33.63 / 55.00 | 98.05 / 41.81 |
| 2, updated first | 16.57 / 15.19 | 33.47 / 43.79 | 74.92 / 50.17 |
| 3, previous first | 16.05 / 14.79 | 40.00 / 55.11 | 57.20 / 37.70 |
| 4, updated first | 15.74 / 14.66 | 32.26 / 50.47 | 136.39 / 38.36 |
| Median | 16.31 / 14.72 | 33.55 / 52.74 | 86.48 / 40.08 |

Median server work per tick fell **9.7%** and median FPS rose **57.2%**.
The median 95th percentile frame interval fell **53.7%**. During seconds
8 through 18, median FPS went from 17.8 to 40.0. Even the improved runs
had occasional slow frames. Monster activity, input timing, CPU scheduling
and network pacing varied. These figures apply to this specific stress test.

## How to reproduce the workload

- Use the 31 files in the local Nexus_Infinity_Gods preset in order,
  cooperative play on SF227 at skill 7, preset gameplay flags, and
  `rngseed set 12345`. Disable autoload, LAN advertising and master updates.
  Use a local loopback server with cheats enabled for the test.
- Use native Vulkan, 1920 x 1080 windowed, VSync off, a 144 FPS limit
  and the FMOD client with volumes at zero. Keep the player stationary.
  The test client enabled god mode at active step 45 and held attack
  from step 150 to 158. Forced benchmark activation was off.
  Peak live monsters with live targets ranged from 10,168 to 10,173.
- Test-only builds used the release compile commands with lightweight
  timestamps. Time server work within the tick loop for 770 ticks from
  the first tick with over 4,000 targeted monsters. Count completed
  displays and measure the intervals between them during seconds 1
  through 20 after the harness detected that threshold (polled every
  200 ms). Calculate percentiles per run and take medians across runs.
  The shipped build includes no automatic inputs or per-frame file writes.

## Why the changes help

In the live test, almost all server tick work was inside the thinker pass.
The CPU now prefetches upcoming actor fields without reordering ticks.
A second cursor follows the same removal rules as the tick cursor.
Actions can still spawn and remove actors or affect subsequent collision
and random decisions in the same tick. Those actions remain serialized.

For tagged-sector teleports, cache destination membership in normal thinker
order, merge in fresh actors at each stat number, and check sectors and tags
live. Removal, promotion, stat changes, deserialization and level changes
invalidate the cache. The TID and random-selection paths are unchanged.

The client observes effect flags during the existing thinker pass. A late
effect activation or fresh spawn forces the original scan. Future code
enabling effects on an existing actor must call `DThinker::RequireEffectScan()`.
The visibility and particle code still runs in its original order.

## Correctness checks

- A separate diagnostic run compared the ordered list against the original
  iterator for 1,788 lookups with 551 destinations each. Every pointer matched.
- An instrumented client ran the original scan as a check for 940 ticks.
  All 874 scans eligible to skip contained zero actors with effects.
- The extracted-source fixture in `tools/test-release-teleport.py` compared
  117,000 cases with the September upstream release, including changed sectors,
  normal and fresh lists, removal and reversed order. See
  [release tests](upstream-release-260925-2352.md) for the build command.
- A single-player SF227 demo recorded on the previous build matched the
  monster-state hash, monster count and random seed checksum on all 350
  measured ticks. These checks cover the sampled simulation state only.
