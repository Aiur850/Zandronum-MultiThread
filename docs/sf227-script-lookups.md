# SF227 script and actor performance

Tested against `de550ff` on Windows x64 with clang-cl 23, C++26 mode,
Release /O2, a Ryzen 9 7950X and a GeForce RTX 4090. The client used native
Vulkan at 1920 x 1080, VSync off and a 144 FPS limit. The test client kept FMOD
effects active at 0.25, with the Windows application session muted and music
volume zero. The dedicated server had no audio. Configuration files, demos
and the 31 files from Nexus Infinity Gods were local test inputs.

## Changes

- ACS counts by exact class with no TID reuse the regular thinker membership
  for that class. A 64-slot table compares the actual class pointer before
  using a slot. A conflicting class replaces the slot. Each query scans fresh
  thinkers directly since they get linked before class construction finishes.
  Removal invalidates the affected class before destruction, stat changes
  and promotion. Map cleanup and deserialization clear cached membership.
  No cached pointer keeps an actor alive. Each count reads health, hidden
  status, spectator flags, tags and inventory ownership again. TID lookup,
  untyped iteration and the replacement class pass keep their original roles.
- Texture lookup retains the full case-insensitive name hash in the existing
  chain entry. On Win64 it fits in the previous padding. Both lookup and
  enumeration skip unrelated hash values before comparing names. Equal hashes
  still require a name match and the existing type and override rules apply.
  Texture replacement keeps the old name and slot.
- On Clang and GCC the thinker loop issues prefetch hints for the next actor's
  touching-sector list, block node, sector and state. The earlier lookahead
  fetches the actor fields themselves. These hints never dereference the
  pointers or submit work to a second thread. Tick order, garbage collection,
  movement, game rules and the network protocol are unchanged.

## Measurements

One instrumented live server ran the original and new count code on the same
state. All 1,249 results matched. Sampled calls totaled 2,627.5 ms before and
21.3 ms after, with 1,176 calls for `DiceOfReset`. A separate paired run
checked 225,280 texture lookups including startup, with 572.9 ms before and
71.0 ms after. These figures include clock overhead and the original ran
first. They measure individual operations. The separate server and client
comparisons below measure the effect during gameplay.

### Live server

Private loopback, skill 7, fixed seed 12345. The client joined as a player,
enabled God mode, fired, then moved in four directions. Timing began when
more than 4,000 monsters had targets. Every run peaked above 10,000.
The timer covers active server tick work and excludes sleeping. Each build
ran three times for 1,140 ticks after activation. The first six tests used
the order baseline, lookups, lookups, baseline, baseline, lookups. The three
combined tests followed the client experiments. All used the same client.

| Build | Three mean tick times in ms | Pooled p95 ms | Pooled p99 ms | Max ms | Over 28.57 ms |
| --- | --- | ---: | ---: | ---: | ---: |
| Baseline | 15.439, 15.418, 15.312 | 21.93 | 25.83 | 34.78 | 11 / 3420 |
| Count and texture lookups | 14.164, 13.950, 14.288 | 19.49 | 22.95 | 31.38 | 5 / 3420 |
| Lookups and prefetch | 13.481, 13.445, 13.570 | 18.55 | 21.19 | 32.38 | 1 / 3420 |

The combined mean fell from 15.39 to 13.50 ms per tick (12.3%). Pooled
p95 improved 15.5%. These are workload-specific wall times. The rate stays
at 35 ticks per second. No networking or mod changes were necessary.

### Fixed client replay

Replayed the same SF227 multiplayer recording in combined, baseline,
baseline, combined order. Frame timestamps covered game ticks 300 through
1419, with 525 through 874 as the busy interval. Each run used the first
frame at or beyond each boundary. The five-second low is the fewest completed
frame intervals in any five seconds starting on a measured frame. The
positions agreed at all 1,054 game ticks with a rendered frame in every run.

| Build | Route FPS | Busy FPS | Lowest 5 s FPS | Lowest 1 s FPS | Busy p95 frame ms | Busy logic ms/tick |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Combined 1 | 55.10 | 39.92 | 34.0 | 29 | 40.12 | 18.11 |
| Baseline 1 | 52.44 | 36.45 | 31.0 | 21 | 46.17 | 18.81 |
| Baseline 2 | 54.10 | 37.81 | 32.8 | 29 | 42.71 | 18.50 |
| Combined 2 | 56.86 | 41.07 | 32.6 | 26 | 37.10 | 17.94 |

Mean route FPS rose 5.1% and busy FPS rose 9.1%. The average five-second
low improved from 31.9 to 33.3 FPS. The second pair had slightly worse lows.
Short drops remain possible. Live routes varied with collisions and input
timing. One live test with just the lookup changes hit a two-FPS second on
the unchanged client. A replay result does not guarantee a minimum FPS.

A separate pair of instrumented replays varied three prefetch choices by tick
and reversed them in the second pass. Across 1,120 paired ticks the linked
data hints reduced mean thinker time from 12.38 to 11.97 ms. Increasing
lookahead from 8 to 16 had a small and inconsistent effect. Fetching the
center block separately had none. A 16-unit BSP grid and moving the radius
and flags next to the actor coordinates also failed to show consistent gains.
These experiments are excluded from the build.

## Regression checks

Run these from an x64 Visual Studio shell with clang-cl on PATH and the
baseline in the Git history.

```bat
python tools/test-script-lookups.py
python tools/test-script-lookups.py --asan
```

The extracted C++ fixtures compare 70,000 actor counts with changing lists,
ownership and flags, plus 79,872 texture queries and ordered lists including
forced full-key collisions. The release teleport fixture separately checks
117,000 cases using the upstream September source. Reproducing the gameplay
measurements requires the local files and recorded route.
