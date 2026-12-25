# Preparing frequently used map sounds

**Preload recent map sounds** is on by default under Sound Options > Advanced
options. Use `snd_asyncprecache 0` to disable it or `snd_asyncprecache 1`
to enable it. This is a local setting for single-player and multiplayer
clients, independent of [distant sound playback](nexus-client-tick-performance.md).
It works with any graphics renderer. A dedicated server bypasses the queue.
Music, voice chat, network messages and the FMOD DLL are unchanged.

## What happens on a map

The first visit records which short Ogg Vorbis effects needed loading during
play. It skips sounds already flagged for the regular precache, raw samples,
player reserves, alias entries and random headers. A map change, device reset
or normal shutdown saves up to 768 hints. Returning to the map with the same
files lets FMOD prepare these effects before a burst of monster activity.
On the first visit the game can also [prepare monster sounds](snd15-performance.md).
Once the player has a listener and the map snapshot is ready, the game thread
checks the living monsters' alert and active sounds once. It follows aliases
and lists possible random variants without selecting one. These candidates
use the remaining hint slots after the learned entries. Only a normal load
can add a candidate to the saved history. With little time before combat,
few eligible samples or monsters that spawn later, the benefit may be small.

On Windows the usual directory is `%LOCALAPPDATA%\zdoom\cache\zandronum-sfx`.
It holds at most 32 files of 9,224 bytes each. Each contains a map and
mod-list key and numeric sound IDs, lump indices and lengths. Removing the
files with the game closed restarts learning. A slot collision can replace a
previous map's list. Each entry is validated against the current sound table
and archive. All audio bytes come from the currently loaded WADs and PK3s.

The game thread reads up to four effects per sound update, with at most 12
pending decodes. Learned samples are at most 256 KiB encoded and fifteen seconds
long. FMOD Ex opens private in-memory samples with `FMOD_NONBLOCKING`.
Only FMOD handles the background decode. The game thread polls completion,
keeps at most 64 MiB of ready PCM, resolves aliases, applies loop metadata
and transfers the requested sample to its normal owner. The ready limit
excludes FMOD's pending work and samples already in normal use.

The regular synchronous loader handles misses, unsupported formats, failures
and requests that arrive before completion. Disabling preloading or resetting
the sound device releases outstanding handles before freeing their input
buffers. This can briefly wait for pending FMOD loads. There are no new
callbacks into game code, changes to playback order or channel limits.

## SF227 measurements

The [multiplayer movement replay](nexus-moving-client-performance.md) used the
same 31 Nexus Infinity Gods files, player inputs and recorded server packets.
The fight peaked at 10,170 monsters targeting the moving player. Tests used
1920 x 1080 Vulkan, 32 channels, a 144 FPS cap, VSync requested off and FMOD
Ex 4.44.64 at `snd_sfxvolume 0.25`. Windows muted just the test process.
The display timer was identical for both conditions. The prior fast distant
sound setting stayed enabled (`snd_playdistant 0`). Off and on refer only to
`snd_asyncprecache`. Enabled runs used the same 536 hints learned from a
separate replay and kept in an isolated directory.

The measured route covers ticks 300 through 1419. The busy interval covers
ticks 525 through 874. The lowest five seconds is the minimum number of
frames in a rolling five-second window divided by five.

| Final series in run order | Lowest 5 s FPS, off / on | Busy 10 s FPS, off / on | Route FPS, off / on | Busy p95 frame ms, off / on |
| --- | ---: | ---: | ---: | ---: |
| On first | 23.6 / 23.6 | 28.96 / 30.93 | 44.80 / 45.88 | 57.46 / 59.74 |
| Off first | 27.2 / 28.2 | 32.04 / 32.81 | 46.68 / 47.00 | 52.70 / 51.87 |
| On first | 26.4 / 22.2 | 30.66 / 27.83 | 46.57 / 46.00 | 56.52 / 61.71 |
| Off first | 25.8 / 28.2 | 30.92 / 30.53 | 44.48 / 46.54 | 54.92 / 54.00 |
| On first | 28.0 / 27.0 | 32.24 / 31.44 | 47.70 / 47.95 | 51.07 / 52.09 |
| Median | 26.4 / 27.0 | 30.92 / 30.93 | 46.57 / 46.54 | 54.92 / 54.00 |

