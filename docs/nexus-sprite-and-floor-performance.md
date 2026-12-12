# Floor queries and dense sprite rendering on SF227

The baseline is `789ce07`. Both builds use the September protocol and
version string `3.3-alpha-r260925-2352`. Neither the network format nor
the actor tick order changed.

## Changes retained

- Floor and ceiling searches, including the destination check during a
  teleport, filter lines inside the block iterator. The same bounding box
  and side tests run after marking each visited line. Contacts keep their
  order, including polyobjects. The teleport rules and destinations stay
  the same.
- A bitset of initialized bots lets actor and pickup removal skip the
  player scan when no bots are active. With bots present the engine still
  checks each player in order and delivers the same goal removal events.
- OpenGL and Vulkan prefetch the next few actors in the sector list
  during sprite projection on Clang and GCC. Projection remains serial.
- Vulkan remembers resolved bindings within one draw list. Every hit
  checks the pipeline, both textures and both samplers. Image transitions,
  viewport, scissor, stencil and draw order still apply per batch.
  The frame owns the resources until its fence retires.
- Vulkan refreshes a program's matrix bytes when a matrix changes or
  the program is relinked. Clip planes, alpha state and target settings
  are still copied for each draw.

## CPU measurements

These are local operation costs. The timers include overhead, several
operations overlap, and the percentages cannot be added.

Four diagnostic replays compared the original code, all candidates,
prefetch with the line filter, and the alternate sprite visibility test
without the line filter. The two Vulkan changes were also varied.
For ticks 300 through 1249, each replay made 4,405,794 floor queries,
17,467,752 position checks and 18,631,857 sector list updates. Each tick
had identical counts for those three operations in all four runs.
For each tick, average the per-call time from the two runs per condition,
then take the median across ticks.

| Operation | Before, ns | After, ns | Change |
| --- | ---: | ---: | ---: |
| Floor and ceiling query | 77.10 | 71.04 | -7.9% |
| Sprite pass per actor with prefetch | 176.31 | 163.45 | -7.3% |

The sprite calculation uses the 265 ticks with matching actor visit
counts across all four replays, totaling 2,524,966 visits per run.
The separate visibility shortcut gave mixed results when tested on
its own. Position checks and sector list updates also showed no clear
benefit. The release keeps the original paths for all three.

Nine diagnostic runs used `ZAN_VK_PROFILE=1`. For each run, divide
command recording time by batches and draw state capture time by
captures for complete 64-frame blocks within ticks 300 through 1419.
The values below are medians across runs with and without each change.
They measure CPU work, excluding GPU completion time.

| Vulkan operation | Before | After | Change |
| --- | ---: | ---: | ---: |
| Batch recording, ns | 507.30 | 455.31 | -10.2% |
| Draw state capture, ns | 178.67 | 168.34 | -5.8% |
| Descriptor lookups per 100 batches | 100.00 | 31.18 | -68.8% |

Bot-free goal cleanup in an isolated 64-slot test fell from about
29.6 to 1.1 ns per call. One and eight bot cases had comparable costs.
A separate 20,000-case test compared goal clearing, event order and
path changes with callbacks that could change later player slots.

## Recorded client performance

The [same moving SF227 recording](nexus-moving-client-performance.md)
uses 31 Nexus Infinity Gods files. The player fires to alert the crowd
and moves around the arena. Each replay ran alone with Vulkan at
1920 x 1080 on an RTX 4090, a 144 FPS limit, VSync requested off,
music muted and an isolated warm sound cache. FMOD processed effects,
with Windows muting only the test process. Both builds used identical
frame timers without the detailed probes or Vulkan counters.

Each cell shows previous / updated. The route is ticks 300 through 1419
and the busy interval is ticks 525 through 874. The lows use rolling
windows across the route. Logic includes client demo processing and sound.

| Run order | Lowest 5 s FPS | Busy FPS | Route FPS | Busy p95 frame ms | Lowest 1 s FPS | Busy logic ms per tick |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Updated first | 33.60 / 32.60 | 38.87 / 38.23 | 53.37 / 54.69 | 38.99 / 44.60 | 30.00 / 28.00 | 18.02 / 18.47 |
| Previous first | 27.20 / 35.00 | 34.75 / 40.90 | 52.45 / 57.80 | 55.04 / 38.11 | 15.00 / 30.00 | 18.72 / 18.13 |
| Updated first | 32.60 / 35.60 | 38.16 / 41.23 | 52.57 / 57.12 | 41.31 / 34.96 | 29.00 / 31.00 | 18.12 / 18.03 |
| Median | 32.60 / 35.00 | 38.16 / 40.90 | 52.57 / 57.12 | 41.31 / 38.11 | 29.00 / 30.00 | 18.12 / 18.13 |
| Change | +7.4% | +7.2% | +8.7% | -7.7% | +3.4% | +0.1% |

Route FPS improved in all three pairs. Busy FPS and the five-second low
improved in two pairs and declined in the first. Median display time
fell from 8.54 to 8.00 ms per frame across the route and from 9.57 to
8.94 ms during the busy interval. Busy client logic time was essentially
unchanged. The lowest second in one updated run was 28 FPS. These data
do not establish a minimum FPS or predict results on other hardware.

## Live multiplayer

The private loopback server ran SF227 with the same files, seed and
difficulty. Each client fired to alert the monsters and followed the
same timed movement commands. Server measurement starts when more than
4,000 monsters have a target. The two fights differed in timing, player
positions and surviving monsters. This is one live pair, which is too
small to establish a repeatable server speedup.

| Metric | Previous | Updated |
| --- | ---: | ---: |
| Peak monsters with a target | 10,172 | 10,174 |
| Peak monsters targeting a player | 10,169 | 10,168 |
| Mean server ms per tick over 1,140 ticks | 15.829 | 15.580 |
| Mean thinker ms per tick | 15.651 | 15.401 |
| Server p95 ms per tick | 23.3 | 22.3 |
| Server ticks over 28.57 ms | 12 | 3 |
| Client FPS, 2 to 32 seconds after alert | 44.85 | 50.96 |
| Client lowest five-second FPS | 30.4 | 32.2 |
| Client lowest one-second FPS | 18 | 26 |

## Regression checks

From a Visual Studio x64 shell with clang-cl on PATH, run
`python tools/test-line-crossings.py --asan` with `789ce07` in the local
history. The fixture compares both old and new traversal loops on synthetic
blockmaps with duplicate lines, polyobjects, nested scans and off-map
bounds. Its diagonal-side test and contact recorder stand in for engine
code. All 40,000 floor and 40,000 teleport scans agreed on visit stamps
and 277,352 ordered contacts including flags.

The [Vulkan checks](../tools/vulkan/README.md) include a four-strip
readback with repeated and colliding texture keys and different scissors.
The legacy frontend alternates a translated and restored model-view matrix
and checks every pixel. Fourteen runs passed, including validation on
NVIDIA and AMD and legacy rendering with and without multisampling.
