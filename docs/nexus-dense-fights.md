# Dense fights on SF227

The comparison starts at `2766407` with the existing sound warmup, networking
worker and renderer settings. All changes are in the engine. The runtime
version stays `3.3-alpha-r260925-2352`. No command numbers, packet layouts,
network compression, mod files, CVAR defaults or game tick rates changed.

## Movement, actors and rendering

- A small in-bounds position query first looks for possible contacts without
  building an actor hash table. Negative queries still run the original line
  checks. A potential contact restarts the normal iterator from the beginning.
  It rechecks flags and positions before each callback. Large and off-map
  boxes use the original iterator. An actor that passes through all actors
  still checks the map geometry.
- When the previous sector list has just the actor's current center sector,
  keep that node and still add all crossed sectors in their normal order.
  Client movement uses the gameplay sector just resolved by `SetOrigin`
  for its immediate floor correction. Inventory travel calls `Travelled`
  between the link and the correction, so it still queries the BSP.
- Actor setup checks state flags before speed rules and avoids player-only
  skin and interpolation queries for other actors. Only dry, stationary
  nonplayers without wind, scrolling or skull flight bypass the XY helper.
  They clear the scroll flag and keep the old floor height. Vertical
  movement, state actions, damage, random draws and callbacks stay ordered.
- OpenGL and Vulkan share billboard rotation for a matching view yaw and
  pitch on the rendering thread. Each sprite retains its own translation.
  Moving lights reuse the current subsector lookup within one update.
  Actors with no light definitions or attached lights can skip the light
  loop. An actor leaving a lit state still deactivates its old lights.

## Isolating the work

Two diagnostic replays selected the old or new paths independently by
tick number and reversed each choice on the second pass. Across ticks
300 through 1419, the two passes had identical per-tick call counts for
19,583,364 position checks, 44,180,746 actor ticks, 16,821,500 state
changes and 4,205,541 light updates per run. For the original lookup path
the diagnostic build checked the freshly linked sector against the BSP.
No mismatch occurred. The player coordinates in whole map units agreed
on all 818 ticks with frame samples in both runs.

For each tick, divide elapsed time by the number of calls. The table
shows the median of those averages in nanoseconds for each condition. Timers add overhead.
Several calls are nested, so these savings cannot be added together.

| Operation | Before | After |
| --- | ---: | ---: |
| Position check, preliminary contact test off / on | 242.4 | 203.9 |
| Client floor correction, linked sector reuse off / on | 445.6 | 431.6 |
| Sector contact list | 110.9 | 109.3 |
| Actor tick including nested work | 296.6 | 295.4 |
| Moving light position | 307.1 | 295.0 |
| Actor light setup | 79.9 | 71.3 |
| Billboard vertices | 51.9 | 22.8 |

The actor-only effect is small. The median paired saving for all actor
ticks together was 0.084 ms per game tick. State changes alone showed no
clear gain. The collision probe had the clearest effect on game logic,
with a median paired saving of 0.596 ms per tick across all position checks.

The experimental cap on catch-up work activated once during startup and
never in the measured fight. Additional prefetches did not improve playback.
Preparing 7,500 synthetic sprite quads took about 100 microseconds with
the serial rotation cache. Worker preparation including gathering varied
from 61 to 135 microseconds. The shipping code retains the existing
scheduler, actor prefetches and thread ownership.

## Gameplay measurements

The [recorded route](nexus-moving-client-performance.md) uses SF227 and
the same 31 Nexus Infinity Gods files, moving after alerting the crowd.
The Windows x64 test used Vulkan at 1920 x 1080 on an RTX 4090, a 144 FPS
limit, VSync requested off, 32 sound channels and an isolated warm sound
cache. FMOD ran with sound effects enabled and Windows muted only the test
process. Music was muted. Frame instrumentation was identical in both
builds. Each replay ran alone. The route covers ticks 300 through 1419,
the busy interval covers ticks 525 through 874 and the lowest five seconds
uses a rolling window over the entire route.

Each cell shows previous / updated. The final row compares the medians.
The logic timer includes client demo processing and sound updates.

| Run order | Lowest 5 s FPS | Busy FPS | Route FPS | Busy p95 frame ms | Lowest 1 s FPS | Busy logic ms per tick |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Updated first | 26.80 / 26.80 | 31.23 / 35.01 | 45.76 / 51.86 | 54.36 / 53.37 | 23.00 / 19.00 | 19.18 / 18.73 |
| Previous first | 28.40 / 31.20 | 33.30 / 37.13 | 48.72 / 51.24 | 50.58 / 44.62 | 25.00 / 27.00 | 19.22 / 18.05 |
| Updated first | 27.40 / 30.60 | 32.75 / 34.33 | 48.34 / 51.51 | 54.05 / 50.94 | 22.00 / 21.00 | 19.19 / 18.53 |
| Median | 27.40 / 30.60 | 32.75 / 35.01 | 48.34 / 51.51 | 54.05 / 50.94 | 23.00 / 21.00 | 19.19 / 18.53 |
| Change | +11.7% | +6.9% | +6.5% | -5.8% | -8.7% | -3.5% |

All three pairs improved busy and route FPS. The five-second low improved
twice and tied once. The lowest single second fell in two pairs. The median
number of frames taking over 50 ms for logic plus display across the route
fell from 29 to 19. These measurements show fewer slow frames overall,
with short dips still possible. A sustained minimum of 30 FPS is not assured.
One earlier exploratory candidate run overlapped a second game session and
averaged 21.62 FPS in the busy interval. The table includes every run in
the separate six-run serial comparison.

## Live multiplayer

A private loopback pair used the preset and a fixed seed. The client fired
to alert the crowd and moved around the map. The paired builds each reached
10,174 monsters with live targets, including 10,173 targeting a player.
These were separate fights, with different server start ticks, player
paths and outcomes. Treat this single pair as a check under load.

| Metric | Before | After |
| --- | ---: | ---: |
| Server mean ms per tick, 1,140 ticks | 16.228 | 14.975 |
| Server thinker mean ms per tick | 16.041 | 14.791 |
| Server p95 ms per tick | 23.6 | 21.1 |
| Server ticks over 28.57 ms | 11 | 2 |
| Live client FPS, 2 to 32 seconds after alert | 43.39 | 46.84 |
| Live lowest five-second FPS | 18.6 | 29.8 |
| Live lowest one-second FPS | 11 | 14 |

## Checks

From a Visual Studio x64 command prompt with clang-cl on PATH and
`2766407` in the local history, run these from the repository root.

```bat
python tools/test-position-candidates.py
python tools/test-actor-setup.py
python tools/test-visual-updates.py
```

The first two tests also accept `--asan`. They use extracted engine code
with synthetic state and callbacks. They cover 262,144 collision queries,
795,478 ordered contacts, 50,000 sector-list transitions and 2,359,296
actor comparisons. The visual test compares 50,000 transformed quads and
200,000 light updates and checks cleanup after leaving a lit state.
The earlier `tools/make-collision-filter-test.py` also checks both parts
of the contact predicate, including 200,000 callback comparisons against
`9553726`. The fixtures require no commercial game assets. The gameplay measurements
require the local map files and demo.
