# SND15 performance on Babylon's Chimera

## Why the first shot and movement were slow

* The native Vulkan adapter was rebuilding render state for each visible
  floor and ceiling subsector. It also allocated temporary indices and
  repeatedly looked up the same buffers while reading sequential vertices.
  It now validates each input range once and reuses vertex storage on the
  render thread. Up to 128 visible fans with shared state use one capture.
  Fan centers and winding stay independent. The lighting pass that can
  change parameters for every fan keeps separate draws.
* A burst of monster alerts could load many unfamiliar sounds on the
  game thread. The [sound queue](nexus-sound-warmup.md) now prepares
  likely alert and active sounds using the existing asynchronous FMOD
  decoder. Learned sounds have priority. Actual requests still resolve
  aliases, pick random sounds, select channels and fall back to the
  normal loader in their original order.

The sound change applies to all client renderers. The drawing optimization
is specific to Vulkan. Server simulation, network packets and mod assets
are unchanged.

## Local measurements

Compared with `98bc245` on Windows x64, Clang Release, RTX 4090, native
Vulkan at 1920 ? 1080. The test used a windowed client, the Lexicon build
133 SND15 map with Nexus and Infinity Gods 0.8, a private loopback server
and a copy of the play settings. Effects ran with audio output muted,
music volume zero, no FPS cap and VSync off. The player used god mode,
fired a handgun three times and moved forward, right, backward and left
repeatedly from spawn. After the first shot, 5,751 of 6,291 living
monsters targeted the player in each live test.

The recorded fight holds the route and server messages constant. The
live tests start with empty sound hint directories. Real movement and
combat can diverge when client and server timing changes. Both comparisons
ran in baseline, candidate, candidate, baseline order. Results cover
about 25 seconds from the first attack, excluding startup and map loading.

| Workload | Average FPS | Slowest full second, FPS | 99th percentile frame, ms | Longest frame near first shot, ms |
| --- | ---: | ---: | ---: | ---: |
| Recorded, baseline | 121.3 / 117.1 | 77 / 73 | 22.3 / 22.2 | 49.1 / 49.0 |
| Recorded, candidate | 154.8 / 145.7 | 89 / 88 | 20.5 / 20.9 | 42.1 / 42.2 |
| Live, baseline | 110.8 / 121.0 | 60 / 64 | 25.5 / 23.7 | 167.6 / 151.3 |
| Live, candidate | 126.3 / 145.1 | 70 / 71 | 22.1 / 22.4 | 38.0 / 28.0 |

The two-run averages improved by 26% on replay and 17% live. Mean time
in the display call on replay fell from 5.78 to 4.57 ms. The slowest
second counts frames completed over a rolling 1,000 ms window. The shot
column reports the longest frame in the opening 35 game ticks. These are
engine frame intervals from instrumented builds. The results depend on
the scene, sound cache, hardware and display settings.

A separate replay pair with the 144 FPS limit and VSync requested averaged
100.9 and 111.9 FPS. The slowest one-second window rose from 68 to 90 FPS.
The client ran in a hidden window for automation, so a monitor in full
screen or borderless mode can have different presentation timing.

## Validation

A separate one-tick-per-frame replay matched all 338,104 logged sound
selections in order, including original and resolved IDs, channel and
flags. The same player positions and health were observed. These probes
compare engine decisions and do not compare the final mixed waveform.

Some screenshots varied between processes, including repeat runs of the
old build. With texture sorting disabled to fix geometry order, vertex
and index hashes matched at all eight sampled ticks. An additional
instrumented run checked both capture paths side by side on the same
render state. More than 5.3 million original array ranges matched the
optimized path for vertex data, indices, shader parameters, batch keys
and draw boundaries. Timing runs used normal rendering with texture
sorting enabled and no comparison probes.
