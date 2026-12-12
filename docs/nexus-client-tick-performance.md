# Client ticks and positional sound in SF227

## Settings and behavior

In Sound Options > Advanced options, **Play distant one-shot sounds** defaults
to **Off**. Use `snd_playdistant 0` for the fast path or `snd_playdistant 1`
to restore the original playback policy. This archived local preference
applies immediately to new sounds in single-player and on clients. A
dedicated server already bypasses playback. The option requires no changes
to FMOD, mods, the stock menu resource or network messages.

The fast path skips an actor effect only if the listener is more than 256
map units beyond its scaled cutoff and the loaded sample has a known
nominal length of 1 to 1,000 ms. It keeps normal playback for player and
camera sounds, loops, UI, area, unpaused, singular and unattenuated sounds,
logarithmic falloff, occupied channels and actor sound sequences waiting on
the body channel. The decision follows alias resolution, channel selection
and random pitch selection. A skipped effect never starts a channel. You
can miss the tail if you move into range quickly. Channel queries, sound
limits and later channel allocation can also differ. Turn it on if a mod
depends on the old behavior.

The separate thinker change prefetches more movement and state fields eight
nodes ahead on Clang and GCC. All reads that affect game state and all
actor ticks stay in the original order on the game thread. The shared
thinker code runs on the server as well.

## Matched multiplayer playback

Follow the [SF227 movement test](nexus-moving-client-performance.md) with
the same local client demo, 31 mods, route, hardware and measurement
windows. The baseline is `076cee6`, including Vulkan sprite culling.
This series used 1920 x 1080 Vulkan, a 144 FPS cap, VSync requested off,
FMOD Ex 4.44.64 active, 32 channels and `snd_sfxvolume 0.25`. Music, menu
and announcer levels were zero. Only the test process was muted in Windows.
Each run used a private copy of the configuration. Identical diagnostic
timestamps after display were used in all three groups.

| Build | Lowest 5 s FPS, three runs | Median lowest 1 s FPS | Median busy 10 s FPS | Median route FPS | Median busy p95 frame time |
| --- | --- | ---: | ---: | ---: | ---: |
| Previous | 10.6, 13.6, 16.8 | 8 | 16.63 | 30.32 | 109.83 ms |
| Prefetch alone | 17.8, 20.4, 19.4 | 15 | 21.19 | 33.95 | 69.36 ms |
| Updated default | 26.0, 24.8, 26.6 | 19 | 30.15 | 44.94 | 55.56 ms |

The median lowest five seconds improved from **13.6 to 26.0 FPS (+91.2%)**.
The busy section improved by 81.3% and the whole route by 48.2%. The
previous and prefetch-only runs alternated order in pairs. The final
three runs followed separately. Across run pairs, 2,398 common displayed
ticks matched the previous player positions to whole map units. The
improvement depends on the sound and actor load. This demo peaked at
10,170 monsters targeting the moving player. Live fights vary with
movement, monster behavior and packet timing. These numbers do not
guarantee a minimum frame rate or predict other maps.

A separate private loopback check with both changes peaked at 10,169
monsters targeting the moving player. Over seconds 2 to 32 after
activation, the client averaged 50.86 FPS with a lowest five-second rate
of 21.6 FPS and a lowest second of 8 FPS. The server averaged 15.48 ms
per tick over 1,160 ticks. This is a live sanity check with no matched
live baseline.

## Single-player and validation

A separate local single-player SF227 timedemo exercised the same mod
order and a stationary encounter with FMOD active. The initial two
alternating pairs, before the additional actor sequence guard, averaged
21.69 / 19.30 and 21.80 / 19.44 ms of thinker time per tick with distant
playback on / off. The corresponding longest ticks were 102.91 / 54.18
and 102.42 / 51.55 ms. All 350 sampled actor and random-state hashes
matched in each run. With the final guard in place, the diagnostic
sound-index build also matched all 350 hashes with the preference on
and off. Diagnostic overhead makes its timings unsuitable for comparison.
These tests measure thinker time separately from FPS.

Use `python tools/test-distant-sound.py` from a VS x64 environment with
clang-cl on PATH for the distance, length, control, channel and sequence
cases. The test compiles the actual decision function with a mock mixer.
The in-game menu was checked at 1920 x 1080 with a temporary INI and
the archived preference was verified across launches. The sound index
fixture exercised device reset and save/load in both directions with
the previous build. The installed builds use the original audio library
and the same `3.3-alpha-r260925-2352` compatibility string.

## Why this helped

In a diagnostic run of the updated build over ticks 525 through 874, the
engine skipped 264,299 short effects and submitted 77,895 positional sounds
to FMOD. The full logic step averaged 19.98 ms and the thinker portion
15.86 ms. Starting 3D channels averaged 0.62 ms per tick. The duration
check averaged 0.029 ms per tick. These timings overlap and include probe
cost. The diagnostic was separate from the FPS runs.

97 requests encountered unloaded sound data. At tick 773, loading accounted
for 16.08 ms of the 16.67 ms measured in sound starts. FMOD 3D starts
on that tick took 0.38 ms. Future tests should compare selectively caching
these sounds against the added load time and memory. The engine already
precaches sounds known to initial actors and map definitions. The tests
did not replace the mixer or move sound calls to other threads.
