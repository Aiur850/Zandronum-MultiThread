# Vulkan draw submission and collision queries

## Scope

The comparison build was `6300312` on Windows x64. This change keeps
`3.3-alpha-r260925-2352`, the protocol, actor order, renderer defaults and
the existing sound and networking behavior. No mod, IWAD or user configuration
changes are needed.

* A read-only movement probe visits contiguous per-block actor pointers.
  It reads live flags, radii and positions. Each block node tracks its slot
  for constant-time removal. A possible hit still takes the existing linked
  list and duplicate filter in their original order. This helps both actor
  movement and the existing client-only local effect path. The extra index
  costs one vector per block and two pointers per reserved entry.
* Only the server needs sector snapshots for lag compensation. It now keeps
  the same 35 pairs of floor and ceiling distances in tic order, outside the
  plane objects. Resetting a changed plane clears only that plane's history.
  Freeing a level discards the entire history, including when the next level
  has the same sector count. The smaller sector object saves 560 bytes per
  sector on this build, before accounting for the server history allocation.
* Vulkan groups up to 16 image and sampler pairs in a descriptor set for
  single-sampler effects. Four low bits of the aligned parameter offset
  select the pair. Compatible adjacent draws can merge without reordering
  translucent surfaces. The renderer retains resources through the frame
  fence. Devices without nonuniform indexing or quad-divergent implicit
  LOD support use ordinary bindings. Multiple samplers and incompatible
  shaders also use ordinary bindings.
* The Vulkan multipass light path projects the actual floor or ceiling fan
  for polygons of 3 to 16 points. It rejects a fan only if all points are
  beyond the same side of the current view with a rounding allowance.
  Replacement vertex projections or a nonidentity model transform disable
  the visibility test. Within a flat, contiguous fans share submission until
  the blend equation changes. Larger fans retain the immediate path.
  This is conservative frustum rejection. It makes no additional assumptions
  about opaque walls, portals, depth clamp or occlusion between objects.
* For the engine's interleaved flat vertex buffer, Vulkan resolves the
  existing storage once per group and bounds checks every fan. It reads
  the latest positions and UVs so plane motion remains visible. Other layouts
  keep the generic array reader. Geometry is still uploaded per frame.

## Measurements

Windows x64 Release, Ryzen 9 7950X, RTX 4090, 1920 by 1080, VSync off,
uncapped Vulkan, dynamic lights enabled, FMOD running with test output
muted. Runs used copied configs and private loopback sessions. The frame
benchmark measures elapsed wall time. Phase timings include nested work.

### SF227

The same modded multiplayer client demo was replayed for 37 seconds per
run, including movement and fire to activate the crowd. The first two pairs
ran in opposite order. These first two comparisons included the collision, sector history,
light and descriptor changes. The final pair also included the specialized
flat buffer reader.

| Pair | Baseline FPS | Updated FPS | Baseline p95 frame ms | Updated p95 frame ms |
| --- | ---: | ---: | ---: | ---: |
| 1 | 91.74 | 108.86 | 29.31 | 25.96 |
| 2 | 100.48 | 112.14 | 27.54 | 25.56 |
| 3 | 104.06 | 107.77 | 26.48 | 26.06 |

Mean FPS rose from 98.76 to 109.59 (+11.0%) across the three pairs.
The mean of the three p95 frame times fell from 27.77 to 25.86 ms.
The slowest complete five-second intervals measured 26.0, 41.1 and
43.7 FPS on the baseline and 45.7, 46.9 and 43.8 FPS on the candidate.
Mean sampled Vulkan recording time fell from 0.70 to 0.52 ms per frame.
The client replay includes effects and timing-dependent work. In particular
the last five seconds varied substantially between baseline runs. Frame
rates in five-second windows are averages. Individual frames can take longer.
No stable 60 FPS floor or whole-application speedup can be inferred.

A separate live SF227 server comparison used the same client route and
seed. Across the busy 20 to 50 second profile interval the server's game
tick work per thinker tick changed from 14.05 to 13.54 ms (3.6% lower).
Both simulations sustained about 35 ticks per second. Target counts peaked
at 10,172 and 10,171. The fights differed slightly, and a single live pair
is indicative only. In separate alternating-tic probe experiments, busy
ticks with more than 7,000 probes averaged 83.92 to 60.05 ns per server
probe and 138.52 to 82.31 ns per client probe. These timings include the
per-query clock overhead and exclude index maintenance.

### SND15

The distant view used the [previous camera setup](snd15-distant-view.md)
with monsters disabled, the Nexus mod set, yaw 351.24 and pitch 0.92.
Two runs per build in alternating order contributed 1,722 frames per build
after excluding 160 initial and eight trailing frame samples in each run.

| Metric | Baseline | Updated |
| --- | ---: | ---: |
| FPS | 111.43 | 122.88 |
| Mean frame time in ms | 8.97 | 8.14 |
| 95th percentile frame time in ms | 12.47 | 11.45 |
| Light pass in ms | 0.95 | 0.57 |
| Floor and ceiling light checks per frame | 4,127 | 1,025 |
| Floor and ceiling light draws per frame | 1,491 | 392 |

The buffer reader alone reduced the combined base and texture passes
from 0.992 to 0.953 ms in a separate alternating-frame test. Its isolated
whole-frame change was small. No camera override ships in the game.

## Validation and rejected trials

* The normal synchronized SND15 view matched all 2,073,600 RGB pixels.
  A rotated additive, seamless view differed at two pixels compared with
  one reference capture. Repeated reference captures themselves varied at
  one of these locations. The rotated run checked 1,553,940 sorted items.
* The Vulkan tests under `tools/vulkan` cover page rollover, sampler reuse,
  alternating textures in one draw, additive and subtractive fan order,
  interleaved buffers, invalid ranges, multisampling and frame reuse.
  All 212 engine shader variants compiled in both modes. 195 used pages.
  Validation used the local Clang build of the Khronos layer. An alternate
  layer build faulted inside the validation DLL.
* Run `tools/test-position-candidates.py --asan` and
  `tools/test-sector-history.py --asan` with Python from a clang-cl
  developer environment. The fixtures compared 262,144 queries, 795,478
  ordered contact callbacks, 50,000 sector lists and 5,968,200 history
  checks. Line crossing, actor setup, visual update and local effect tests
  also passed.
* `tools/test-renderer-compatibility.py` tested the official September
  build against this server and this client against the official server
  in software, OpenGL and Vulkan on Doom II MAP01.
* Trials of smaller software tiles, four-column drawing, specialized spans,
  seven software workers, OpenGL multi-draw and OpenGL matrix readback
  did not consistently improve total frame time. A special inert actor
  relink shortcut and a compact light lookup table also showed little or
  no benefit. These experiments are excluded. Existing software and OpenGL
  raster paths, worker counts and the serialized actor tick loop remain.
