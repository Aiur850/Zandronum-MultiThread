# Moving through SF227 with Nexus Infinity Gods

This follows the [stationary test](nexus-infinity-sf227-performance.md).
The baseline is `91ac744`. The change only affects the native Vulkan client.

## Matched multiplayer replay

Each pair used the same recorded SF227 fight, with the same camera path,
incoming commands and player inputs. Timing includes game logic, audio,
drawing and presentation. Every pair improved in the slowest five seconds.

| Order | Lowest 5 s FPS, before / after | Busy 10 s FPS | Whole route FPS | Busy 10 s p95 frame ms |
| --- | ---: | ---: | ---: | ---: |
| Previous first | 8.4 / 13.6 | 10.55 / 16.08 | 23.67 / 30.38 | 162.17 / 115.41 |
| Updated first | 11.2 / 14.8 | 15.13 / 19.18 | 25.96 / 32.66 | 118.83 / 100.50 |
| Previous first | 10.0 / 13.8 | 13.34 / 17.49 | 23.65 / 30.53 | 153.04 / 100.03 |
| Median | 10.0 / 13.8 | 13.34 / 17.49 | 23.67 / 30.53 | 153.04 / 100.50 |
| Change | +38.0% | +31.2% | +29.0% | -34.3% |

The median lowest one-second rate was 5 FPS before and 8 FPS after. Short
windows are sensitive to individual long frames. The route average above
30 FPS does not imply a sustained 30 FPS. During the busy interval, median
display time per frame fell from 14.69 to 11.74 ms. Client game logic and
replay processing still used about 80% of wall time at 35 game ticks/s.

## Workload and measurement

- Ryzen 9 7950X, RTX 4090, Windows x64, clang-cl 23.1.2 Release. Use the 31
  files from the Nexus Infinity Gods preset in order, cooperative SF227,
  skill 7, preset gameplay flags, seed 12345, no autoload. Use a private
  loopback server with LAN and master announcements disabled.
- The client used native Vulkan at 1920 x 1080 with VSync requested off,
  a 144 FPS cap, normal dynamic lights and FMOD running with volume at zero.
  Each process used a copy of the INI.
- The test client enabled god mode at active step 45, pressed attack at 150
  and released at 158. Starting at 170, it cycled forward, right, backward
  and left for 90 steps each, with no more attacks. Forced activation was off.
  The recording peaked at 10,170 living monsters targeting the player.
- Replay the recorded client demo in real time using `-playdemo`. The local
  recording has SHA-256
  `894f2bd2b0483a34ff3f8e0b78b2706c3c2ccc6797e0e3c4ea98959219146bb0`.
  Use the first completed frame at or beyond game ticks 300 and 1420 as
  the movement interval endpoints. Use ticks 525 and 875 for the busy
  section. At all 1,861 paired game ticks displayed by both builds, player
  positions matched to whole map units.
- Identical test-only instrumentation recorded a steady-clock timestamp
  after each display. For the minimum, count completed frames in each
  interval `(t, t + 5 seconds]` contained in the movement interval, starting
  at each frame completion. Divide the smallest count by five. Calculate
  section FPS from frame intervals divided by elapsed time and p95 from
  sorted intervals. Compare medians across runs using unrounded values.
  Test controls and timestamp logging are absent from the shipped builds.

## Live loopback check

Two pairs used the same server binary and alternating client order. Measure
seconds 2 through 32 after the server first sees over 4,000 monsters with
live targets. Count targets pointing to the player separately.

| Order | Peak targeting player, before / after | Lowest 5 s FPS | Lowest 1 s FPS | Whole interval FPS |
| --- | ---: | ---: | ---: | ---: |
| Previous first | 10,168 / 10,168 | 22.0 / 19.8 | 12 / 10 | 34.32 / 36.41 |
| Updated first | 10,172 / 10,168 | 1.0 / 10.8 | 1 / 4 | 17.61 / 26.53 |

Paths diverged as live movement, collisions, packet timing and combat
varied. Use the replay for comparisons on a fixed route. The live runs
show how far the lows can vary, even with the same input schedule and seed.
The lowest five seconds regressed in one live pair. There is no guaranteed
live minimum or reliable live percentage from these four runs.

In the worst baseline frame sequence the client ran up to 33 game ticks
between displays. The earlier server build averaged 15.3 to 16.1 ms/tick
across these runs. The updated client still had a 272 ms frame with 245 ms
in the tick loop, 23 ms in display and 4 ms in packet handling outside
the tick loop. A tick can include more network work. The renderer cannot
recover all of that time.

## Change and checks

Project the four final billboard corners using the active view before
lighting, binding textures or submitting geometry. Only skip a sprite if
all corners are beyond the same side of the view, with a rounding margin.
Keep depth clipping on the GPU. Use the original path for models, unknown
or replaced vertex shaders and nonidentity model transforms. A separate
diagnostic counted 3,186,914 early exits in 8,900,000 sprite checks (35.8%).
No actors, network updates, ticks or visible effects are intentionally
removed. No new worker touches shared game state.

All 14 Vulkan checks passed, including the legacy adapter with and without
4x MSAA. The adapter covers all four sides, large and partly visible quads,
the edge guard, depth, reflected and translated views, custom projection
fallback and texture matrix changes.
