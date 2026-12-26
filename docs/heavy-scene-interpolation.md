# Heavy-scene movement and optional Vulkan sprite interpolation

The normal and profiling builds keep the `3.3-alpha-r260925-2352` protocol.
There are no new packets or server settings. Existing configuration, WADs,
FMOD and renderer selection can stay as they are.

## Using the optional redraw

This feature defaults to off. For uncapped Vulkan gameplay, use these
console settings if you want to try it.

```text
vid_vsync 0
vid_maxfps 0
cl_capfps 0
vk_sprite_interpolation 1
```

Use `vk_sprite_interpolation 0` to disable it. Restore your previous
VSync and frame cap separately. Enabling the option does not change those
settings. It needs the normal threaded renderer, frame overlap, draw sync,
no MSAA and a non-FIFO presentation mode. Removing a cap can increase GPU
load, power use and tearing. The ordinary FPS counter measures game frames.

During a long game tick the Vulkan worker can redraw the last ordered
batch once using up to 10 ms of remaining sprite motion between two
known positions. The worker uses captured data only. Foreground geometry
still blocks the sprite. Player sprites, models, large jumps, bobbing
actors and portal views are excluded. It needs an eligible billboard
list with at least 1,024 entries and at least 16 moving quads in the final
unflushed draw list. A clear, upload or target change can freeze earlier
sprites into the background. At the tic endpoint no extra motion remains.

The intermediate view keeps the original camera, HUD, animation frames,
visibility, lighting, clipping and translucent sort order. Small visual
discrepancies can occur near overlaps and occlusion edges. It cannot show
new input, advance the server or fill every stall. Leave it disabled if
you prefer a consistent view of all objects or are GPU limited.

The worker saves color, depth and stencil before the final list. Its
two lazy images cost about 24 MiB at 1080p or 95 MiB at 4K before driver
overhead. The normal screen stays available for readbacks. An early
frontend request cancels the 10 ms wait. The worker skips busy fences,
unavailable swap images and surface recreation. Once acquired, an image
must be submitted, so a redraw already in progress can still cost time.
The CPU cannot mutate the context until the existing handoff completes.
Failure to allocate the extra images disables the feature for that context.

## Always-on work

* OpenGL and Vulkan reuse verified sprite rotations and unscaled texture
  metrics within a view. Each material, actor scale, offset, mirror,
  lighting and clipping decision is still checked in draw order.
* The multiplayer client checks every original substep for multi-step
  missiles that have no blockmap links. The fast path requires line-free
  blocks, a single unchanged flat sector and no possible actor contact. One final relink
  preserves sector order, blocking state and visit counters. Any uncertainty
  leaves the complete movement to the usual routine.
* Vertical tests skip the linked list only when the existing collision
  probe excludes all potential blockers. Player and species-sensitive
  queries and positive probes retain the original iterator and tie order.
  Actor ticking, actions and contact handling remain serialized.

## Measurements

Windows x64 Release, clang-cl C++26, Ryzen 9 7950X and RTX 4090, 1920 by
1080 Vulkan with lighting, full particle density, uncapped, VSync off,
FMOD 4.44.64 active and test process muted. The SF227 multiplayer replay
uses 31 Nexus Infinity Gods files and a player firing and moving across
the arena. A separate instrumented executable records timing. The probes
and demo are excluded from the distributed executable and source tree.

Randomized within-run comparisons include failed fast-path attempts.
The percentages describe CPU time in the measured regions.

| Region | Samples | Original | Updated | Reduction |
| --- | ---: | ---: | ---: | ---: |
| Sprite layout section | 25,800,000 | 68.76 ns | 57.16 ns | 16.9% |
| Eligible multi-step missile movement | 838,384 | 727.33 ns | 676.50 ns | 7.0% |
| Vertical collision queries | 100,000 | 730.39 ns | 381.04 ns | 47.8% |

The sprite result favored the cache in 127 of 129 blocks. Multi-step
movement improved in all ten blocks. The single-step trial cost about
8 ns extra per call, so those moves retain the original loop. The
vertical test checked 30,138 negative shortcuts against the original
function. These short measurements include timer overhead.

### Replay timing

Five 37-second runs in test order used the same replay and
coarse game-loop probes. The updated runs also timestamped each present.
The busy window covers tics 825 through 999 with 8,001,450 existing
and 554,794 fresh thinker visits in every row. The low uses rolling
windows of at least one second after tic 99. The p95 is the 95th
percentile of regular game frame time in the busy window.