The median lowest five seconds improved by 2.3%, with two wins, two losses
and one tie. The median lowest second was 21 FPS in both groups. One enabled
run dipped to 8 FPS for a second. The median route FPS was essentially flat
(-0.07%). The logic interval before display, which includes demo processing,
took less total time over the route in four pairs. None of this establishes
a repeatable improvement to minimum FPS. The benefit is less synchronous
loading. Positions matched to whole map units on all 4,994 common displayed
ticks. The first three pairs gave a lower median five-second rate with
preloading, so the series was extended by two more alternating pairs.

In the initial three alternating pairs, median lowest five-second FPS rose
from 23.6 to 27.8, busy FPS from 29.15 to 31.92 and route FPS from 44.51
to 47.10. Player positions matched to whole map units on 2,948 common
displayed ticks. The five-pair series above followed changes to
bounds, duplicate handling, the idle path and reset behavior. The learning
limit was subsequently raised from 10 to 15 seconds so a fresh visit could
learn the same 10.6-second effect already in the timing cache. The new
threshold only affects which hints can be learned. These are replay
measurements. A live server, different mods or another route can produce
different frame times. Neither series establishes a minimum FPS.

A separate instrumented cold and repeat visit showed why preloading helps.
Out of 511 learned entries, 496 went to FMOD, 479 became ready and 454
were used. During the busy interval 48 prepared sounds were used. Total
synchronous sample creation time over those 350 ticks dropped from 130.3
to 43.4 ms. Synchronous archive reads dropped from 12.2 to 6.3 ms. These
figures cover on-demand loads only. Preloading moves work earlier and
does not eliminate the work of decoding.

A second diagnostic pair used the shipping thresholds, started with an
empty directory and exited normally between visits. The first visit saved
507 hints. FMOD queued 492 samples, 473 became ready and 446 were used.
In the busy interval, 52 were used and synchronous sample creation fell
from 129.9 to 26.6 ms (-79.5%). On-demand archive reads fell from 12.5
to 5.0 ms. The 10.6-second Tier1/Roll sound cost 10.87 ms to create at
tick 773 on the first visit. On the next visit it was ready at tick 158
and used at tick 773.

## Other approaches tested

The following experiments used the initial warm cache. They were excluded
from the release because none showed a repeatable improvement in the
slowest stretch over preloading alone.

| Experiment | Lowest five-second FPS per run | Route FPS per run |
| --- | ---: | ---: |
| Preloading alone | 26.0, 28.0, 27.8 | 46.94, 48.00, 47.10 |
| FMOD zero-volume virtualization | 26.0 | 45.86 |
| 256 virtual slots for distant short effects | 29.2, 26.6, 27.4 | 48.10, 46.39, 46.47 |
| 256 virtual slots for distant effects over 1 through 5 seconds | 27.6, 25.2 | 48.76, 44.50 |
| XAudio2 for eligible mono positional effects | 27.4, 20.6 | 46.25, 44.24 |

The short-effect experiment advanced virtual voices on the FMOD clock and
started audible playback at the elapsed position. It tracked about 22,500
sounds per run. Only 24 to 26 reached the listener. It had limited capacity
and could not preserve every tail. The separate longer-effect trial fell
back to normal playback when full. In a single pair with
`snd_playdistant 1`, FMOD's zero-volume virtualization reduced the lowest
five-second rate from 19.4 to 13.2 FPS.

The Windows XAudio2 experiment handled 7,951 and 8,028 positional effects.
It retained FMOD for decoding, unsupported voices, music and voice chat.
The prototype used simplified spatialization. It cannot predict how a
complete replacement backend would perform.

## Checks

From a VS x64 command prompt with clang-cl on PATH, run the queue test
from the repository root. Use a new, nonexistent scratch directory on each
invocation and leave assertions enabled.

```bat
clang-cl /nologo /std:c++latest /EHsc /O2 /D_CRT_SECURE_NO_WARNINGS tools\test-sound-warmup.cpp /Fobuild\warmup.obj /Febuild\warmup.exe
build\warmup.exe build\warmup-%RANDOM%-%RANDOM%
python tools\test-distant-sound.py
```

The queue fixture also passed under AddressSanitizer. It exercises slow
decodes, duplicate and damaged records, changed assets, early requests,
oversized output, device teardown and disabling and re-enabling the queue.
An in-game fixture learned 30 real Ogg effects on a normal exit, used all
30 on the next launch and reset the device while work was pending.
The channel lifecycle fixture checked game-thread ownership, channel order
and loading saved games in both directions with the previous build.