| Configuration | Full FPS | Busy FPS | Busy p95 ms | Low 1 s FPS | Busy simulation ms/tic |
| --- | ---: | ---: | ---: | ---: | ---: |
| Updated, optional redraw | 131.93 | 53.37 | 30.94 | 38.92 | 17.29 |
| Updated, default | 135.76 | 54.40 | 30.24 | 37.97 | 17.30 |
| Previous build `0d3bca9` | 133.25 | 49.99 | 33.13 | 34.29 | 17.67 |
| Final, default | 141.43 | 53.03 | 33.09 | 34.73 | 17.50 |
| Final, optional redraw | 138.65 | 53.39 | 30.82 | 37.91 | 17.30 |

The last two runs repeat the same test after restricting the missile
shortcut to client mode. This recording uses client mode. The previous
build's three passes ranged from 127.78 to 133.25 FPS overall, 49.21 to
51.05 FPS during the fight, and 32.15 to 36.16 FPS for the low. The two
updated default runs ranged from 135.76 to 141.43 overall and 53.03
to 54.40 during the fight. Their lows varied from 34.73 to 37.97 FPS.
Compared to the adjacent 49.99 baseline the busy improvement was 6.1%
to 8.8%. Lows overlap and the sample is small. During development two
experimental passes fell to 20.80 and 29.01 busy FPS with repeated
catch-up ticks. Both simulation and drawing slowed down. The cause
was not isolated and the final runs did not reproduce this stall.

The first opt-in pass submitted 267 primary frames plus 104 intermediate
images in the busy window. That is 74.18 submissions per second with a
52.86 low over one second. The busy p95 interval between submissions
fell from 30.72 ms for the primary frames alone to 28.21 ms including
the extra images. The longest interval stayed at 47.70 ms. The display
can discard or tear submissions. Physical scanout and input latency
were not measured. The game thread still produced 53.37 FPS, and a
17.29 ms simulation tick alone exceeds a 60 Hz frame budget.

The final opt-in repeat submitted 267 primary and 106 extra images in
the same window. It averaged 74.62 submissions per second with a 51.57
low. The busy p95 submission interval went from 30.69 ms for primary
frames alone to 26.64 ms including redraws. The longest was 48.13 ms.

### Dedicated server

An isolated SF227 server ran the same mod list with a firing client.
It reached 10,171 targeted monsters. The player got stuck near the
start, so this is a different encounter from the roaming replay. Old and
new code paths were selected per call using a test-only random sequence.
Vertical queries fell from 424.88 to 288.10 ns over 100,000 calls
(32.2% less time). The multi-step missile trial went from 885.08 to
902.83 ns over 373,506 calls. The released shortcut therefore requires
client mode, which includes multiplayer demo playback. Servers and
single-player retain the original missile movement. The vertical shortcut
is shared. There is no measured whole-server speedup.

## Verification

* A separate fixed-tick run restored state before executing the original
  movement for comparison. Across 700,000 attempts, 247,760 predictions
  matched the original path, including 241,257 multi-step moves. The
  other 452,240 attempts left state untouched. Checks included actor
  fields, sector links, touching nodes, blocking pointers, special-line
  order, push time and visit counters.
* All eleven final fixed-time 1080p RGBA captures matched one earlier
  reference run. Baseline runs themselves differed in a small HUD region
  and at tick 85. These are sampled images with interpolation disabled.
* The standalone Vulkan checks exercise redraw pixels, saved depth,
  original screen readback, MSAA fallback, cancellation, resize, worker
  errors, resource lifetime and shutdown. Check the legacy test reports
  `Interpolated image checked: 1` at 1x on supported hardware and 0 at
  4x. Synchronization validation reported no errors on this machine.
* The Windows x64 clang-cl test commands include
  `python tools/test-open-missile.py --asan` (50,000 cases) and
  `python tools/test-position-candidates.py --asan` (266,240 vertical
  queries with 24,802 blockers plus ordered position and sector tests).
  Local effects, actor setup, empty-block relinking, BSP projection and
  visual-update fixtures also passed.
* A stock September client received an authenticated snapshot from the
  updated server. Updated software, OpenGL and Vulkan clients each
  authenticated and rendered 100 frames against a stock September
  server on Doom II MAP01.
